module;
#include <chrono>
#include <concepts>
#include <exception>
#include <expected>
#include <functional>
#include <type_traits>
#include <utility>
#include <exec/variant_sender.hpp>
#include <stdexec/execution.hpp>

export module cqrs.execution:admission;

namespace cqrs::execution::detail
{
namespace sx = ::stdexec;
}

export namespace cqrs::execution
{

enum class Completion
{
    accepted,
    rejected,
    error,
    stopped
};

/// Attach noexcept terminal diagnostics to a std::expected-valued child.
template< detail::sx::sender Child, typename Record >
auto observe
(
    Child  child,
    Record record
)
{
    namespace sx = detail::sx;
    using Clock  = std::chrono::steady_clock;
    static_assert
    (
        std::is_nothrow_invocable_v< Record &, Completion, Clock::duration >,
        "cqrs execution: a terminal diagnostic must not throw"
    );
    static_assert( std::is_nothrow_copy_constructible_v< Record > );
    return sx::let_value
    (
        sx::just( std::move( child ), std::move( record ) ),
        []
        (
            Child  &work,
            Record &sink
        )
        {
            const auto time = Clock::now();
            return std::move( work ) |
                   sx::then
                   (
                       [&sink, time]( auto result )
                       {
                           // A throwing result move must be observed only by let_error.
                           struct RecordOnReturn
                           {
                               Record           &sink;
                               Completion        completion;
                               Clock::time_point time;
                               int               uncaught = std::uncaught_exceptions();

                               ~RecordOnReturn() noexcept
                               {
                                   if( std::uncaught_exceptions() == uncaught )
                                   {
                                       std::invoke
                                       (
                                           sink,
                                           completion,
                                           Clock::now() - time
                                       );
                                   }
                               }
                           } recordOnReturn{ sink, result ? Completion::accepted : Completion::rejected, time };
                           return result;
                       }
                   ) |
                   sx::let_error
                   (
                       [&sink, time]( std::exception_ptr error ) noexcept
                       {
                           std::invoke
                           (
                               sink,
                               Completion::error,
                               Clock::now() - time
                           );
                           return sx::just_error( std::move( error ) );
                       }
                   ) |
                   sx::let_stopped
                   (
                       [&sink, time]() noexcept
                       {
                           std::invoke
                           (
                               sink,
                               Completion::stopped,
                               Clock::now() - time
                           );
                           return sx::just_stopped();
                       }
                   );
        }
    );
}

/// Normalize only the retained request. Start the next sender only on success.
template
<
    typename Result,
    typename Request,
    typename Validate,
    typename Next
>
auto validated
(
    Request  &request,
    Validate validate,
    Next     next
)
{
    namespace sx = detail::sx;
    using Check  = std::expected< void, typename Result::error_type >;
    static_assert
    (
        std::same_as< std::invoke_result_t< Validate &, Request & >, Check >,
        "cqrs execution: validation must preserve the declared business error"
    );
    return sx::let_value
    (
        sx::just( std::move( validate ), std::move( next ) ),
        [&request]
        (
            Validate &check,
            Next     &make
        )
        {
            using Rejected = decltype( sx::just( std::declval< Result >() ) );
            using Accepted = std::invoke_result_t< Next & >;
            using Choice   = exec::variant_sender< Rejected, Accepted >;
            if( auto result = std::invoke( check, request ); !result )
            {
                return Choice( sx::just( Result( std::unexpected( std::move( result ).error() ) ) ) );
            }
            return Choice( std::invoke( make ) );
        }
    );
}
}
