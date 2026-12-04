#include <cstdlib>
#include <expected>
#include <string_view>
#include <tuple>

import cqrs.workflow;

namespace wf = cqrs::workflow;
struct A
{
};
struct B
{
};
struct C
{
};
struct Join
{
};
struct Sender
{
};

int main()
{
    int  later = 0;
    auto stop  = wf::transform
    (
        []( int ) -> std::expected< int, int >
        {
            return std::unexpected( 13 );
        }
    );
    auto shouldSkip = wf::transform
    (
        [&]( int n )
        {
            ++later;
            return n * 2;
        }
    );
    auto graph = wf::graph
    (
        wf::node< A >( stop, wf::input() ),
        wf::node< B >( shouldSkip, wf::from< A >() ),
        wf::node< C >( shouldSkip, wf::input() ),
        wf::node< Join >
        (
            wf::transform
            (
                []( const auto &ports )
                {
                    return std::get< 0 >( ports ) + std::get< 1 >( ports );
                }
            ),
            wf::from< B, C >()
        ),
        wf::output< Join >()
    );
    wf::TraceLog log;
    Sender       sender;
    auto         result = wf::runTraced< int >( sender, graph, 42, log );
    if( result != std::unexpected( 13 ) || later )
    {
        return EXIT_FAILURE;
    }
    bool dependent = false, independent = false, transitive = false;
    for( const auto &event : log.snapshot().events )
    {
        if( event.state != wf::TraceState::skipped )
        {
            continue;
        }
        dependent |= event.path.id() == "root_1" && event.skip == wf::TraceSkip::dependencyFailed;
        independent |= event.path.id() == "root_2" && event.skip == wf::TraceSkip::failFast;
        transitive |= event.path.id() == "root_3" && event.skip == wf::TraceSkip::dependencyFailed;
    }
    if
    (
        !dependent   ||
        !independent ||
        !transitive
    )
    {
        return EXIT_FAILURE;
    }
    const auto   fanout = wf::parallel( stop, shouldSkip, shouldSkip );
    wf::TraceLog fanoutLog;
    const auto   stopped = wf::runTraced< int >( sender, fanout, 42, fanoutLog );
    if( stopped != std::unexpected( 13 ) || later != 0 )
    {
        return EXIT_FAILURE;
    }
    unsigned skipped = 0;
    for( const auto &event : fanoutLog.snapshot().events )
    {
        if( event.state == wf::TraceState::skipped && event.skip == wf::TraceSkip::failFast )
        {
            if( event.path.id() == "root_1" )
            {
                skipped |= 1;
            }
            else if( event.path.id() == "root_2" )
            {
                skipped |= 2;
            }
        }
    }
    return skipped == 3 ? EXIT_SUCCESS : EXIT_FAILURE;
}
