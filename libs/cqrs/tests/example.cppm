module;
#include <expected>
#include <chrono>
#include <string>
export module cqrs_test.example;
import cqrs;

export namespace test_domain
{
enum class Error
{
    invalid,
    transient,
    uncertain
};
template< typename T >
using Result = std::expected< T, Error >;
struct Query
{
    using result_type            = Result< int >;
    static constexpr bool writes = false;
    int                   value;
};
struct ClassQuery
{
    using result_type            = Result< int >;
    static constexpr bool writes = false;
    int                   value;
};
struct Event
{
    using result_type = Result< void >;
};
struct EmptyEvent
{
};
struct OneEvent
{
};
struct Surround;
struct Reject
{
    using cqrs_policy = cqrs::MandatoryPolicy;
    using runs_before = cqrs::PolicyList< Surround >;
};
struct Surround
{
    using cqrs_policy       = cqrs::MandatoryPolicy;
    using runs_after        = cqrs::PolicyList< Reject >;
    using requires_policies = cqrs::PolicyList< Reject >;
};
struct Metadata
{
};
struct RetryWrite
{
    using result_type                = Result< int >;
    static constexpr bool writes     = true;
    static constexpr bool retry_safe = true;
    int                   failures;
    Error                 error;
};
struct Context
{
    std::string                trace;
    int                        calls              = 0;
    bool                       fail_subscriber    = false;
    int                        transactions       = 0;
    int                        commits            = 0;
    int                        rollbacks          = 0;
    bool                       transaction_active = false;
    cqrs::TtlCache< int, int > answers{ 2, std::chrono::minutes( 5 ) };
    cqrs::RetryDecision        retryDecision( Error error ) const
    {
        if( error == Error::uncertain )
        {
            return cqrs::RetryDecision::uncertainCommit;
        }
        return error == Error::transient ? cqrs::RetryDecision::transient : cqrs::RetryDecision::stop;
    }
    bool cacheAllowed( const ClassQuery & ) const
    {
        return !transaction_active;
    }
    auto &cache( const ClassQuery & )
    {
        return answers;
    }
    int cache_key( const ClassQuery &query ) const
    {
        return query.value;
    }
};
}

export namespace test_handlers::nested
{
using namespace test_domain;

[[
    = cqrs::Handler< Query >{},
    = cqrs::Logged{},
    = cqrs::Retry{ 2 },
    = Reject{},
    = Surround{},
    = cqrs::Measured{},
    = Metadata{}
]]
Result< int > query
(
    Context     &context,
    const Query &input
)
{
    context.trace += 'q';
    if( ++context.calls == 1 )
    {
        return std::unexpected( Error::transient );
    }
    return input.value;
}

[[
    = cqrs::Handler< RetryWrite >{},
    = cqrs::Retry{ 3 },
    = cqrs::Transactional{}
]]
Result< int > write
(
    const RetryWrite &input,
    Context          &context
)
{
    context.trace += 'w';
    if( !context.transaction_active )
    {
        return std::unexpected( Error::invalid );
    }
    if( context.transactions <= input.failures )
    {
        return std::unexpected( input.error );
    }
    return context.transactions;
}

struct[[= cqrs::Behavior{ 18 }]]
Transaction
{
    using policy_type                    = cqrs::Transactional;
    static constexpr bool retry_boundary = true;

    Result< int > handle
    (
        RetryWrite &,
        Context &context,
        auto next,
        cqrs::Transactional
    )
    {
        if( context.transaction_active )
        {
            return std::unexpected( Error::invalid );
        }
        context.transaction_active = true;
        ++context.transactions;
        context.trace += 'B';
        auto result                = next();
        context.transaction_active = false;
        if( !result && result.error() != Error::uncertain )
        {
            ++context.rollbacks;
            context.trace += 'R';
        }
        else if( result )
        {
            ++context.commits;
            context.trace += 'C';
        }
        else
        {
            context.trace += '?';
        }
        return result;
    }
};

[[= cqrs::NotificationHandler< Event >{}]]
Result< void > alpha
(
    const Event &,
    Context &context
)
{
    context.trace += 'a';
    if( context.fail_subscriber )
    {
        return std::unexpected( Error::invalid );
    }
    return {};
}

[[= cqrs::NotificationHandler< OneEvent >{}]]
void single
(
    const OneEvent &,
    Context &context
)
{
    context.trace += 's';
}

struct[[= cqrs::Behavior{ 5 }]]
Log
{
    using policy_type = cqrs::Logged;
    auto handle
    (
        auto &,
        Context &context,
        auto next,
        cqrs::Logged
    )
    {
        context.trace += '>';
        auto result = next();
        context.trace += '<';
        return result;
    }
};

struct[[= cqrs::Behavior{ 10 }]]
Check
{
    using policy_type = Reject;
    Result< int > handle
    (
        Query &input,
        Context &context,
        auto next,
        Reject
    )
    {
        context.trace += 'v';
        if( input.value < 0 )
        {
            return std::unexpected( Error::invalid );
        }
        input.value += 1;
        return next();
    }
};

using Retry = cqrs::RetryBehavior;
struct[[= cqrs::Behavior{ 15 }]]
RetryPolicy : Retry
{
};

struct[[= cqrs::Behavior{ 15 }]]
CachePolicy : cqrs::CacheBehavior
{
};

struct[[= cqrs::Behavior{ 20 }]]
Inner
{
    using policy_type = Surround;
    auto handle
    (
        Query &,
        Context &context,
        auto next,
        Surround
    )
    {
        context.trace += '(';
        auto result = next();
        context.trace += ')';
        return result;
    }
};
}
