module;
#include <cstddef>
#include <tuple>
#include <utility>

export module cqrs.workflow:limits;

import :nodes;
import :graph;

export namespace cqrs::workflow
{

struct PlanLimits
{
    std::size_t nodes = 256;
    std::size_t depth = 32;
    std::size_t edges = 2048;
};

struct PlanSize
{
    std::size_t nodes;
    std::size_t depth;
    std::size_t edges;
};

}

namespace cqrs::workflow::detail
{

template
<
    typename Tuple,
    typename Visitor,
    std::size_t... Indices
>
constexpr void visitTypes
(
    Visitor visitor,
    std::index_sequence< Indices... >
)
{
    ( visitor.template operator()< std::tuple_element_t< Indices, Tuple > >(), ... );
}

template< typename Tuple, typename Visitor >
constexpr void visitTypes( Visitor visitor )
{
    visitTypes< Tuple >( visitor, std::make_index_sequence< std::tuple_size_v< Tuple > >{} );
}

consteval std::size_t inputEdges( const GraphInput * )
{
    return 0;
}

template< typename... Keys >
consteval std::size_t inputEdges( const From< Keys... > * )
{
    return sizeof...( Keys );
}

template
<
    typename Node,
    PlanLimits Limits,
    std::size_t Level
>
consteval PlanSize measurePlan()
{
    PlanSize size{ 1, Level, 0 };
    if constexpr( Level <= Limits.depth )
    {
        const auto add = [&]< typename Child >()
        {
            constexpr auto nested = measurePlan< Child, Limits, Level + 1 >();
            size.nodes += nested.nodes;
            size.edges += nested.edges + 1;
            if( nested.depth > size.depth )
            {
                size.depth = nested.depth;
            }
        };
        if constexpr( Node::kind == Kind::graph )
        {
            using Entries = typename Node::node_tuple;
            visitTypes< Entries >
            (
                [&]< typename Entry >()
                {
                    add.template operator()< decltype( std::declval< Entry >().expression ) >();
                    size.edges += inputEdges( static_cast< typename Entry::dependencies * >( nullptr ) );
                }
            );
            ++size.nodes;
            ++size.edges;
        }
        else if constexpr( Node::kind == Kind::sequence || Node::kind == Kind::parallel )
        {
            using Children = decltype( std::declval< Node >().children );
            visitTypes< Children >( add );
            if constexpr( Node::kind == Kind::sequence )
            {
                size.edges += std::tuple_size_v< Children > - 1;
            }
        }
        else if constexpr( Node::kind == Kind::branch )
        {
            add.template operator()< decltype( std::declval< Node >().whenTrue ) >();
            add.template operator()< decltype( std::declval< Node >().whenFalse ) >();
        }
        else if constexpr( Node::kind == Kind::selection )
        {
            add.template operator()< decltype( std::declval< Node >().otherwise ) >();
            using Cases = decltype( std::declval< Node >().cases );
            visitTypes< Cases >
            (
                [&]< typename Entry >()
                {
                    add.template operator()< decltype( std::declval< Entry >().child ) >();
                }
            );
        }
        else if constexpr( Node::kind == Kind::recovery )
        {
            add.template operator()< decltype( std::declval< Node >().child ) >();
            add.template operator()< decltype( std::declval< Node >().recovery ) >();
        }
        else if constexpr( requires( Node &node ) { node.child; } )
        {
            add.template operator()< decltype( std::declval< Node >().child ) >();
        }
    }
    return size;
}

}

export namespace cqrs::workflow
{

/// Validate bounded static structure before binding values or admitting work.
template< Expression Node, PlanLimits Limits = PlanLimits{} >
consteval PlanSize validatePlan()
{
    constexpr auto size = detail::measurePlan< Node, Limits, 1 >();
    static_assert( size.depth <= Limits.depth, "cqrs workflow: static depth limit exceeded" );
    static_assert( size.nodes <= Limits.nodes, "cqrs workflow: static node limit exceeded" );
    static_assert( size.edges <= Limits.edges, "cqrs workflow: static edge limit exceeded" );
    return size;
}

}
