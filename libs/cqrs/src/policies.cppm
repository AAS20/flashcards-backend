module;
#include <meta>
#include <type_traits>

export module cqrs:policies;

export namespace cqrs
{

template< typename... Requests >
struct Catalog
{
};
struct Command
{
};
struct Query
{
};
struct Notification
{
};

template< typename Request >
struct RequestTraits
{
    static constexpr bool command = !std::meta::annotations_of_with_type( ^^Request, ^^Command ).empty();
    static constexpr bool query   = !std::meta::annotations_of_with_type( ^^Request, ^^Query ).empty();
    static_assert( !( command && query ), "cqrs: conflicting message annotations" );
    static constexpr bool writes = []
    {
        if constexpr( requires { Request::writes; } )
        {
            static_assert
            (
                !( command || query ) || Request::writes == command,
                "cqrs: request marker and legacy writes disagree"
            );
            return Request::writes;
        }
        else
        {
            static_assert( command || query, "cqrs: request write semantics are not declared" );
            return command;
        }
    }();
};

template< std::meta::info... Roots >
struct Discovery
{
};

template< auto... Values >
struct DefaultPolicies
{
};
template< typename... Types >
struct RequiredPolicies
{
};
template< typename... Types >
struct AllowedOptOut
{
};
template< typename Policy >
struct Disable
{
};

template
<
    typename Defaults = DefaultPolicies<>,
    typename Required = RequiredPolicies<>,
    typename OptOut   = AllowedOptOut<>
>
struct PolicySettings
{
};

template
<
    typename Context,
    typename Roots,
    typename PolicyConfig = PolicySettings<>,
    typename Dependencies = void
>
struct Configuration
{
};

template< typename Request = void >
struct Handler
{
};
/// Provider-neutral classification. A synchronous mediator rejects this marker.
template< typename Request = void >
struct SenderHandler
{
};

/// Provider-free workflow binding; handled only by an explicitly selected registry mode.
template< typename Request >
struct Workflow
{
};
template< typename Event = void >
struct NotificationHandler
{
};
template< typename Event = void >
struct SenderNotificationHandler
{
};
struct IndependentSubscriber
{
};

struct Behavior
{
    int priority;
};
template< typename Policy >
struct BehaviorFor
{
    int priority;
};
// A policy opts in with a nested cqrs_policy alias. Empty marker types and
// aggregate annotation arguments both remain usable as structural values.
struct MandatoryPolicy
{
};
struct OptionalPolicy
{
};
template< typename... Types >
struct PolicyList
{
};

struct Transactional
{
    using cqrs_policy = MandatoryPolicy;
};
struct Validated
{
    using cqrs_policy = MandatoryPolicy;
};
struct Logged
{
    using cqrs_policy = OptionalPolicy;
};
struct Measured
{
    using cqrs_policy = OptionalPolicy;
};
struct Cacheable
{
    using cqrs_policy    = MandatoryPolicy;
    using conflicts_with = PolicyList< Transactional >;
};
struct Retry
{
    using cqrs_policy = MandatoryPolicy;
    using runs_before = PolicyList< Transactional >;
    unsigned attempts = 2;

    constexpr bool valid() const
    {
        return attempts > 0;
    }
};

enum class RetryDecision
{
    stop,
    transient,
    uncertainCommit
};

/// Place outside the transaction behavior. Each call to next must acquire a fresh transaction.
struct RetryBehavior
{
    using policy_type = Retry;

    template
    <
        typename Request,
        typename Context,
        typename Next
    >
    auto handle
    (
        Request &,
        Context &context,
        Next &&next,
        Retry policy
    )
    {
        constexpr bool retry_safe = []
        {
            if constexpr( !RequestTraits< Request >::writes )
            {
                return true;
            }
            else if constexpr( requires { Request::retry_safe; } )
            {
                return Request::retry_safe;
            }
            else
            {
                return false;
            }
        }();
        static_assert( retry_safe, "cqrs: unsafe retry of a command" );
        auto result = next();
        for( unsigned attempt = 1; attempt < policy.attempts && !result; ++attempt )
        {
            if( context.retryDecision( result.error() ) != RetryDecision::transient )
            {
                break;
            }
            result = next();
        }
        return result;
    }
};

} // namespace cqrs
