module;
#include <array>
#include <cstddef>
#include <concepts>
#include <expected>
#include <meta>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

export module cqrs.workflow:binding;

import cqrs;
import :nodes;
import :graph;
import :execution;

namespace cqrs::workflow::detail
{

template< Expression Node >
consteval void requirements
(
    const Node                     &node,
    std::vector< std::meta::info > &result
)
{
    if constexpr( Node::kind == Kind::invoke )
    {
        using Request = typename Node::request_type;
        result.push_back( std::meta::dealias( remove_cvref( ^^Request ) ) );
    }
    else if constexpr( Node::kind == Kind::graph )
    {
        std::apply
        (
            [&]( const auto &...item )
            {
                ( requirements( item.expression, result ), ... );
            },
            node.nodes
        );
    }
    else if constexpr( Node::kind == Kind::sequence || Node::kind == Kind::parallel )
    {
        std::apply
        (
            [&]( const auto &...item )
            {
                ( requirements( item, result ), ... );
            },
            node.children
        );
    }
    else if constexpr( Node::kind == Kind::branch )
    {
        requirements( node.whenTrue, result );
        requirements( node.whenFalse, result );
    }
    else if constexpr( Node::kind == Kind::selection )
    {
        requirements( node.otherwise, result );
        std::apply
        (
            [&]( const auto &...item )
            {
                ( requirements( item.child, result ), ... );
            },
            node.cases
        );
    }
    else if constexpr( Node::kind == Kind::recovery )
    {
        requirements( node.child, result );
        requirements( node.recovery, result );
    }
    else if constexpr( requires { node.child; } )
    {
        requirements( node.child, result );
    }
}

template< typename Registry >
struct Calls
{
    typename Registry::ContextType &context;
    template< typename Request >
    typename Request::result_type send( Request request )
    {
        return Registry::sendSynchronous( context, request );
    }
};

template< typename Registry, typename Request >
consteval auto inputs()
{
    constexpr auto                 entity = Registry::template handler< Request >();
    std::vector< std::meta::info > result;
    if constexpr( Registry::template workflow< Request >() && entity != std::meta::info{} )
    {
        static constexpr auto graph = [:entity:]();
        static_assert
        (
            Expression< std::remove_cvref_t< decltype( graph ) > >,
            "cqrs workflow: annotated factory must return a typed expression"
        );
        requirements( graph, result );
    }
    return result;
}

template< typename Registry, typename... Requests >
consteval bool noCrossWorkflowCycle( cqrs::Catalog< Requests... > )
{
    constexpr std::size_t                                 count = sizeof...( Requests );
    static constexpr std::array< std::meta::info, count > known{ std::meta::dealias( ^^Requests )... };
    std::array< std::array< bool, count >, count >        paths{};
    std::size_t                                           row      = 0;
    bool                                                  complete = true;
    const auto                                            set      = [&]( auto dependencies )
    {
        for( auto dependency : dependencies )
        {
            std::size_t col = 0;
            while( col < count && dependency != known[col] )
            {
                ++col;
            }
            if( col == count )
            {
                complete = false;
            }
            else
            {
                paths[row][col] = true;
            }
        }
        ++row;
    };
    ( set( inputs< Registry, Requests >() ), ... );
    if( !complete )
    {
        throw "cqrs workflow: invoke request outside registry";
    }
    for( std::size_t via = 0; via < count; ++via )
    {
        for( std::size_t from = 0; from < count; ++from )
        {
            for( std::size_t to = 0; to < count; ++to )
            {
                paths[from][to] |= paths[from][via] && paths[via][to];
            }
        }
    }
    for( std::size_t i = 0; i < count; ++i )
    {
        if( paths[i][i] )
        {
            return false;
        }
    }
    return true;
}

struct WorkflowMode
{
    static constexpr bool allowNative   = false;
    static constexpr bool allowWorkflow = true;

    template< typename Registry >
    static consteval bool validatesGraphs()
    {
        return noCrossWorkflowCycle< Registry >( typename Registry::RequestCatalog{} );
    }

    template
    <
        typename Registry,
        std::meta::info Entity,
        typename Request
    >
    static auto normalized
    (
        typename Registry::ContextType &context,
        Request                        &request
    )
    {
        static constexpr auto expression = [:Entity:]();
        using E                          = typename Request::result_type::error_type;
        Calls< Registry > sender{ context };
        return run< E >( sender, expression, std::move( request ) );
    }

    template
    <
        typename Registry,
        std::meta::info Entity,
        typename Request
    >
    static consteval bool validatesWorkflow()
    {
        using Context = typename Registry::ContextType;
        using Result  = typename Request::result_type;
        using Actual =
            decltype( normalized< Registry, Entity >( std::declval< Context & >(), std::declval< Request & >() ) );
        if constexpr( std::is_void_v< typename Result::value_type > )
        {
            return std::same_as< Actual, std::expected< Unit, typename Result::error_type > >;
        }
        else
        {
            return std::same_as< Actual, Result >;
        }
    }

    template
    <
        typename Registry,
        std::meta::info Entity,
        typename Request
    >
    static typename Request::result_type execute
    (
        typename Registry::ContextType &context,
        Request                        &request
    )
    {
        if constexpr( std::is_void_v< typename Request::result_type::value_type > )
        {
            auto result = normalized< Registry, Entity >( context, request );
            if( !result )
            {
                return std::unexpected( std::move( result ).error() );
            }
            return {};
        }
        else
        {
            return normalized< Registry, Entity >( context, request );
        }
    }
};

}

export namespace cqrs::workflow
{

namespace registry
{

template< typename Registry >
consteval bool acyclic()
{
    return detail::noCrossWorkflowCycle< Registry >( typename Registry::RequestCatalog{} );
}

}

template< typename Configuration >
class Mediator
{
    using Registry = cqrs::ConfiguredRegistry< Configuration, detail::WorkflowMode >;
    static_assert( sizeof( Registry ) > 0 );

public:
    using Context = typename Registry::ContextType;
    explicit Mediator( Context &context ) noexcept
        : context_( context )
    {
    }

    template< typename Request >
    typename Request::result_type send( Request request )
    {
        return Registry::sendSynchronous( context_, request );
    }

private:
    Context &context_;
};

}
