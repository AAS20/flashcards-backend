module;
#include <array>
#include <concepts>
#include <cstddef>
#include <memory>
#include <span>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <utility>

export module cqrs.workflow.execution:parallel_effects;
import cqrs;
import cqrs.workflow;

export namespace cqrs::workflow
{

/// Parallel adapters attest effects of both request pipelines and graph callables.
enum class ParallelEffect
{
    pure,
    read,
    unknown
};

/// Erases the identity, not the access guarantee. Use the same owner object
/// for overlapping views, and include resources borrowed by implicit policies.
class ParallelResource
{
    const void *owner_;
    bool        isolated_;

    ParallelResource( const void *owner, bool isolated )
        : owner_( owner )
        , isolated_( isolated )
    {
    }

public:
    template< typename T >
    static ParallelResource sharedRead( const T &owner )
    {
        return { std::addressof( owner ), false };
    }

    template< typename T >
    static ParallelResource isolated( const T &owner )
    {
        return { std::addressof( owner ), true };
    }

    template< typename T >
    static ParallelResource sharedRead( const T && ) = delete;

    template< typename T >
    static ParallelResource isolated( const T && ) = delete;

    [[nodiscard]]
    bool conflicts( ParallelResource other ) const noexcept
    {
        return owner_ == other.owner_ && ( isolated_ || other.isolated_ );
    }
};

}

namespace cqrs::workflow::async_detail
{

constexpr ParallelEffect mergeEffects
(
    ParallelEffect lhs,
    ParallelEffect rhs
) noexcept
{
    return lhs > rhs ? lhs : rhs;
}

template< typename Mediator, typename T >
consteval ParallelEffect declaredEffect()
{
    if constexpr( requires {
                      typename std::integral_constant< ParallelEffect, Mediator::template parallelEffect< T > >;
                  } )
    {
        return Mediator::template parallelEffect< T >;
    }
    else
    {
        return ParallelEffect::unknown;
    }
}

template< typename Mediator, typename Node >
consteval ParallelEffect parallelEffectOf();

template< typename Mediator, typename... Nodes >
consteval ParallelEffect groupEffect( const std::tuple< Nodes... > * )
{
    ParallelEffect combined = ParallelEffect::pure;
    ( ( combined = mergeEffects( combined, parallelEffectOf< Mediator, Nodes >() ) ), ... );
    return combined;
}

template< typename Mediator, typename Node >
consteval ParallelEffect parallelEffectOf()
{
    using N = std::remove_cvref_t< Node >;
    if constexpr( N::kind == Kind::invoke )
    {
        using Request = typename N::request_type;
        if constexpr( cqrs::RequestTraits< Request >::writes )
        {
            return ParallelEffect::unknown;
        }
        else
        {
            return mergeEffects
            (
                declaredEffect< Mediator, Request >(),
                declaredEffect< Mediator, decltype( N::mapper ) >()
            );
        }
    }
    else if constexpr( N::kind == Kind::parallel || N::kind == Kind::sequence )
    {
        return groupEffect< Mediator >( static_cast< const decltype( N::children ) * >( nullptr ) );
    }
    else if constexpr( N::kind == Kind::branch )
    {
        return mergeEffects
        (
            declaredEffect< Mediator, decltype( N::predicate ) >(),
            mergeEffects
            (
                parallelEffectOf< Mediator, decltype( N::whenTrue ) >(),
                parallelEffectOf< Mediator, decltype( N::whenFalse ) >()
            )
        );
    }
    else if constexpr( N::kind == Kind::retain || N::kind == Kind::subgraph )
    {
        return parallelEffectOf< Mediator, decltype( N::child ) >();
    }
    else if constexpr( N::kind == Kind::transform )
    {
        return declaredEffect< Mediator, decltype( N::callable ) >();
    }
    else if constexpr( N::kind == Kind::filter )
    {
        return declaredEffect< Mediator, decltype( N::predicate ) >();
    }
    else
    {
        // Until their implicit effects are modeled, do not overlap cleanup,
        // retry/rollback, transactions or arbitrary dynamic subscopes.
        return ParallelEffect::unknown;
    }
}

template
<
    std::size_t Index,
    typename Mediator,
    typename Child
>
std::span< const ParallelResource > branchResources
(
    const Mediator &mediator,
    const Child    &child
)
{
    [[maybe_unused]]
    constexpr auto effect = parallelEffectOf< Mediator, Child >();
    static_assert
    (
        effect != ParallelEffect::unknown,
        "cqrs workflow: parallel branch requires declared pure/read effects"
    );
    if constexpr( effect == ParallelEffect::read )
    {
        static_assert
        (
            requires {
                {
                    mediator.parallelResources( std::integral_constant< std::size_t, Index >{}, child )
                } -> std::same_as< std::span< const ParallelResource > >;
            },
            "cqrs workflow: parallel read requires explicit branch resource bindings"
        );
        auto bindings = mediator.parallelResources( std::integral_constant< std::size_t, Index >{}, child );
        if( bindings.empty() || bindings.size() > 16 )
        {
            throw std::invalid_argument( "cqrs workflow: invalid parallel resource binding count" );
        }
        return bindings;
    }
    return {};
}

template
<
    typename Mediator,
    typename Children,
    std::size_t... Indices
>
void checkParallelResources
(
    const Mediator &mediator,
    const Children &children,
    std::index_sequence< Indices... >
)
{
    // Discover the entire set before compose() can invoke any branch.
    const std::array bindings{ branchResources< Indices >( mediator, std::get< Indices >( children ) )... };
    for( std::size_t first = 0; first < bindings.size(); ++first )
    {
        for( std::size_t second = first + 1; second < bindings.size(); ++second )
        {
            for( const auto a : bindings[first] )
            {
                for( const auto b : bindings[second] )
                {
                    if( a.conflicts( b ) )
                    {
                        throw std::invalid_argument( "cqrs workflow: conflicting parallel resource aliases" );
                    }
                }
            }
        }
    }
}

}
