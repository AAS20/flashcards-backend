module;
#include <concepts>
#include <expected>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>
#include <exec/unless_stop_requested.hpp>
#include <exec/variant_sender.hpp>
#include <stdexec/execution.hpp>

export module cqrs.execution:notifications;

import cqrs;
import :contract;

namespace cqrs::execution::detail
{

namespace sx = ::stdexec;

template< typename Registry, typename Event >
struct EventFrame
{
    Event                          event;
    typename Registry::ContextType context;
};

template
<
    typename Registry,
    std::size_t Index,
    typename Event
>
auto subscribe( EventFrame< Registry, Event > &frame )
{
    using Result = typename Registry::template EventResult< Event >;
    return sx::let_value
    (
        sx::just(),
        [&frame]()
        {
            constexpr auto entry = Registry::template subscriber< Event, Index >();
            if constexpr( entry.native )
            {
                return checked< Result >
                (
                    Registry::template callSubscriber< Event, Index >( frame.context, frame.event )
                );
            }
            else if constexpr
            (
                std::is_void_v<
                    decltype( Registry::template callSubscriber< Event, Index >( frame.context, frame.event ) )
                >
            )
            {
                Registry::template callSubscriber< Event, Index >( frame.context, frame.event );
                return sx::just( Result{} );
            }
            else
            {
                return sx::just( Registry::template callSubscriber< Event, Index >( frame.context, frame.event ) );
            }
        }
    );
}

template
<
    typename Registry,
    std::size_t Index,
    typename Event
>
auto notifySerial( EventFrame< Registry, Event > &frame )
{
    using Result = typename Registry::template EventResult< Event >;
    if constexpr( Index == Registry::template subscribers< Event >.size() )
    {
        return sx::just( Result{} );
    }
    else
    {
        return sx::let_value
        (
            subscribe< Registry, Index >( frame ),
            [&frame]( Result &result )
            {
                using Failure = decltype( sx::just( std::declval< Result >() ) );
                using Next    = decltype( notifySerial< Registry, Index + 1 >( frame ) );
                if constexpr( std::same_as< Failure, Next > )
                {
                    if( !result )
                    {
                        return sx::just( std::move( result ) );
                    }
                    return notifySerial< Registry, Index + 1 >( frame );
                }
                else
                {
                    using Choice = exec::variant_sender< Failure, Next >;
                    if( !result )
                    {
                        return Choice( sx::just( std::move( result ) ) );
                    }
                    return Choice( notifySerial< Registry, Index + 1 >( frame ) );
                }
            }
        );
    }
}

template
<
    typename Registry,
    typename Factory,
    typename Event,
    typename Dispatch
>
auto notifyWithFrame
(
    Factory  factory,
    Event    event,
    Dispatch work
)
{
    using Frame = EventFrame< Registry, Event >;
    static_assert( std::same_as< typename Registry::ContextType, std::invoke_result_t< Factory & > > );
    return sx::let_value
    (
        sx::just( std::move( factory ), std::move( event ) ),
        [work]
        (
            Factory &make,
            Event   &input
        )
        {
            return sx::let_value
            (
                sx::just( std::unique_ptr< Frame >( new Frame{ std::move( input ), std::invoke( make ) } ) ),
                [work]( auto &frame )
                {
                    return work( *frame );
                }
            );
        }
    );
}

template
<
    typename Registry,
    sx::scheduler Scheduler,
    typename Factory,
    typename Event
>
auto publishSerial
(
    Scheduler scheduler,
    Factory   factory,
    Event     event
)
{
    static_assert( Registry::template knownEvent< Event >(), "cqrs: publication of an unmarked notification" );
    if constexpr( Registry::template subscribers< Event >.empty() )
    {
        return exec::unless_stop_requested( sx::just( typename Registry::template EventResult< Event >{} ) );
    }
    else
    {
        auto body = notifyWithFrame< Registry >
        (
            std::move( factory ),
            std::move( event ),
            []( auto &frame )
            {
                return notifySerial< Registry, 0 >( frame );
            }
        );
        return exec::unless_stop_requested
        (
            sx::starts_on( std::move( scheduler ), exec::unless_stop_requested( std::move( body ) ) )
        );
    }
}

template
<
    typename Registry,
    std::size_t Index,
    sx::scheduler Scheduler,
    typename Factory,
    typename Event
>
auto launchSubscriber
(
    const Scheduler &scheduler,
    const Factory   &factory,
    const Event     &event
)
{
    auto work = notifyWithFrame< Registry >
    (
        factory,
        event,
        []( auto &frame )
        {
            return subscribe< Registry, Index >( frame );
        }
    );
    return exec::unless_stop_requested( sx::starts_on( scheduler, exec::unless_stop_requested( std::move( work ) ) ) );
}

template
<
    typename Registry,
    sx::scheduler Scheduler,
    typename Factory,
    typename Event,
    std::size_t... Indices
>
auto parallelPublish
(
    Scheduler scheduler,
    Factory factory,
    Event event,
    std::index_sequence< Indices... >
)
{
    static_assert( Registry::template knownEvent< Event >(), "cqrs: publication of an unmarked notification" );
    using Context = typename Registry::ContextType;
    using Result  = typename Registry::template EventResult< Event >;
    if constexpr( sizeof...( Indices ) == 0 )
    {
        return exec::unless_stop_requested( sx::just( Result{} ) );
    }
    else
    {
        static_assert
        (
            requires { requires Context::parallelNotifications; },
            "cqrs execution: a parallel notification needs independent per-subscriber context"
        );
        static_assert
        (
            ( Registry::template subscriber< Event, Indices >().independent && ... ),
            "cqrs execution: parallel subscriber is not explicitly independent"
        );
        static_assert( std::copy_constructible< Event > && std::copy_constructible< Factory > );
        return exec::unless_stop_requested
        (
            sx::when_all( launchSubscriber< Registry, Indices >( scheduler, factory, event )... ) |
            sx::then
            (
                []( auto... results ) -> Result
                {
                    Result first;
                    ( (void)( !results && first ? ( first = std::move( results ), true ) : false ), ... );
                    return first;
                }
            )
        );
    }
}

}
