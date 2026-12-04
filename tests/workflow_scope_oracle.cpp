#include <cstdlib>
#include <expected>
#include <tuple>
#include <utility>
#if WORKFLOW_ASYNC
#include <stdexec/execution.hpp>
import cqrs.workflow.execution;
#endif
import cqrs.workflow;

namespace wf = cqrs::workflow;

struct Fixture
{
};
struct Hidden
{
};
struct Chosen
{
};
struct Independent
{
};
struct Output
{
};

int main()
{
    int        yesRuns{}, noRuns{}, joins{};
    const auto yesArm = wf::graph
    (
        wf::node< Hidden >
        (
            wf::transform
            (
                [&yesRuns]( int value )
                {
                    ++yesRuns;
                    return value + 1;
                }
            ),
            wf::input()
        ),
        wf::output< Hidden >()
    );
    const auto selection = wf::branch
    (
        []( int value )
        {
            return value > 0;
        },
        wf::subgraph( yesArm ),
        wf::transform
        (
            [&noRuns]( int value )
            {
                ++noRuns;
                return value - 1;
            }
        )
    );
    const auto side = wf::transform
    (
        []( int value )
        {
            return value * 10;
        }
    );
#if CASE == 1
    using Required = Hidden;
#else
    using Required = Chosen;
#endif
#if CASE == 2
    const auto combine = wf::transform
    (
        []( const int *value )
        {
            return *value;
        }
    );
#else
    const auto combine = wf::transform
    (
        [&joins]( const std::tuple< const int &, const int & > &both )
        {
            ++joins;
            return std::get< 0 >( both ) + std::get< 1 >( both );
        }
    );
#endif
    const auto outer = wf::graph
    (
        wf::node< Output >( combine, wf::from< Required, Independent >() ),
        wf::node< Independent >( side, wf::input() ),
        wf::node< Chosen >( selection, wf::input() ),
        wf::output< Output >()
    );
    auto run = [&]( int value ) -> std::expected< int, int >
    {
#if WORKFLOW_ASYNC
        const auto result =
            stdexec::sync_wait( wf::runAsync< int >( Fixture{}, outer, value, stdexec::inline_scheduler{} ) );
        return result ? std::get< 0 >( *result ) : std::unexpected( -999 );
#else
        Fixture mediator;
        return wf::run< int >( mediator, outer, value );
#endif
    };
    if
    (
        run( 5 ) != 56 ||
        yesRuns != 1   ||
        noRuns != 0    ||
        joins != 1
    )
    {
        return EXIT_FAILURE;
    }
    return run( -5 ) == -56 && yesRuns == 1 && noRuns == 1 && joins == 2 ? EXIT_SUCCESS : EXIT_FAILURE;
}
