module;
#include <concepts>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <utility>

export module cqrs.workflow:replay;
import cqrs;
import :nodes;
import :graph;

namespace cqrs::workflow::detail
{
template< typename Node >
consteval bool replayable();

template< typename... T >
consteval bool childrenReplayable( const std::tuple< T... > * )
{
    return ( replayable< T >() && ... );
}

template< typename... Entry >
consteval bool casesReplayable( const std::tuple< Entry... > * )
{
    return ( replayable< decltype( std::declval< Entry >().child ) >() && ... );
}

template< typename... Entry >
consteval bool graphReplayable( const std::tuple< Entry... > * )
{
    return ( replayable< decltype( std::declval< Entry >().expression ) >() && ... );
}

template< typename Node >
consteval bool replayable()
{
    using N          = std::remove_cvref_t< Node >;
    const auto *node = static_cast< const N * >( nullptr );
    if constexpr( N::kind == Kind::invoke )
    {
        using R = typename N::request_type;
        if constexpr( cqrs::RequestTraits< R >::query || requires { R::writes; } )
        {
            // The mediator's explicit replay approval also covers handler implementations and dependency isolation.
            return !cqrs::RequestTraits< R >::writes;
        }
        else
        {
            return false;
        }
    }
    else if constexpr( N::kind == Kind::sequence || N::kind == Kind::parallel )
    {
        return childrenReplayable( static_cast< const decltype( node->children ) * >( nullptr ) );
    }
    else if constexpr( N::kind == Kind::branch )
    {
        return replayable< decltype( node->whenTrue ) >() && replayable< decltype( node->whenFalse ) >();
    }
    else if constexpr( N::kind == Kind::selection )
    {
        return replayable< decltype( node->otherwise ) >() &&
               casesReplayable( static_cast< const decltype( node->cases ) * >( nullptr ) );
    }
    else if constexpr( N::kind == Kind::graph )
    {
        return graphReplayable( static_cast< const typename N::node_tuple * >( nullptr ) );
    }
    else if constexpr( N::kind == Kind::recovery )
    {
        return replayable< decltype( node->child ) >() && replayable< decltype( node->recovery ) >();
    }
    else if constexpr
    (
        N::kind == Kind::retain   ||
        N::kind == Kind::subgraph ||
        N::kind == Kind::foreach
    )
    {
        return replayable< decltype( node->child ) >();
    }
    else
    {
        // Nested retry, unknown transaction outcomes and cleanup effects cannot be replayed implicitly.
        return N::kind == Kind::transform || N::kind == Kind::filter;
    }
}

template< typename Node >
consteval bool transactionReplayable();

template< typename... Nodes >
consteval bool transactionChildrenReplayable( const std::tuple< Nodes... > * )
{
    return ( transactionReplayable< Nodes >() && ... );
}

template< typename Node >
consteval bool transactionReplayable()
{
    using N = std::remove_cvref_t< Node >;
    if constexpr( N::kind == Kind::invoke )
    {
        using R = typename N::request_type;
        if constexpr
        (
            cqrs::RequestTraits< R >::command ||
            cqrs::RequestTraits< R >::query   ||
            requires { R::writes; }
        )
        {
            if constexpr( !cqrs::RequestTraits< R >::writes )
            {
                return true;
            }
            else
            {
                return requires { requires R::retry_safe; };
            }
        }
        else
        {
            return false;
        }
    }
    else if constexpr( N::kind == Kind::sequence )
    {
        return transactionChildrenReplayable( static_cast< const decltype( N::children ) * >( nullptr ) );
    }
    else if constexpr( N::kind == Kind::branch )
    {
        return transactionReplayable< decltype( N::whenTrue ) >() &&
               transactionReplayable< decltype( N::whenFalse ) >();
    }
    else if constexpr( N::kind == Kind::retain || N::kind == Kind::subgraph )
    {
        return transactionReplayable< decltype( N::child ) >();
    }
    else
    {
        // No nested owner, nested retry or recovery of an unrolled-back write.
        return N::kind == Kind::transform || N::kind == Kind::filter;
    }
}

}

export namespace cqrs::workflow
{

inline constexpr unsigned maximumWorkflowAttempts = 128;

template< Expression Node >
inline constexpr bool retryBodyIsReadOnly = detail::replayable< Node >();

template< Expression Node >
inline constexpr bool transactionRetryBodyIsSafe = detail::transactionReplayable< Node >();

inline void validateRetryBudget( unsigned maximum )
{
    if( maximum == 0 || maximum > maximumWorkflowAttempts )
    {
        throw std::invalid_argument( "cqrs workflow: retry budget outside 1..128" );
    }
}

inline void validateTransactionalReplay
(
    unsigned maximum,
    Nesting  nesting
)
{
    validateRetryBudget( maximum );
    if( nesting != Nesting::forbid )
    {
        throw std::invalid_argument( "cqrs workflow: transaction replay requires an independent owner" );
    }
}

template< typename Classifier, typename Error >
cqrs::RetryDecision transactionReplayDecision
(
    const Classifier &classifier,
    const Error      &error
)
{
    static_assert
    (
        std::same_as< std::invoke_result_t< const Classifier &, const Error & >, cqrs::RetryDecision >,
        "cqrs workflow: transaction replay requires the typed decision protocol"
    );
    return classifier( error );
}

template< typename Classifier, typename Error >
cqrs::RetryDecision retryDecision
(
    const Classifier &classifier,
    const Error      &error
)
{
    using Decision = std::invoke_result_t< const Classifier &, const Error & >;
    static_assert
    (
        std::same_as< Decision, bool > || std::same_as< Decision, cqrs::RetryDecision >,
        "cqrs workflow: retry classifier must return bool or RetryDecision exactly"
    );
    if constexpr( std::same_as< Decision, bool > )
    {
        return classifier( error ) ? cqrs::RetryDecision::transient : cqrs::RetryDecision::stop;
    }
    else
    {
        return classifier( error );
    }
}
}
