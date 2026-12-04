module;
#include <array>
#include <cstddef>
#include <meta>
#include <type_traits>
#include <utility>

export module cqrs;

export import :policies;
export import :cache;
export import :reflection;
export import :registry;
export import :ordering;
export import :effective;

export namespace cqrs
{

struct PolicyInvocation
{
    std::meta::info implementation;
    std::meta::info value;
};

/// A reflection-based mediator bound to one catalog, context type and set of reachable roots.
template
<
    typename Requests,
    typename Context,
    std::meta::info... Roots
>
class Mediator
{
    using Info     = std::meta::info;
    using Registry = detail::Registry< Requests, Context, Roots... >;
    static_assert( sizeof( Registry ) > 0 );
    using Resolver = typename Registry::Resolver;

public:
    static constexpr auto requestCount = Registry::requestCount;

    template< typename Request >
    static constexpr bool contains = Registry::template contains< Request >;

    template< typename Request >
    static consteval Info handlerFor()
    {
        static_assert( contains< Request >, "cqrs: request outside catalog" );
        return Registry::template handler< Request >();
    }

    template< typename Request >
    static consteval auto policyPlan()
    {
        constexpr auto                             entity  = handlerFor< Request >();
        constexpr auto                             plan    = Registry::template pipelineOrder< entity, Request >;
        static constexpr auto                      indices = std::define_static_array( plan.positions );
        std::array< PolicyInvocation, plan.count > result{};
        std::size_t                                position = 0;
        template for( constexpr auto index : indices )
        {
            if( position < plan.count )
            {
                constexpr auto binding = Registry::behaviors_[index];
                using Behavior         = [:binding.entity:];
                using Policy           = detail::BehaviorPolicyT< Behavior, binding.policy >;
                result[position++] = { binding.entity, Registry::template selectedPolicy< entity, Request, Policy >() };
            }
        }
        return result;
    }

    explicit Mediator( Context &context )
        : context_( context )
    {
    }

    /// Owns a working copy of the message so validation can normalize it before dispatch.
    template< typename Request >
    typename Request::result_type send( Request request )
    {
        static_assert( Registry::template contains< Request >, "cqrs: request outside catalog" );
        return Registry::sendSynchronous( context_, request );
    }

    /// Calls subscribers in qualified-name order. Stops on the first recoverable failure.
    /// Publish committed events after send succeeds, or use only transaction-local subscribers.
    template< typename Event >
    typename detail::NotificationResult< Event >::type publish( const Event &event )
    {
        static_assert( Registry::template knownEvent< Event >(), "cqrs: publication of an unmarked notification" );
        using Result = typename detail::NotificationResult< Event >::type;
        static_assert
        (
            detail::Expected< Result >::value && std::is_void_v< typename Result::value_type >,
            "cqrs: notification result_type must be std::expected<void, E>"
        );
        static constexpr auto subscribers =
            std::define_static_array( Registry::template matches< Event, detail::Kind::notification >() );
        template for( constexpr auto entity : subscribers )
        {
            using Actual = decltype( detail::invoke< entity, Resolver >( context_, event ) );
            if constexpr( std::is_void_v< Actual > )
            {
                detail::invoke< entity, Resolver >( context_, event );
            }
            else
            {
                if( auto result = detail::invoke< entity, Resolver >( context_, event ); !result )
                {
                    return result;
                }
            }
        }
        return {};
    }

private:
    Context &context_;
};

namespace detail
{
template< typename Config >
struct AutoMediatorAdapter;

template
<
    typename Context,
    typename Options,
    typename Dependencies,
    std::meta::info... Roots
>
struct AutoMediatorAdapter< Configuration< Context, Discovery< Roots... >, Options, Dependencies > >
{
    using Inventory = [:automaticCatalog< Options, Dependencies, Roots... >():];
    using type      = Mediator< Inventory, Context, Roots... >;
};
}

template< typename Config >
using AutoMediator = typename detail::AutoMediatorAdapter< Config >::type;

} // namespace cqrs
