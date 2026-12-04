#include <chrono>
#include <vector>
#include <cstdlib>
#include <expected>
#include <string>
#include <string_view>
#include <stdexcept>

import cqrs.workflow;

namespace wf = cqrs::workflow;

struct Fixture
{
    static constexpr bool safeWorkflowRetry = true;
    wf::TraceError        workflowErrorId( int error ) const noexcept
    {
        return { 17, static_cast< unsigned >( error ) };
    }
};

int main()
{
    Fixture      sender;
    wf::TraceLog log;
    int          executions = 0;
    auto         graph      = wf::branch
    (
        []( const std::string &x )
        {
            return !x.empty();
        },
        wf::transform
        (
            [&]( const std::string & ) -> std::expected< int, int >
            {
                ++executions;
                return std::unexpected( 11 );
            }
        ),
        wf::transform
        (
            [&]( const std::string & )
            {
                executions += 20;
                return 0;
            }
        )
    );
    auto result = wf::runTraced< int >( sender, graph, std::string( "sensitive fixture" ), log );
    auto copy   = log.snapshot();
    if
    (
        result != std::unexpected( 11 ) ||
        executions != 1                 ||
        copy.truncated                  ||
        copy.events.size() != 5
    )
    {
        return EXIT_FAILURE;
    }
    if
    (
        copy.events[0].path.id() != "root"               ||
        copy.events[1].state != wf::TraceState::skipped  ||
        copy.events[1].path.id() != "root_1"             ||
        copy.events[2].path.id() != "root_0"             ||
        copy.events[3].state != wf::TraceState::rejected ||
        copy.events[3].error.code != 11                  ||
        copy.events[4].error.domain != 17
    )
    {
        return EXIT_FAILURE;
    }
    for( std::size_t index = 0; index < copy.events.size(); ++index )
    {
        const auto &entry = copy.events[index];
        if
        (
            entry.sequence != index        ||
            entry.duration > entry.elapsed ||
            ( index && entry.elapsed < copy.events[index - 1].elapsed )
        )
        {
            return EXIT_FAILURE;
        }
    }
    wf::TraceLog limited( 2 );
    (void)wf::runTraced< int >( sender, graph, std::string( "sensitive fixture" ), limited );
    const auto slice = limited.snapshot();
    if( !slice.truncated || slice.events.size() != 2 )
    {
        return EXIT_FAILURE;
    }
    wf::TraceLog exception;
    try
    {
        (void)wf::runTraced< int >
        (
            sender,
            wf::transform
            (
                []( int ) -> int
                {
                    throw std::logic_error( "sensitive fixture" );
                }
            ),
            4,
            exception
        );
        return EXIT_FAILURE;
    }
    catch( const std::logic_error & )
    {
    }
    if( exception.snapshot().events.back().state != wf::TraceState::exception )
    {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
