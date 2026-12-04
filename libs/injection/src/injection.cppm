module;
#include <array>
#include <concepts>
#include <cstddef>
#include <functional>
#include <tuple>
#include <type_traits>
#include <utility>

export module injection;

export namespace injection
{

template< typename Service, typename Getter >
struct Accessor
{
    using service_type = Service;

    template< typename Context >
    static constexpr decltype( auto ) get( Context &context )
        requires requires { Getter::get( context ); }
    {
        return Getter::get( context );
    }
};

template< typename Service >
struct Self
{
    using service_type = Service;

    static constexpr Service &get( Service &context )
    {
        return context;
    }
};

template< typename... Registered >
struct Bindings
{
};

/// A slot filled by a caller-owned value (e.g. const Request&).
template< typename Reference >
struct Value
{
    using reference                   = Reference;
    static constexpr bool callerValue = true;
};

template< typename Reference >
struct Dependency
{
    using reference                   = Reference;
    static constexpr bool callerValue = false;
};

} // namespace injection

namespace injection::detail
{

template< typename T >
inline constexpr bool is_self = false;

template< typename T >
inline constexpr bool is_self< Self< T > > = true;

template< typename Context, typename Binding >
concept ExactBinding = requires( Context &context ) {
    typename Binding::service_type;
    { Binding::get( context ) } -> std::same_as< typename Binding::service_type & >;
    requires !is_self< Binding > || std::same_as< Context, typename Binding::service_type >;
};

template< typename Reference >
concept Lvalue = std::is_lvalue_reference_v< Reference > && !std::is_volatile_v< std::remove_reference_t< Reference > >;

template< typename Reference, typename Bind >
inline constexpr bool same_service =
    std::same_as< std::remove_cvref_t< Reference >, std::remove_cv_t< typename Bind::service_type > >;

} // namespace injection::detail

export namespace injection
{

template< typename Context, typename Config >
struct Resolver;

template< typename Context, typename... Registered >
struct Resolver< Context, Bindings< Registered... > >
{
    static_assert
    (
        ( detail::ExactBinding< Context, Registered > && ... ),
        "injection: binding must yield the registered lvalue reference"
    );

private:
    template< typename Ref >
    static constexpr std::size_t count = ( std::size_t( detail::same_service< Ref, Registered > ) + ... + 0U );

    static_assert
    (
        ( ( count< typename Registered::service_type > == 1 ) && ... ),
        "injection: duplicate binding for a service type"
    );

    template< typename Ref >
    static consteval auto index()
    {
        const std::array< bool, sizeof...( Registered ) > matches{ detail::same_service< Ref, Registered >... };
        for( std::size_t position = 0; position < matches.size(); ++position )
        {
            if( matches[position] )
            {
                return position;
            }
        }
        return matches.size();
    }

    template< typename Ref >
    using Binding = std::tuple_element_t< index< Ref >(), std::tuple< Registered... > >;

    template< typename Ref, typename Message >
    static constexpr Ref resolve
    (
        Context &,
        Message &message,
        Value< Ref >
    )
    {
        static_assert
        (
            detail::Lvalue< Ref > && std::same_as< std::remove_cvref_t< Ref >, std::remove_cv_t< Message > > &&
                std::is_convertible_v< Message &, Ref >,
            "injection: incompatible caller-owned value"
        );
        return message;
    }

    template< typename Ref, typename Message >
    static constexpr Ref resolve
    (
        Context &context,
        Message &,
        Dependency< Ref >
    )
    {
        return get< Ref >( context );
    }

    template< typename Slot, typename... Slots >
    static constexpr bool uniqueDependency =
        Slot::callerValue || ( std::size_t
        (
            !Slots::callerValue && std::same_as<
                                                              std::remove_cvref_t< typename Slot::reference >,
                                                              std::remove_cvref_t< typename Slots::reference >
                                                          >
        ) +
                                 ... + 0U ) == 1;

public:
    using context_type = Context;

    template< typename Ref >
    static constexpr bool available = []
    {
        if constexpr( !detail::Lvalue< Ref > || count< Ref > != 1 )
        {
            return false;
        }
        else
        {
            return std::is_convertible_v< typename Binding< Ref >::service_type &, Ref >;
        }
    }();

    template< typename Ref >
    static constexpr Ref get( Context &context )
    {
        static_assert( detail::Lvalue< Ref >, "injection: dependency must be a nonvolatile lvalue reference" );
        static_assert( !detail::Lvalue< Ref > || available< Ref >, "injection: missing or incompatible dependency" );
        if constexpr( available< Ref > )
        {
            return Binding< Ref >::get( context );
        }
    }

    /// List-initialization sequences accessor calls exactly once, in source parameter order.
    /// The tuple only holds references and never owns or extends a service lifetime.
    template
    <
        typename Callable,
        typename Message,
        typename... Slots
    >
    static constexpr decltype( auto ) invoke
    (
        Callable &&callable,
        Context  &context,
        Message  &value,
        Slots... slots
    )
    {
        static_assert
        (
            ( uniqueDependency< Slots, Slots... > && ... ),
            "injection: a callable may request a service only once"
        );
        std::tuple< typename Slots::reference... > references{ resolve( context, value, slots )... };
        return std::apply( std::forward< Callable >( callable ), references );
    }
};

} // namespace injection
