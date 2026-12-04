#include <expected>
#include <meta>
#include <stdexec/execution.hpp>

import cqrs;
import cqrs.execution;

namespace ex = cqrs::execution;
namespace sx = stdexec;

namespace invalid
{
struct Context
{
};
using Result = std::expected< int, int >;

#if CASE == 7
struct[[= cqrs::Command{}]]
#else
struct[[= cqrs::Query{}]]
#endif
    Input
{
    using result_type = Result;
};

#if CASE == 4
struct[[= cqrs::BehaviorFor< cqrs::Transactional >{ 1 }]]
Transaction
{
    template< typename... Args >
    auto wrap( Args &&... )
    {
        return sx::just( Result( 1 ) );
    }
};
[[
    = ex::SenderHandler<>{},
    = cqrs::Transactional{}
]]
#else
[[= ex::SenderHandler<>{}]]
#endif
    auto selected( const Input & )
{
#if CASE == 0
    return Result( 1 );
#elif CASE == 1
    return sx::just( 1 );
#elif CASE == 2
    return sx::just( Result( 1 ), Result( 2 ) );
#elif CASE == 3
    return sx::let_value
    (
        sx::just(),
        []
        {
            return sx::just_error( 1 );
        }
    );
#else
    return sx::just( Result( 1 ) );
#endif
}

#if CASE == 5
[[= cqrs::Handler<>{}]]
Result duplicate( const Input & )
{
    return 1;
}
#endif

using Config = cqrs::Configuration< Context, cqrs::Discovery< ^^invalid > >;
}

int main()
{
#if CASE == 6
    (void)sizeof( cqrs::AutoMediator< invalid::Config > );
#else
    (void)ex::makeMediator< invalid::Config >
    (
        []
        {
            return invalid::Context{};
        }
    );
#endif
}
