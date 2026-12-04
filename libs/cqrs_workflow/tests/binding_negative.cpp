#include <expected>
#include <meta>
#include <string>

import cqrs;
import cqrs.workflow;

namespace wf = cqrs::workflow;
namespace fixture
{

struct Context
{
};
#if CASE == 6
struct Required
{
    using cqrs_policy = cqrs::OptionalPolicy;
};

struct[[= cqrs::Behavior{ 5 }]]
Enforcer
{
    using policy_type = Required;
    auto handle
    (
        auto &,
        Context &,
        auto next,
        Required
    )
    {
        return next();
    }
};

struct[[
    = cqrs::Query{},
    = cqrs::Disable< Required >{}
]]
#else
struct[[= cqrs::Query{}]]
#endif
    One
{
    using result_type = std::expected< int, int >;
    int n;
};
#if CASE == 0
struct[[= cqrs::Query{}]]
Two
{
    using result_type = One::result_type;
    int n;
};
[[= cqrs::Workflow< Two >{}]]
consteval auto fromTwo()
{
    return wf::invoke< One >
    (
        []( const Two &x )
        {
            return One{ x.n };
        }
    );
}
#endif
#if CASE == 4
struct NotRegistered
{
    using result_type = One::result_type;
};
[[= cqrs::Workflow< NotRegistered >{}]]
consteval auto notRegistered()
{
    return wf::transform
    (
        []( const NotRegistered & )
        {
            return 7;
        }
    );
}
#endif

[[= cqrs::Workflow< One >{}]]
#if CASE == 2
    constexpr auto fromOne( int )
{
    return wf::transform
    (
        []( const One &x )
        {
            return x.n;
        }
    );
}
#elif CASE == 0
    consteval auto fromOne()
{
    return wf::invoke< Two >
    (
        []( const One &x )
        {
            return Two{ x.n };
        }
    );
}
#elif CASE == 5
    consteval auto fromOne()
{
    return wf::transform
    (
        []( const One & )
        {
            return std::string{};
        }
    );
}
#else
    consteval auto fromOne()
{
    return wf::transform
    (
        []( const One &x )
        {
            return x.n;
        }
    );
}
#endif
#if CASE == 1
[[= cqrs::Workflow< One >{}]]
consteval auto competing()
{
    return wf::transform
    (
        []( const One &x )
        {
            return x.n;
        }
    );
}
#endif
#if CASE == 6
using Policies = cqrs::PolicySettings<
    cqrs::DefaultPolicies< Required{} >,
    cqrs::RequiredPolicies< Required >,
    cqrs::AllowedOptOut< Required >
>;
using Config = cqrs::Configuration< Context, cqrs::Discovery< ^^fixture >, Policies >;
#else
using Config = cqrs::Configuration< Context, cqrs::Discovery< ^^fixture > >;
#endif
}

int main()
{
#if CASE == 3
    (void)sizeof( cqrs::AutoMediator< fixture::Config > );
#else
    (void)sizeof( wf::Mediator< fixture::Config > );
#endif
}
