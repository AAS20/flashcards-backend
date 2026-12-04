module;
#include <array>
#include <concepts>
#include <ranges>
#include <stdexcept>
#include <expected>
#include <functional>
#include <optional>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

export module cqrs.workflow:execution;

import cqrs;
import errors;
import :nodes;
import :graph;
import :limits;
import :replay;
import :ownership;
import :trace;

export namespace cqrs::workflow
{

template
<
    typename Error,
    typename Boundary,
    typename Value,
    typename ChildError
>
auto projectInvocationResult( std::expected< Value, ChildError > result )
{
    static_assert( OwnedPort< Value >, "cqrs workflow: dataflow values must own their output" );
    using Output = std::conditional_t< std::is_void_v< Value >, Unit, Value >;
    using Result = std::expected< Output, Error >;
    if constexpr( std::same_as< Boundary, void > )
    {
        static_assert
        (
            std::same_as< Error, ChildError >,
            "cqrs workflow: error type mismatch; use an explicit conversion"
        );
        if( !result )
        {
            return Result( std::unexpected( std::move( result ).error() ) );
        }
    }
    else
    {
        static_assert
        (
            errors::ConvertibleAt< Error, Boundary, ChildError >,
            "cqrs workflow: missing explicit direct child error converter"
        );
        if( !result )
        {
            return Result( std::unexpected( errors::convert< Error, Boundary >( std::move( result ).error() ) ) );
        }
    }
    if constexpr( std::is_void_v< Value > )
    {
        return Result( Unit{} );
    }
    else
    {
        return Result( std::in_place, *std::move( result ) );
    }
}

}

namespace cqrs::workflow::detail
{

template< typename T >
inline constexpr bool expected = false;

template< typename T, typename E >
inline constexpr bool expected< std::expected< T, E > > = true;

template< typename Result >
using Output = std::conditional_t< std::is_void_v< typename Result::value_type >, Unit, typename Result::value_type >;

template
<
    typename E,
    typename F,
    typename... Args
>
auto normalizedCall
(
    const F    &function,
    Args &&... args
)
{
    static_assert( std::invocable< const F &, Args... >, "cqrs workflow: dataflow input does not match the callable" );
    using R = std::invoke_result_t< const F &, Args... >;
    if constexpr( expected< R > )
    {
        static_assert( OwnedPort< typename R::value_type >, "cqrs workflow: dataflow values must own their output" );
        static_assert
        (
            std::same_as< typename R::error_type, E >,
            "cqrs workflow: error type mismatch; use an explicit conversion"
        );
        if constexpr( std::is_void_v< typename R::value_type > )
        {
            auto result = std::invoke( function, std::forward< Args >( args )... );
            if( !result )
            {
                return std::expected< Unit, E >( std::unexpected( std::move( result ).error() ) );
            }
            return std::expected< Unit, E >( Unit{} );
        }
        else
        {
            return std::invoke( function, std::forward< Args >( args )... );
        }
    }
    else if constexpr( std::is_void_v< R > )
    {
        std::invoke( function, std::forward< Args >( args )... );
        return std::expected< Unit, E >( Unit{} );
    }
    else
    {
        static_assert( OwnedPort< R >, "cqrs workflow: dataflow values must own their output" );
        return std::expected< R, E >( std::in_place, std::invoke( function, std::forward< Args >( args )... ) );
    }
}

template
<
    typename E,
    typename Sender,
    Expression Node,
    typename In
>
auto evaluate
(
    Sender     &sender,
    const Node &node,
    In         &&input
);

template
<
    typename E,
    typename Sender,
    Expression Node,
    typename In
>
auto childResult
(
    Sender     &sender,
    std::size_t ordinal,
    const Node &node,
    In        &&input,
    std::size_t attempt   = 0,
    std::size_t iteration = 0
)
{
    if constexpr( tracedContext< Sender > )
    {
        auto child = sender;
        child.path = sender.path.child( ordinal );
        if( attempt )
        {
            child.attempt = attempt;
        }
        if( iteration )
        {
            child.iteration = iteration;
        }
        return evaluate< E >( child, node, std::forward< In >( input ) );
    }
    else
    {
        return evaluate< E >( sender, node, std::forward< In >( input ) );
    }
}

template< typename Sender >
void skipChild
(
    Sender &sender,
    std::size_t ordinal,
    Kind kind,
    TraceSkip reason = TraceSkip::notSelected
)
{
    if constexpr( tracedContext< Sender > )
    {
        auto child = sender;
        child.path = sender.path.child( ordinal );
        child.emit
        (
            kind,
            TraceState::skipped,
            TraceLog::Clock::now(),
            {},
            reason
        );
    }
}

template
<
    std::size_t First,
    typename Sender,
    typename Children,
    std::size_t... Offset
>
void skipSeries
(
    Sender &sender,
    TraceSkip reason,
    std::index_sequence< Offset... >
)
{
    if constexpr( tracedContext< Sender > )
    {
        ( skipChild( sender, First + Offset, std::tuple_element_t< First + Offset, Children >::kind, reason ), ... );
    }
}

template
<
    std::size_t First,
    typename Graph,
    typename Sender,
    std::size_t... I
>
void skipDagTail
(
    Sender &sender,
    std::index_sequence< I... >
)
{
    if constexpr( tracedContext< Sender > )
    {
        constexpr auto plan    = graphPlan< Graph >();
        constexpr auto reasons = []
        {
            constexpr auto                      plan = graphPlan< Graph >();
            std::array< TraceSkip, plan.count > tags{};
            std::array< bool, plan.count >      unavailable{};
            unavailable[plan.order[First - 1]] = true;
            for( std::size_t rank = First; rank < plan.count; ++rank )
            {
                const auto index = plan.order[rank];
                for( std::size_t pred = 0; pred < plan.count; ++pred )
                {
                    if( plan.dependencies[index][pred] && unavailable[pred] )
                    {
                        unavailable[index] = true;
                        break;
                    }
                }
                tags[index] = unavailable[index] ? TraceSkip::dependencyFailed : TraceSkip::failFast;
            }
            return tags;
        }();
        using Nodes     = typename Graph::node_tuple;
        const auto emit = [&]< std::size_t Rank >()
        {
            constexpr auto index = plan.order[Rank];
            using Entry          = std::tuple_element_t< index, Nodes >;
            using Expr           = decltype( std::declval< Entry >().expression );
            skipChild
            (
                sender,
                index,
                Expr::kind,
                reasons[index]
            );
        };
        ( emit.template operator()< I + First >(), ... );
    }
}

template
<
    typename E,
    std::size_t Index,
    typename Sender,
    typename Children,
    typename In
>
auto sequential
(
    Sender         &sender,
    const Children &children,
    In             &&input
)
{
    auto current = childResult< E >( sender, Index, std::get< Index >( children ), std::forward< In >( input ) );
    if constexpr( Index + 1 == std::tuple_size_v< Children > )
    {
        return current;
    }
    else
    {
        using Final = decltype( sequential< E, Index + 1 >( sender, children, *std::move( current ) ) );
        if( !current )
        {
            skipSeries< Index + 1, Sender, Children >
            (
                sender,
                TraceSkip::dependencyFailed,
                std::make_index_sequence< std::tuple_size_v< Children > - Index - 1 >{}
            );
            return Final( std::unexpected( std::move( current ).error() ) );
        }
        return sequential< E, Index + 1 >( sender, children, *std::move( current ) );
    }
}

template
<
    typename E,
    typename Sender,
    typename Children,
    typename In,
    std::size_t... Indices
>
auto parallelOutput( Sender &, const Children &, const In &, std::index_sequence< Indices... > )
    -> std::tuple< Output< decltype( evaluate< E >
    (
        std::declval< Sender & >(),
        std::get< Indices >( std::declval< const Children & >() ),
        std::declval< const In & >()
    ) ) >... >;

template
<
    typename E,
    typename Result,
    std::size_t Index,
    typename Sender,
    typename Children,
    typename In,
    typename... Values
>
Result serialFanIn
(
    Sender         &sender,
    const Children &children,
    const In       &input,
    Values &&...   values
)
{
    if constexpr( Index == std::tuple_size_v< Children > )
    {
        return Result( std::in_place, std::forward< Values >( values )... );
    }
    else
    {
        auto result = childResult< E >( sender, Index, std::get< Index >( children ), input );
        if( !result )
        {
            skipSeries< Index + 1, Sender, Children >
            (
                sender,
                TraceSkip::failFast,
                std::make_index_sequence< std::tuple_size_v< Children > - Index - 1 >{}
            );
            return std::unexpected( std::move( result ).error() );
        }
        return serialFanIn< E, Result, Index + 1 >
        (
            sender,
            children,
            input,
            std::forward< Values >( values )...,
            *std::move( result )
        );
    }
}

template
<
    typename G,
    typename Slots,
    typename In
>
decltype( auto ) graphInput
(
    const Slots &,
    const In &input,
    GraphInput
)
{
    return ( input );
}

template
<
    typename G,
    typename Slots,
    typename In,
    typename Key
>
decltype( auto ) graphInput
(
    const Slots &slots,
    const In &,
    From< Key >
)
{
    constexpr auto plan  = graphPlan< G >();
    constexpr auto index = graphIndex< Key >( static_cast< const G * >( nullptr ) );
    return std::as_const( std::get< plan.rank[index] >( slots ) );
}

template
<
    typename G,
    typename Slots,
    typename In,
    typename... Keys
>
    requires( sizeof...( Keys ) > 1 )
auto graphInput
(
    const Slots &slots,
    const In &input,
    From< Keys... >
)
{
    return std::forward_as_tuple( graphInput< G >( slots, input, From< Keys >{} )... );
}

template
<
    typename E,
    std::size_t Rank,
    typename Sender,
    typename G,
    typename In,
    typename Slots
>
auto dagStep
(
    Sender   &sender,
    const G  &graph,
    const In &input,
    Slots    slots
)
{
    constexpr auto plan  = graphPlan< G >();
    constexpr auto index = plan.order[Rank];
    using Node           = std::tuple_element_t< index, typename G::node_tuple >;
    auto intermediate    = childResult< E >
    (
        sender,
        index,
        std::get< index >( graph.nodes ).expression,
        graphInput< G >( slots, input, typename Node::dependencies{} )
    );
    if constexpr( Rank + 1 == plan.count )
    {
        static_assert( index == plan.output, "cqrs workflow: all active nodes must reach the output" );
        return intermediate;
    }
    else
    {
        using Extended = decltype( std::tuple_cat( slots, std::tie( *intermediate ) ) );
        using Final    = decltype( dagStep< E, Rank + 1 >( sender, graph, input, std::declval< Extended >() ) );
        if( !intermediate )
        {
            skipDagTail< Rank + 1, G >( sender, std::make_index_sequence< plan.count - Rank - 1 >{} );
            return Final( std::unexpected( std::move( intermediate ).error() ) );
        }
        return dagStep< E, Rank + 1 >( sender, graph, input, std::tuple_cat( slots, std::tie( *intermediate ) ) );
    }
}

template< typename Key, typename... Cases >
consteval bool switchValid( const std::tuple< Cases... > * )
{
    if constexpr( !( std::same_as< std::remove_cv_t< decltype( Cases::value ) >, Key > && ... ) )
    {
        return false;
    }
    else
    {
        constexpr std::array< Key, sizeof...( Cases ) > values{ Cases::value... };
        for( std::size_t i = 0; i < values.size(); ++i )
        {
            for( std::size_t j = i + 1; j < values.size(); ++j )
            {
                if( values[i] == values[j] )
                {
                    return false;
                }
            }
        }
        return true;
    }
}

template
<
    typename E,
    std::size_t Index,
    typename Sender,
    typename Selection,
    typename Key,
    typename In
>
auto choose
(
    Sender          &sender,
    const Selection &selection,
    Key             key,
    In              &&input
)
{
    using Result = decltype( childResult< E >( sender, 0, selection.otherwise, std::forward< In >( input ) ) );
    if constexpr( Index == std::tuple_size_v< decltype( selection.cases ) > )
    {
        return childResult< E >( sender, 0, selection.otherwise, std::forward< In >( input ) );
    }
    else
    {
        const auto &entry = std::get< Index >( selection.cases );
        using Actual      = decltype( childResult< E >( sender, Index + 1, entry.child, std::forward< In >( input ) ) );
        static_assert( std::same_as< Result, Actual >, "cqrs workflow: switch arm output types must match" );
        if( key == entry.value )
        {
            return childResult< E >( sender, Index + 1, entry.child, std::forward< In >( input ) );
        }
        return choose< E, Index + 1 >( sender, selection, key, std::forward< In >( input ) );
    }
}

template
<
    typename E,
    typename Sender,
    Expression Node,
    typename In
>
auto evaluateBody
(
    Sender     &sender,
    const Node &node,
    In         &&input
)
{
    if constexpr( Node::kind == Kind::invoke )
    {
        using Request = typename Node::request_type;
        using Mapped  = std::remove_cvref_t< std::invoke_result_t< decltype( node.mapper ), In > >;
        static_assert( std::same_as< Mapped, Request >, "cqrs workflow: invoke mapper must produce the exact request" );
        static_assert
        (
            requires {
                { sender.send( std::declval< Request >() ) } -> std::same_as< typename Request::result_type >;
            },
            "cqrs workflow: invoke must return the exact request result"
        );
        using Result   = typename Request::result_type;
        using Boundary = typename Node::error_boundary;
        Request mapped = std::invoke( node.mapper, std::forward< In >( input ) );
        if constexpr( tracedContext< Sender > )
        {
            sender.stage = TraceStage::dispatch;
        }
        if constexpr( std::same_as< Boundary, void > && !std::is_void_v< typename Result::value_type > )
        {
            static_assert
            (
                OwnedPort< typename Result::value_type >,
                "cqrs workflow: dataflow values must own their output"
            );
            static_assert
            (
                std::same_as< E, typename Result::error_type >,
                "cqrs workflow: error type mismatch; use an explicit conversion"
            );
            return sender.send( std::move( mapped ) );
        }
        else
        {
            auto child = sender.send( std::move( mapped ) );
            if constexpr( tracedContext< Sender > )
            {
                sender.stage = TraceStage::conversion;
            }
            auto projected = projectInvocationResult< E, Boundary >( std::move( child ) );
            if constexpr( tracedContext< Sender > )
            {
                sender.stage = TraceStage::dispatch;
            }
            return projected;
        }
    }
    else if constexpr( Node::kind == Kind::transform )
    {
        return normalizedCall< E >( node.callable, std::forward< In >( input ) );
    }
    else if constexpr( Node::kind == Kind::sequence )
    {
        return sequential< E, 0 >( sender, node.children, std::forward< In >( input ) );
    }
    else if constexpr( Node::kind == Kind::parallel )
    {
        constexpr auto count = std::tuple_size_v< decltype( node.children ) >;
        using Values =
            decltype( parallelOutput< E >( sender, node.children, input, std::make_index_sequence< count >{} ) );
        return serialFanIn< E, std::expected< Values, E >, 0 >( sender, node.children, input );
    }
    else if constexpr( Node::kind == Kind::branch )
    {
        static_assert
        (
            std::same_as< std::invoke_result_t< decltype( node.predicate ), const std::remove_cvref_t< In > & >, bool >,
            "cqrs workflow: a branch predicate must return bool exactly"
        );
        using A = decltype( childResult< E >( sender, 0, node.whenTrue, std::forward< In >( input ) ) );
        using B = decltype( childResult< E >( sender, 1, node.whenFalse, std::forward< In >( input ) ) );
        static_assert( std::same_as< A, B >, "cqrs workflow: branch output types must match" );
        if( std::invoke( node.predicate, std::as_const( input ) ) )
        {
            skipChild
            (
                sender,
                1,
                decltype( node.whenFalse )::kind
            );
            return childResult< E >( sender, 0, node.whenTrue, std::forward< In >( input ) );
        }
        skipChild
        (
            sender,
            0,
            decltype( node.whenTrue )::kind
        );
        return childResult< E >( sender, 1, node.whenFalse, std::forward< In >( input ) );
    }
    else if constexpr( Node::kind == Kind::retain )
    {
        auto result  = childResult< E >( sender, 0, node.child, std::as_const( input ) );
        using Value  = std::tuple< std::remove_cvref_t< In >, Output< decltype( result ) > >;
        using Result = std::expected< Value, E >;
        if( !result )
        {
            return Result( std::unexpected( std::move( result ).error() ) );
        }
        return Result
        (
            std::in_place,
            std::forward< In >( input ),
            *std::move( result )
        );
    }
    else if constexpr( Node::kind == Kind::filter )
    {
        using Value = std::remove_cvref_t< In >;
        static_assert
        (
            std::same_as< std::invoke_result_t< decltype( node.predicate ), const Value & >, bool >,
            "cqrs workflow: a filter predicate must return bool exactly"
        );
        using Result = std::expected< std::optional< Value >, E >;
        if( !std::invoke( node.predicate, std::as_const( input ) ) )
        {
            return Result( std::in_place );
        }
        return Result
        (
            std::in_place,
            std::in_place,
            std::forward< In >( input )
        );
    }
    else if constexpr( Node::kind == Kind::selection )
    {
        using Key = std::invoke_result_t< decltype( node.selector ), const std::remove_cvref_t< In > & >;
        static_assert
        (
            std::integral< Key > || std::is_enum_v< Key >,
            "cqrs workflow: switch key must be integral or enum"
        );
        static_assert
        (
            switchValid< Key >( static_cast< const decltype( node.cases ) * >( nullptr ) ),
            "cqrs workflow: invalid or duplicate switch case"
        );
        return choose< E, 0 >
        (
            sender,
            node,
            std::invoke( node.selector, std::as_const( input ) ),
            std::forward< In >( input )
        );
    }
    else if constexpr( Node::kind == Kind::foreach )
    {
        using Range = std::remove_cvref_t< In >;
        static_assert
        (
            std::ranges::sized_range< const Range >,
            "cqrs workflow: foreach needs a sized range to enforce its bound before work"
        );
        using Item       = std::ranges::range_reference_t< const Range >;
        using ItemResult = decltype( childResult< E >( sender, 0, node.child, std::declval< Item >() ) );
        using Values     = std::vector< Output< ItemResult > >;
        using Result     = std::expected< Values, E >;
        static_assert
        (
            std::same_as< std::invoke_result_t< decltype( node.boundError ), std::size_t, std::size_t >, E >,
            "cqrs workflow: foreach bound error must be explicit and typed"
        );
        const std::size_t count = std::ranges::size( std::as_const( input ) );
        if( count > Node::maximum )
        {
            return Result( std::unexpected( std::invoke( node.boundError, count, Node::maximum ) ) );
        }
        Values values;
        values.reserve( count );
        for( auto &&item : std::as_const( input ) )
        {
            auto result = childResult< E >
            (
                sender,
                0,
                node.child,
                std::forward< decltype( item ) >( item ),
                0,
                values.size() + 1
            );
            if( !result )
            {
                return Result( std::unexpected( std::move( result ).error() ) );
            }
            values.push_back( *std::move( result ) );
        }
        return Result( std::in_place, std::move( values ) );
    }
    else if constexpr( Node::kind == Kind::recovery )
    {
        using Input = std::remove_cvref_t< In >;
        static_assert
        (
            std::same_as< std::invoke_result_t< decltype( node.predicate ), const E & >, bool >,
            "cqrs workflow: recovery classifier must return bool exactly"
        );
        using RetryInput     = RecoveryInput< Input, E >;
        auto initial         = childResult< E >( sender, 0, node.child, std::as_const( input ) );
        using RecoveryResult = decltype( childResult< E >( sender, 1, node.recovery, std::declval< RetryInput >() ) );
        static_assert
        (
            std::same_as< decltype( initial ), RecoveryResult >,
            "cqrs workflow: recovery output type must match"
        );
        if( initial || !std::invoke( node.predicate, std::as_const( initial.error() ) ) )
        {
            skipChild
            (
                sender,
                1,
                std::remove_cvref_t< decltype( node.recovery ) >::kind
            );
            return initial;
        }
        return childResult< E >( sender, 1, node.recovery, RetryInput{ input, initial.error() } );
    }
    else if constexpr( Node::kind == Kind::finally )
    {
        static_assert
        (
            NoFailCleanup< decltype( node.cleanup ) >,
            "cqrs workflow: finally cleanup must be noexcept and return void exactly"
        );
        Terminal terminal = Terminal::exception;
        struct Guard
        {
            const decltype( node.cleanup ) &clean;
            const Terminal                 &terminal;
            ~Guard()
            {
                std::invoke( clean, terminal );
            }
        } guard{ node.cleanup, terminal };
        auto result = childResult< E >( sender, 0, node.child, std::forward< In >( input ) );
        terminal    = result ? Terminal::success : Terminal::businessFailure;
        return result;
    }
    else if constexpr( Node::kind == Kind::transaction )
    {
        auto body = [&]
        {
            return childResult< E >( sender, 0, node.child, std::forward< In >( input ) );
        };
        using Result = decltype( body() );
        if constexpr( requires {
                          { sender.transaction( body, node.nesting ) } -> std::same_as< Result >;
                      } )
        {
            return sender.transaction( body, node.nesting );
        }
        else
        {
            static_assert
            (
                requires {
                    { sender.transaction( body ) } -> std::same_as< Result >;
                },
                "cqrs workflow: transaction requires an explicit typed affinity capability"
            );
            if( node.nesting != Nesting::forbid )
            {
                throw std::invalid_argument( "cqrs workflow: session did not opt into nesting" );
            }
            return sender.transaction( body );
        }
    }
    else if constexpr( Node::kind == Kind::retry )
    {
        using Input = std::remove_cvref_t< In >;
        static_assert
        (
            std::copy_constructible< Input >,
            "cqrs workflow: retry requires an independently replayable input"
        );
        if constexpr( Node::transactionalReplay )
        {
            static_assert
            (
                requires( const Sender &session ) {
                    requires Sender::safeTransactionalWorkflowRetry;
                    { session.workflowEffect() } noexcept -> std::same_as< TraceEffect >;
                },
                "cqrs workflow: transaction replay requires explicit rollback confirmation"
            );
            static_assert
            (
                transactionRetryBodyIsSafe< decltype( node.child.child ) >,
                "cqrs workflow: transaction replay forbids nested ownership, retry or an unsafe request"
            );
            validateTransactionalReplay( node.maximum, node.child.nesting );
        }
        else
        {
            static_assert
            (
                requires { requires Sender::safeWorkflowRetry; },
                "cqrs workflow: retry needs an explicit replay-safety capability"
            );
            static_assert
            (
                retryBodyIsReadOnly< std::remove_cvref_t< decltype( node.child ) > >,
                "cqrs workflow: nested retry or potentially effectful retry body"
            );
            validateRetryBudget( node.maximum );
        }
        for( unsigned attempt = 1;; ++attempt )
        {
            auto result = childResult< E >( sender, 0, node.child, Input( input ), attempt );
            if( result || attempt >= node.maximum )
            {
                return result;
            }
            if constexpr( Node::transactionalReplay )
            {
                if
                (
                    sender.workflowEffect() != TraceEffect::rolledBack ||
                    transactionReplayDecision( node.transient, std::as_const( result.error() ) ) !=
                        cqrs::RetryDecision::transient
                )
                {
                    return result;
                }
            }
            else if
            (
                retryDecision( node.transient, std::as_const( result.error() ) ) != cqrs::RetryDecision::transient
            )
            {
                return result;
            }
        }
    }
    else if constexpr( Node::kind == Kind::graph )
    {
        return dagStep< E, 0 >( sender, node, std::as_const( input ), std::tuple{} );
    }
    else if constexpr( Node::kind == Kind::subgraph )
    {
        return childResult< E >( sender, 0, node.child, std::forward< In >( input ) );
    }
    else
    {
        static_assert( false, "cqrs workflow: unsupported synchronous node" );
    }
}

template
<
    typename E,
    typename Sender,
    Expression Node,
    typename In
>
auto evaluate
(
    Sender     &sender,
    const Node &node,
    In         &&input
)
{
    if constexpr( tracedContext< Sender > )
    {
        sender.stage     = traceStageFor( Node::kind );
        const auto start = TraceLog::Clock::now();
        sender.emit
        (
            Node::kind,
            TraceState::entered,
            start
        );
        try
        {
            auto result = evaluateBody< E >( sender, node, std::forward< In >( input ) );
            if( result )
            {
                sender.emit
                (
                    Node::kind,
                    TraceState::completed,
                    start
                );
            }
            else
            {
                sender.emit
                (
                    Node::kind,
                    TraceState::rejected,
                    start,
                    sender.project( result.error() )
                );
            }
            return result;
        }
        catch( ... )
        {
            sender.emit
            (
                Node::kind,
                TraceState::exception,
                start
            );
            throw;
        }
    }
    else
    {
        return evaluateBody< E >( sender, node, std::forward< In >( input ) );
    }
}

}

export namespace cqrs::workflow
{

/// Synchronous execution with explicit dataflow, typed errors, and deterministic serial fan-in.
template
<
    typename E,
    typename Sender,
    Expression Node,
    typename In
>
auto run
(
    Sender     &sender,
    const Node &node,
    In         &&input
)
{
    (void)validatePlan< Node >();
    return detail::evaluate< E >( sender, node, std::forward< In >( input ) );
}

template
<
    typename E,
    typename Sender,
    Expression Node,
    typename In
>
auto runTraced
(
    Sender     &sender,
    const Node &node,
    In        &&input,
    TraceLog   &log,
    TracePath   path    = {},
    std::size_t attempt = 0
)
{
    detail::TraceContext< Sender > operation{ sender, log, path, attempt };
    return run< E >( operation, node, std::forward< In >( input ) );
}

}
