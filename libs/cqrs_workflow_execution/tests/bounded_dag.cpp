#include <array>
#include <atomic>
#include <concepts>
#include <cstdlib>
#include <expected>
#include <latch>
#include <tuple>
#include <exec/static_thread_pool.hpp>
#include <stdexec/execution.hpp>

import cqrs.workflow;
import cqrs.workflow.execution;

namespace wf = cqrs::workflow;
namespace sx = stdexec;
using Result = std::expected< int, int >;

enum Stage : unsigned
{
    root,
    left,
    right,
    tail,
    join
};

struct Request
{
    using result_type            = Result;
    static constexpr bool writes = false;
    int                   data;
    Stage                 stage;
};

struct Input
{
    Stage stage;

    Request operator()( int value ) const
    {
        return { value, stage };
    }
};

struct Output
{
    Request operator()( const auto &ports ) const
    {
        return { std::get< 0 >( ports ) + std::get< 1 >( ports ) + std::get< 2 >( ports ), join };
    }
};

struct State
{
    std::array< std::atomic< unsigned >, 5 > calls{};
    std::latch                               ready{ 2 };
    std::latch                               observed{ 2 };
    std::atomic< unsigned >                  active{};
    std::atomic< unsigned >                  completed{};
    std::atomic< bool >                      incorrect{};
    bool                                     reject{};
};

struct Mediator
{
    static constexpr bool parallelWorkflow = true;
#if CASE == 1
    static constexpr std::size_t parallelNamedWorkflowLimit = 17;
#else
    static constexpr std::size_t parallelNamedWorkflowLimit = 2;
#endif

    template< typename T >
    static constexpr auto parallelEffect =
        std::same_as< T, Request > || std::same_as< T, Input > || std::same_as< T, Output >
            ? wf::ParallelEffect::pure
            : wf::ParallelEffect::unknown;

    exec::static_thread_pool *pool;
    State                    *state;

    auto sendAsync
    (
        Request request,
        auto
    ) const
    {
        const auto agent = request.stage == right ? 1u : 0u;
        return sx::schedule( pool->get_scheduler_on_thread( agent ) ) |
               sx::then
               (
                   [state = state, request]() -> Result
                   {
                       const auto stage = request.stage;
                       if( ++state->calls[stage] != 1 )
                       {
                           state->incorrect = true;
                       }
                       const auto done = state->completed.load();
                       if( stage == left || stage == right )
                       {
                           if( ( done & 1u ) == 0 )
                           {
                               state->incorrect = true;
                           }
                           ++state->active;
                           state->ready.arrive_and_wait();
                           if( state->active != 2 || state->calls[tail] != 0 )
                           {
                               state->incorrect = true;
                           }
                           state->observed.arrive_and_wait();
                           --state->active;
                       }
                       if( stage == tail && ( done != 7 || state->active != 0 ) )
                       {
                           state->incorrect = true;
                       }
                       if( stage == join && done != 15 )
                       {
                           state->incorrect = true;
                       }
                       state->completed.fetch_or( 1u << stage );
                       if( state->reject && stage == left )
                       {
                           return std::unexpected( 83 );
                       }
                       if( state->reject && stage == right )
                       {
                           return std::unexpected( 17 );
                       }
                       return request.data + 1;
                   }
               );
    }
};

struct Root
{
};
struct Left
{
};
struct Right
{
};
struct Tail
{
};
struct Join
{
};

int main()
{
    exec::static_thread_pool pool( 2 );
    const auto               plan = wf::graph
    (
        wf::node< Join >( wf::invoke< Request >( Output{} ), wf::from< Left, Right, Tail >() ),
        wf::node< Left >( wf::invoke< Request >( Input{ left } ), wf::from< Root >() ),
        wf::node< Right >( wf::invoke< Request >( Input{ right } ), wf::from< Root >() ),
        wf::node< Tail >( wf::invoke< Request >( Input{ tail } ), wf::from< Root >() ),
        wf::node< Root >( wf::invoke< Request >( Input{ root } ), wf::input() ),
        wf::output< Join >()
    );
    for( bool rejected : { false, true } )
    {
        State state;
        state.reject = rejected;
        const auto completion =
            sx::sync_wait( wf::runAsync< int >( Mediator{ &pool, &state }, plan, 11, pool.get_scheduler() ) );
        if
        (
            !completion     ||
            state.incorrect ||
            state.active != 0
        )
        {
            return EXIT_FAILURE;
        }
        const auto &outcome = std::get< 0 >( *completion );
        if( rejected )
        {
            if
            (
                outcome != std::unexpected( 83 ) ||
                state.completed != 7             ||
                state.calls[tail] != 0           ||
                state.calls[join] != 0
            )
            {
                return EXIT_FAILURE;
            }
        }
        else if( outcome != 40 || state.completed != 31 )
        {
            return EXIT_FAILURE;
        }
    }
    return EXIT_SUCCESS;
}
