#include <expected>
#include <stdexec/execution.hpp>

import cqrs;
import cqrs.workflow;
import cqrs.workflow.execution;

namespace wf = cqrs::workflow;
namespace sx = stdexec;
using Result = std::expected< int, int >;

struct Write
{
    using result_type            = Result;
    static constexpr bool writes = true;
#if CASE == 7 || CASE == 8
    static constexpr bool retry_safe = true;
#endif
    int data;
};

struct Session
{
#if CASE == 6 || CASE == 7
    static constexpr bool safeTransactionalWorkflowRetry = true;
    wf::TraceEffect       workflowEffect() const noexcept
    {
        return wf::TraceEffect::rolledBack;
    }
#endif
#if CASE != 4
    Result send( Write request )
    {
        return request.data;
    }
#else
    auto sendAsync
    (
        Write request,
        auto
    )
    {
        return sx::just( Result( request.data ) );
    }
#endif
    template< typename Body >
    auto transaction
    (
        Body body,
        wf:: Nesting
    )
    {
        return body();
    }
};

struct Mediator
{
    static constexpr bool parallelWorkflow  = true;
    static constexpr bool safeWorkflowRetry = true;
    template< typename >
    static constexpr auto parallelEffect = wf::ParallelEffect::pure;

#if CASE == 2
    Session  session;
    Session &syncWorkflowSession()
    {
        return session;
    }
#elif CASE != 1
    Session syncWorkflowSession()
    {
        return {};
    }
#endif
};

int main()
{
    auto write = wf::invoke< Write >
    (
        []( int n )
        {
            return Write{ n };
        }
    );
    auto scope = wf::transaction( write );
#if CASE == 3
    auto graph = wf::parallel( scope, scope );
#elif CASE == 5
    auto graph = wf::retry
    (
        3,
        scope,
        []( int )
        {
            return true;
        }
    );
#elif CASE == 6 || CASE == 8
    auto graph = wf::retryTransaction
    (
        2,
        scope,
        []( int )
        {
            return cqrs::RetryDecision::transient;
        }
    );
#elif CASE == 7
    auto inner = wf::retryTransaction
    (
        2,
        scope,
        []( int )
        {
            return cqrs::RetryDecision::transient;
        }
    );
    auto graph = wf::retryTransaction
    (
        2,
        wf::transaction( inner ),
        []( int )
        {
            return cqrs::RetryDecision::transient;
        }
    );
#else
    auto graph = scope;
#endif
    (void)wf::runAsync< int >( Mediator{}, graph, 1, sx::inline_scheduler{} );
}
