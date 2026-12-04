module;
#include <concepts>
#include <optional>
#include <type_traits>
#include <utility>
#include <exec/repeat_until.hpp>
#include <exec/unless_stop_requested.hpp>
#include <stdexec/execution.hpp>

export module cqrs.workflow.execution:transaction_replay;
import cqrs;
import cqrs.workflow;

namespace cqrs::workflow::async_detail
{

namespace sx = ::stdexec;

template< typename Input, typename Result >
struct TransactionReplayFrame
{
    Input                   seed;
    unsigned                attempt{};
    std::optional< Result > last;
};

template
<
    typename Error,
    typename Mediator,
    typename Node,
    typename In,
    typename Scheduler,
    typename Trace
>
auto runAffineReplay
(
    Mediator        &mediator,
    const Node      &node,
    In              &&input,
    const Scheduler &scheduler,
    Trace           trace
)
{
    using Input   = std::remove_cvref_t< In >;
    using Session = decltype( mediator.syncWorkflowSession() );
    static_assert
    (
        std::copy_constructible< Input >,
        "cqrs workflow: retry requires an independently replayable input"
    );
    constexpr bool confirmedSession = !std::is_reference_v< Session > && requires( const Session &session ) {
        requires Session::safeTransactionalWorkflowRetry;
        { session.workflowEffect() } noexcept -> std::same_as< TraceEffect >;
    };
    constexpr bool safeBody = transactionRetryBodyIsSafe< decltype( node.child.child ) >;
    static_assert
    (
        confirmedSession,
        "cqrs workflow: transaction replay requires explicit rollback confirmation and an owned session"
    );
    static_assert( safeBody, "cqrs workflow: transaction replay forbids nested ownership, retry or an unsafe request" );
    if constexpr( confirmedSession && safeBody )
    {
        validateTransactionalReplay( node.maximum, node.child.nesting );
        using Result = decltype( run< Error >( std::declval< Session & >(), node.child, std::declval< Input >() ) );
        using Frame  = TransactionReplayFrame< Input, Result >;
        return sx::let_value
        (
            sx::just( Frame{ Input( std::as_const( input ) ) } ),
            [
                &mediator,
                &node,
                &scheduler,
                trace
            ]( Frame &frame )
            {
                auto attempt = sx::then
                (
                    sx::just(),
                    [
                        &mediator,
                        &node,
                        &frame,
                        trace
                    ]
                    {
                        auto session = mediator.syncWorkflowSession();
                        ++frame.attempt;
                        auto outcome = [&]
                        {
                            if constexpr( Trace::enabled )
                            {
                                return runTraced< Error >
                                (
                                    session,
                                    node.child,
                                    Input( frame.seed ),
                                    *trace.log,
                                    trace.path.child( 0 ),
                                    frame.attempt
                                );
                            }
                            else
                            {
                                return run< Error >( session, node.child, Input( frame.seed ) );
                            }
                        }();
                        const bool done =
                            outcome || frame.attempt >= node.maximum ||
                            session.workflowEffect() != TraceEffect::rolledBack ||
                            transactionReplayDecision( node.transient, std::as_const( outcome.error() ) ) !=
                                cqrs::RetryDecision::transient;
                        frame.last.emplace( std::move( outcome ) );
                        return done;
                    }
                );
                auto admitted = exec::unless_stop_requested
                (
                    sx::starts_on( scheduler, exec::unless_stop_requested( std::move( attempt ) ) )
                );
                return exec::repeat_until( std::move( admitted ) ) | sx::then
                (
                    [&frame]
                                                                         {
                                                                             return std::move( *frame.last );
                                                                         }
                );
            }
        );
    }
}

}
