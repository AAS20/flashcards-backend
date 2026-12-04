#include <expected>
#include <meta>
#include <stdexec/execution.hpp>

import cqrs;
import cqrs.execution;
namespace sx = stdexec;
namespace fixture
{
using Result = std::expected< int, int >;
struct Dependency
{
};
struct Context
{
#if CASE == 4
    static constexpr bool parallelNotifications = true;
#endif
};

#if CASE == 4 || CASE == 5
struct[[= cqrs::Notification{}]]
Event
{
    using result_type = std::expected< void, int >;
};
#if CASE == 5
[[
    = cqrs::IndependentSubscriber{},
    = cqrs::SenderNotificationHandler<>{}
]]
#else
[[= cqrs::SenderNotificationHandler<>{}]]
#endif
    auto notify( const Event & )
{
    return sx::just( Event::result_type{} );
}
#else
struct[[= cqrs::Query{}]]
Input
{
    using result_type = Result;
};
#if CASE == 0
// The request is marked but there is no handler: a registry declaration is sufficient.
#elif CASE == 1
struct Unmarked
{
    using result_type = Result;
};
[[= cqrs::SenderHandler< Unmarked >{}]]
auto hidden( const Unmarked & )
{
    return sx::just( Result( 1 ) );
}
[[= cqrs::SenderHandler<>{}]]
auto run( const Input & )
{
    return sx::just( Result( 2 ) );
}
#elif CASE == 2
[[= cqrs::SenderHandler<>{}]]
auto run
(
    const Input &,
    Dependency &
)
{
    return sx::just( Result( 3 ) );
}
#else
struct[[= cqrs::BehaviorFor< cqrs::Cacheable >{ 10 }]]
Cache
{
    template< typename... Args >
    auto wrap( Args &&... )
    {
        return sx::just( Result( 4 ) );
    }
};
[[
    = cqrs::SenderHandler<>{},
    = cqrs::Cacheable{}
]]
auto run( const Input & )
{
    return sx::just( Result( 3 ) );
}
#endif
#endif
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
#if CASE == 4 || CASE == 5
    (void)mediator.publishParallel( fixture::Event{}, sx::inline_scheduler{} );
#else
    (void)mediator;
#endif
}
