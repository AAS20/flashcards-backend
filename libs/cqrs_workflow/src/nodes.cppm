module;
#include <concepts>
#include <cstddef>
#include <tuple>
#include <type_traits>
#include <utility>

export module cqrs.workflow:nodes;

export namespace cqrs::workflow
{

struct Unit
{
    friend constexpr bool operator==( Unit, Unit ) = default;
};

template< typename T >
concept Expression = requires { typename std::remove_cvref_t< T >::workflow_node; };

struct Identity
{
    template< typename T >
    constexpr decltype( auto ) operator()( T &&value ) const noexcept
    {
        return std::forward< T >( value );
    }
};

enum class Kind
{
    invoke,
    transform,
    sequence,
    branch,
    selection,
    parallel,
    retain,
    filter,
    foreach,
    recovery,
    finally,
    subgraph,
    transaction,
    retry,
    graph
};

template
<
    typename Request,
    typename Mapper,
    typename Boundary = void
>
struct Invocation
{
    using workflow_node        = void;
    using request_type         = Request;
    using error_boundary       = Boundary;
    static constexpr Kind kind = Kind::invoke;
    [[no_unique_address]]
    Mapper mapper;
};

template< typename Request, typename Mapper = Identity >
constexpr auto invoke( Mapper mapper = {} )
{
    return Invocation< Request, Mapper >{ std::move( mapper ) };
}

/// An explicit direct A15 converter for crossing a child/root error boundary.
template
<
    typename Request,
    typename Boundary,
    typename Mapper = Identity
>
    requires( !std::same_as< Boundary, void > )
constexpr auto invokeWithError( Mapper mapper = {} )
{
    return Invocation< Request, Mapper, Boundary >{ std::move( mapper ) };
}

template< typename Callable >
struct Transform
{
    using workflow_node        = void;
    static constexpr Kind kind = Kind::transform;
    [[no_unique_address]]
    Callable callable;
};

template< typename Callable >
constexpr auto transform( Callable callable )
{
    return Transform< Callable >{ std::move( callable ) };
}

template< Kind NodeKind, typename... Children >
struct Group
{
    using workflow_node            = void;
    static constexpr Kind     kind = NodeKind;
    std::tuple< Children... > children;
};

template< Expression... Children >
    requires( sizeof...( Children ) > 0 )
constexpr auto parallel( Children... children )
{
    return Group< Kind::parallel, Children... >{ { std::move( children )... } };
}

namespace detail
{
template< typename A >
constexpr auto sequenceTuple( A &&child )
{
    if constexpr( std::remove_cvref_t< A >::kind == Kind::sequence )
    {
        return std::forward< A >( child ).children;
    }
    else
    {
        return std::tuple{ std::forward< A >( child ) };
    }
}
}

template< Expression... Children >
    requires( sizeof...( Children ) > 0 )
constexpr auto sequence( Children... children )
{
    return std::apply
    (
        []( auto &&...items )
        {
            return Group< Kind::sequence, std::remove_cvref_t< decltype( items ) >... >{
                { std::forward< decltype( items ) >( items )... }
            };
        },
        std::tuple_cat( detail::sequenceTuple( std::move( children ) )... )
    );
}

template< Expression A, Expression B >
constexpr auto operator|( A lhs, B rhs )
{
    return sequence( std::move( lhs ), std::move( rhs ) );
}

template
<
    typename Predicate,
    typename Then,
    typename Else
>
struct Branch
{
    using workflow_node        = void;
    static constexpr Kind kind = Kind::branch;
    [[no_unique_address]]
    Predicate predicate;
    [[no_unique_address]]
    Then whenTrue;
    [[no_unique_address]]
    Else whenFalse;
};

template
<
    typename Predicate,
    Expression Then,
    Expression Else
>
constexpr auto branch
(
    Predicate predicate,
    Then      whenTrue,
    Else      whenFalse
)
{
    return Branch< Predicate, Then, Else >{ std::move( predicate ), std::move( whenTrue ), std::move( whenFalse ) };
}

template< Kind NodeKind, typename Child >
struct Scope
{
    using workflow_node        = void;
    static constexpr Kind kind = NodeKind;
    [[no_unique_address]]
    Child child;
};

template< Expression Child >
constexpr auto retain( Child child )
{
    return Scope< Kind::retain, Child >{ std::move( child ) };
}

template< Expression Child >
constexpr auto subgraph( Child child )
{
    return Scope< Kind::subgraph, Child >{ std::move( child ) };
}

template< typename Predicate >
struct Filter
{
    using workflow_node        = void;
    static constexpr Kind kind = Kind::filter;
    [[no_unique_address]]
    Predicate predicate;
};

template< typename Predicate >
constexpr auto filter( Predicate predicate )
{
    return Filter< Predicate >{ std::move( predicate ) };
}

template
<
    std::size_t Maximum,
    typename Child,
    typename BoundError
>
struct ForEach
{
    using workflow_node                  = void;
    static constexpr Kind        kind    = Kind::foreach;
    static constexpr std::size_t maximum = Maximum;
    [[no_unique_address]]
    Child child;
    [[no_unique_address]]
    BoundError boundError;
};

template
<
    std::size_t Maximum,
    Expression Child,
    typename BoundError
>
constexpr auto forEach
(
    Child      child,
    BoundError onExcess
)
{
    static_assert( Maximum > 0, "cqrs workflow: foreach must have a positive bound" );
    return ForEach< Maximum, Child, BoundError >{ std::move( child ), std::move( onExcess ) };
}

template
<
    typename Child,
    typename Predicate,
    typename Fallback
>
struct Recovery
{
    using workflow_node        = void;
    static constexpr Kind kind = Kind::recovery;
    [[no_unique_address]]
    Child child;
    [[no_unique_address]]
    Predicate predicate;
    [[no_unique_address]]
    Fallback recovery;
};

template
<
    Expression Child,
    typename Predicate,
    Expression Fallback
>
constexpr auto recover
(
    Child     child,
    Predicate predicate,
    Fallback  fallback
)
{
    return Recovery< Child, Predicate, Fallback >{ std::move( child ), std::move( predicate ), std::move( fallback ) };
}

template< typename Child, typename Cleanup >
struct Finally
{
    using workflow_node        = void;
    static constexpr Kind kind = Kind::finally;
    [[no_unique_address]]
    Child child;
    [[no_unique_address]]
    Cleanup cleanup;
};

template< Expression Child, typename Cleanup >
constexpr auto finally
(
    Child   child,
    Cleanup cleanup
)
{
    return Finally< Child, Cleanup >{ std::move( child ), std::move( cleanup ) };
}

template< auto Value, typename Child >
struct SwitchCase
{
    static constexpr auto value = Value;
    [[no_unique_address]]
    Child child;
};

template< auto Value, Expression Child >
constexpr auto caseOf( Child child )
{
    return SwitchCase< Value, Child >{ std::move( child ) };
}

template
<
    typename Selector,
    typename Default,
    typename... Cases
>
struct Selection
{
    using workflow_node        = void;
    static constexpr Kind kind = Kind::selection;
    [[no_unique_address]]
    Selector selector;
    [[no_unique_address]]
    Default                otherwise;
    std::tuple< Cases... > cases;
};

template
<
    typename Selector,
    Expression Other,
    typename... Cases
>
constexpr auto switchOn
(
    Selector selector,
    Other    otherwise,
    Cases... cases
)
{
    return Selection< Selector, Other, Cases... >{ std::move( selector ),
        std::move( otherwise ),
        { std::move( cases )... } };
}

enum class Terminal
{
    success,
    businessFailure,
    exception,
    stopped
};

/// A scope finalizer cannot hide a typed failure behind an implicit conversion to void.
template< typename Cleanup >
concept NoFailCleanup = requires( const Cleanup &cleanup, Terminal terminal ) {
    { cleanup( terminal ) } noexcept -> std::same_as< void >;
};

template< typename Input, typename E >
struct RecoveryInput
{
    const Input &input;
    const E     &error;
};

enum class Nesting
{
    forbid,
    share
};

template< typename Child >
struct Transaction
{
    using workflow_node        = void;
    static constexpr Kind kind = Kind::transaction;
    [[no_unique_address]]
    Child   child;
    Nesting nesting;
};

template< Expression Child >
constexpr auto transaction
(
    Child child,
    Nesting nesting = Nesting::forbid
)
{
    return Transaction< Child >{ std::move( child ), nesting };
}

template
<
    typename Child,
    typename Classifier,
    bool TransactionalReplay = false
>
struct Retry
{
    using workflow_node                       = void;
    static constexpr Kind kind                = Kind::retry;
    static constexpr bool transactionalReplay = TransactionalReplay;
    unsigned              maximum;
    [[no_unique_address]]
    Child child;
    [[no_unique_address]]
    Classifier transient;
};

/// The capability declaration is checked by the selected executor.
template< Expression Child, typename Classifier >
constexpr auto retry
(
    unsigned   attempts,
    Child      child,
    Classifier transient
)
{
    return Retry< Child, Classifier >{ attempts, std::move( child ), std::move( transient ) };
}

/// Roll back a whole explicitly opted-in owner scope before considering another attempt.
template< Expression Child, typename Classifier >
constexpr auto retryTransaction
(
    unsigned             attempts,
    Transaction< Child > owner,
    Classifier           transient
)
{
    return Retry< Transaction< Child >, Classifier, true >{ attempts, std::move( owner ), std::move( transient ) };
}

}
