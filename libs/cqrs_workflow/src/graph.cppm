module;
#include <array>
#include <concepts>
#include <cstddef>
#include <tuple>
#include <type_traits>
#include <utility>

export module cqrs.workflow:graph;
import :nodes;

export namespace cqrs::workflow
{

struct GraphInput
{
};

constexpr GraphInput input() noexcept
{
    return {};
}

template< typename... Keys >
struct From
{
};

template< typename... Keys >
    requires( sizeof...( Keys ) > 0 )
constexpr auto from() noexcept
{
    return From< Keys... >{};
}

template
<
    typename Key,
    typename Node,
    typename Ports
>
struct NamedNode
{
    using node_key     = Key;
    using dependencies = Ports;
    [[no_unique_address]]
    Node expression;
};

template
<
    typename Key,
    Expression Node,
    typename Ports
>
constexpr auto node
(
    Node expression,
    Ports
)
{
    return NamedNode< Key, Node, Ports >{ std::move( expression ) };
}

template< typename Key >
struct GraphOutput
{
    using key_type = Key;
};

template< typename Key >
constexpr auto output() noexcept
{
    return GraphOutput< Key >{};
}

template< typename Output, typename... Nodes >
struct Graph
{
    using workflow_node        = void;
    using output_key           = Output;
    using node_tuple           = std::tuple< Nodes... >;
    static constexpr Kind kind = Kind::graph;
    node_tuple            nodes;
};

namespace graph_detail
{
template< typename Tuple, std::size_t... Indices >
constexpr auto makeGraph
(
    Tuple &&args,
    std::index_sequence< Indices... >
)
{
    using Key = typename std::tuple_element_t< sizeof...( Indices ), std::remove_reference_t< Tuple > >::key_type;
    return Graph< Key, std::tuple_element_t< Indices, std::remove_reference_t< Tuple > >... >{
        { std::get< Indices >( std::forward< Tuple >( args ) )... }
    };
}
}

template< typename... Args >
    requires( sizeof...( Args ) >= 2 )
constexpr auto graph( Args... args )
{
    return graph_detail::makeGraph
    (
        std::tuple{ std::move( args )... },
        std::make_index_sequence< sizeof...( Args ) - 1 >{}
    );
}

}

namespace cqrs::workflow::detail
{

template< std::size_t Count >
struct GraphPlan
{
    static constexpr std::size_t                   count = Count;
    std::array< std::size_t, Count >               order{};
    std::array< std::size_t, Count >               rank{};
    std::array< std::array< bool, Count >, Count > dependencies{};
    std::array< bool, Count >                      input{};
    bool                                           distinct{ true };
    bool                                           validPorts{ true };
    bool                                           acyclic{ true };
    bool                                           connected{ true };
    std::size_t                                    output{ Count };
};

template< typename Key, typename... Nodes >
consteval std::size_t keyIndex()
{
    std::size_t index = 0;
    std::size_t found = sizeof...( Nodes );
    ( ( std::same_as< Key, typename Nodes::node_key > ? found = index : found, ++index ), ... );
    return found;
}

template< typename... Nodes, std::size_t Count >
consteval void addPorts
(
    GraphPlan< Count > &plan,
    std::size_t dependent,
    GraphInput
)
{
    plan.input[dependent] = true;
}

template
<
    typename... Nodes,
    std::size_t Count,
    typename... Keys
>
consteval void addPorts
(
    GraphPlan< Count > &plan,
    std::size_t dependent,
    From< Keys... >
)
{
    const auto visit = [&]( std::size_t predecessor )
    {
        if( predecessor >= Count || plan.dependencies[dependent][predecessor] )
        {
            plan.validPorts = false;
        }
        else
        {
            plan.dependencies[dependent][predecessor] = true;
        }
    };
    ( visit( keyIndex< Keys, Nodes... >() ), ... );
}

template< typename Key, typename... Nodes >
consteval auto planGraph( const Graph< Key, Nodes... > * )
{
    constexpr auto     count = sizeof...( Nodes );
    GraphPlan< count > plan;
    plan.output = keyIndex< Key, Nodes... >();
    plan.validPorts &= plan.output < count;
    std::size_t index = 0;
    ( ( plan.distinct &= keyIndex< typename Nodes::node_key, Nodes... >() == index, ++index ), ... );
    index = 0;
    ( addPorts< Nodes... >( plan, index++, typename Nodes::dependencies{} ), ... );
    if( !plan.validPorts || !plan.distinct )
    {
        return plan;
    }

    std::array< bool, count > scheduled{};
    std::array< bool, count > reachable{};
    for( std::size_t rank = 0; rank < count; ++rank )
    {
        std::size_t chosen = count;
        for( std::size_t i = 0; i < count; ++i )
        {
            if( scheduled[i] )
            {
                continue;
            }
            bool available = true;
            for( std::size_t predecessor = 0; predecessor < count; ++predecessor )
            {
                available &= !plan.dependencies[i][predecessor] || scheduled[predecessor];
            }
            if( available )
            {
                chosen = i;
                break;
            }
        }
        if( chosen == count )
        {
            plan.acyclic = false;
            return plan;
        }
        plan.order[rank]  = chosen;
        plan.rank[chosen] = rank;
        reachable[chosen] = plan.input[chosen];
        for( std::size_t predecessor = 0; predecessor < count; ++predecessor )
        {
            reachable[chosen] |= plan.dependencies[chosen][predecessor] && reachable[predecessor];
        }
        scheduled[chosen] = true;
    }

    std::array< bool, count > used{};
    used[plan.output] = true;
    for( auto rank = count; rank > 0; --rank )
    {
        const auto node = plan.order[rank - 1];
        for( std::size_t predecessor = 0; predecessor < count; ++predecessor )
        {
            used[predecessor] |= used[node] && plan.dependencies[node][predecessor];
        }
    }
    for( std::size_t i = 0; i < count; ++i )
    {
        plan.connected &= reachable[i] && used[i];
    }
    return plan;
}

template
<
    typename Key,
    typename Output,
    typename... Nodes
>
consteval std::size_t graphIndex( const Graph< Output, Nodes... > * )
{
    return keyIndex< Key, Nodes... >();
}

}

export namespace cqrs::workflow
{
template< typename G, typename Key >
consteval std::size_t graphPortIndex()
{
    return detail::graphIndex< Key >( static_cast< const G * >( nullptr ) );
}

template< typename G >
consteval auto graphPlan()
{
    static_assert( std::tuple_size_v< typename G::node_tuple > <= 256, "cqrs workflow: static node limit exceeded" );
    constexpr auto plan = detail::planGraph( static_cast< const G * >( nullptr ) );
    static_assert( plan.distinct, "cqrs workflow: repeated node key" );
    static_assert( plan.validPorts, "cqrs workflow: missing or repeated port" );
    static_assert( plan.acyclic, "cqrs workflow: cyclic named graph" );
    static_assert( plan.connected, "cqrs workflow: orphaned node" );
    return plan;
}
}
