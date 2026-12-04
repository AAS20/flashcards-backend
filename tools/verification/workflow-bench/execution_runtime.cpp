#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <iostream>
#include <meta>
#include <string>
#include <tuple>
#include <exec/static_thread_pool.hpp>
#include <stdexec/execution.hpp>

import cqrs;
import cqrs.execution;

namespace ex = cqrs::execution;
namespace sx = stdexec;

namespace fixture
{
using Result = std::expected< std::uint64_t, int >;

struct[[= cqrs::Query{}]]
Read
{
    using result_type = Result;
    std::uint64_t value;
};

[[gnu::noinline]]
Result work( Read request )
{
    auto n = request.value;
    for( unsigned i = 0; i < 24; ++i )
    {
        n = ( n ^ ( n >> 11 ) ) * UINT64_C( 0x9e3779b97f4a7c15 ) + i;
    }
    return n;
}

struct Context
{
    Result send( Read request ) const
    {
        return work( request );
    }
};

[[= ex::SenderHandler<>{}]]
auto handler( const Read &request )
{
    return sx::just( request ) | sx::then( work );
}

using Config = cqrs::Configuration< Context, cqrs::Discovery< ^^fixture > >;
}

int main
(
    int  argc,
    char **argv
)
{
    const unsigned repetitions = 3;
    const unsigned count       = argc == 2 ? std::stoul( argv[1] ) : 4000;
    if( count == 0 || count > 1000000 )
    {
        return EXIT_FAILURE;
    }
    exec::static_thread_pool pool( 2 );
    const auto               scheduler = pool.get_scheduler();
    const auto               session   = []
    {
        return fixture::Context{};
    };
    const auto native = ex::makeMediator< fixture::Config >( session );
    auto       sample = [&]
    (
        unsigned mode,
        unsigned n
    )
    {
        const auto    start = std::chrono::steady_clock::now();
        std::uint64_t sum   = 0;
        for( unsigned index = 0; index < n; ++index )
        {
            const fixture::Read message{ index };
            if( mode == 0 )
            {
                sum ^= *session().send( message );
            }
            else if( mode == 1 )
            {
                sum ^= *std::get< 0 >( *sx::sync_wait( ex::scheduleSend( scheduler, session, message ) ) );
            }
            else
            {
                sum ^= *std::get< 0 >( *sx::sync_wait( native.sendAsync( message, scheduler ) ) );
            }
        }
        const auto ns =
            std::chrono::duration_cast< std::chrono::nanoseconds >( std::chrono::steady_clock::now() - start );
        return std::pair{ sum, ns.count() };
    };
    constexpr const char *names[]{ "sync", "scheduled-e1", "native-e2" };
    for( unsigned i = 0; i < 3; ++i )
    {
        (void)sample( i, 100 );
    }
    const auto expected = sample( 0, count ).first;
    std::cout << "repetition,mode,iterations,ns,checksum\n";
    for( unsigned i = 0; i < repetitions; ++i )
    {
        for( unsigned slot = 0; slot < 3; ++slot )
        {
            const auto mode      = ( i + slot ) % 3;
            const auto [sum, ns] = sample( mode, count );
            if( sum != expected )
            {
                return EXIT_FAILURE;
            }
            std::cout << i << ',' << names[mode] << ',' << count << ',' << ns << ',' << sum << '\n';
        }
    }
    return EXIT_SUCCESS;
}
