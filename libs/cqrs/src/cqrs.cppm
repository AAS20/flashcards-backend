module;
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

export namespace cqrs
{

/// A reflection-based mediator bound to one catalog, context type and set of reachable roots.
template
<
    typename Requests,
    typename Context,
    std::meta::info... Roots
>
class Mediator;

template
<
    typename Context,
    std::meta::info... Roots,
    typename... Requests
>
class Mediator< Catalog< Requests... >, Context, Roots... >
{
    using Info = std::meta::info;

    using Registry = detail::Registry< Catalog< Requests... >, Context, Roots... >;
    static_assert( sizeof( Registry ) > 0 );

    template
    <
        Info Entity,
        std::size_t Position,
        typename Request
    >
    static typename Request::result_type pipeline
    (
        Context &context,
        Request &request
    )
    {
        if constexpr( Position == Registry::behaviors_.size() )
        {
            return detail::invoke< Entity >( context, request );
        }
        else
        {
            constexpr auto behavior = Registry::behaviors_[Position].entity;
            using B                 = [:behavior:];
            using Policy            = typename B::policy_type;
            constexpr auto count    = std::meta::annotations_of_with_type( Entity, ^^Policy ).size();
            if constexpr( count == 0 )
            {
                return pipeline< Entity, Position + 1 >( context, request );
            }
            else
            {
                constexpr auto policy =
                    std::meta::extract< Policy >( std::meta::annotations_of_with_type( Entity, ^^Policy ).front() );
                const auto next = [&context, &request]
                {
                    return pipeline< Entity, Position + 1 >( context, request );
                };
                return B{}.handle( request, context, next, policy );
            }
        }
    }

public:
    explicit Mediator( Context &context )
        : context_( context )
    {
    }

    /// Owns a working copy of the message so validation can normalize it before dispatch.
    template< typename Request >
    typename Request::result_type send( Request request )
    {
        static_assert( ( std::same_as< Request, Requests > || ... ), "cqrs: request outside catalog" );
        return pipeline< Registry::template handler< Request >(), 0 >( context_, request );
    }

    /// Calls subscribers in qualified-name order. Stops on the first recoverable failure.
    /// Publish committed events after send succeeds, or use only transaction-local subscribers.
    template< typename Event >
    typename detail::NotificationResult< Event >::type publish( const Event &event )
    {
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
            using Actual = decltype( detail::invoke< entity >( context_, event ) );
            if constexpr( std::is_void_v< Actual > )
            {
                detail::invoke< entity >( context_, event );
            }
            else
            {
                if( auto result = detail::invoke< entity >( context_, event ); !result )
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

} // namespace cqrs
