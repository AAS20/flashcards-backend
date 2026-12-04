#include <expected>
#include <meta>
#include <string>

import cqrs;
import cqrs.workflow;

namespace wf = cqrs::workflow;

struct A
{
};
struct B
{
};
struct C
{
};
struct Sender
{
};

namespace fixture
{
struct Context
{
};
struct[[= cqrs::Query{}]]
Input
{
    using result_type = std::expected< int, int >;
    int n;
};
#if CASE == 6
[[= cqrs::Workflow< Input >{}]]
consteval auto recursive()
{
    return wf::invoke< Input >() | wf::transform
    (
        []( int n )
                                       {
                                           return n;
                                       }
    );
}
#endif
using Config = cqrs::Configuration< Context, cqrs::Discovery< ^^fixture > >;
}

int main()
{
    auto id = wf::transform
    (
        []( int n )
        {
            return n;
        }
    );
#if CASE == 0
    using G = decltype( wf::graph
    (
        wf::node< A >( id, wf::from< B >() ),
        wf::node< B >( id, wf::from< A >() ),
        wf::output< B >()
    ) );
    (void)wf::graphPlan< G >();
#elif CASE == 1
    using G = decltype( wf::graph( wf::node< A >( id, wf::from< C >() ), wf::output< A >() ) );
    (void)wf::graphPlan< G >();
#elif CASE == 2
    using G =
        decltype( wf::graph( wf::node< A >( id, wf::input() ), wf::node< B >( id, wf::input() ), wf::output< B >() ) );
    (void)wf::graphPlan< G >();
#elif CASE == 3
    using G =
        decltype( wf::graph( wf::node< A >( id, wf::input() ), wf::node< A >( id, wf::input() ), wf::output< A >() ) );
    (void)wf::graphPlan< G >();
#elif CASE == 4
    Sender sender;
    (void)wf::run< int >
    (
        sender,
        wf::branch
        (
            []( int )
            {
                return true;
            },
            id,
            wf::transform
            (
                []( int )
                {
                    return std::string{};
                }
            )
        ),
        1
    );
#elif CASE == 5
    Sender sender;
    (void)wf::run< int >( sender, wf::transaction( id ), 1 );
#elif CASE == 7
    using Group = decltype( wf::sequence( id, id ) );
    (void)wf::validatePlan< Group, wf::PlanLimits{ 2, 32, 2048 } >();
#elif CASE == 8
    using Group = decltype( wf::subgraph( wf::subgraph( id ) ) );
    (void)wf::validatePlan< Group, wf::PlanLimits{ 256, 2, 2048 } >();
#elif CASE == 9
    using Group = decltype( wf::sequence( id, id ) );
    (void)wf::validatePlan< Group, wf::PlanLimits{ 256, 32, 2 } >();
#elif CASE == 10 || CASE == 11
    Sender sender;
    auto   key = []( int x )
    {
        return x;
    };
#if CASE == 10
    auto select = wf::switchOn( key, id, wf::caseOf< 1 >( id ), wf::caseOf< 1 >( id ) );
#else
    auto select = wf::switchOn( key, id, wf::caseOf< true >( id ) );
#endif
    (void)wf::run< int >( sender, select, 1 );
#elif CASE == 12
    Sender sender;
    auto   noImplicitDefault = wf::filter
    (
        []( int n )
                                   {
                                     return n > 0;
                                   }
    ) |
                               id;
    (void)wf::run< int >( sender, noImplicitDefault, 4 );
#elif CASE == 13
    auto inner = wf::graph( wf::node< A >( id, wf::input() ), wf::output< A >() );
    using G    = decltype( wf::graph
    (
        wf::node< B >( wf::subgraph( inner ), wf::input() ),
        wf::node< C >( id, wf::from< A >() ),
        wf::output< C >()
    ) );
    (void)wf::graphPlan< G >();
#elif CASE == 14
    using G = decltype( wf::graph
    (
        wf::node< A >( id, wf::input() ),
        wf::node< B >( id, wf::from< A, A >() ),
        wf::output< B >()
    ) );
    (void)wf::graphPlan< G >();
#elif CASE == 15
    Sender sender;
    auto   scoped = wf::finally
    (
        id,
        []( wf::Terminal ) noexcept -> std::expected< void, int >
        {
            return std::unexpected( 5 );
        }
    );
    (void)wf::run< int >( sender, scoped, 1 );
#else
    (void)sizeof( wf::Mediator< fixture::Config > );
#endif
}
