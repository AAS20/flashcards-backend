module;
#include <concepts>
#include <exception>
#include <type_traits>
#include <utility>
#include <stdexec/execution.hpp>

export module cqrs.execution:contract;

namespace cqrs::execution::detail
{
namespace sx = ::stdexec;

template< typename Result, typename Signature >
inline constexpr bool properValue = false;
template< typename Result >
inline constexpr bool properValue< Result, sx::set_value_t( Result ) > = true;
template< typename Result >
inline constexpr bool properValue< Result, sx::set_value_t( Result && ) > = true;

template< typename Result, typename Signature >
inline constexpr bool supportedCompletion =
    properValue< Result, Signature > || std::same_as< Signature, sx::set_error_t( std::exception_ptr ) > ||
    std::same_as< Signature, sx::set_stopped_t() >;

template< typename Result, typename Signatures >
inline constexpr bool validCompletions = false;
template< typename Result, typename... Sigs >
inline constexpr bool validCompletions< Result, sx::completion_signatures< Sigs... > > =
    ( supportedCompletion< Result, Sigs > && ... ) && ( ( properValue< Result, Sigs > ? 1 : 0 ) + ... + 0 ) == 1;

template
<
    typename Sender,
    typename Result,
    typename Env = sx::env<>
>
concept ExactSender =
    sx::sender_in< Sender, Env > && validCompletions< Result, sx::completion_signatures_of_t< Sender, Env > >;

// Exposes exactly the child's channels and attributes. Checks every concrete environment,
// including the one obtained from the receiver at connect. Never creates an operation of its own.
template< typename Result, typename Child >
struct CheckedSender
{
    using sender_concept = sx::sender_tag;
    Child child;

    decltype( auto ) get_env() const noexcept
    {
        return sx::get_env( child );
    }

    template< typename Self, typename... Env >
    static consteval auto get_completion_signatures()
    {
        using Source              = decltype( ( std::declval< Self >().child ) );
        constexpr auto signatures = sx::get_completion_signatures< Source, Env... >();
        if constexpr( sizeof...( Env ) != 0 )
        {
            static_assert
            (
                validCompletions< Result, std::remove_cvref_t< decltype( signatures ) > >,
                "cqrs execution: invalid completion in actual receiver environment"
            );
        }
        return signatures;
    }

    template< typename Self, sx::receiver Receiver >
    auto connect( this Self &&self, Receiver receiver ) noexcept(
        noexcept( sx::connect( std::forward< Self >( self ).child, std::move( receiver ) ) )
    )
    {
        using Source = decltype( ( std::forward< Self >( self ).child ) );
        static_assert
        (
            ExactSender< Source, Result, sx::env_of_t< Receiver > >,
            "cqrs execution: invalid completion in actual receiver environment"
        );
        return sx::connect( std::forward< Self >( self ).child, std::move( receiver ) );
    }
};

template< typename Result, typename Child >
auto checked( Child child )
{
    return CheckedSender< Result, Child >{ std::move( child ) };
}
}
