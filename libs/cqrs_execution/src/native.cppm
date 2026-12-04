module;
#include <concepts>
#include <exception>
#include <functional>
#include <memory>
#include <meta>
#include <type_traits>
#include <utility>
#include <exec/unless_stop_requested.hpp>
#include <stdexec/execution.hpp>

export module cqrs.execution:native;

import cqrs;
import :scheduled;
import :contract;
import :notifications;

namespace cqrs::execution::detail
{

namespace sx = ::stdexec;

template< typename Result >
struct ProbeNext
{
    auto operator()() const -> decltype( sx::just( std::declval< Result >() ) );
};

struct NativeMode
{
    static constexpr bool allowNative = true;
    template< typename Result, typename Sender >
    static consteval bool validatesNotification()
    {
        return ExactSender< Sender, Result >;
    }

    template< typename Request, typename Sender >
    static consteval bool validatesHandler()
    {
        if constexpr( RequestTraits< Request >::writes )
        {
            if constexpr( requires {
                              { Request::nativeEffectFree } -> std::convertible_to< bool >;
                          } )
            {
                static_assert( Request::nativeEffectFree, "cqrs execution: native command must declare safe effects" );
            }
            else
            {
                static_assert( false, "cqrs execution: native command must declare safe effects" );
            }
        }
        return ExactSender< Sender, typename Request::result_type >;
    }

    template
    <
        typename Behavior,
        typename Policy,
        typename Context,
        typename Request
    >
    static consteval bool supportsPolicy()
    {
        using Result = typename Request::result_type;
        if constexpr( std::same_as< Policy, cqrs::Transactional > || std::same_as< Policy, cqrs::Cacheable > )
        {
            return false;
        }
        else
        {
            return requires( Request &request, Context &context, Policy policy ) {
                requires ExactSender<
                    decltype( Behavior{}.wrap( request, context, ProbeNext< Result >{}, policy ) ),
                    Result
                >;
            };
        }
    }
};

template< typename Registry, typename Request >
struct Frame
{
    Request                        request;
    typename Registry::ContextType context;
};

template
<
    typename Registry,
    std::size_t Index,
    typename Request,
    typename Terminal
>
auto senderPipeline
(
    typename Registry::ContextType &context,
    Request                        &request,
    Terminal                       terminal
)
{
    const auto launch =
    [
        &context,
        &request,
        terminal
    ]()
    {
        constexpr auto entity = Registry::template handler< Request >();
        constexpr auto plan   = Registry::template pipelineOrder< entity, Request >;
        if constexpr( Index == plan.count )
        {
            return terminal( context, request );
        }
        else
        {
            constexpr auto binding = Registry::template policyAt< entity, Request, Index >();
            using Behavior         = [:binding.behavior:];
            using Policy           = [:binding.policy:];
            constexpr auto policy  = std::meta::extract< Policy >( binding.value );
            return Behavior{}.wrap
            (
                request,
                context,
                [
                    &context,
                    &request,
                    terminal
                ]
                {
                    return senderPipeline< Registry, Index + 1 >( context, request, terminal );
                },
                policy
            );
        }
    };
    using Result = typename Request::result_type;
    static_assert( ExactSender< decltype( launch() ), Result >, "cqrs execution: invalid sender policy composition" );
    return sx::let_value
    (
        sx::just(),
        [launch]()
        {
            return checked< Result >( launch() );
        }
    );
}

template< typename Registry, typename Request >
auto nativePipeline( Frame< Registry, Request > &frame )
{
    return senderPipeline< Registry, 0 >
    (
        frame.context,
        frame.request,
        []
        (
            auto &context,
            auto &request
        )
        {
            return Registry::callHandler( context, request );
        }
    );
}

template
<
    typename Registry,
    typename Factory,
    typename Request
>
struct Job
{
    Factory factory;
    Request request;
};

template
<
    typename Registry,
    typename Factory,
    typename Request
>
auto makeFrame( Job< Registry, Factory, Request > &job )
{
    using F       = Frame< Registry, Request >;
    using Context = typename Registry::ContextType;
    static_assert
    (
        std::same_as< std::invoke_result_t< Factory & >, Context >,
        "cqrs execution: context factory must create the exact owned registry context"
    );
    return std::unique_ptr< F >( new F{ std::move( job.request ), std::invoke( job.factory ) } );
}

}

export namespace cqrs::execution
{

using cqrs::SenderHandler;
using cqrs::SenderNotificationHandler;
using cqrs::IndependentSubscriber;

namespace registry
{

using Mode = detail::NativeMode;

template
<
    typename Registry,
    typename Request,
    typename Terminal
>
auto wrap
(
    typename Registry::ContextType &context,
    Request                        &request,
    Terminal                       terminal
)
{
    return detail::senderPipeline< Registry, 0 >( context, request, std::move( terminal ) );
}

}

template
<
    typename Sender,
    typename Result,
    typename Env = detail::sx::env<>
>
concept SenderOf = detail::ExactSender< Sender, Result, Env >;

/// Selects a real typed registry with ordinary and explicitly marked native handlers.
template< typename Configuration, typename Factory >
class Mediator
{
    using Registry = cqrs::ConfiguredRegistry< Configuration, detail::NativeMode >;
    static_assert( sizeof( Registry ) > 0 );

public:
    explicit Mediator( Factory factory )
        : factory_( std::move( factory ) )
    {
    }

    template< detail::sx::scheduler Scheduler, typename Request >
    auto sendAsync( Request request, Scheduler scheduler ) const &
        requires std::copy_constructible< Factory >
    {
        return dispatch
        (
            std::move( request ),
            std::move( scheduler ),
            factory_
        );
    }

    template< detail::sx::scheduler Scheduler, typename Request >
    auto sendAsync
    (
        Request   request,
        Scheduler scheduler
    ) &&
    {
        return dispatch
        (
            std::move( request ),
            std::move( scheduler ),
            std::move( factory_ )
        );
    }

    template< detail::sx::scheduler Scheduler, typename Event >
    auto publishAsync( Event event, Scheduler scheduler ) const &
        requires std::copy_constructible< Factory >
    {
        return detail::publishSerial< Registry >( std::move( scheduler ), factory_, std::move( event ) );
    }

    template< detail::sx::scheduler Scheduler, typename Event >
    auto publishAsync
    (
        Event     event,
        Scheduler scheduler
    ) &&
    {
        return detail::publishSerial< Registry >( std::move( scheduler ), std::move( factory_ ), std::move( event ) );
    }

    template< detail::sx::scheduler Scheduler, typename Event >
    auto publishParallel( Event event, Scheduler scheduler ) const &
        requires std::copy_constructible< Factory >
    {
        return detail::parallelPublish< Registry >
        (
            std::move( scheduler ),
            factory_,
            std::move( event ),
            std::make_index_sequence< Registry::template subscribers< Event >.size() >{}
        );
    }

private:
    template< typename Request, typename Scheduler >
    static auto dispatch
    (
        Request   request,
        Scheduler scheduler,
        Factory   factory
    )
    {
        namespace sx = detail::sx;
        static_assert( Registry::template contains< Request >, "cqrs execution: request outside catalog" );
        using Job = detail::Job< Registry, Factory, Request >;
        auto work = sx::let_value
        (
            sx::just( Job{ std::move( factory ), std::move( request ) } ),
            []( Job &job )
            {
                if constexpr( Registry::template native< Request >() )
                {
                    return sx::let_value
                    (
                        sx::just( detail::makeFrame( job ) ),
                        []( auto &frame )
                        {
                            return detail::nativePipeline< Registry >( *frame );
                        }
                    );
                }
                else
                {
                    auto frame = detail::makeFrame( job );
                    return sx::just( Registry::sendSynchronous( frame->context, frame->request ) );
                }
            }
        );
        return ::exec::unless_stop_requested
        (
            sx::starts_on( std::move( scheduler ), ::exec::unless_stop_requested( std::move( work ) ) )
        );
    }

    [[no_unique_address]]
    Factory factory_;
};

template< typename Configuration, typename Factory >
auto makeMediator( Factory factory )
{
    return Mediator< Configuration, Factory >( std::move( factory ) );
}

}
