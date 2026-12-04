#include <cstdlib>
#include <expected>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <tuple>
#if WORKFLOW_ASYNC
#include <stdexec/execution.hpp>
import cqrs.workflow.execution;
#endif
import cqrs.workflow;

namespace wf = cqrs::workflow;
using Result = std::expected< int, int >;

struct Read
{
    using result_type            = Result;
    static constexpr bool writes = false;
    int                   data;
};

struct Fixture
{
    Result send( Read request ) const
    {
        if( request.data == 2 )
        {
            throw std::runtime_error( "unexported dispatch detail" );
        }
        if( request.data == 3 )
        {
            return std::unexpected( 71 );
        }
        return request.data;
    }

#if WORKFLOW_ASYNC
    auto sendAsync
    (
        Read message,
        auto
    ) const
    {
        return stdexec::just( send( message ) );
    }
#endif

    wf::TraceError workflowErrorId( int code ) const noexcept
    {
        return { 6, static_cast< unsigned >( code ) };
    }
};

int main()
{
    const auto graph = wf::invoke< Read >
    (
        []( int value )
                           {
                               if( value == 1 )
                               {
                                   throw std::invalid_argument( "unexported map detail" );
                               }
                               return Read{ value };
                           }
    ) |
                       wf::transform
                       (
                           []( int result )
                           {
                               return result + 1;
                           }
                       );
    Fixture    fixture;
    for( int input : { 1, 2, 3, 4 } )
    {
        auto trace = std::make_shared< wf::TraceLog >( 32 );
        try
        {
#if WORKFLOW_ASYNC
            const auto outcome = stdexec::sync_wait
            (
                wf::runAsyncTraced< int >( fixture, graph, input, stdexec::inline_scheduler{}, trace )
            );
            if( !outcome )
            {
                return EXIT_FAILURE;
            }
            const auto &result = std::get< 0 >( *outcome );
#else
            const auto result = wf::runTraced< int >( fixture, graph, input, *trace );
#endif
            if
            (
                ( input == 3 && result != std::unexpected( 71 ) ) ||
                ( input == 4 && result != 5 )                     ||
                input < 3
            )
            {
                return EXIT_FAILURE;
            }
        }
        catch( const std::exception &error )
        {
            if
            (
                input > 2 ||
                std::string_view( error.what() ) !=
                                 ( input == 1 ? "unexported map detail" : "unexported dispatch detail" )
            )
            {
                return EXIT_FAILURE;
            }
        }

        bool     correct        = false;
        unsigned terminalEvents = 0;
        for( const auto &event : trace->snapshot().events )
        {
            if( event.path.id() != "root_0" || event.state == wf::TraceState::entered )
            {
                continue;
            }
            ++terminalEvents;
            const auto stage    = input == 1 ? wf::TraceStage::mapping : wf::TraceStage::dispatch;
            const auto terminal = input <= 2   ? wf::TraceState::exception
                                  : input == 3 ? wf::TraceState::rejected
                                               : wf::TraceState::completed;
            correct = event.stage == stage && event.state == terminal &&
                      event.error.domain == ( input == 3 ? 6u : 0u ) && event.error.code == ( input == 3 ? 71u : 0u );
        }
        if( !correct || terminalEvents != 1 )
        {
            return EXIT_FAILURE;
        }
    }
    return EXIT_SUCCESS;
}
