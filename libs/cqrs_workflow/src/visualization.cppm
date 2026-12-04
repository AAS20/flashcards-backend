module;
#include <cstddef>
#include <stdexcept>
#include <unordered_set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

export module cqrs.workflow:visualization;
import :nodes;
import :graph;
import :limits;
import :diagram_text;

export namespace cqrs::workflow
{

struct Vertex
{
    std::string id;
    std::string label;
};

struct Edge
{
    std::string from;
    std::string to;
    std::string kind;
};

struct Diagram
{
    std::vector< Vertex > vertices;
    std::vector< Edge >   edges;
};

}

namespace cqrs::workflow::detail
{

inline void checkDiagram( const Diagram &diagram )
{
    constexpr auto limits = PlanLimits{};
    if( diagram.vertices.size() > limits.nodes || diagram.edges.size() > limits.edges )
    {
        throw std::length_error( "cqrs workflow: diagram exceeds structural limits" );
    }
    std::unordered_set< std::string_view > ids;
    for( const auto &vertex : diagram.vertices )
    {
        if( !validDiagramId( vertex.id ) || !ids.insert( vertex.id ).second )
        {
            throw std::invalid_argument( "cqrs workflow: invalid or duplicate diagram id" );
        }
    }
    for( const auto &edge : diagram.edges )
    {
        if( !ids.contains( edge.from ) || !ids.contains( edge.to ) )
        {
            throw std::invalid_argument( "cqrs workflow: unknown diagram endpoint" );
        }
    }
}

inline constexpr std::string_view kindName( Kind kind )
{
    switch( kind )
    {
    case Kind::invoke:
        return "invoke";
    case Kind::transform:
        return "transform";
    case Kind::sequence:
        return "sequence";
    case Kind::branch:
        return "branch";
    case Kind::selection:
        return "switch";
    case Kind::parallel:
        return "parallel";
    case Kind::retain:
        return "retain";
    case Kind::filter:
        return "filter";
    case Kind::foreach:
        return "foreach";
    case Kind::recovery:
        return "recover";
    case Kind::finally:
        return "finally";
    case Kind::subgraph:
        return "subgraph";
    case Kind::transaction:
        return "transaction";
    case Kind::retry:
        return "retry";
    case Kind::graph:
        return "named graph";
    }
    return "unknown";
}

inline std::string occurrence
(
    std::string_view parent,
    std::size_t      n
)
{
    return std::string( parent ) + "_" + std::to_string( n );
}

template< Expression Node >
void collect
(
    Diagram           &diagram,
    const Node        &node,
    const std::string &key
)
{
    diagram.vertices.push_back( { key, std::string( kindName( Node::kind ) ) } );
    const auto child = [&]
    (
        const auto       &expression,
        std::size_t      index,
        std::string_view reason
    )
    {
        auto id = occurrence( key, index );
        diagram.edges.push_back( { key, id, std::string( reason ) } );
        collect
        (
            diagram,
            expression,
            id
        );
    };
    if constexpr( Node::kind == Kind::graph )
    {
        constexpr auto plan = graphPlan< Node >();
        std::size_t    index{};
        std::apply
        (
            [&]( const auto &...item )
            {
                ( ( child( item.expression, index++, "scope" ) ), ... );
            },
            node.nodes
        );
        for( std::size_t dst = 0; dst < plan.count; ++dst )
        {
            for( std::size_t src = 0; src < plan.count; ++src )
            {
                if( plan.dependencies[dst][src] )
                {
                    diagram.edges.push_back( { occurrence( key, src ), occurrence( key, dst ), "data" } );
                }
            }
        }
        diagram.vertices.push_back( { key + "_output", "output" } );
        diagram.edges.push_back( { occurrence( key, plan.output ), key + "_output", "data" } );
    }
    else if constexpr( Node::kind == Kind::sequence || Node::kind == Kind::parallel )
    {
        std::size_t index{};
        std::apply
        (
            [&]( const auto &...item )
            {
                ( ( child( item, index++, "scope" ) ), ... );
            },
            node.children
        );
        if constexpr( Node::kind == Kind::sequence )
        {
            for( std::size_t slot = 1; slot < index; ++slot )
            {
                diagram.edges.push_back( { occurrence( key, slot - 1 ), occurrence( key, slot ), "data" } );
            }
        }
    }
    else if constexpr( Node::kind == Kind::branch )
    {
        child
        (
            node.whenTrue,
            0,
            "true"
        );
        child
        (
            node.whenFalse,
            1,
            "false"
        );
    }
    else if constexpr( Node::kind == Kind::selection )
    {
        child
        (
            node.otherwise,
            0,
            "default"
        );
        std::size_t index{ 1 };
        std::apply
        (
            [&]( const auto &...entry )
            {
                ( ( child( entry.child, index++, "case" ) ), ... );
            },
            node.cases
        );
    }
    else if constexpr( Node::kind == Kind::recovery )
    {
        child
        (
            node.child,
            0,
            "body"
        );
        child
        (
            node.recovery,
            1,
            "fallback"
        );
    }
    else if constexpr( requires { node.child; } )
    {
        child
        (
            node.child,
            0,
            "body"
        );
    }
}

}

export namespace cqrs::workflow
{

template< Expression Node >
auto describe( const Node &node )
{
    (void)validatePlan< Node >();
    Diagram diagram;
    detail::collect
    (
        diagram,
        node,
        "root"
    );
    return diagram;
}

inline std::string toDot( const Diagram &diagram )
{
    detail::checkDiagram( diagram );
    std::string output = "digraph workflow {\n";
    for( const auto &[id, label] : diagram.vertices )
    {
        output += "  " + id + " [label=\"" + detail::diagramText( label, detail::TextFormat::dot ) + "\"];\n";
    }
    for( const auto &[from, to, kind] : diagram.edges )
    {
        output +=
            "  " + from + " -> " + to + " [label=\"" + detail::diagramText( kind, detail::TextFormat::dot ) + "\"];\n";
    }
    return output + "}\n";
}

inline std::string toMermaid( const Diagram &diagram )
{
    detail::checkDiagram( diagram );
    std::string output = "flowchart TD\n";
    for( const auto &[id, label] : diagram.vertices )
    {
        output += "  " + id + "[\"" + detail::diagramText( label, detail::TextFormat::mermaid ) + "\"]\n";
    }
    for( const auto &[from, to, kind] : diagram.edges )
    {
        output += "  " + from + " -->|" + detail::diagramText( kind, detail::TextFormat::mermaid ) + "| " + to + "\n";
    }
    return output;
}

}
