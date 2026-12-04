#include <cstdlib>
#include <tuple>

import cqrs.workflow;

namespace wf = cqrs::workflow;

struct Start
{
};
struct Left
{
};
struct Right
{
};
struct Join
{
};

int main()
{
    auto start = wf::transform
    (
        []( unsigned n )
        {
            return n + 1;
        }
    );
    auto left = wf::transform
    (
        []( unsigned n )
        {
            return n * 2;
        }
    );
    auto right = wf::transform
    (
        []( unsigned n )
        {
            return n * 3;
        }
    );
    auto join = wf::transform
    (
        []( auto inputs )
        {
            return std::get< 0 >( inputs ) + std::get< 1 >( inputs );
        }
    );

    auto diamond = wf::graph
    (
        wf::node< Join >( join, wf::from< Left, Right >() ),
        wf::node< Right >( right, wf::from< Start >() ),
        wf::node< Left >( left, wf::from< Start >() ),
        wf::node< Start >( start, wf::input() ),
        wf::output< Join >()
    );
    constexpr auto order = wf::graphPlan< decltype( diamond ) >().order;
    static_assert( order[0] == 3 && order[3] == 0 );
    struct Mediator
    {
    } mediator;
    return wf::run< int >( mediator, diamond, 8u ) == 45u ? EXIT_SUCCESS : EXIT_FAILURE;
}
