module;
#include <array>
#include <concepts>
#include <expected>
#include <functional>
#include <memory>
#include <meta>
#include <exception>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <vector>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <exec/repeat_until.hpp>
#include <exec/unless_stop_requested.hpp>
#include <exec/variant_sender.hpp>
#include <stdexec/execution.hpp>

export module cqrs.workflow.execution;
import cqrs;
import cqrs.execution;
import cqrs.workflow;
export import :trace;
export import :parallel_effects;
export import :effect_fence;
export import :transaction_replay;

namespace cqrs::workflow::async_detail
{

namespace sx = ::stdexec;

template< typename Child >
using CompletionTuple =
    std::variant_alternative_t< 0, sx::value_types_of_t< Child, sx::env<>, std::tuple, std::variant > >;
template< typename Child >
using Awaited = std::remove_cvref_t< std::tuple_element_t< 0, CompletionTuple< Child > > >;
template< typename Child >
using Output = typename Awaited< Child >::value_type;

template
<
    typename Error,
    typename Mediator,
    Expression Node,
    typename In,
    typename Scheduler,
    typename Trace
>
auto compose
(
    Mediator        &mediator,
    const Node      &node,
    In              &&input,
    const Scheduler &scheduler,
    Trace           trace
);

template
<
    typename Error,
    typename Mediator,
    Expression Node,
    typename In,
    typename Scheduler,
    typename Trace
>
auto composeBody
(
    Mediator        &mediator,
    const Node      &node,
    In              &&input,
    const Scheduler &scheduler,
    Trace           trace
);

template< typename Child, typename Next >
auto andThen
(
    Child child,
    Next  next
)
{
    return sx::let_value
    (
        std::move( child ),
        [next = std::move( next )]( auto &result )
        {
            using Success = std::invoke_result_t< const Next &, decltype( *std::move( result ) ) >;
            using Result  = Awaited< Success >;
            using Failure = decltype( sx::just( std::declval< Result >() ) );
            if constexpr( std::same_as< Success, Failure > )
            {
                if( !result )
                {
                    return sx::just( Result( std::unexpected( std::move( result ).error() ) ) );
                }
                return std::invoke( next, *std::move( result ) );
            }
            else
            {
                using Choice = exec::variant_sender< Failure, Success >;
                if( !result )
                {
                    return Choice( sx::just( Result( std::unexpected( std::move( result ).error() ) ) ) );
                }
                return Choice( std::invoke( next, *std::move( result ) ) );
            }
        }
    );
}

template< typename Match, typename Selected >
auto chooseSender
(
    bool     selectMatch,
    Match    matched,
    Selected other
)
{
    using Yes = std::invoke_result_t< Match & >;
    using No  = std::invoke_result_t< Selected & >;
    static_assert( std::same_as< Awaited< Yes >, Awaited< No > >, "cqrs workflow: async arm output types must match" );
    if constexpr( std::same_as< Yes, No > )
    {
        return selectMatch ? std::invoke( matched ) : std::invoke( other );
    }
    else
    {
        using Choice = exec::variant_sender< Yes, No >;
        if( selectMatch )
        {
            return Choice( std::invoke( matched ) );
        }
        return Choice( std::invoke( other ) );
    }
}

template
<
    typename Error,
    std::size_t Index,
    typename Mediator,
    typename Group,
    typename In,
    typename Scheduler,
    typename Trace
>
auto sequence
(
    Mediator        &mediator,
    const Group     &group,
    In              &&input,
    const Scheduler &scheduler,
    Trace           trace
)
{
    auto child = compose< Error >
    (
        mediator,
        std::get< Index >( group.children ),
        std::forward< In >( input ),
        scheduler,
        trace.child( Index )
    );
    if constexpr( Index + 1 == std::tuple_size_v< decltype( group.children ) > )
    {
        return child;
    }
    else
    {
        return andThen
        (
            std::move( child ),
            [
                &mediator,
                &group,
                &scheduler,
                trace
            ]( auto &&value )
            {
                return sequence< Error, Index + 1 >
                (
                    mediator,
                    group,
                    std::forward< decltype( value ) >( value ),
                    scheduler,
                    trace
                );
            }
        );
    }
}

template< typename Error >
inline constexpr auto collectFanIn = []( auto... results )
{
    using Values = std::tuple< typename decltype( results )::value_type... >;
    using Result = std::expected< Values, Error >;
    std::optional< Error > first;
    ( (void)( !results && !first ? ( first.emplace( std::move( results ).error() ), true ) : false ), ... );
    if( first )
    {
        return Result( std::unexpected( std::move( *first ) ) );
    }
    return Result( std::in_place, *std::move( results )... );
};

template
<
    typename Error,
    typename Mediator,
    typename Group,
    typename In,
    typename Scheduler,
    typename Trace,
    std::size_t... Indices
>
auto parallel
(
    Mediator        &mediator,
    const Group     &group,
    const In        &input,
    const Scheduler &scheduler,
    Trace            trace,
    std::index_sequence< Indices... >
)
{
    static_assert
    (
        requires { requires Mediator::parallelWorkflow; },
        "cqrs workflow: parallel workflow needs explicit isolated scheduling and bindings"
    );
    checkParallelResources
    (
        std::as_const( mediator ),
        group.children,
        std::index_sequence< Indices... >{}
    );
    return sx::when_all
    (
        compose< Error >
               (
                   mediator,
                   std::get< Indices >( group.children ),
                   input,
                   scheduler,
                   trace.child( Indices )
               )...
    ) |
           sx::then( collectFanIn< Error > );
}

template
<
    typename G,
    auto Ranks,
    typename Slots,
    typename In
>
decltype( auto ) namedPort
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
    auto Ranks,
    typename Slots,
    typename In,
    typename Key
>
decltype( auto ) namedPort
(
    const Slots &slots,
    const In &,
    From< Key >
)
{
    constexpr auto index = graphPortIndex< G, Key >();
    return std::as_const( std::get< Ranks[index] >( slots ) );
}

template
<
    typename G,
    auto Ranks,
    typename Slots,
    typename In,
    typename... Keys
>
    requires( sizeof...( Keys ) > 1 )
auto namedPort
(
    const Slots &slots,
    const In &input,
    From< Keys... >
)
{
    return std::forward_as_tuple( namedPort< G, Ranks >( slots, input, From< Keys >{} )... );
}

template
<
    typename Error,
    std::size_t Index,
    auto        Ranks,
    typename Mediator,
    typename G,
    typename In,
    typename Slots,
    typename Scheduler,
    typename Trace
>
auto composeDagNode
(
    Mediator        &mediator,
    const G         &graph,
    const In        &input,
    const Slots     &slots,
    const Scheduler &scheduler,
    Trace           trace
)
{
    using Node             = std::tuple_element_t< Index, typename G::node_tuple >;
    decltype( auto ) port  = namedPort< G, Ranks >( slots, input, typename Node::dependencies{} );
    auto             store = [&]
    {
        if constexpr( std::is_lvalue_reference_v< decltype( port ) > )
        {
            return sx::just( std::cref( port ) );
        }
        else
        {
            return sx::just( std::move( port ) );
        }
    };
    return sx::let_value
    (
        store(),
        [
            &mediator,
            &graph,
            &scheduler,
            trace
        ]( auto &item )
        {
            if constexpr( requires { item.get(); } )
            {
                return compose< Error >
                (
                    mediator,
                    std::get< Index >( graph.nodes ).expression,
                    item.get(),
                    scheduler,
                    trace.child( Index )
                );
            }
            else
            {
                return compose< Error >
                (
                    mediator,
                    std::get< Index >( graph.nodes ).expression,
                    std::as_const( item ),
                    scheduler,
                    trace.child( Index )
                );
            }
        }
    );
}

template
<
    typename Error,
    std::size_t Rank,
    typename Mediator,
    typename G,
    typename In,
    typename Slots,
    typename Scheduler,
    typename Trace
>
auto runDag
(
    Mediator        &mediator,
    const G         &graph,
    const In        &input,
    Slots           slots,
    const Scheduler &scheduler,
    Trace           trace
)
{
    constexpr auto plan  = graphPlan< G >();
    constexpr auto index = plan.order[Rank];
    auto           ready = composeDagNode< Error, index, plan.rank >( mediator, graph, input, slots, scheduler, trace );
    if constexpr( Rank + 1 == plan.count )
    {
        static_assert( index == plan.output, "cqrs workflow: all active outputs must converge" );
        return ready;
    }
    else
    {
        return andThen
        (
            std::move( ready ),
            [
                &mediator,
                &graph,
                &input,
                slots,
                &scheduler,
                trace
            ]( auto &&value )
            {
                return runDag< Error, Rank + 1 >
                (
                    mediator,
                    graph,
                    input,
                    std::tuple_cat( slots, std::tie( value ) ),
                    scheduler,
                    trace
                );
            }
        );
    }
}

template< std::size_t Count >
struct DagBatches
{
    std::array< std::size_t, Count > order{};
    std::array< std::size_t, Count > rank{};
    std::array< std::size_t, Count > widths{};
};

template< typename G, std::size_t Limit >
consteval auto boundedDagPlan()
{
    static_assert( Limit >= 2 && Limit <= 16, "cqrs workflow: parallel named DAG limit must be 2..16" );
    constexpr auto                        plan = graphPlan< G >();
    DagBatches< plan.count >              result;
    std::array< std::size_t, plan.count > pending{};
    std::array< bool, plan.count >        admitted{};
    for( std::size_t node = 0; node < plan.count; ++node )
    {
        for( const bool predecessor : plan.dependencies[node] )
        {
            pending[node] += predecessor;
        }
    }
    for( std::size_t offset = 0; offset < plan.count; )
    {
        const auto  limit = Limit >= 2 && Limit <= 16 ? Limit : std::size_t{ 2 };
        std::size_t width = 0;
        for( std::size_t node = 0; node < plan.count && width < limit; ++node )
        {
            if( !admitted[node] && pending[node] == 0 )
            {
                admitted[node]               = true;
                result.order[offset + width] = node;
                result.rank[node]            = offset + width;
                ++width;
            }
        }
        // graphPlan has already proved connectivity and absence of cycles.
        if( width == 0 )
        {
            throw std::logic_error( "cqrs workflow: invalid named DAG batch plan" );
        }
        result.widths[offset] = width;
        for( std::size_t item = 0; item < width; ++item )
        {
            const auto settled = result.order[offset + item];
            for( std::size_t node = 0; node < plan.count; ++node )
            {
                pending[node] -= plan.dependencies[node][settled];
            }
        }
        offset += width;
    }
    return result;
}

template
<
    auto Order,
    std::size_t Offset,
    std::size_t... Indices
>
consteval auto dagBatchIndices( std::index_sequence< Indices... > )
{
    return std::index_sequence< Order[Offset + Indices]... >{};
}

template
<
    typename Error,
    auto Ranks,
    typename Mediator,
    typename G,
    typename In,
    typename Slots,
    typename Scheduler,
    typename Trace,
    std::size_t... Indices
>
auto composeDagBatch
(
    Mediator                          &mediator,
    const G                           &graph,
    const In                          &input,
    const Slots                       &slots,
    const Scheduler                   &scheduler,
    Trace                             trace,
    std::index_sequence< Indices... > indices
)
{
    const auto expressions = std::apply
    (
        []( const auto &...named )
        {
            return std::tie( named.expression... );
        },
        graph.nodes
    );
    checkParallelResources
    (
        std::as_const( mediator ),
        expressions,
        indices
    );
    return sx::when_all
    (
        composeDagNode< Error, Indices, Ranks >( mediator, graph, input, slots, scheduler, trace )...
    ) |
           sx::then( collectFanIn< Error > );
}

template
<
    typename Error,
    std::size_t Offset,
    std::size_t Limit,
    typename Mediator,
    typename G,
    typename In,
    typename Slots,
    typename Scheduler,
    typename Trace
>
auto runBoundedDag
(
    Mediator        &mediator,
    const G         &graph,
    const In        &input,
    Slots           slots,
    const Scheduler &scheduler,
    Trace           trace
)
{
    static_assert
    (
        requires { requires Mediator::parallelWorkflow; },
        "cqrs workflow: parallel workflow needs explicit isolated scheduling and bindings"
    );
    constexpr auto plan    = boundedDagPlan< G, Limit >();
    constexpr auto width   = plan.widths[Offset];
    constexpr auto indices = dagBatchIndices< plan.order, Offset >( std::make_index_sequence< width >{} );
    if constexpr( Offset + width == graphPlan< G >().count )
    {
        constexpr auto index = plan.order[Offset];
        static_assert( width == 1 && index == graphPlan< G >().output );
        const auto &output = std::get< index >( graph.nodes ).expression;
        (void)branchResources< index >( std::as_const( mediator ), output );
        return composeDagNode< Error, index, plan.rank >( mediator, graph, input, slots, scheduler, trace );
    }
    else
    {
        return andThen
        (
            composeDagBatch< Error, plan.rank >( mediator, graph, input, slots, scheduler, trace, indices ),
            [
                &mediator,
                &graph,
                &input,
                slots,
                &scheduler,
                trace
            ]( auto &&values )
            {
                auto nextSlots = std::apply
                (
                    [&slots]( auto &...items )
                    {
                        return std::tuple_cat( slots, std::tie( items... ) );
                    },
                    values
                );
                return runBoundedDag< Error, Offset + width, Limit >
                (
                    mediator,
                    graph,
                    input,
                    nextSlots,
                    scheduler,
                    trace
                );
            }
        );
    }
}

template< typename Key, typename... Cases >
consteval bool switchKeysValid( const std::tuple< Cases... > * )
{
    if constexpr( !( std::same_as< Key, std::remove_cv_t< decltype( Cases::value ) > > && ... ) )
    {
        return false;
    }
    else
    {
        Key keys[]{ Cases::value..., Key{} };
        for( std::size_t a = 0; a < sizeof...( Cases ); ++a )
        {
            for( std::size_t b = a + 1; b < sizeof...( Cases ); ++b )
            {
                if( keys[a] == keys[b] )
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
    typename Error,
    std::size_t Index,
    typename Mediator,
    typename Node,
    typename In,
    typename Key,
    typename Scheduler,
    typename Trace
>
auto selectCase
(
    Mediator        &mediator,
    const Node      &node,
    In              &&input,
    Key             key,
    const Scheduler &scheduler,
    Trace           trace
)
{
    if constexpr( Index == std::tuple_size_v< decltype( node.cases ) > )
    {
        return compose< Error >( mediator, node.otherwise, std::forward< In >( input ), scheduler, trace.child( 0 ) );
    }
    else
    {
        const auto &entry = std::get< Index >( node.cases );
        return chooseSender
        (
            key == entry.value,
            [&]
            {
                return compose< Error >
                (
                    mediator,
                    entry.child,
                    std::forward< In >( input ),
                    scheduler,
                    trace.child( Index + 1 )
                );
            },
            [&]
            {
                return selectCase< Error, Index + 1 >
                (
                    mediator,
                    node,
                    std::forward< In >( input ),
                    key,
                    scheduler,
                    trace
                );
            }
        );
    }
}

template
<
    typename Node,
    typename Key,
    typename Trace,
    std::size_t... I
>
void skipOtherCases
(
    const Node &node,
    Key key,
    Trace trace,
    std::index_sequence< I... >
)
{
    const bool match = ( ( key == std::get< I >( node.cases ).value ) || ... );
    if( match )
    {
        trace.child( 0 ).skip( NodeKind< decltype( node.otherwise ) > );
    }
    ( ( key != std::get< I >( node.cases ).value
              ? trace.child( I + 1 ).skip( NodeKind< decltype( std::get< I >( node.cases ).child ) > )
              : void() ),
        ... );
}

template< typename Value, typename Result >
struct[[= cqrs::Query{}]]
RetryPacket
{
    using result_type = Result;
    Value       value;
    std::size_t attempt{};
};

template
<
    typename Error,
    typename Mediator,
    typename Node,
    typename Iterator,
    typename Scheduler,
    typename Trace
>
auto composeElement
(
    Mediator        &mediator,
    const Node      &node,
    Iterator        &at,
    const Scheduler &scheduler,
    Trace           trace
)
{
    using Item = decltype( *at );
    if constexpr( std::is_reference_v< Item > )
    {
        return compose< Error >( mediator, node, *at, scheduler, trace );
    }
    else
    {
        // Keep the value (including a value proxy) alive until the child completes.
        return sx::let_value
        (
            sx::just( *at ),
            [
                &mediator,
                &node,
                &scheduler,
                trace
            ]( auto &item )
            {
                return compose< Error >( mediator, node, static_cast< Item && >( item ), scheduler, trace );
            }
        );
    }
}

template
<
    typename Error,
    typename Mediator,
    typename Node,
    typename Range,
    typename Scheduler,
    typename Trace
>
auto collection
(
    Mediator        &mediator,
    const Node      &node,
    const Range     &values,
    const Scheduler &scheduler,
    Trace           trace
)
{
    static_assert( std::ranges::sized_range< const Range >, "cqrs workflow: async foreach needs a preflightable size" );
    using Iter   = std::ranges::iterator_t< const Range >;
    using Tail   = std::ranges::sentinel_t< const Range >;
    using Child  = decltype( composeElement< Error >
    (
        mediator,
        node.child,
        std::declval< Iter & >(),
        scheduler,
        trace.child( 0 )
    ) );
    using Values = std::vector< Output< Child > >;
    using Result = std::expected< Values, Error >;
    using Check  = std::invoke_result_t< decltype( node.boundError ), std::size_t, std::size_t >;
    static_assert( std::same_as< Check, Error > );

    struct Collection
    {
        Iter                   at;
        Tail                   end;
        Values                 accumulated;
        std::optional< Error > failed;
    };
    return sx::let_value
    (
        sx::just(),
        [
            &mediator,
            &node,
            &values,
            &scheduler,
            trace
        ]
        {
            const auto count = static_cast< std::size_t >( std::ranges::size( values ) );
            return chooseSender
            (
                count > Node::maximum,
                [&]
                {
                    return sx::just
                    (
                        Result( std::unexpected( std::invoke( node.boundError, count, Node::maximum ) ) )
                    );
                },
                [&]
                {
                    return sx::let_value
                    (
                        sx::just( Collection{ std::ranges::begin( values ), std::ranges::end( values ), {}, {} } ),
                        [
                            &mediator,
                            &node,
                            &scheduler,
                            trace
                        ]( Collection &state )
                        {
                            auto iteration = exec::unless_stop_requested
                            (
                                sx::let_value
                                (
                                    sx::just(),
                                    [
                                        &mediator,
                                        &node,
                                        &scheduler,
                                        &state,
                                        trace
                                    ]
                                    {
                                        return chooseSender
                                        (
                                            state.at == state.end,
                                            []
                                            {
                                                return sx::just( true );
                                            },
                                            [&]
                                            {
                                                return composeElement< Error >
                                                (
                                                    mediator,
                                                    node.child,
                                                    state.at,
                                                    scheduler,
                                                    trace.child( 0 ).atIteration( state.accumulated.size() + 1 )
                                                ) |
                                                       sx::then
                                                       (
                                                           [&state]( auto result )
                                                           {
                                                               if( !result )
                                                               {
                                                                   state.failed.emplace( std::move( result ).error() );
                                                                   return true;
                                                               }
                                                               state.accumulated.push_back( *std::move( result ) );
                                                               ++state.at;
                                                               return state.at == state.end;
                                                           }
                                                       );
                                            }
                                        );
                                    }
                                )
                            );
                            return exec::repeat_until( std::move( iteration ) ) |
                                   sx::then
                                   (
                                       [&state]() -> Result
                                       {
                                           if( state.failed )
                                           {
                                               return std::unexpected( std::move( *state.failed ) );
                                           }
                                           return std::move( state.accumulated );
                                       }
                                   );
                        }
                    );
                }
            );
        }
    );
}

template
<
    typename Error,
    typename Mediator,
    Expression Node,
    typename In,
    typename Scheduler,
    typename Trace
>
auto composeBody
(
    Mediator        &mediator,
    const Node      &node,
    In              &&input,
    const Scheduler &scheduler,
    Trace           trace
)
{
    if constexpr( Node::kind == Kind::invoke )
    {
        using Request = typename Node::request_type;
        using Result  = typename Request::result_type;
        static_assert
        (
            OwnedPort< typename Result::value_type >,
            "cqrs workflow: dataflow values must own their output"
        );
        using Boundary = typename Node::error_boundary;
        static_assert
        (
            !std::same_as< Boundary, void > || std::same_as< typename Result::error_type, Error >,
            "cqrs workflow: error type mismatch; use an explicit conversion"
        );
        return sx::let_value
        (
            sx::just(),
            [
                &mediator,
                &node,
                &input,
                &scheduler,
                trace
            ]
            {
                using Mapped = std::remove_cvref_t< std::invoke_result_t< decltype( node.mapper ), In > >;
                static_assert
                (
                    std::same_as< Mapped, Request >,
                    "cqrs workflow: invoke mapper must produce the exact request"
                );
                Request mapped = std::invoke( node.mapper, std::forward< In >( input ) );
                if constexpr( Trace::enabled )
                {
                    trace.mark( TraceStage::dispatch );
                }
                auto child = mediator.sendAsync( std::move( mapped ), scheduler );
                static_assert
                (
                    cqrs::execution::SenderOf< decltype( child ), Result >,
                    "cqrs workflow: invoke must send the exact request result and supported terminal channels"
                );
                if constexpr( !std::same_as< Boundary, void > || std::is_void_v< typename Result::value_type > )
                {
                    return std::move( child ) |
                           sx::then
                           (
                               [trace]( Result value )
                               {
                                   if constexpr( Trace::enabled )
                                   {
                                       trace.mark( TraceStage::conversion );
                                   }
                                   auto out = projectInvocationResult< Error, Boundary >( std::move( value ) );
                                   if constexpr( Trace::enabled )
                                   {
                                       trace.mark( TraceStage::dispatch );
                                   }
                                   return out;
                               }
                           );
                }
                else
                {
                    return child;
                }
            }
        );
    }
    else if constexpr( Node::kind == Kind::sequence )
    {
        return sequence< Error, 0 >( mediator, node, std::forward< In >( input ), scheduler, trace );
    }
    else if constexpr( Node::kind == Kind::parallel )
    {
        return parallel< Error >
        (
            mediator,
            node,
            std::as_const( input ),
            scheduler,
            trace,
            std::make_index_sequence< std::tuple_size_v< decltype( node.children ) > >{}
        );
    }
    else if constexpr( Node::kind == Kind::branch )
    {
        return sx::let_value
        (
            sx::just(),
            [
                &mediator,
                &node,
                &input,
                &scheduler,
                trace
            ]
            {
                using Yes = decltype( compose< Error >
                (
                    mediator,
                    node.whenTrue,
                    std::forward< In >( input ),
                    scheduler,
                    trace.child( 0 )
                ) );
                using No  = decltype( compose< Error >
                (
                    mediator,
                    node.whenFalse,
                    std::forward< In >( input ),
                    scheduler,
                    trace.child( 1 )
                ) );
                static_assert
                (
                    std::same_as< Awaited< Yes >, Awaited< No > >,
                    "cqrs workflow: async branch output types must match"
                );
                const bool yes = std::invoke( node.predicate, std::as_const( input ) );
                if( yes )
                {
                    trace.child( 1 ).skip( NodeKind< decltype( node.whenFalse ) > );
                }
                else
                {
                    trace.child( 0 ).skip( NodeKind< decltype( node.whenTrue ) > );
                }
                if constexpr( std::same_as< Yes, No > )
                {
                    return yes ? compose< Error >
                    (
                        mediator,
                        node.whenTrue,
                        std::forward< In >( input ),
                        scheduler,
                        trace.child( 0 )
                    )
                               : compose< Error >
                               (
                                   mediator,
                                   node.whenFalse,
                                   std::forward< In >( input ),
                                   scheduler,
                                   trace.child( 1 )
                               );
                }
                else
                {
                    using Choice = exec::variant_sender< Yes, No >;
                    if( yes )
                    {
                        return Choice
                        (
                            compose< Error >
                            (
                                mediator,
                                node.whenTrue,
                                std::forward< In >( input ),
                                scheduler,
                                trace.child( 0 )
                            )
                        );
                    }
                    return Choice
                    (
                        compose< Error >
                        (
                            mediator,
                            node.whenFalse,
                            std::forward< In >( input ),
                            scheduler,
                            trace.child( 1 )
                        )
                    );
                }
            }
        );
    }
    else if constexpr( Node::kind == Kind::selection )
    {
        using Key = std::invoke_result_t< decltype( node.selector ), const std::remove_cvref_t< In > & >;
        static_assert( std::integral< Key > || std::is_enum_v< Key > );
        static_assert
        (
            switchKeysValid< Key >( static_cast< const decltype( node.cases ) * >( nullptr ) ),
            "cqrs workflow: invalid or duplicate switch case"
        );
        return sx::let_value
        (
            sx::just(),
            [
                &mediator,
                &node,
                &input,
                &scheduler,
                trace
            ]
            {
                const auto key = std::invoke( node.selector, std::as_const( input ) );
                if constexpr( Trace::enabled )
                {
                    skipOtherCases
                    (
                        node,
                        key,
                        trace,
                        std::make_index_sequence< std::tuple_size_v< decltype( node.cases ) > >{}
                    );
                }
                return selectCase< Error, 0 >( mediator, node, std::forward< In >( input ), key, scheduler, trace );
            }
        );
    }
    else if constexpr( Node::kind == Kind::foreach )
    {
        return collection< Error >( mediator, node, std::as_const( input ), scheduler, trace );
    }
    else if constexpr( Node::kind == Kind::recovery )
    {
        using Input    = std::remove_cvref_t< In >;
        using Recovery = RecoveryInput< Input, Error >;
        auto initial   = compose< Error >( mediator, node.child, std::as_const( input ), scheduler, trace.child( 0 ) );
        return sx::let_value
        (
            std::move( initial ),
            [
                &mediator,
                &node,
                &input,
                &scheduler,
                trace
            ]( auto &result )
            {
                static_assert
                (
                    std::same_as< std::invoke_result_t< decltype( node.predicate ), const Error & >, bool >
                );
                return chooseSender
                (
                    result || !std::invoke( node.predicate, std::as_const( result.error() ) ),
                    [&]
                    {
                        trace.child( 1 ).skip( NodeKind< decltype( node.recovery ) > );
                        return sx::just( std::move( result ) );
                    },
                    [&]
                    {
                        return sx::let_value
                        (
                            sx::just( Recovery{ input, result.error() } ),
                            [
                                &mediator,
                                &node,
                                &scheduler,
                                trace
                            ]( Recovery &args )
                            {
                                return compose< Error >
                                (
                                    mediator,
                                    node.recovery,
                                    std::move( args ),
                                    scheduler,
                                    trace.child( 1 )
                                );
                            }
                        );
                    }
                );
            }
        );
    }
    else if constexpr( Node::kind == Kind::retry )
    {
        if constexpr( Node::transactionalReplay )
        {
            return runAffineReplay< Error >( mediator, node, std::forward< In >( input ), scheduler, trace );
        }
        else
        {
            using Input = std::remove_cvref_t< In >;
            using Child = std::remove_cvref_t< decltype( node.child ) >;
            static_assert
            (
                retryBodyIsReadOnly< Child > && requires { requires Mediator::safeWorkflowRetry; },
                "cqrs workflow: nested retry or potentially effectful retry body"
            );
            validateRetryBudget( node.maximum );
            using Work   = decltype( compose< Error >
            (
                mediator,
                node.child,
                std::declval< Input && >(),
                scheduler,
                trace.child( 0 )
            ) );
            using Packet = RetryPacket< Input, Awaited< Work > >;
            return cqrs::execution::retrySafe
            (
                Packet{ Input( std::as_const( input ) ) },
                [
                    &mediator,
                    &node,
                    &scheduler,
                    attempt = std::size_t{},
                    trace
                ]( Packet packet ) mutable
                {
                    packet.attempt = ++attempt;
                    return sx::let_value
                    (
                        sx::just( std::move( packet ) ),
                        [
                            &mediator,
                            &node,
                            &scheduler,
                            trace
                        ]( Packet &owned )
                        {
                            return compose< Error >
                            (
                                mediator,
                                node.child,
                                std::move( owned.value ),
                                scheduler,
                                trace.child( 0 ).atAttempt( owned.attempt )
                            );
                        }
                    );
                },
                [&node]( const Error &error )
                {
                    return retryDecision( node.transient, error );
                },
                node.maximum
            );
        }
    }
    else if constexpr( Node::kind == Kind::transaction )
    {
        static_assert
        (
            requires { mediator.syncWorkflowSession(); },
            "cqrs workflow: suspending transaction forbidden; provide one owned affine synchronous session"
        );
        if constexpr( requires { mediator.syncWorkflowSession(); } )
        {
            static_assert
            (
                !std::is_reference_v< decltype( mediator.syncWorkflowSession() ) >,
                "cqrs workflow: asynchronous transaction session must be an owned value"
            );
        }
        auto body = sx::then
        (
            sx::just(),
            [
                &mediator,
                &node,
                &input,
                trace
            ]
            {
                auto session = mediator.syncWorkflowSession();
                if constexpr( Trace::enabled )
                {
                    return runTraced< Error >( session, node, std::forward< In >( input ), *trace.log, trace.path );
                }
                else
                {
                    return run< Error >( session, node, std::forward< In >( input ) );
                }
            }
        );
        return exec::unless_stop_requested
        (
            sx::starts_on( scheduler, exec::unless_stop_requested( std::move( body ) ) )
        );
    }
    else if constexpr( Node::kind == Kind::graph )
    {
        if constexpr( requires { Mediator::parallelNamedWorkflowLimit; } )
        {
            return runBoundedDag< Error, 0, Mediator::parallelNamedWorkflowLimit >
            (
                mediator,
                node,
                std::as_const( input ),
                std::tuple{},
                scheduler,
                trace
            );
        }
        else
        {
            return runDag< Error, 0 >( mediator, node, std::as_const( input ), std::tuple{}, scheduler, trace );
        }
    }
    else if constexpr( Node::kind == Kind::retain )
    {
        auto body = compose< Error >( mediator, node.child, std::as_const( input ), scheduler, trace.child( 0 ) );
        return std::move( body ) |
               sx::then
               (
                   [&input]( auto result )
                   {
                       using Value  = std::tuple< std::remove_cvref_t< In >, typename decltype( result )::value_type >;
                       using Result = std::expected< Value, Error >;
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
               );
    }
    else if constexpr( Node::kind == Kind::finally )
    {
        auto body = compose< Error >( mediator, node.child, std::forward< In >( input ), scheduler, trace.child( 0 ) );
        static_assert
        (
            NoFailCleanup< decltype( node.cleanup ) >,
            "cqrs workflow: async finally cleanup must be noexcept and return void exactly"
        );
        return cqrs::execution::observe
        (
            std::move( body ),
            [&node]
            (
                cqrs::execution::Completion completion,
                auto
            ) noexcept
            {
                using Completion = cqrs::execution::Completion;
                switch( completion )
                {
                case Completion::accepted:
                    std::invoke( node.cleanup, Terminal::success );
                    break;
                case Completion::rejected:
                    std::invoke( node.cleanup, Terminal::businessFailure );
                    break;
                case Completion::error:
                    std::invoke( node.cleanup, Terminal::exception );
                    break;
                case Completion::stopped:
                    std::invoke( node.cleanup, Terminal::stopped );
                    break;
                }
            }
        );
    }
    else if constexpr( Node::kind == Kind::subgraph )
    {
        return compose< Error >( mediator, node.child, std::forward< In >( input ), scheduler, trace.child( 0 ) );
    }
    else if constexpr( Node::kind == Kind::transform || Node::kind == Kind::filter )
    {
        return sx::then
        (
            sx::just(),
            [
                &mediator,
                &node,
                &input
            ]
            {
                return run< Error >( mediator, node, std::forward< In >( input ) );
            }
        );
    }
    else
    {
        static_assert( false, "cqrs workflow: async node not yet available" );
    }
}

template
<
    typename Error,
    typename Mediator,
    Expression Node,
    typename In,
    typename Scheduler,
    typename Trace
>
auto compose
(
    Mediator        &mediator,
    const Node      &node,
    In              &&input,
    const Scheduler &scheduler,
    Trace           trace
)
{
    if constexpr( !Trace::enabled || Node::kind == Kind::transaction )
    {
        return composeBody< Error >( mediator, node, std::forward< In >( input ), scheduler, trace );
    }
    else
    {
        return sx::let_value
        (
            sx::just( StageSlot{ traceStageFor( Node::kind ) } ),
            [
                &mediator,
                &node,
                &input,
                &scheduler,
                trace
            ]( StageSlot &stage )
            {
                auto cursor  = trace;
                cursor.stage = &stage;
                auto start   = TraceLog::Clock::now();
                cursor.emit
                (
                    Node::kind,
                    TraceState::entered,
                    start
                );
                return watch
                (
                    [&]
                    {
                        return composeBody< Error >( mediator, node, std::forward< In >( input ), scheduler, cursor );
                    },
                    mediator,
                    cursor,
                    Node::kind,
                    start
                );
            }
        );
    }
}

template
<
    typename Mediator,
    typename Node,
    typename In,
    typename Scheduler,
    typename Trace
>
struct Frame
{
    Mediator  mediator;
    Node      node;
    In        input;
    Scheduler scheduler;
    [[no_unique_address]]
    Trace trace;
};

}

namespace cqrs::workflow::async_detail
{

template
<
    typename Error,
    typename Mediator,
    Expression Node,
    typename In,
    async_detail::sx::scheduler Scheduler,
    typename Trace
>
auto runAsyncImpl
(
    Mediator  mediator,
    Node      node,
    In        input,
    Scheduler scheduler,
    Trace     trace
)
{
    static_assert( OwnedPort< In >, "cqrs workflow: asynchronous root input must own its data" );
    static_assert
    (
        async_detail::safeAsyncEffectFence< Node >(),
        "cqrs workflow: unsafe work after an effectful async boundary; enclose the work in one affine transaction"
    );
    (void)validatePlan< Node >();
    namespace sx = async_detail::sx;
    using Frame  = async_detail::Frame< Mediator, Node, In, Scheduler, Trace >;
    auto child   = sx::let_value
    (
        sx::just
        (
            Frame{ std::move( mediator ), std::move( node ), std::move( input ), scheduler, std::move( trace ) }
        ),
        []( Frame &frame )
        {
            return async_detail::compose< Error >
            (
                frame.mediator,
                frame.node,
                std::move( frame.input ),
                frame.scheduler,
                frame.trace
            );
        }
    );
    return exec::unless_stop_requested
    (
        sx::starts_on( std::move( scheduler ), exec::unless_stop_requested( std::move( child ) ) )
    );
}

}

export namespace cqrs::workflow
{

template
<
    typename Error,
    typename Mediator,
    Expression Node,
    typename In,
    async_detail::sx::scheduler Scheduler
>
auto runAsync
(
    Mediator  mediator,
    Node      node,
    In        input,
    Scheduler scheduler
)
{
    return async_detail::runAsyncImpl< Error >
    (
        std::move( mediator ),
        std::move( node ),
        std::move( input ),
        std::move( scheduler ),
        async_detail::NoTrace{}
    );
}

template
<
    typename Error,
    typename Mediator,
    Expression Node,
    typename In,
    async_detail::sx::scheduler Scheduler
>
auto runAsyncTraced
(
    Mediator                    mediator,
    Node                        node,
    In                          input,
    Scheduler                   scheduler,
    std::shared_ptr< TraceLog > trace
)
{
    if( !trace )
    {
        throw std::invalid_argument( "cqrs workflow: trace requires an owned sink" );
    }
    return async_detail::runAsyncImpl< Error >
    (
        std::move( mediator ),
        std::move( node ),
        std::move( input ),
        std::move( scheduler ),
        async_detail::TraceCursor{ std::move( trace ) }
    );
}

}

namespace cqrs::workflow::async_detail
{

struct RegisteredMode : cqrs::execution::registry::Mode
{
    static constexpr bool allowWorkflow = true;
    static constexpr bool asyncWorkflow = true;

    template< typename Registry >
    static consteval bool validatesGraphs()
    {
        return cqrs::workflow::registry::acyclic< Registry >();
    }

    template
    <
        typename Registry,
        std::meta::info Entity,
        typename Request
    >
    static consteval bool validatesWorkflow()
    {
        constexpr auto expression = [:Entity:]();
        using Graph               = std::remove_cvref_t< decltype( expression ) >;
        if constexpr( Expression< Graph > && !cqrs::RequestTraits< Request >::writes )
        {
            static_assert
            (
                !mayCommit< Graph >(),
                "cqrs workflow: a registered read request cannot hide a write or transaction"
            );
        }
        return Expression< Graph > && OwnedPort< Request >;
    }
};

template< typename Registry >
struct RegisteredCalls
{
    typename Registry::ContextType &context;

    template< typename Request, sx::scheduler Scheduler >
    auto sendAsync
    (
        Request   request,
        Scheduler scheduler
    ) const
    {
        return exec::unless_stop_requested
        (
            sx::starts_on
            (
                scheduler,
                exec::unless_stop_requested
                (
                    sx::let_value
                    (
                        sx::just( std::move( request ) ),
                        [context = std::ref( context ), scheduler]( Request &owned )
                        {
                            using Result = typename Request::result_type;
                            if constexpr( Registry::template workflow< Request >() )
                            {
                                constexpr auto entity = Registry::template handler< Request >();
                                return cqrs::execution::registry::wrap< Registry >
                                (
                                    context.get(),
                                    owned,
                                    [scheduler]
                                    (
                                        auto    &scope,
                                        Request &original
                                    )
                                    {
                                        static constexpr auto graph = [:entity:]();
                                        using Error                 = typename Result::error_type;
                                        auto child                  = runAsync< Error >
                                        (
                                            RegisteredCalls{ scope },
                                            graph,
                                            std::move( original ),
                                            scheduler
                                        );
                                        if constexpr( std::is_void_v< typename Result::value_type > )
                                        {
                                            return std::move( child ) |
                                                   sx::then
                                                   (
                                                       []( std::expected< Unit, Error > result ) -> Result
                                                       {
                                                           if( !result )
                                                           {
                                                               return std::unexpected( std::move( result ).error() );
                                                           }
                                                           return {};
                                                       }
                                                   );
                                        }
                                        else
                                        {
                                            return child;
                                        }
                                    }
                                );
                            }
                            else if constexpr( Registry::template native< Request >() )
                            {
                                return cqrs::execution::registry::wrap< Registry >
                                (
                                    context.get(),
                                    owned,
                                    []
                                    (
                                        auto    &scope,
                                        Request &input
                                    )
                                    {
                                        return Registry::callHandler( scope, input );
                                    }
                                );
                            }
                            else
                            {
                                return sx::just( Registry::sendSynchronous( context.get(), owned ) );
                            }
                        }
                    )
                )
            )
        );
    }
};

}

export namespace cqrs::workflow
{

/// One invocation owns one registry context. Child requests reuse its effective policies and context.
template< typename Configuration, typename Factory >
class AsyncMediator
{
    using Registry = cqrs::ConfiguredRegistry< Configuration, async_detail::RegisteredMode >;
    using Context  = typename Registry::ContextType;
    static_assert( std::same_as< std::invoke_result_t< Factory & >, Context > );
    static_assert( sizeof( Registry ) > 0 );

public:
    explicit AsyncMediator( Factory factory )
        : factory_( std::move( factory ) )
    {
    }

    template< typename Request, async_detail::sx::scheduler Scheduler >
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

    template< typename Request, async_detail::sx::scheduler Scheduler >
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

private:
    template< typename Request, typename Scheduler >
    static auto dispatch
    (
        Request   request,
        Scheduler scheduler,
        Factory   factory
    )
    {
        namespace sx = async_detail::sx;
        static_assert( Registry::template contains< Request >, "cqrs workflow: request outside registry" );
        auto work = sx::let_value
        (
            sx::just( std::move( factory ), std::move( request ) ),
            [scheduler]
            (
                Factory &make,
                Request &input
            )
            {
                return sx::let_value
                (
                    sx::just( std::unique_ptr< Context >( new Context( std::invoke( make ) ) ) ),
                    [&input, scheduler]( std::unique_ptr< Context > &context )
                    {
                        return async_detail::RegisteredCalls< Registry >{ *context }.sendAsync
                        (
                            std::move( input ),
                            scheduler
                        );
                    }
                );
            }
        );
        return exec::unless_stop_requested
        (
            sx::starts_on( std::move( scheduler ), exec::unless_stop_requested( std::move( work ) ) )
        );
    }

    [[no_unique_address]]
    Factory factory_;
};

template< typename Configuration, typename Factory >
auto makeAsyncMediator( Factory factory )
{
    return AsyncMediator< Configuration, Factory >( std::move( factory ) );
}

}
