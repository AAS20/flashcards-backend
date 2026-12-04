module;
#include <concepts>
#include <functional>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <exec/repeat_until.hpp>
#include <exec/unless_stop_requested.hpp>
#include <stdexec/execution.hpp>

export module cqrs.execution:retry;

import cqrs;

namespace cqrs::execution::detail
{

namespace sx = ::stdexec;

template
<
    typename Request,
    typename Attempt,
    typename Classify
>
struct RetryState
{
    using Result = typename Request::result_type;
    Request                 seed;
    Attempt                 attempt;
    Classify                classify;
    unsigned                maximum;
    unsigned                count{};
    std::optional< Result > last;
};

}

export namespace cqrs::execution
{
/// Explicit retry of replayable effect-safe operations. Every attempt receives a fresh copy.
template
<
    typename Request,
    typename Attempt,
    typename Classify
>
auto retrySafe
(
    Request  seed,
    Attempt  attempt,
    Classify classifier,
    unsigned maximum
)
{
    namespace sx = detail::sx;
    using Result = typename Request::result_type;
    using Error  = typename Result::error_type;
    static_assert( std::copy_constructible< Request >, "cqrs execution: retries require an owned replayable request" );
    static_assert
    (
        !RequestTraits< Request >::writes || requires { Request::retry_safe; },
        "cqrs execution: write retry requires an explicit safety declaration"
    );
    if constexpr( RequestTraits< Request >::writes && requires { Request::retry_safe; } )
    {
        static_assert( Request::retry_safe, "cqrs execution: write retry is not safe" );
        static_assert
        (
            requires { requires Request::nativeEffectFree; },
            "cqrs execution: native retries forbid irreversible writes"
        );
    }
    static_assert
    (
        std::same_as< std::invoke_result_t< Classify &, const Error & >, RetryDecision >,
        "cqrs execution: retry requires the typed decision protocol"
    );
    using State = detail::RetryState< Request, Attempt, Classify >;
    if( maximum == 0 )
    {
        throw std::invalid_argument( "CQRS retry budget must be positive" );
    }
    return sx::let_value
    (
        sx::just( State{ std::move( seed ), std::move( attempt ), std::move( classifier ), maximum } ),
        []( State &state )
        {
            auto iteration = exec::unless_stop_requested
            (
                sx::let_value
                (
                    sx::just(),
                    [&state]
                    {
                        ++state.count;
                        return std::invoke( state.attempt, Request( state.seed ) );
                    }
                ) |
                sx::then
                (
                    [&state]( Result result )
                    {
                        const bool done =
                            result || state.count >= state.maximum ||
                            std::invoke( state.classify, std::as_const( result.error() ) ) != RetryDecision::transient;
                        state.last.emplace( std::move( result ) );
                        return done;
                    }
                )
            );
            return exec::repeat_until( std::move( iteration ) ) | sx::then
            (
                [&state]
                                                                      {
                                                                          return std::move( *state.last );
                                                                      }
            );
        }
    );
}
}
