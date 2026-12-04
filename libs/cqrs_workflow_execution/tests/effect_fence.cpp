#include <cstdlib>
#include <expected>
#include <tuple>
#include <stdexec/execution.hpp>

import cqrs.workflow;
import cqrs.workflow.execution;

namespace wf = cqrs::workflow;
namespace sx = stdexec;
using Result = std::expected< int, int >;

struct Write
{
    using result_type            = Result;
    static constexpr bool writes = true;
    int                   data;
};

struct Session
{
    Result send( Write request ) const
    {
        return request.data + 1;
    }

    template< typename Body >
    auto transaction
    (
        Body body,
        wf:: Nesting
    ) const
    {
        return body();
    }
};

struct Mediator
{
    Session syncWorkflowSession() const
    {
        return {};
    }

    auto sendAsync
    (
        Write request,
        auto
    ) const
    {
        return sx::just( Result( request.data + 1 ) );
    }
};

struct Predecessor
{
};
struct Next
{
};

int main()
{
    const auto write = wf::invoke< Write >
    (
        []( int n )
        {
            return Write{ n };
        }
    );
    const auto prepare = wf::transform
    (
        []( int n )
        {
            return n * 2;
        }
    );
#if CASE == 1
    const auto graph = wf::transaction( write ) | prepare;
#elif CASE == 2
    const auto graph = write | prepare;
#elif CASE == 3
    const auto graph = wf::graph
    (
        wf::node< Predecessor >( write, wf::input() ),
        wf::node< Next >( prepare, wf::from< Predecessor >() ),
        wf::output< Next >()
    );
#elif CASE == 4
    const auto graph = wf::recover
    (
        wf::transaction( write ),
        []( int )
        {
            return true;
        },
        wf::transform
        (
            []( const wf::RecoveryInput< int, int > & )
            {
                return 7;
            }
        )
    );
#else
    const auto graph = prepare | wf::transaction( write );
#endif
    const auto result = sx::sync_wait( wf::runAsync< int >( Mediator{}, graph, 20, sx::inline_scheduler{} ) );
    return result && std::get< 0 >( *result ) == 41 ? EXIT_SUCCESS : EXIT_FAILURE;
}
