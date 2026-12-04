#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <iostream>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <exec/static_thread_pool.hpp>
#include <stdexec/execution.hpp>

import cqrs;
import cqrs.workflow;
import cqrs.workflow.execution;

namespace sx = stdexec;
namespace wf = cqrs::workflow;
using Result = std::expected< std::uint64_t, int >;

struct Read
{
    using result_type            = Result;
    static constexpr bool writes = false;
    std::uint64_t         seed;
};

[[gnu::noinline]]
Result read( Read request )
{
    auto n = request.seed;
    for( unsigned i = 0; i < 24; ++i )
    {
        n = ( n ^ ( n >> 11 ) ) * UINT64_C( 0x9e3779b97f4a7c15 ) + i;
    }
    return n;
}

struct Mediator
{
    template< typename >
    static constexpr auto parallelEffect = wf::ParallelEffect::pure;

    static constexpr bool     parallelWorkflow = true;
    exec::static_thread_pool *pool;
    Result                    send( Read input ) const
    {
        return read( input );
    }
    auto sendAsync
    (
        Read input,
        auto
    ) const
    {
        return sx::starts_on
        (
            pool->get_scheduler_on_thread( input.seed % 2 ),
            sx::just( input ) | sx::then
            (
                []( Read request )
                                    {
                                        return read( request );
                                    }
            )
        );
    }
};

enum class Mode
{
    manual,
    sync,
    serial,
    fanoutSerial,
    fanoutParallel,
    trace
};

int main
(
    int  argc,
    char **argv
)
{
    const unsigned rounds = argc == 2 ? std::stoul( argv[1] ) : 2000;
    if( rounds == 0 || rounds > 1000000 )
    {
        return EXIT_FAILURE;
    }
    exec::static_thread_pool pool( 2 );
    Mediator                 mediator{ &pool };
    auto                     scheduler = pool.get_scheduler();
    auto                     first     = wf::invoke< Read >
    (
        []( std::uint64_t n )
        {
            return Read{ n };
        }
    );
    auto second = wf::invoke< Read >
    (
        []( std::uint64_t n )
        {
            return Read{ n + 1 };
        }
    );
    auto       serial           = first | second;
    auto       serializedFanout = wf::retain( first ) |
                                  wf::retain
                                  (
                                      wf::invoke< Read >
                                      (
                                          []( const auto &v )
                                          {
                                        return Read{ std::get< 0 >( v ) + 1 };
                                          }
                                      )
                                  ) |
                                  wf::transform
                                  (
                                      []( const auto &v )
                                      {
                                    return std::get< 1 >( std::get< 0 >( v ) ) ^ std::get< 1 >( v );
                                      }
                                  );
    auto       parallelFanout   = wf::parallel( first, second ) | wf::transform
    (
        []( const auto &v )
                                                                      {
                                                                  return std::get< 0 >( v ) ^ std::get< 1 >( v );
                                                                      }
    );
    const auto sample           = [&]( Mode mode, unsigned n ) -> std::pair< std::uint64_t, std::int64_t >
    {
        std::uint64_t checksum = 0;
        const auto    start    = std::chrono::steady_clock::now();
        for( unsigned i = 0; i < n; ++i )
        {
            switch( mode )
            {
            case Mode::manual:
                checksum ^= *mediator.send( Read{ *mediator.send( Read{ i } ) + 1 } );
                break;
            case Mode::sync:
                checksum ^= *wf::run< int >( mediator, serial, std::uint64_t( i ) );
                break;
            case Mode::serial:
                checksum ^= *std::get< 0 >
                (
                    *sx::sync_wait( wf::runAsync< int >( mediator, serial, std::uint64_t( i ), scheduler ) )
                );
                break;
            case Mode::fanoutSerial:
                checksum ^= *std::get< 0 >
                (
                    *sx::sync_wait( wf::runAsync< int >( mediator, serializedFanout, std::uint64_t( i ), scheduler ) )
                );
                break;
            case Mode::fanoutParallel:
                checksum ^= *std::get< 0 >
                (
                    *sx::sync_wait( wf::runAsync< int >( mediator, parallelFanout, std::uint64_t( i ), scheduler ) )
                );
                break;
            case Mode::trace:
                checksum ^= *std::get< 0 >( *sx::sync_wait
                (
                    wf::runAsyncTraced< int >
                    (
                        mediator,
                        serial,
                        std::uint64_t( i ),
                        scheduler,
                        std::make_shared< wf::TraceLog >( 16 )
                    )
                ) );
                break;
            }
        }
        return {
            checksum,
            std::chrono::duration_cast< std::chrono::nanoseconds >( std::chrono::steady_clock::now() - start ).count()
        };
    };
    constexpr const char *names[]{ "manual",
        "sync",
        "sender-serial",
        "fanout-serial",
        "fanout-parallel",
        "sender-traced" };
    constexpr unsigned    modeCount = sizeof( names ) / sizeof( *names );
    for( unsigned index = 0; index < modeCount; ++index )
    {
        (void)sample( static_cast< Mode >( index ), 100 );
    }
    std::uint64_t parallelExpected = 0;
    for( unsigned i = 0; i < rounds; ++i )
    {
        parallelExpected ^= *read( Read{ i } ) ^ *read( Read{ i + 1 } );
    }
    std::cout << "repetition,mode,iterations,ns,checksum\n";
    for( unsigned repetition = 0; repetition < 3; ++repetition )
    {
        const auto expected = sample( Mode::manual, rounds ).first;
        for( unsigned slot = 0; slot < modeCount; ++slot )
        {
            const auto code      = ( slot + 2 * repetition ) % modeCount;
            const auto mode      = static_cast< Mode >( code );
            const auto [sum, ns] = sample( mode, rounds );
            const bool fanout    = mode == Mode::fanoutSerial || mode == Mode::fanoutParallel;
            if( sum != ( fanout ? parallelExpected : expected ) )
            {
                return EXIT_FAILURE;
            }
            std::cout << repetition << ',' << names[code] << ',' << rounds << ',' << ns << ',' << sum << '\n';
        }
    }
}
