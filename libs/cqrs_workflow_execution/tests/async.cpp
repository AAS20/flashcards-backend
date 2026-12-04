#include <atomic>
#include <cstdlib>
#include <expected>
#include <latch>
#include <meta>
#include <memory>
#include <tuple>
#include <vector>
#include <exec/static_thread_pool.hpp>
#include <stdexec/execution.hpp>

import cqrs;
import cqrs.execution;
import cqrs.workflow;
import cqrs.workflow.execution;

namespace ex = cqrs::execution;
namespace wf = cqrs::workflow;
namespace sx = stdexec;

namespace fixture
{

using Result = std::expected< int, int >;

struct[[= cqrs::Query{}]]
Query
{
    using result_type = Result;
    int         n;
    bool        wait;
    std::size_t agent;
};

struct State
{
    std::latch         overlapped{ 2 };
    std::atomic< int > runs{};
};

struct Context
{
    State &state;
};

[[= cqrs::Handler<>{}]]
Result load
(
    const Query &message,
    Context     &context
)
{
    ++context.state.runs;
    if( message.wait )
    {
        context.state.overlapped.arrive_and_wait();
    }
    return message.n < 0 ? Result( std::unexpected( -message.n ) ) : Result( message.n );
}

using Config = cqrs::Configuration< Context, cqrs::Discovery< ^^fixture > >;
}

template< typename Core >
struct ParallelMediator
{
    template< typename >
    static constexpr auto parallelEffect = wf::ParallelEffect::pure;

    static constexpr bool     parallelWorkflow  = true;
    static constexpr bool     safeWorkflowRetry = true;
    Core                      core;
    exec::static_thread_pool &pool;

    auto sendAsync
    (
        fixture::Query query,
        auto
    ) const
    {
        const auto agent = query.agent;
        return core.sendAsync( std::move( query ), pool.get_scheduler_on_thread( agent ) );
    }
};

int main()
{
    exec::static_thread_pool pool( 2 );
    fixture::State           state;
    auto                     core = ex::makeMediator< fixture::Config >
    (
        [&]
        {
            return fixture::Context{ state };
        }
    );
    auto mediator = ParallelMediator{ core, pool };
    auto parallel = wf::parallel
    (
        wf::invoke< fixture::Query >
                        (
                            []( int n )
                            {
                                return fixture::Query{ n, true, 0 };
                            }
                        ),
        wf::invoke< fixture::Query >
                        (
                            []( int n )
                            {
                                return fixture::Query{ n + 2, true, 1 };
                            }
                        )
    ) |
                    wf::transform
                    (
                        []( std::tuple< int, int > values )
                        {
                            return std::get< 0 >( values ) + std::get< 1 >( values );
                        }
                    );
    auto sender   = wf::runAsync< int >( mediator, parallel, 20, pool.get_scheduler() );
    if( state.runs != 0 )
    {
        return EXIT_FAILURE;
    }
    auto joined = sx::sync_wait( std::move( sender ) );
    if
    (
        !joined                        ||
        std::get< 0 >( *joined ) != 42 ||
        state.runs != 2
    )
    {
        return EXIT_FAILURE;
    }

    auto ordered = wf::parallel
    (
        wf::invoke< fixture::Query >
        (
            []( int )
            {
                return fixture::Query{ -71, false, 0 };
            }
        ),
        wf::invoke< fixture::Query >
        (
            []( int )
            {
                return fixture::Query{ -11, false, 1 };
            }
        )
    );
    auto failed = sx::sync_wait( wf::runAsync< int >( mediator, ordered, 0, pool.get_scheduler() ) );
    if
    (
        !failed                                           ||
        std::get< 0 >( *failed ) != std::unexpected( 71 ) ||
        state.runs != 4
    )
    {
        return EXIT_FAILURE;
    }

    sx::inplace_stop_source source;
    (void)source.request_stop();
    auto work = wf::runAsync< int >( mediator, parallel, 0, pool.get_scheduler() );
    auto stopped =
        sx::sync_wait( sx::write_env( std::move( work ), sx::prop{ sx::get_stop_token, source.get_token() } ) );
    if( stopped || state.runs != 4 )
    {
        return EXIT_FAILURE;
    }

    struct Start
    {
    };
    struct Read
    {
    };
    struct Total
    {
    };
    auto graph = wf::graph
    (
        wf::node< Total >
        (
            wf::transform
            (
                []( auto ports )
                {
                    return std::get< 0 >( ports ) + std::get< 1 >( ports );
                }
            ),
            wf::from< Start, Read >()
        ),
        wf::node< Read >
        (
            wf::invoke< fixture::Query >
            (
                []( int n )
                {
                    return fixture::Query{ n + 4, false, 1 };
                }
            ),
            wf::from< Start >()
        ),
        wf::node< Start >
        (
            wf::transform
            (
                []( const auto &n )
                {
                    return *n;
                }
            ),
            wf::input()
        ),
        wf::output< Total >()
    );
    wf::Terminal terminal = wf::Terminal::exception;
    auto         scoped   = wf::finally
    (
        graph,
        [&]( wf::Terminal end ) noexcept
        {
            terminal = end;
        }
    );
    auto dag =
        sx::sync_wait( wf::runAsync< int >( mediator, scoped, std::make_unique< int >( 19 ), pool.get_scheduler() ) );
    if
    (
        !dag                              ||
        std::get< 0 >( *dag ) != 42       ||
        terminal != wf::Terminal::success ||
        state.runs != 5
    )
    {
        return EXIT_FAILURE;
    }

    auto query = wf::invoke< fixture::Query >
    (
        []( int n )
        {
            return fixture::Query{ n, false, 1 };
        }
    );
    auto each = wf::forEach< 2 >
    (
        query,
        []
        (
            std:: size_t,
            std:: size_t
        )
        {
            return 73;
        }
    );
    auto list = sx::sync_wait( wf::runAsync< int >( mediator, each, std::vector{ 4, 8 }, pool.get_scheduler() ) );
    if
    (
        !list                                         ||
        std::get< 0 >( *list ) != std::vector{ 4, 8 } ||
        state.runs != 7
    )
    {
        return EXIT_FAILURE;
    }
    auto tooMany =
        sx::sync_wait( wf::runAsync< int >( mediator, each, std::vector{ 4, 8, 10 }, pool.get_scheduler() ) );
    if
    (
        !tooMany                                           ||
        std::get< 0 >( *tooMany ) != std::unexpected( 73 ) ||
        state.runs != 7
    )
    {
        return EXIT_FAILURE;
    }

    auto recover = wf::recover
    (
        query,
        []( int error )
        {
            return error == 4;
        },
        wf::transform
        (
            []( const auto &problem )
            {
                return problem.error - problem.input;
            }
        )
    );
    auto recovered = sx::sync_wait( wf::runAsync< int >( mediator, recover, -4, pool.get_scheduler() ) );
    if
    (
        !recovered                       ||
        std::get< 0 >( *recovered ) != 8 ||
        state.runs != 8
    )
    {
        return EXIT_FAILURE;
    }

    auto retry = wf::retry
    (
        3,
        query,
        []( int error )
        {
            return error == 4;
        }
    );
    auto failedAgain = sx::sync_wait( wf::runAsync< int >( mediator, retry, -4, pool.get_scheduler() ) );
    if
    (
        !failedAgain                                          ||
        std::get< 0 >( *failedAgain ) != std::unexpected( 4 ) ||
        state.runs != 11
    )
    {
        return EXIT_FAILURE;
    }
    auto select = wf::switchOn
    (
        []( int n )
        {
            return n;
        },
        wf::transform
        (
            []( int )
            {
                return -1;
            }
        ),
        wf::caseOf< 2 >( query )
    );
    auto selected = sx::sync_wait( wf::runAsync< int >( mediator, select, 2, pool.get_scheduler() ) );
    if
    (
        !selected                       ||
        std::get< 0 >( *selected ) != 2 ||
        state.runs != 12
    )
    {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
