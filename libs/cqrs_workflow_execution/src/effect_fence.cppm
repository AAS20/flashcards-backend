module;
#include <array>
#include <cstddef>
#include <tuple>
#include <type_traits>

export module cqrs.workflow.execution:effect_fence;
import cqrs;
import cqrs.workflow;

namespace cqrs::workflow::async_detail
{

template< typename Node >
consteval bool mayCommit();

template< typename Node >
consteval bool safeAsyncEffectFence();

template< typename... Items >
consteval bool anyCommit( const std::tuple< Items... > * )
{
    return ( mayCommit< Items >() || ... );
}

template< typename... Cases >
consteval bool anyCaseCommit( const std::tuple< Cases... > * )
{
    return ( mayCommit< decltype( Cases::child ) >() || ... );
}

template< typename... Named >
consteval bool anyNodeCommit( const std::tuple< Named... > * )
{
    return ( mayCommit< decltype( Named::expression ) >() || ... );
}

template< typename Node >
consteval bool mayCommit()
{
    using N = std::remove_cvref_t< Node >;
    if constexpr( N::kind == Kind::transaction )
    {
        return true;
    }
    else if constexpr( N::kind == Kind::invoke )
    {
        return cqrs::RequestTraits< typename N::request_type >::writes;
    }
    else if constexpr( N::kind == Kind::sequence || N::kind == Kind::parallel )
    {
        return anyCommit( static_cast< const decltype( N::children ) * >( nullptr ) );
    }
    else if constexpr( N::kind == Kind::branch )
    {
        return mayCommit< decltype( N::whenTrue ) >() || mayCommit< decltype( N::whenFalse ) >();
    }
    else if constexpr( N::kind == Kind::selection )
    {
        return mayCommit< decltype( N::otherwise ) >() ||
               anyCaseCommit( static_cast< const decltype( N::cases ) * >( nullptr ) );
    }
    else if constexpr( N::kind == Kind::graph )
    {
        return anyNodeCommit( static_cast< const typename N::node_tuple * >( nullptr ) );
    }
    else if constexpr( N::kind == Kind::recovery )
    {
        return mayCommit< decltype( N::child ) >() || mayCommit< decltype( N::recovery ) >();
    }
    else if constexpr( requires { N::child; } )
    {
        return mayCommit< decltype( N::child ) >();
    }
    else
    {
        return false;
    }
}

template< typename... Nodes >
consteval bool safeSequenceFence( const std::tuple< Nodes... > * )
{
    constexpr std::array effects{ mayCommit< Nodes >()... };
    for( std::size_t n = 0; n + 1 < effects.size(); ++n )
    {
        if( effects[n] )
        {
            return false;
        }
    }
    return ( safeAsyncEffectFence< Nodes >() && ... );
}

template< typename... Cases >
consteval bool safeSelectionFence( const std::tuple< Cases... > * )
{
    return ( safeAsyncEffectFence< decltype( Cases::child ) >() && ... );
}

template< typename Node >
consteval bool safeAsyncEffectFence()
{
    using N = std::remove_cvref_t< Node >;
    if constexpr( N::kind == Kind::sequence )
    {
        return safeSequenceFence( static_cast< const decltype( N::children ) * >( nullptr ) );
    }
    else if constexpr( N::kind == Kind::branch )
    {
        return safeAsyncEffectFence< decltype( N::whenTrue ) >() && safeAsyncEffectFence< decltype( N::whenFalse ) >();
    }
    else if constexpr( N::kind == Kind::selection )
    {
        return safeAsyncEffectFence< decltype( N::otherwise ) >() &&
               safeSelectionFence( static_cast< const decltype( N::cases ) * >( nullptr ) );
    }
    else if constexpr
    (
        N::kind == Kind::graph    ||
        N::kind == Kind::foreach  ||
        N::kind == Kind::recovery ||
        N::kind == Kind::retain
    )
    {
        return !mayCommit< N >();
    }
    else if constexpr( N::kind == Kind::finally || N::kind == Kind::subgraph )
    {
        return safeAsyncEffectFence< decltype( N::child ) >();
    }
    else
    {
        // An explicit affine transaction contains an entirely synchronous body.
        // Parallel and retry already check effects with their more specific gates.
        return true;
    }
}

}
