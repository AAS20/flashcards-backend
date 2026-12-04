#include <cstdlib>
#include <meta>
#include <expected>
#include <stdexcept>
#include <tuple>
#include <utility>
#if WORKFLOW_ASYNC
#include <stdexec/execution.hpp>
import cqrs.workflow.execution;
#endif
import cqrs.workflow;
import cqrs;

namespace wf = cqrs::workflow;
using Result = std::expected< int, int >;
struct Mediator
{
    static constexpr bool safeWorkflowRetry = true;
};
struct Write
{
    using result_type            = Result;
    static constexpr bool writes = true;
};
struct Undeclared
{
    using result_type = Result;
};
template< typename Graph >
auto execute( const Graph &graph )
{
#if WORKFLOW_ASYNC
    auto result = stdexec::sync_wait( wf::runAsync< int >( Mediator{}, graph, 42, stdexec::inline_scheduler{} ) );
    if( !result )
    {
        std::abort();
    }
    return std::get< 0 >( std::move( *result ) );
#else
    Mediator mediator;
    return wf::run< int >( mediator, graph, 42 );
#endif
}

int main()
{
    auto classify = []( int code )
    {
        return code == 11 ? cqrs::RetryDecision::transient : cqrs::RetryDecision::uncertainCommit;
    };
    int  calls = 0;
    auto read  = wf::transform
    (
        [&]( int n ) -> Result
        {
            if( n != 42 )
            {
                return std::unexpected( 99 );
            }
            ++n;
            if( ++calls < 3 )
            {
                return std::unexpected( 11 );
            }
            return n;
        }
    );
#if CASE == 1
    (void)execute( wf::retry( 2, wf::subgraph( wf::retry( 2, read, classify ) ), classify ) );
#elif CASE == 2
    (void)execute
    (
        wf::retry
        (
            2,
            wf::invoke< Write >
            (
                []( int )
                {
                    return Write{};
                }
            ),
            classify
        )
    );
#elif CASE == 3
    (void)execute
    (
        wf::retry
        (
            2,
            wf::invoke< Undeclared >
            (
                []( int )
                {
                    return Undeclared{};
                }
            ),
            classify
        )
    );
#else
    if( execute( wf::retry( 3, read, classify ) ) != 43 || calls != 3 )
    {
        return EXIT_FAILURE;
    }
    calls        = 0;
    auto unknown = wf::transform
    (
        [&]( int ) -> Result
        {
            ++calls;
            return std::unexpected( 31 );
        }
    );
    if( execute( wf::retry( 3, unknown, classify ) ) != std::unexpected( 31 ) || calls != 1 )
    {
        return EXIT_FAILURE;
    }
    calls = 0;
    for( const unsigned maximum : { 0u, wf::maximumWorkflowAttempts + 1 } )
    {
        try
        {
            (void)execute( wf::retry( maximum, read, classify ) );
            return EXIT_FAILURE;
        }
        catch( const std::invalid_argument & )
        {
            if( calls )
            {
                return EXIT_FAILURE;
            }
        }
    }
#endif
    return EXIT_SUCCESS;
}
