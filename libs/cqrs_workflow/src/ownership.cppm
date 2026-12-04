module;
#include <array>
#include <concepts>
#include <functional>
#include <optional>
#include <ranges>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

export module cqrs.workflow:ownership;

namespace cqrs::workflow::detail
{

template< typename T >
consteval bool ownsPort();

template< typename T >
struct Components : std::true_type
{
};

template< typename T >
struct Components< std::reference_wrapper< T > > : std::false_type
{
};

template< typename T >
struct Components< std::optional< T > > : std::bool_constant< ownsPort< T >() >
{
};

template< typename T, typename Allocator >
struct Components< std::vector< T, Allocator > > : std::bool_constant< ownsPort< T >() >
{
};

template< typename T, std::size_t N >
struct Components< std::array< T, N > > : std::bool_constant< ownsPort< T >() >
{
};

template< typename... T >
struct Components< std::tuple< T... > > : std::bool_constant< ( ownsPort< T >() && ... ) >
{
};

template< typename First, typename Second >
struct Components< std::pair< First, Second > > : std::bool_constant< ownsPort< First >() && ownsPort< Second >() >
{
};

template< typename... T >
struct Components< std::variant< T... > > : std::bool_constant< ( ownsPort< T >() && ... ) >
{
};

template< typename T >
consteval bool ownsPort()
{
    using V = std::remove_cvref_t< T >;
    return !std::is_reference_v< T > && !std::is_pointer_v< V > && !std::ranges::view< V > &&
           !std::ranges::borrowed_range< V > && Components< V >::value;
}

}

export namespace cqrs::workflow
{

/// Obvious references, standard views and nested borrowed ports may not leave a node.
/// A user aggregate remains responsible for the lifetime of its opaque fields.
template< typename T >
concept OwnedPort = detail::ownsPort< T >();

}
