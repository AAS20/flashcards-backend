#include <expected>
#include <meta>
#include <type_traits>
#include <utility>
#include <stdexec/execution.hpp>

import cqrs;
import cqrs.execution;

namespace sx = stdexec;
namespace fixture
{
struct ReadMode : sx::forwarding_query_t
{
    template< typename Env >
    constexpr auto operator()( const Env &env ) const noexcept
    {
        if constexpr( requires { env.query( *this ); } )
        {
            return env.query( *this );
        }
        else
        {
            return std::integral_constant< int, 0 >{};
        }
    }
};

struct Context
{
};
struct[[= cqrs::Query{}]]
Input
{
    using result_type = std::expected< int, int >;
};
[[= cqrs::SenderHandler<>{}]]
auto run( const Input & )
{
    return sx::read_env( ReadMode{} ) |
           sx::then
           (
               []( auto mode )
               {
                   if constexpr( decltype( mode )::value == 2 )
                   {
                       return 0; // legal empty environment, deliberately wrong only under the test receiver's query
                   }
                   else
                   {
                       return Input::result_type( 40 + decltype( mode )::value );
                   }
               }
           );
}
using Config = cqrs::Configuration< Context, cqrs::Discovery< ^^fixture > >;
}

int main()
{
    auto mediator = cqrs::execution::makeMediator< fixture::Config >
    (
        []
        {
            return fixture::Context{};
        }
    );
    auto sender = mediator.sendAsync( fixture::Input{}, sx::inline_scheduler{} );
#if CASE == 1
    constexpr int mode = 2;
#else
    constexpr int mode = 1;
#endif
    auto result = sx::sync_wait
    (
        sx::write_env( std::move( sender ), sx::prop{ fixture::ReadMode{}, std::integral_constant< int, mode >{} } )
    );
    return result && std::get< 0 >( *result ) == 41 ? 0 : 1;
}
