module;
#include <concepts>
#include <functional>
#include <type_traits>
#include <utility>
#include <exec/unless_stop_requested.hpp>
#include <stdexec/execution.hpp>

export module cqrs.execution:scheduled;

import :provider;

namespace cqrs::execution::detail
{
template
<
    typename Factory,
    typename Message,
    typename Invocation
>
struct OwnedInvocation
{
    Factory factory;
    Message message;

    auto operator()() && -> decltype( Invocation{}( std::invoke( factory ), std::move( message ) ) )
    {
        auto session = std::invoke( factory );
        return Invocation{}( std::move( session ), std::move( message ) );
    }
};

struct Send
{
    auto operator()( auto &&session, auto &&message ) const
        -> decltype( session.send( std::forward< decltype( message ) >( message ) ) )
    {
        return session.send( std::forward< decltype( message ) >( message ) );
    }
};

struct Publish
{
    auto operator()( auto &&session, auto &&event ) const -> decltype( session.publish( event ) )
    {
        return session.publish( event );
    }
};

template
<
    typename Invocation,
    ::stdexec::scheduler Scheduler,
    typename Factory,
    typename Message
>
auto scheduleOwned
(
    Scheduler scheduler,
    Factory   factory,
    Message   message
)
{
    static_assert
    (
        !std::is_reference_v< std::invoke_result_t< Factory & > >,
        "cqrs execution: a context factory must return an owned session"
    );

    using Job            = OwnedInvocation< Factory, Message, Invocation >;
    using Result         = decltype( std::declval< Job >()() );
    using DeclaredResult = typename Message::result_type;
    static_assert
    (
        std::same_as< Result, DeclaredResult >,
        "cqrs execution: scheduled invocation must preserve the declared result type"
    );

    auto invoke = []( Job owned ) -> Result
    {
        return std::move( owned )();
    };
    auto work = ::stdexec::then( ::stdexec::just( Job{ std::move( factory ), std::move( message ) } ), invoke );

    return ::exec::unless_stop_requested
    (
        ::stdexec::starts_on( std::move( scheduler ), ::exec::unless_stop_requested( std::move( work ) ) )
    );
}
}

export namespace cqrs::execution
{
/// Owns the request and a session factory; start admits one session on the caller's scheduler.
/// A late stop cannot overwrite an admitted synchronous invocation's result.
template
<
    ::stdexec::scheduler Scheduler,
    typename Factory,
    typename Request
>
auto scheduleSend
(
    Scheduler scheduler,
    Factory   factory,
    Request   request
)
{
    return detail::scheduleOwned< detail::Send >( std::move( scheduler ), std::move( factory ), std::move( request ) );
}

/// Serial, synchronous notification policy invoked as one scheduled operation.
template
<
    ::stdexec::scheduler Scheduler,
    typename Factory,
    typename Event
>
auto schedulePublish
(
    Scheduler scheduler,
    Factory   factory,
    Event     event
)
{
    return detail::scheduleOwned< detail::Publish >( std::move( scheduler ), std::move( factory ), std::move( event ) );
}
}
