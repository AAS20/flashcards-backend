#include <chrono>
#include <cstdlib>
#include <expected>
#include <memory>
#include <stdexcept>
#include <tuple>
#include <vector>
#include <stdexec/execution.hpp>
#include <exec/variant_sender.hpp>
#include <exec/static_thread_pool.hpp>

import cqrs.workflow;
import cqrs.workflow.execution;

namespace wf = cqrs::workflow;
namespace sx = stdexec;
using Result = std::expected< int, int >;

struct Read
{
    using result_type = Result;
    int                   value;
    static constexpr bool writes = false;
};

struct Fixture
{
    static constexpr bool safeWorkflowRetry = true;
    int                  *calls{};
    auto                  sendAsync
    (
        Read request,
        auto scheduler
    )
    {
        auto body    = sx::just( Result( request.value ) );
        using Choice = exec::variant_sender< decltype( body ), decltype( sx::just_stopped() ) >;
        return sx::let_value
        (
            sx::schedule( scheduler ),
            [request, count = calls]() -> Choice
            {
                ++*count;
                if( request.value == 99 )
                {
                    return Choice( sx::just_stopped() );
                }
                return Choice( sx::just( Result( request.value ) ) );
            }
        );
    }
    wf::TraceError workflowErrorId( int code ) const noexcept
    {
        return { 17, static_cast< unsigned >( code ) };
    }
};

int main()
{
    auto                     log  = std::make_shared< wf::TraceLog >();
    int                      runs = 0, unused = 0;
    exec::static_thread_pool pool( 1 );
    auto                     branch = wf::branch
    (
        []( int v )
        {
            return v > 0;
        },
        wf::subgraph
        (
            wf::transform
            (
                []( int ) -> Result
                {
                    return std::unexpected( 7 );
                }
            )
        ),
        wf::transform
        (
            [&]( int n )
            {
                ++unused;
                return n;
            }
        )
    );
    auto work = wf::runAsyncTraced< int >( Fixture{ &runs }, branch, 2, pool.get_scheduler(), log );
    if( !log->snapshot().events.empty() )
    {
        return EXIT_FAILURE;
    }
    auto rejection = sx::sync_wait( std::move( work ) );
    if
    (
        !rejection                                          ||
        std::get< 0 >( *rejection ) != std::unexpected( 7 ) ||
        unused
    )
    {
        return EXIT_FAILURE;
    }
    const auto events = log->snapshot().events;
    if
    (
        events.size() != 7                         ||
        events[0].path.id() != "root"              ||
        events[1].state != wf::TraceState::skipped ||
        events[1].path.id() != "root_1"            ||
        events[4].path.id() != "root_0_0"          ||
        events[4].error.domain != 17               ||
        events[4].error.code != 7                  ||
        events.back().state != wf::TraceState::rejected
    )
    {
        return EXIT_FAILURE;
    }
    for( std::size_t n = 0; n < events.size(); ++n )
    {
        if
        (
            events[n].sequence != n                      ||
            events[n].agent != wf::TraceAgent::scheduler ||
            events[n].duration < std::chrono::nanoseconds::zero()
        )
        {
            return EXIT_FAILURE;
        }
    }

    auto stoppedLog = std::make_shared< wf::TraceLog >();
    auto read       = wf::invoke< Read >
    (
        []( int n )
        {
            return Read{ n };
        }
    );
    int  settled    = 0;
    auto usingScope = wf::finally
    (
        read,
        [&]( wf::Terminal terminal ) noexcept
        {
            settled += terminal == wf::Terminal::stopped && runs == 1 ? 1 : 100;
        }
    );
    auto stopped = sx::sync_wait
    (
        wf::runAsyncTraced< int >( Fixture{ &runs }, usingScope, 99, pool.get_scheduler(), stoppedLog )
    );
    if
    (
        stopped                                   ||
        runs != 1                                 ||
        settled != 1                              ||
        stoppedLog->snapshot().events.size() != 4 ||
        stoppedLog->snapshot().events.back().state != wf::TraceState::stopped
    )
    {
        return EXIT_FAILURE;
    }

    sx::inplace_stop_source source;
    (void)source.request_stop();
    auto early   = std::make_shared< wf::TraceLog >();
    auto skipped = sx::sync_wait
    (
        sx::write_env
        (
            wf::runAsyncTraced< int >( Fixture{ &runs }, read, 99, pool.get_scheduler(), early ),
            sx::prop{ sx::get_stop_token, source.get_token() }
        )
    );
    if
    (
        skipped   ||
        runs != 1 ||
        !early->snapshot().events.empty()
    )
    {
        return EXIT_FAILURE;
    }

    auto small = std::make_shared< wf::TraceLog >( 1 );
    auto success =
        sx::sync_wait( wf::runAsyncTraced< int >( Fixture{ &runs }, read, 31, pool.get_scheduler(), small ) );
    if
    (
        !success                        ||
        std::get< 0 >( *success ) != 31 ||
        !small->snapshot().truncated    ||
        small->snapshot().events.size() != 1
    )
    {
        return EXIT_FAILURE;
    }

    auto thrown = std::make_shared< wf::TraceLog >();
    try
    {
        auto failure = wf::transform
        (
            []( int ) -> int
            {
                throw std::runtime_error( "private fixture text" );
            }
        );
        (void)sx::sync_wait( wf::runAsyncTraced< int >( Fixture{ &runs }, failure, 3, pool.get_scheduler(), thrown ) );
        return EXIT_FAILURE;
    }
    catch( const std::runtime_error & )
    {
        if
        (
            thrown->snapshot().events.size() != 2 ||
            thrown->snapshot().events.back().state != wf::TraceState::exception
        )
        {
            return EXIT_FAILURE;
        }
    }
    auto repeated = std::make_shared< wf::TraceLog >();
    int  attempts = 0;
    auto retry    = wf::retry
    (
        3,
        wf::transform
        (
            [&]( int val ) -> Result
            {
                return ++attempts == 3 ? Result( val ) : Result( std::unexpected( 5 ) );
            }
        ),
        []( int error )
        {
            return error == 5;
        }
    );
    auto eventual =
        sx::sync_wait( wf::runAsyncTraced< int >( Fixture{ &runs }, retry, 8, pool.get_scheduler(), repeated ) );
    std::vector< std::size_t > tries;
    for( const auto &event : repeated->snapshot().events )
    {
        if( event.kind == wf::Kind::transform && event.state == wf::TraceState::entered )
        {
            tries.push_back( event.attempt );
        }
    }
    if
    (
        !eventual                       ||
        std::get< 0 >( *eventual ) != 8 ||
        tries != std::vector< std::size_t >{ 1, 2, 3 }
    )
    {
        return EXIT_FAILURE;
    }

    auto logEach = std::make_shared< wf::TraceLog >();
    auto each    = wf::forEach< 2 >
    (
        wf::transform
        (
            []( int val )
            {
                return val + 3;
            }
        ),
        []
        (
            std:: size_t,
            std:: size_t
        )
        {
            return 9;
        }
    );
    auto collection = sx::sync_wait
    (
        wf::runAsyncTraced< int >( Fixture{ &runs }, each, std::vector{ 1, 2 }, pool.get_scheduler(), logEach )
    );
    std::vector< std::size_t > iterations;
    for( const auto &event : logEach->snapshot().events )
    {
        if( event.kind == wf::Kind::transform && event.state == wf::TraceState::completed )
        {
            iterations.push_back( event.iteration );
        }
    }
    if
    (
        !collection                                         ||
        std::get< 0 >( *collection ) != std::vector{ 4, 5 } ||
        iterations != std::vector< std::size_t >{ 1, 2 }
    )
    {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
