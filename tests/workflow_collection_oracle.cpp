#include <array>
#include <cstdlib>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
#if WORKFLOW_ASYNC
#include <stdexec/execution.hpp>
import cqrs.workflow.execution;
#endif
import cqrs.workflow;

namespace wf = cqrs::workflow;
struct Empty
{
};

// The fixtures carry their projections and all backing state by value.
template< typename Range >
struct OwnedFixtureRange
{
    Range values;
    auto  begin() const
    {
        return values.begin();
    }
    auto end() const
    {
        return values.end();
    }
    auto size() const
    {
        return values.size();
    }
};

template< typename Graph, typename Input >
auto runCase
(
    const Graph &graph,
    Input       input
)
{
#if WORKFLOW_ASYNC
    auto result =
        stdexec::sync_wait( wf::runAsync< int >( Empty{}, graph, std::move( input ), stdexec::inline_scheduler{} ) );
    if( !result )
    {
        std::abort();
    }
    return std::get< 0 >( std::move( *result ) );
#else
    Empty empty;
    return wf::run< int >( empty, graph, std::move( input ) );
#endif
}

int main()
{
    std::vector< int > admitted;
    auto               each = wf::forEach< 3 >
    (
        wf::transform
        (
            [&]( int n ) -> std::expected< int, int >
            {
                admitted.push_back( n );
                if( n < 0 )
                {
                    return std::unexpected( 73 );
                }
                return n * 2;
            }
        ),
        []
        (
            std::size_t count,
            std::size_t max
        )
        {
            return count > max ? 19 : 23;
        }
    );
    auto zero = runCase( each, std::vector< int >{} );
    if
    (
        !zero          ||
        !zero->empty() ||
        !admitted.empty()
    )
    {
        return EXIT_FAILURE;
    }
    auto oversized = runCase( each, std::vector{ 1, 2, 3, 4 } );
    if( oversized != std::unexpected( 19 ) || !admitted.empty() )
    {
        return EXIT_FAILURE;
    }
    auto failed = runCase( each, std::vector{ 3, -2, 7 } );
    if( failed != std::unexpected( 73 ) || admitted != std::vector{ 3, -2 } )
    {
        return EXIT_FAILURE;
    }
    admitted.clear();
    auto success = runCase( each, std::vector{ 8, 5, 3 } );
    if
    (
        !success                             ||
        *success != std::vector{ 16, 10, 6 } ||
        admitted != std::vector{ 8, 5, 3 }
    )
    {
        return EXIT_FAILURE;
    }

    const auto boundError = []
    (
        std::size_t count,
        std::size_t limit
    )
    {
        return count > limit ? 73 : 74;
    };
    auto fromValues = wf::forEach< 3 >
    (
        wf::transform
        (
            []( int &&value )
            {
                return value * 2;
            }
        ),
        boundError
    );
    auto values = runCase( fromValues, OwnedFixtureRange{ std::views::iota( 1, 4 ) } );
    if( !values || *values != std::vector{ 2, 4, 6 } )
    {
        return EXIT_FAILURE;
    }
    const auto proxy = [backing = std::array{ 5, 6, 7 }]( int index )
    {
        return std::cref( backing[index] );
    };
    auto proxies   = OwnedFixtureRange{ std::views::iota( 0, 3 ) | std::views::transform( proxy ) };
    auto fromProxy = wf::forEach< 3 >
    (
        wf::transform
        (
            []( std::reference_wrapper< const int > &&item )
            {
                return item.get();
            }
        ),
        boundError
    );
    auto proxyValues = runCase( fromProxy, proxies );
    if( !proxyValues || *proxyValues != std::vector{ 5, 6, 7 } )
    {
        return EXIT_FAILURE;
    }

    auto       current     = std::make_shared< std::weak_ptr< int > >();
    const auto materialize = [current]( int value )
    {
        auto owner = std::make_shared< int >( value );
        *current   = owner;
        return owner;
    };
    auto generated = OwnedFixtureRange{ std::views::iota( 1, 4 ) | std::views::transform( materialize ) };
    auto owning    = wf::forEach< 3 >
    (
        wf::transform
        (
            [current]( const std::shared_ptr< int > & )
            {
                auto live = current->lock();
                return live ? *live : -1;
            }
        ),
        boundError
    );
    auto owned = runCase( owning, generated );
    if
    (
        !owned                           ||
        *owned != std::vector{ 1, 2, 3 } ||
        !current->expired()
    )
    {
        return EXIT_FAILURE;
    }

    int  seen     = 0;
    auto filtered = wf::filter
    (
        [&]( const std::unique_ptr< int > &n )
        {
            ++seen;
            return *n > 0;
        }
    );
    auto       absent   = runCase( filtered, std::make_unique< int >( -1 ) );
    auto       owner    = std::make_unique< int >( 17 );
    const int *identity = owner.get();
    auto       present  = runCase( filtered, std::move( owner ) );
    if
    (
        seen != 2                       ||
        !absent                         ||
        *absent                         ||
        !present                        ||
        !*present                       ||
        ( **present ).get() != identity ||
        ***present != 17
    )
    {
        return EXIT_FAILURE;
    }

    int selections = 0, matched = 0, fallback = 0;
    enum class Key
    {
        known
    };
    auto select = wf::switchOn
    (
        [&]( int n )
        {
            ++selections;
            return static_cast< Key >( n );
        },
        wf::transform
        (
            [&]( int )
            {
                ++fallback;
                return -9;
            }
        ),
        wf::caseOf< Key::known >( wf::transform
        (
            [&]( int )
            {
                ++matched;
                return 5;
            }
        ) )
    );
    if
    (
        runCase( select, 0 ) != 5    ||
        runCase( select, 100 ) != -9 ||
        selections != 2              ||
        matched != 1                 ||
        fallback != 1
    )
    {
        return EXIT_FAILURE;
    }

#if !WORKFLOW_ASYNC
    Empty empty;
    auto  repeated = wf::subgraph
    (
        wf::transform
        (
            []( int v )
            {
                return v + 1;
            }
        )
    );
    wf::TraceLog            log;
    auto                    value = wf::runTraced< int >( empty, wf::sequence( repeated, repeated ), 3, log );
    std::set< std::string > paths;
    for( const auto &event : log.snapshot().events )
    {
        if( event.kind == wf::Kind::transform && event.state == wf::TraceState::entered )
        {
            paths.insert( event.path.id() );
        }
    }
    if( value != 5 || paths != std::set< std::string >{ "root_0_0", "root_1_0" } )
    {
        return EXIT_FAILURE;
    }
#endif
    return EXIT_SUCCESS;
}
