#include <exec/static_thread_pool.hpp>
#include <stdexec/execution.hpp>

#include <atomic>
#include <cstdlib>
#include <expected>
#include <latch>
#include <memory>
#include <stdexcept>
#include <thread>
#include <utility>

import cqrs.execution;

namespace ex = cqrs::execution;
namespace sx = stdexec;

using Result = std::expected< int, int >;
struct Query
{
    using result_type = Result;
    std::unique_ptr< int > input;
};

struct Session
{
    std::atomic< int > &stage;
    std::thread::id     origin;
    std::latch         *admitted{};
    std::latch         *proceed{};

    ~Session()
    {
        ++stage;
    }

    Result send( Query request )
    {
        if( std::this_thread::get_id() == origin )
        {
            throw std::logic_error( "unscheduled" );
        }
        ++stage;
        if( admitted )
        {
            admitted->count_down();
            proceed->wait();
        }
        if( *request.input == -1 )
        {
            return std::unexpected( 83 );
        }
        if( *request.input == -2 )
        {
            throw std::runtime_error( "handler aborted" );
        }
        return *request.input + 1;
    }
};

struct QueuedReceiver
{
    using receiver_concept = sx::receiver_tag;
    sx::run_loop          &loop;
    sx::inplace_stop_token stop;
    int                   &terminal;
    unsigned              &completions;
    auto                   get_env() const noexcept
    {
        return sx::env{ sx::prop{ sx::get_stop_token, stop } };
    }
    void set_value( Result ) && noexcept
    {
        ++completions;
        terminal = 1;
        loop.finish();
    }
    void set_error( std::exception_ptr ) && noexcept
    {
        ++completions;
        terminal = -1;
        loop.finish();
    }
    void set_stopped() && noexcept
    {
        ++completions;
        terminal = 2;
        loop.finish();
    }
};

int main()
{
    exec::static_thread_pool pool( 1 );
    std::atomic< int >       stage{};
    const auto               origin = std::this_thread::get_id();
    auto                     simple = [&]
    {
        ++stage;
        return Session{ stage, origin };
    };
    auto const scheduler = pool.get_scheduler();
    auto       work      = ex::scheduleSend( scheduler, simple, Query{ std::make_unique< int >( 41 ) } );
    static_assert( sx::sender< decltype( work ) > );
    if( stage != 0 )
    {
        return EXIT_FAILURE;
    }
    auto completed = sx::sync_wait( std::move( work ) );
    if
    (
        !completed                        ||
        std::get< 0 >( *completed ) != 42 ||
        stage != 3
    )
    {
        return EXIT_FAILURE;
    }

    auto rejected = sx::sync_wait( ex::scheduleSend( scheduler, simple, Query{ std::make_unique< int >( -1 ) } ) );
    if
    (
        !rejected                                           ||
        std::get< 0 >( *rejected ) != std::unexpected( 83 ) ||
        stage != 6
    )
    {
        return EXIT_FAILURE;
    }
    try
    {
        (void)sx::sync_wait( ex::scheduleSend( scheduler, simple, Query{ std::make_unique< int >( -2 ) } ) );
        return EXIT_FAILURE;
    }
    catch( const std::runtime_error & )
    {
    }
    if( stage != 9 )
    {
        return EXIT_FAILURE;
    }

    sx::inplace_stop_source before;
    (void)before.request_stop();
    auto stopped = sx::sync_wait
    (
        sx::write_env
        (
            ex::scheduleSend( scheduler, simple, Query{ std::make_unique< int >( 2 ) } ),
            sx::prop{ sx::get_stop_token, before.get_token() }
        )
    );
    if( stopped || stage != 9 )
    {
        return EXIT_FAILURE;
    }

    for( unsigned repetition = 0; repetition < 50; ++repetition )
    {
        sx::run_loop            loop;
        sx::inplace_stop_source pending;
        int                     terminal = 0;
        unsigned                count    = 0;
        auto work      = ex::scheduleSend( loop.get_scheduler(), simple, Query{ std::make_unique< int >( 9 ) } );
        auto operation = sx::connect( std::move( work ), QueuedReceiver{ loop, pending.get_token(), terminal, count } );
        sx::start( operation );
        if
        (
            terminal != 0 ||
            count != 0    ||
            stage != 9
        )
        {
            return EXIT_FAILURE;
        }
        (void)pending.request_stop();
        loop.run();
        if
        (
            terminal != 2 ||
            count != 1    ||
            stage != 9
        )
        {
            return EXIT_FAILURE;
        }
    }

    std::latch              admitted( 1 );
    std::latch              proceed( 1 );
    sx::inplace_stop_source after;
    auto                    guarded = [&]
    {
        ++stage;
        return Session{ stage, origin, &admitted, &proceed };
    };
    std::jthread requestStop
    (
        [&]
        {
            admitted.wait();
            (void)after.request_stop();
            proceed.count_down();
        }
    );
    auto committed = sx::sync_wait
    (
        sx::write_env
        (
            ex::scheduleSend( scheduler, guarded, Query{ std::make_unique< int >( 6 ) } ),
            sx::prop{ sx::get_stop_token, after.get_token() }
        )
    );
    if
    (
        !committed                       ||
        std::get< 0 >( *committed ) != 7 ||
        stage != 12
    )
    {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
