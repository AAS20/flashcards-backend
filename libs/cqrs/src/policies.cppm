module;
#include <type_traits>

export module cqrs:policies;

export namespace cqrs
{

template< typename... Requests >
struct Catalog
{
};
template< typename Request >
struct Handler
{
};
template< typename Event >
struct NotificationHandler
{
};
struct Behavior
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
            if constexpr( !Request::writes )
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
