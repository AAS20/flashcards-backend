export module cqrs_test.other;
import cqrs;
import cqrs_test.example;

export namespace unrelated
{
using namespace test_domain;

struct[[
    = cqrs::Handler< ClassQuery >{},
    = cqrs::Cacheable{}
]]
ObjectHandler
{
    Context      &context;
    Result< int > handle( const ClassQuery &input ) const
    {
        context.trace += 'c';
        return input.value + 1;
    }
};
}

export namespace test_handlers::another
{
using namespace test_domain;

[[= cqrs::NotificationHandler< Event >{}]]
void beta
(
    const Event &,
    Context &context
)
{
    context.trace += 'b';
}

int unannotated()
{
    return 0;
}
}

export namespace automatic_cases
{
struct Offset
{
    using cqrs_policy = cqrs::OptionalPolicy;
};

struct[[= cqrs::BehaviorFor< Offset >{ 8 }]]
AddOne
{
    auto handle
    (
        auto &,
        auto &,
        auto next,
        Offset
    ) const
    {
        auto result = next();
        if( result )
        {
            ++*result;
        }
        return result;
    }
};

struct Scale
{
    using cqrs_policy = cqrs::OptionalPolicy;
    using runs_before = cqrs::PolicyList< Offset >;
    int            factor;
    constexpr bool valid() const
    {
        return factor > 0;
    }
};

struct[[= cqrs::Behavior{ 8 }]]
Scaling
{
    using policy_type = Scale;
    auto handle
    (
        auto &,
        auto &,
        auto next,
        Scale policy
    ) const
    {
        auto result = next();
        if( result )
        {
            *result *= policy.factor;
        }
        return result;
    }
};

struct[[= cqrs::Query{}]]
Read
{
    using result_type = test_domain::Result< int >;
    int value;
};

struct[[
    = cqrs::Command{},
    = cqrs::Disable< Scale >{}
]]
Write
{
    using result_type = test_domain::Result< int >;
    int value;
};

struct[[
    = cqrs::Query{},
    = cqrs::Disable< Scale >{}
]]
Unscaled
{
    using result_type = test_domain::Result< int >;
    int value;
};

struct[[= cqrs::Handler<>{}]]
UnscaledHandler
{
    Unscaled::result_type handle( const Unscaled &request ) const
    {
        return request.value;
    }
};

struct[[= cqrs::Notification{}]]
Event
{
};

struct[[= cqrs::Notification{}]]
Empty
{
};

[[= cqrs::Handler<>{}]]
Read::result_type read( const Read &request )
{
    return request.value + 1;
}

[[
    = cqrs::Handler<>{},
    = Scale{ 3 }
]]
Write::result_type write
(
    const Write          &request,
    test_domain::Context &context
)
{
    ++context.calls;
    return request.value;
}

[[= cqrs::NotificationHandler<>{}]]
void record
(
    test_domain::Context &context,
    const Event &
)
{
    context.trace += 'n';
}
}
