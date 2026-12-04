#include <expected>
#include <meta>

import cqrs;

namespace cases
{
struct Context
{
};

struct Meter
{
    using cqrs_policy = cqrs::OptionalPolicy;
    int factor;
};
struct Unrecognized
{
};

#if CASE == 3
struct[[
    = cqrs::Query{},
    = cqrs::Command{}
]]
#elif CASE == 7
struct[[
    = cqrs::Query{},
    = cqrs::Disable< Meter >{}
]]
#elif CASE == 9
struct[[
    = cqrs::Query{},
    = cqrs::Disable< Unrecognized >{}
]]
#elif CASE == 2
struct
#else
struct[[= cqrs::Query{}]]
#endif
    Input
{
    using result_type = std::expected< int, bool >;
#if CASE == 11
    static constexpr bool writes = true;
#endif
};

#if CASE == 1 || CASE == 2 || ( CASE >= 6 && CASE <= 11 )
[[= cqrs::Handler< Input >{}]]
Input::result_type first( const Input & )
{
    return 0;
}
#endif

#if CASE == 1
[[= cqrs::Handler<>{}]]
Input::result_type second( const Input & )
{
    return 0;
}
#elif CASE == 4
[[= cqrs::Handler<>{}]]
Input::result_type wrong( Input )
{
    return 0;
}
#elif CASE == 5
[[= cqrs::Handler<>{}]]
Input::result_type wrong
(
    const Input &,
    const Input &
)
{
    return 0;
}
#elif CASE == 12
[[= cqrs::Handler<>{}]]
Input::result_type wrong( const Context & )
{
    return 0;
}
#elif CASE == 13
struct[[= cqrs::Handler<>{}]]
Ambiguous
{
    Input::result_type handle( const Input & )
    {
        return 0;
    }
    Input::result_type handle( int )
    {
        return 0;
    }
};

#endif

#if CASE == 10
struct[[= cqrs::BehaviorFor< Meter >{ 1 }]]
Mismatch
{
    using policy_type = cqrs::Logged;
};
#endif

}

using cases::Meter;

#if CASE == 6
using Policies = cqrs::PolicySettings< cqrs::DefaultPolicies< Meter{ 1 }, Meter{ 2 } > >;
#elif CASE == 7
using Policies = cqrs::PolicySettings<
    cqrs::DefaultPolicies< Meter{ 1 } >,
    cqrs::RequiredPolicies< Meter >,
    cqrs::AllowedOptOut< Meter >
>;
#elif CASE == 8
using Policies = cqrs::PolicySettings< cqrs::DefaultPolicies<>, cqrs::RequiredPolicies< Meter > >;
#else
using Policies = cqrs::PolicySettings<>;
#endif
using Configuration = cqrs::Configuration< cases::Context, cqrs::Discovery< ^^cases >, Policies >;
static_assert( sizeof( cqrs::AutoMediator< Configuration > ) > 0 );

int main()
{
}
