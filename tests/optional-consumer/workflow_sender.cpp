#include <cstdlib>
#include <expected>
#include <tuple>
#include <exec/static_thread_pool.hpp>
#include <stdexec/execution.hpp>

import cqrs.workflow;
import cqrs.workflow.execution;

int main()
{
    namespace wf = cqrs::workflow;
    struct Context
    {
    } context;
    exec::static_thread_pool worker( 1 );
    auto                     node = wf::transform
    (
        []( int x )
        {
            return x * 2;
        }
    );
    auto result = stdexec::sync_wait( wf::runAsync< int >( context, node, 21, worker.get_scheduler() ) );
    return result && std::get< 0 >( *result ) == 42 ? EXIT_SUCCESS : EXIT_FAILURE;
}
