#include "execution_store_probe.hpp"

#include <cstdlib>
#include <expected>
#include <filesystem>
#include <iostream>
#include <memory>
#include <meta>
#include <stdexcept>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <exec/static_thread_pool.hpp>
#include <stdexec/execution.hpp>

import cqrs;
import cqrs.workflow;
import cqrs.workflow.execution;
import flashcards.application;
import flashcards.infrastructure.sqlite;

namespace fs = std::filesystem;
namespace wf = cqrs::workflow;
namespace f  = flashcards;
namespace sx = stdexec;

namespace
{

enum class Issue
{
    rejected,
    nesting,
    rollbackOnly,
    transient,
    uncertainCommit,
    storage
};

using Result = std::expected< f::Id, Issue >;

namespace participantFixture
{
struct[[= cqrs::Command{}]]
Insert
{
    using result_type                = Result;
    static constexpr bool retry_safe = true;
    std::string           name;
};

struct[[= cqrs::Query{}]]
Reject
{
    using result_type = Result;
    f::Id acceptedId{};
    bool  refuseFirst{};
};

struct Participation
{
    using cqrs_policy = cqrs::MandatoryPolicy;
};

struct Context
{
    f::SqliteStore       &store;
    const f::Transaction *owner;
    std::thread::id       agent;
    unsigned             *insertions;
    unsigned             *rejections;
};

struct[[= cqrs::Behavior{ 5 }]]
RequireOwner
{
    using policy_type = Participation;

    Result handle
    (
        auto &,
        Context &context,
        auto next,
        Participation
    )
    {
        if( !context.owner || context.agent != std::this_thread::get_id() )
        {
            return std::unexpected( Issue::nesting );
        }
        return next();
    }
};

[[= cqrs::Handler<>{}]]
Result insert
(
    const Insert &message,
    Context      &context
)
{
    if( context.insertions )
    {
        ++*context.insertions;
    }
    return context.store.insertDeck( message.name, "" ).id;
}

[[= cqrs::Handler<>{}]]
Result reject
(
    const Reject &message,
    Context      &context
)
{
    if( !message.refuseFirst || !context.rejections )
    {
        return std::unexpected( Issue::rejected );
    }
    if( ++*context.rejections == 1 )
    {
        return std::unexpected( Issue::transient );
    }
    return message.acceptedId;
}

using Policies =
    cqrs::PolicySettings< cqrs::DefaultPolicies< Participation{} >, cqrs::RequiredPolicies< Participation > >;
using Config = cqrs::Configuration< Context, cqrs::Discovery< ^^participantFixture >, Policies >;
}

using participantFixture::Insert;
using participantFixture::Reject;

struct Session
{
    f::SqliteStore          &store;
    f::Transaction          *transactionOwner{};
    bool                     permitSharing{};
    bool                     rollbackOnly{};
    sx::inplace_stop_source *afterCommitAttempt{};
    wf::TraceEffect          effect{ wf::TraceEffect::notReported };
    std::thread::id          agent{ std::this_thread::get_id() };
    unsigned                *insertions{};

    unsigned             *rejections{};
    wf::TraceStage        transactionStage{ wf::TraceStage::transaction };
    static constexpr bool safeTransactionalWorkflowRetry = true;

    wf::TraceEffect workflowEffect() const noexcept
    {
        return effect;
    }

    wf::TraceStage workflowStage() const noexcept
    {
        return transactionStage;
    }

    wf::TraceError workflowErrorId( Issue issue ) const noexcept
    {
        return { 88, static_cast< unsigned >( issue ) + 1 };
    }

    template< typename Request >
    Result send( Request request )
    {
        participantFixture::Context context{ store, transactionOwner, agent, insertions, rejections };
        cqrs::AutoMediator< participantFixture::Config > conduit( context );
        return conduit.send( std::move( request ) );
    }

    template< typename Body >
    auto transaction( Body body, wf::Nesting nesting ) -> decltype( body() )
    {
        using Expected = decltype( body() );
        if( agent != std::this_thread::get_id() )
        {
            return Expected( std::unexpected( Issue::storage ) );
        }
        if( transactionOwner )
        {
            if( !permitSharing || nesting != wf::Nesting::share )
            {
                rollbackOnly = true;
                effect       = wf::TraceEffect::rollbackOnly;
                return Expected( std::unexpected( Issue::nesting ) );
            }
            auto result = body();
            rollbackOnly |= !result;
            effect = rollbackOnly ? wf::TraceEffect::rollbackOnly : wf::TraceEffect::notReported;
            return result;
        }

        transactionStage = wf::TraceStage::transaction;
        effect           = wf::TraceEffect::notReported;
        try
        {
            auto owner       = store.begin( true );
            transactionOwner = owner.get();
            permitSharing    = nesting == wf::Nesting::share;
            rollbackOnly     = false;
            struct Reset
            {
                Session &session;
                ~Reset()
                {
                    session.transactionOwner = nullptr;
                }
            } reset{ *this };
            auto result = body();
            if( result && !rollbackOnly )
            {
                effect           = wf::TraceEffect::uncertain;
                transactionStage = wf::TraceStage::commit;
                owner->commit();
                effect = wf::TraceEffect::committed;
                if( afterCommitAttempt )
                {
                    (void)afterCommitAttempt->request_stop();
                }
            }
            if( !result && !rollbackOnly )
            {
                effect = owner->tryRollback() ? wf::TraceEffect::rolledBack : wf::TraceEffect::uncertain;
            }
            if( result && rollbackOnly )
            {
                return std::unexpected( Issue::rollbackOnly );
            }
            return result;
        }
        catch( const f::StorageFailure & )
        {
            if( effect == wf::TraceEffect::uncertain )
            {
                if( afterCommitAttempt )
                {
                    (void)afterCommitAttempt->request_stop();
                }
                return std::unexpected( Issue::uncertainCommit );
            }
            return std::unexpected( Issue::storage );
        }
    }
};

struct AsyncSession
{
    f::SqliteStore          &store;
    sx::inplace_stop_source *afterCommitAttempt{};
    unsigned                *insertions{};
    unsigned                *rejections{};
    Session                  syncWorkflowSession() const
    {
        Session value{ store };
        value.afterCommitAttempt = afterCommitAttempt;
        value.insertions         = insertions;
        value.rejections         = rejections;
        return value;
    }
};

struct Directory
{
    fs::path name;
    Directory()
    {
        auto buffer = ( fs::temp_directory_path() / "flashcards-workflow-txn-XXXXXX" ).string();
        if( !mkdtemp( buffer.data() ) )
        {
            throw std::runtime_error( "Cannot make temporary directory" );
        }
        name = std::move( buffer );
    }
    ~Directory()
    {
        std::error_code issue;
        fs::remove_all( name, issue );
    }
};

wf::TraceEvent transactionTerminal( const wf::TraceLog &log )
{
    const auto events = log.snapshot().events;
    for( auto item = events.rbegin(); item != events.rend(); ++item )
    {
        if
        (
            item->kind == wf::Kind::transaction    &&
            item->state != wf::TraceState::entered &&
            item->state != wf::TraceState::skipped
        )
        {
            return *item;
        }
    }
    throw std::runtime_error( "Missing transaction terminal trace" );
}

}

int main
(
    int  argc,
    char **argv
)
{
    if( argc != 2 )
    {
        std::cerr << "transaction check failed at line " << __LINE__ << '\n';
        return EXIT_FAILURE;
    }
    Directory      directory;
    f::SqliteStore store( directory.name / "workflow.db", argv[1] );
    f::Application app( store );
    Session        synchronous{ store };

    unsigned unownedWrites = 0;
    synchronous.insertions = &unownedWrites;
    if( synchronous.send( Insert{ "No transaction" } ) != std::unexpected( Issue::nesting ) || unownedWrites != 0 )
    {
        std::cerr << "transaction check failed at line " << __LINE__ << '\n';
        return EXIT_FAILURE;
    }
    synchronous.insertions = nullptr;

    auto create = wf::invoke< Insert >
    (
        []( const std::string &name )
        {
            return Insert{ name };
        }
    );
    auto fail = wf::invoke< Reject >
    (
        []( f::Id )
        {
            return Reject{};
        }
    );
    auto inner     = wf::transaction( create | fail, wf::Nesting::share );
    auto recovered = wf::recover
    (
        inner,
        []( Issue issue )
        {
            return issue == Issue::rejected;
        },
        wf::transform
        (
            []( const auto & )
            {
                return f::Id{ 1 };
            }
        )
    );
    auto rejectedOuter = wf::transaction( recovered, wf::Nesting::share );
    auto rolledBack    = wf::run< Issue >( synchronous, rejectedOuter, std::string( "Rollback sync" ) );
    if( rolledBack != std::unexpected( Issue::rollbackOnly ) )
    {
        std::cerr << "transaction check failed at line " << __LINE__ << '\n';
        return EXIT_FAILURE;
    }

    const auto ownerDenied       = wf::transaction( wf::transaction( create, wf::Nesting::share ) );
    const auto participantDenied = wf::transaction( wf::transaction( create ), wf::Nesting::share );
    for( const auto &result : { wf::run< Issue >( synchronous, ownerDenied, std::string( "Owner did not share" ) ),
             wf::run< Issue >( synchronous, participantDenied, std::string( "Participant did not join" ) ) } )
    {
        if( result != std::unexpected( Issue::nesting ) )
        {
            std::cerr << "transaction check failed at line " << __LINE__ << '\n';
            return EXIT_FAILURE;
        }
    }

    exec::static_thread_pool worker( 1 );
    auto                     scheduler       = worker.get_scheduler();
    auto                     traceRollback   = std::make_shared< wf::TraceLog >();
    auto                     rolledBackAsync = sx::sync_wait
    (
        wf::runAsyncTraced< Issue >
        (
            AsyncSession{ store },
            rejectedOuter,
            std::string( "Rollback async" ),
            scheduler,
            traceRollback
        )
    );
    if( !rolledBackAsync || std::get< 0 >( *rolledBackAsync ) != std::unexpected( Issue::rollbackOnly ) )
    {
        std::cerr << "transaction check failed at line " << __LINE__ << '\n';
        return EXIT_FAILURE;
    }
    const auto rejectedEvent = traceRollback->snapshot().events.back();
    if
    (
        rejectedEvent.kind != wf::Kind::transaction           ||
        rejectedEvent.path.id() != "root"                     ||
        rejectedEvent.effect != wf::TraceEffect::rollbackOnly ||
        rejectedEvent.state != wf::TraceState::rejected
    )
    {
        std::cerr << "transaction check failed at line " << __LINE__ << '\n';
        return EXIT_FAILURE;
    }
    auto before = app.send( f::ListDecks{} );
    if( !before || !before->empty() )
    {
        std::cerr << "transaction check failed at line " << __LINE__ << '\n';
        return EXIT_FAILURE;
    }

    auto                    traceCommit = std::make_shared< wf::TraceLog >();
    sx::inplace_stop_source lateStop;
    unsigned                cleanupCalls = 0;
    wf::Terminal            cleanupState = wf::Terminal::stopped;
    const auto              scopedCreate = wf::finally
    (
        wf::transaction( create ),
        [&]( wf::Terminal state ) noexcept
        {
            ++cleanupCalls;
            cleanupState = state;
        }
    );
    auto written = sx::sync_wait
    (
        sx::write_env
        (
            wf::runAsyncTraced< Issue >
            (
                AsyncSession{ store, &lateStop },
                scopedCreate,
                std::string( "Committed" ),
                scheduler,
                traceCommit
            ),
            sx::prop{ sx::get_stop_token, lateStop.get_token() }
        )
    );
    auto after = app.send( f::ListDecks{} );
    if
    (
        !written                   ||
        !std::get< 0 >( *written ) ||
        !after                     ||
        after->size() != 1         ||
        after->front().name != "Committed"
    )
    {
        std::cerr << "transaction check failed at line " << __LINE__ << '\n';
        return EXIT_FAILURE;
    }
    const auto committedEvent = transactionTerminal( *traceCommit );
    if
    (
        cleanupCalls != 1                                   ||
        cleanupState != wf::Terminal::success               ||
        !lateStop.stop_requested()                          ||
        committedEvent.kind != wf::Kind::transaction        ||
        committedEvent.effect != wf::TraceEffect::committed ||
        committedEvent.state != wf::TraceState::completed   ||
        committedEvent.agent != wf::TraceAgent::synchronous
    )
    {
        std::cerr << "transaction check failed at line " << __LINE__ << '\n';
        return EXIT_FAILURE;
    }
    const executionProbe::Database diagnostic( directory.name / "workflow.db" );
    diagnostic.injectCommitFailure();
    const auto committedSnapshot = diagnostic.snapshot();

    auto                    failedTrace = std::make_shared< wf::TraceLog >();
    sx::inplace_stop_source stopAfterFailure;
    unsigned                attemptedInserts = 0;
    const auto              failedCommit     = sx::sync_wait
    (
        sx::write_env
        (
            wf::runAsyncTraced< Issue >
            (
                AsyncSession{ store, &stopAfterFailure, &attemptedInserts },
                scopedCreate,
                std::string( "commit-fault" ),
                scheduler,
                failedTrace
            ),
            sx::prop{ sx::get_stop_token, stopAfterFailure.get_token() }
        )
    );
    if
    (
        !failedCommit                                                               ||
        std::get< 0 >( *failedCommit ) != std::unexpected( Issue::uncertainCommit ) ||
        cleanupCalls != 2                                                           ||
        cleanupState != wf::Terminal::businessFailure                               ||
        !stopAfterFailure.stop_requested()                                          ||
        attemptedInserts != 1                                                       ||
        diagnostic.snapshot() != committedSnapshot                                  ||
        !diagnostic.read( "SELECT id FROM test_child" ).empty()
    )
    {
        std::cerr << "transaction check failed at line " << __LINE__ << '\n';
        return EXIT_FAILURE;
    }
    const auto failure = transactionTerminal( *failedTrace );
    if
    (
        failure.kind != wf::Kind::transaction        ||
        failure.state != wf::TraceState::rejected    ||

        failure.stage != wf::TraceStage::commit      ||
        failure.effect != wf::TraceEffect::uncertain ||
        failure.error.domain != 88                   ||
        failure.error.code != static_cast< unsigned >( Issue::uncertainCommit ) + 1
    )
    {
        std::cerr << "transaction check failed at line " << __LINE__ << '\n';
        return EXIT_FAILURE;
    }
    const auto transientAction = wf::invoke< Reject >
    (
        []( f::Id id )
        {
            return Reject{ id, true };
        }
    );
    const auto classify = []( Issue issue )
    {
        return issue == Issue::transient ? cqrs::RetryDecision::transient : cqrs::RetryDecision::stop;
    };
    const auto replayable  = wf::retryTransaction( 2, wf::transaction( create | transientAction ), classify );
    unsigned   syncInserts = 0, syncRejections = 0;
    synchronous.insertions = &syncInserts;
    synchronous.rejections = &syncRejections;
    if
    (
        !wf::run< Issue >( synchronous, replayable, std::string( "Replay sync" ) ) ||
        syncInserts != 2                                                           ||
        syncRejections != 2
    )
    {
        std::cerr << "transaction check failed at line " << __LINE__ << '\n';
        return EXIT_FAILURE;
    }
    unsigned   asyncInserts = 0, asyncRejections = 0;
    auto       replayTrace = std::make_shared< wf::TraceLog >();
    const auto replayed    = sx::sync_wait
    (
        wf::runAsyncTraced< Issue >
        (
            AsyncSession{ store, nullptr, &asyncInserts, &asyncRejections },
            replayable,
            std::string( "Replay async" ),
            scheduler,
            replayTrace
        )
    );
    if
    (
        !replayed                   ||
        !std::get< 0 >( *replayed ) ||
        asyncInserts != 2           ||
        asyncRejections != 2        ||
        diagnostic.read( "SELECT name FROM decks ORDER BY id" ) !=
            executionProbe::Table{ { "Committed" }, { "Replay sync" }, { "Replay async" } }
    )
    {
        std::cerr << "transaction check failed at line " << __LINE__ << '\n';
        return EXIT_FAILURE;
    }

    bool firstRolledBack = false, secondCommitted = false;
    for( const auto &event : replayTrace->snapshot().events )
    {
        firstRolledBack |=
            event.kind == wf::Kind::transaction && event.attempt == 1 && event.effect == wf::TraceEffect::rolledBack;
        secondCommitted |=
            event.kind == wf::Kind::transaction && event.attempt == 2 && event.effect == wf::TraceEffect::committed;
    }
    if( !firstRolledBack || !secondCommitted )
    {
        std::cerr << "transaction check failed at line " << __LINE__ << '\n';
        return EXIT_FAILURE;
    }

    const auto              beforeMoreAttempts = diagnostic.snapshot();
    sx::inplace_stop_source stopBetween;
    asyncInserts            = 0;
    asyncRejections         = 0;
    const auto cancelReplay = wf::retryTransaction
    (
        2,
        wf::transaction( create | transientAction ),
        [&]( Issue error )
        {
            (void)stopBetween.request_stop();
            return classify( error );
        }
    );
    const auto cancelled = sx::sync_wait
    (
        sx::write_env
        (
            wf::runAsync< Issue >
            (
                AsyncSession{ store, nullptr, &asyncInserts, &asyncRejections },
                cancelReplay,
                std::string( "Cancelled replay" ),
                scheduler
            ),
            sx::prop{ sx::get_stop_token, stopBetween.get_token() }
        )
    );
    if
    (
        cancelled            ||
        asyncInserts != 1    ||
        asyncRejections != 1 ||
        diagnostic.snapshot() != beforeMoreAttempts
    )
    {
        std::cerr << "transaction check failed at line " << __LINE__ << '\n';
        return EXIT_FAILURE;
    }

    unsigned   classificationAttempts = 0;
    const auto cannotReplay           = wf::retryTransaction
    (
        2,
        wf::transaction( create ),
        [&]( Issue )
        {
            ++classificationAttempts;
            return cqrs::RetryDecision::transient;
        }
    );
    asyncInserts         = 0;
    const auto uncertain = sx::sync_wait
    (
        wf::runAsync< Issue >
        (
            AsyncSession{ store, nullptr, &asyncInserts },
            cannotReplay,
            std::string( "commit-fault" ),
            scheduler
        )
    );
    if
    (
        !uncertain                                                               ||
        std::get< 0 >( *uncertain ) != std::unexpected( Issue::uncertainCommit ) ||
        asyncInserts != 1                                                        ||
        classificationAttempts != 0                                              ||
        diagnostic.snapshot() != beforeMoreAttempts
    )
    {
        std::cerr << "transaction check failed at line " << __LINE__ << '\n';
        return EXIT_FAILURE;
    }
    try
    {
        (void)wf::run< Issue >
        (
            synchronous,
            wf::retryTransaction( 2, wf::transaction( create, wf::Nesting::share ), classify ),
            std::string( "Disallowed owner" )
        );
        std::cerr << "transaction check failed at line " << __LINE__ << '\n';
        return EXIT_FAILURE;
    }
    catch( const std::invalid_argument & )
    {
        if( syncInserts != 2 || diagnostic.snapshot() != beforeMoreAttempts )
        {
            std::cerr << "transaction check failed at line " << __LINE__ << '\n';
            return EXIT_FAILURE;
        }
    }

    asyncInserts         = 0;
    asyncRejections      = 0;
    const auto exhausted = sx::sync_wait
    (
        wf::runAsync< Issue >
        (
            AsyncSession{ store, nullptr, &asyncInserts, &asyncRejections },
            wf::retryTransaction( 1, wf::transaction( create | transientAction ), classify ),
            std::string( "Exhausted replay" ),
            scheduler
        )
    );
    if
    (
        !exhausted                                                         ||
        std::get< 0 >( *exhausted ) != std::unexpected( Issue::transient ) ||
        asyncInserts != 1                                                  ||
        asyncRejections != 1                                               ||
        diagnostic.snapshot() != beforeMoreAttempts
    )
    {
        std::cerr << "transaction check failed at line " << __LINE__ << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
