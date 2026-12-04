#include <array>
#include <cstdlib>
#include <exception>
#include <expected>
#include <ranges>
#include <stdexcept>
#include <tuple>
#include <string_view>
#include <utility>
#include <stdexec/execution.hpp>

import cqrs.workflow;
import cqrs.workflow.execution;

namespace wf = cqrs::workflow;
namespace sx = stdexec;
using Result = std::expected< int, int >;

struct Mediator
{
};

struct QueueReceiver
{
    using receiver_concept = sx::receiver_tag;
    sx::run_loop          &loop;
    sx::inplace_stop_token token;
    unsigned              &completions;
    wf::Terminal          &terminal;
    auto                   get_env() const noexcept
    {
        return sx::env{ sx::prop{ sx::get_stop_token, token } };
    }
    template< typename Value >
    void set_value( std::expected< Value, int > result ) && noexcept
    {
        ++completions;
        terminal = result ? wf::Terminal::success : wf::Terminal::businessFailure;
        loop.finish();
    }
    void set_error( std::exception_ptr ) && noexcept
    {
        ++completions;
        terminal = wf::Terminal::exception;
        loop.finish();
    }
    void set_stopped() && noexcept
    {
        ++completions;
        terminal = wf::Terminal::stopped;
        loop.finish();
    }
};

#if CASE == 0
template< typename Range >
struct OwnedRange
{
    Range values;
    auto  begin() const
    {
        return values.begin();
    }
    auto end() const
    {
        return values.end();
    }
    auto size() const
    {
        return values.size();
    }
};

bool stopBetweenIterations()
{
    sx::run_loop            loop;
    sx::inplace_stop_source source;
    unsigned                dereferenced = 0, mapped = 0, cleaned = 0, signals = 0;
    auto                    cleanup = wf::Terminal::success, terminal = wf::Terminal::success;
    bool                    stopRequested = false;
    auto                    values        = OwnedRange{ std::views::iota( 1, 4 ) | std::views::transform
    (
        [&]( int value )
                                                                                       {
                                                                 ++dereferenced;
                                                                 return value;
                                                             }
    ) };
    auto collection = wf::finally
    (
        wf::forEach< 3 >
        (
            wf::transform
            (
                [&]( int value )
                {
                    ++mapped;
                    if( value == 1 )
                    {
                        // Request stop while the first item is admitted. No
                        // other thread or timing window can admit the next item.
                        stopRequested = source.request_stop();
                    }
                    return value;
                }
            ),
            []
            (
                std:: size_t,
                std:: size_t
            )
            {
                return 83;
            }
        ),
        [&]( wf::Terminal result ) noexcept
        {
            ++cleaned;
            cleanup = result;
        }
    );
    auto work      = wf::runAsync< int >( Mediator{}, collection, std::move( values ), loop.get_scheduler() );
    auto operation = sx::connect( std::move( work ), QueueReceiver{ loop, source.get_token(), signals, terminal } );
    sx::start( operation );
    const bool lazy = dereferenced == 0 && mapped == 0 && cleaned == 0 && signals == 0;
    loop.run();
    return lazy && stopRequested && dereferenced == 1 && mapped == 1 && cleaned == 1 && signals == 1 &&
           cleanup == wf::Terminal::stopped && terminal == wf::Terminal::stopped;
}
#endif

int main()
{
    int  started = 0, settled = 0;
    auto pending = wf::finally
    (
        wf::transform
        (
            [&]( int n )
            {
                ++started;
                return n;
            }
        ),
        [&]( wf::Terminal ) noexcept
        {
            ++settled;
        }
    );
    for( int repetition = 0; repetition < 50; ++repetition )
    {
        sx::run_loop            loop;
        sx::inplace_stop_source source;
        unsigned                signals  = 0;
        auto                    terminal = wf::Terminal::success;
        auto                    work     = wf::runAsync< int >( Mediator{}, pending, 42, loop.get_scheduler() );
        auto operation = sx::connect( std::move( work ), QueueReceiver{ loop, source.get_token(), signals, terminal } );
        sx::start( operation );
        if
        (
            signals != 0 ||
            started      ||
            settled
        )
        {
            return EXIT_FAILURE;
        }
        (void)source.request_stop();
        loop.run();
        if
        (
            signals != 1                      ||
            terminal != wf::Terminal::stopped ||
            started                           ||
            settled
        )
        {
            return EXIT_FAILURE;
        }
    }

#if CASE == 0
    if( !stopBetweenIterations() )
    {
        return EXIT_FAILURE;
    }
#endif

    std::array< wf::Terminal, 3 > terminal{};
    unsigned                      at     = 0;
    auto                          finish = wf::finally
    (
        wf::transform
        (
            []( int v ) -> Result
            {
                if( v == 0 )
                {
                    throw std::runtime_error( "original error" );
                }
                if( v < 0 )
                {
                    return std::unexpected( 7 );
                }
                return v;
            }
        ),
#if CASE == 1
        []( wf::Terminal )
        {
            throw std::runtime_error( "unsupported throwing cleanup" );
        }
    );
#elif CASE == 2
        []( wf::Terminal ) noexcept -> std::expected< void, int >
        {
            return std::unexpected( 5 );
        }
    );
#else
        [&]( wf::Terminal state ) noexcept
        {
            if( at < terminal.size() )
            {
                terminal[at] = state;
            }
            ++at;
        }
    );
#endif
    const auto run = [&]( int v )
    {
        return sx::sync_wait( wf::runAsync< int >( Mediator{}, finish, v, sx::inline_scheduler{} ) );
    };
    auto accepted = run( 4 );
    auto rejected = run( -1 );
    if
    (
        !accepted                       ||
        std::get< 0 >( *accepted ) != 4 ||
        !rejected                       ||
        std::get< 0 >( *rejected ) != std::unexpected( 7 )
    )
    {
        return EXIT_FAILURE;
    }
    try
    {
        (void)run( 0 );
        return EXIT_FAILURE;
    }
    catch( const std::runtime_error &error )
    {
        if( std::string_view( error.what() ) != "original error" )
        {
            return EXIT_FAILURE;
        }
    }
    return at == 3 && terminal ==
                          std::array{ wf::Terminal::success, wf::Terminal::businessFailure, wf::Terminal::exception }
               ? EXIT_SUCCESS
               : EXIT_FAILURE;
}
