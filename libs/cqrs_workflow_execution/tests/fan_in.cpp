#include <atomic>
#include <chrono>
#include <cstdlib>
#include <expected>
#include <latch>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>
#include <exec/static_thread_pool.hpp>
#include <stdexec/execution.hpp>

import cqrs.workflow;
import cqrs.workflow.execution;

namespace wf = cqrs::workflow;
namespace sx = stdexec;
using Result = std::expected< int, int >;

struct Read
{
    using result_type            = Result;
    static constexpr bool writes = false;
    int                   data;
    unsigned              agent;
    bool                  infrastructure;
};

struct State
{
    std::shared_ptr< wf::TraceLog > trace = std::make_shared< wf::TraceLog >( 32 );
    std::latch                      admitted{ 2 };
    std::atomic< unsigned >         finished{};
};

struct Mediator
{
    template< typename >
    static constexpr auto parallelEffect = wf::ParallelEffect::pure;

    static constexpr bool     parallelWorkflow = true;
    exec::static_thread_pool *pool;
    State                    *state;

    auto sendAsync
    (
        Read request,
        auto
    )
    {
        return sx::schedule( pool->get_scheduler_on_thread( request.agent ) ) |
               sx::then
               (
                   [state = state, request]() -> Result
                   {
                       state->admitted.arrive_and_wait();
                       if( request.agent == 0 )
                       {
                           const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds( 2 );
                           for( ;; )
                           {
                               bool settled = false;
                               for( const auto &event : state->trace->snapshot().events )
                               {
                                   if( event.path.id() == "root_1" && event.state != wf::TraceState::entered )
                                   {
                                       settled = true;
                                       break;
                                   }
                               }
                               if( settled )
                               {
                                   break;
                               }
                               if( std::chrono::steady_clock::now() > deadline )
                               {
                                   throw std::runtime_error( "settlement fixture timed out" );
                               }
                               std::this_thread::yield();
                           }
                       }
                       ++state->finished;
                       if( request.infrastructure )
                       {
                           throw std::runtime_error( "provider child failed" );
                       }
                       if( request.data < 0 )
                       {
                           return std::unexpected( -request.data );
                       }
                       return request.data;
                   }
               );
    }
};

int main()
{
    exec::static_thread_pool pool( 2 );
    auto                     graph = wf::parallel
    (
        wf::invoke< Read >
        (
            []( int n )
            {
                return Read{ n, 0, false };
            }
        ),
        wf::invoke< Read >
        (
            []( int n )
            {
                return Read{ n + 1, 1, n == -100 };
            }
        )
    );
    for( int input : { 4, -10, -100 } )
    {
        State state;
        try
        {
            auto joined = sx::sync_wait
            (
                wf::runAsyncTraced< int >( Mediator{ &pool, &state }, graph, input, pool.get_scheduler(), state.trace )
            );
            if( !joined || state.finished != 2 )
            {
                return EXIT_FAILURE;
            }
            const auto &result = std::get< 0 >( *joined );
            if( input == 4 && ( !result || *result != std::tuple{ 4, 5 } ) )
            {
                return EXIT_FAILURE;
            }
            if( input == -10 && result != std::unexpected( 10 ) )
            {
                return EXIT_FAILURE;
            }
            if( input == -100 )
            {
                return EXIT_FAILURE;
            }
        }
        catch( const std::runtime_error &error )
        {
            if
            (
                input != -100       ||
                state.finished != 2 ||
                std::string_view( error.what() ) != "provider child failed"
            )
            {
                return EXIT_FAILURE;
            }
        }
        int first = -1, second = -1, root = -1;
        for( const auto &event : state.trace->snapshot().events )
        {
            if( event.state == wf::TraceState::entered )
            {
                continue;
            }
            const auto id = event.path.id();
            if( id == "root_0" )
            {
                if( first != -1 )
                {
                    return EXIT_FAILURE;
                }
                first = static_cast< int >( event.sequence );
            }
            if( id == "root_1" )
            {
                if( second != -1 )
                {
                    return EXIT_FAILURE;
                }
                second = static_cast< int >( event.sequence );
            }
            if( id == "root" )
            {
                if( root != -1 )
                {
                    return EXIT_FAILURE;
                }
                root = static_cast< int >( event.sequence );
            }
        }
        if( !( 0 <= second && second < first && first < root ) )
        {
            return EXIT_FAILURE;
        }
    }
    return EXIT_SUCCESS;
}
