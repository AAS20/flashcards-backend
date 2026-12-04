#include "execution_store_probe.hpp"

#include <cstdlib>
#include <expected>
#include <filesystem>
#include <latch>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>
#include <exec/static_thread_pool.hpp>
#include <stdexec/execution.hpp>

import cqrs.execution;
import flashcards.application;
import flashcards.infrastructure.sqlite;

namespace fs = std::filesystem;
namespace sx = stdexec;
namespace f  = flashcards;
namespace ex = cqrs::execution;

namespace
{
struct Directory
{
    fs::path name;
    Directory()
    {
        auto pattern = ( fs::temp_directory_path() / "flashcards-execution-XXXXXX" ).string();
        if( !mkdtemp( pattern.data() ) )
        {
            throw std::runtime_error( "cannot create disposable database directory" );
        }
        name = std::move( pattern );
    }
    ~Directory()
    {
        std::error_code status;
        fs::remove_all( name, status );
    }
};

template< typename T >
T require( f::Result< T > result )
{
    if( !result )
    {
        throw std::runtime_error( result.error().message );
    }
    return *std::move( result );
}

auto scenario( auto send )
{
    auto               deck    = require( send( f::CreateDeck{ "  Physics  ", "initial" } ) );
    auto               updated = require( send( f::UpdateDeck{ deck.id, "Physics", "updated" } ) );
    auto               card    = require( send( f::CreateCard{ deck.id, "Velocity?", "Distance per time" } ) );
    auto               changed = require( send( f::UpdateCard{ card.id, card.question, "Displacement per time" } ) );
    const f::AddReview review{ changed.id, "9e9229c4-8831-4d08-9ac4-83d9fe17fa21", changed.revision, true };
    auto               first  = require( send( review ) );
    auto               repeat = require( send( review ) );
    auto               stats  = require( send( f::GetStatistics{ deck.id } ) );
    auto               decks  = require( send( f::ListDecks{} ) );
    auto               cards  = require( send( f::ListCards{ deck.id } ) );
    if
    (
        deck.name != "Physics"                ||
        changed.revision != card.revision + 1 ||
        !first.inserted                       ||
        repeat.inserted                       ||
        first.review.id != repeat.review.id   ||
        stats.reviewCount != 1                ||
        stats.rememberedCount != 1            ||
        decks.size() != 1                     ||
        cards.size() != 1
    )
    {
        throw std::runtime_error( "business parity fixture failed" );
    }
    return std::tuple{ deck.id,
        updated.description,
        changed.revision,
        first.review.id,
        stats.total,
        stats.reviewCount,
        decks.front().name,
        cards.front().answer };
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
        return EXIT_FAILURE;
    }
    Directory      directory;
    fs::path       migrations( argv[1] );
    f::SqliteStore local( directory.name / "sync.db", migrations );
    f::Application sync( local );
    const auto     expected = scenario
    (
        [&]( auto message )
        {
            return sync.send( std::move( message ) );
        }
    );

    exec::static_thread_pool pool( 1 );
    auto                     scheduler = pool.get_scheduler();
    auto                     open      = sx::schedule( scheduler ) |
                                         sx::then
                                         (
                                             [&]
                                             {
                        return std::make_unique< f::SqliteStore >( directory.name / "scheduled.db", migrations );
                                             }
                                         );
    auto                     store     = std::move( std::get< 0 >( sx::sync_wait( std::move( open ) ).value() ) );
    auto                     make      = [&]
    {
        return f::Application( *store );
    };
    const auto send = [&]( auto message )
    {
        auto result = sx::sync_wait( ex::scheduleSend( scheduler, make, std::move( message ) ) );
        if( !result )
        {
            throw std::runtime_error( "unexpected stopped" );
        }
        return std::get< 0 >( std::move( *result ) );
    };
    if( scenario( send ) != expected )
    {
        return EXIT_FAILURE;
    }
    executionProbe::Database syncDb( directory.name / "sync.db" );
    executionProbe::Database scheduledDb( directory.name / "scheduled.db" );
    const auto               snapshot = syncDb.snapshot();
    if( snapshot != scheduledDb.snapshot() )
    {
        return EXIT_FAILURE;
    }
    syncDb.injectCommitFailure();
    scheduledDb.injectCommitFailure();
    const auto syncFailure      = sync.send( f::CreateDeck{ "commit-fault", "" } );
    const auto scheduledFailure = send( f::CreateDeck{ "commit-fault", "" } );
    if
    (
        syncFailure                                               ||
        scheduledFailure                                          ||
        scheduledFailure.error().code != syncFailure.error().code ||
        syncDb.snapshot() != snapshot                             ||
        scheduledDb.snapshot() != snapshot                        ||
        !syncDb.read( "SELECT id FROM test_child" ).empty()       ||
        !scheduledDb.read( "SELECT id FROM test_child" ).empty()
    )
    {
        return EXIT_FAILURE;
    }
    // The E1 adapter has already admitted a real transaction. A stop
    // requested by the rejection observer must not erase the COMMIT error.
    sx::inplace_stop_source failedCommitStop;
    unsigned                failedCommitAttempts = 0;
    const auto              observer             = [&]
    {
        return f::Application
        (
            *store,
            {},
            [&]( std::string_view message )
            {
                if( message == "CreateDeck started" )
                {
                    ++failedCommitAttempts;
                }
                else if( message == "CreateDeck rejected" )
                {
                    (void)failedCommitStop.request_stop();
                }
            }
        );
    };
    const auto stoppedAfterFailure = sx::sync_wait
    (
        sx::write_env
        (
            ex::scheduleSend( scheduler, observer, f::CreateDeck{ "commit-fault", "" } ),
            sx::prop{ sx::get_stop_token, failedCommitStop.get_token() }
        )
    );
    if
    (
        !stoppedAfterFailure                                                                ||
        std::get< 0 >( *stoppedAfterFailure )                                               ||
        std::get< 0 >( *stoppedAfterFailure ).error().code != scheduledFailure.error().code ||
        !failedCommitStop.stop_requested()                                                  ||
        failedCommitAttempts != 1                                                           ||
        scheduledDb.snapshot() != snapshot                                                  ||
        !scheduledDb.read( "SELECT id FROM test_child" ).empty()
    )
    {
        return EXIT_FAILURE;
    }
    auto invalid = send( f::CreateDeck{ "   ", "" } );
    if( invalid || invalid.error().code != f::ErrorCode::invalidInput )
    {
        return EXIT_FAILURE;
    }

    std::latch              committed( 1 );
    std::latch              allowComplete( 1 );
    sx::inplace_stop_source source;
    auto                    gated = [&]
    {
        return f::Application
        (
            *store,
            {},
            [&]( std::string_view message )
            {
                if( message == "CreateDeck succeeded" )
                {
                    committed.count_down();
                    allowComplete.wait();
                }
            }
        );
    };
    std::jthread stopper
    (
        [&]
        {
            committed.wait();
            (void)source.request_stop();
            allowComplete.count_down();
        }
    );
    auto outcome = sx::sync_wait
    (
        sx::write_env
        (
            ex::scheduleSend( scheduler, gated, f::CreateDeck{ "Committed", "" } ),
            sx::prop{ sx::get_stop_token, source.get_token() }
        )
    );
    stopper.join();
    if( !outcome || !std::get< 0 >( *outcome ) )
    {
        return EXIT_FAILURE;
    }
    auto rows = require( send( f::ListDecks{} ) );
    if( rows.size() != 2 || rows.back().name != "Committed" )
    {
        return EXIT_FAILURE;
    }

    (void)sx::sync_wait
    (
        sx::schedule( scheduler ) | sx::then
        (
            [owned = std::move( store )]() mutable
                                        {
                                            owned.reset();
                                        }
        )
    );
    return EXIT_SUCCESS;
}
