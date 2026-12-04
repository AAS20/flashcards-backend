#include <cstdlib>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#if WORKFLOW_ASYNC
#include <stdexec/execution.hpp>
import cqrs.workflow.execution;
#endif
import cqrs.workflow;

namespace wf = cqrs::workflow;
struct Fixture
{
#if WORKFLOW_ASYNC
    template< typename >
    static constexpr auto parallelEffect = wf::ParallelEffect::pure;

#endif
    static constexpr bool parallelWorkflow = true;
};

int main()
{
    Fixture mediator;
#if CASE == 1
    auto view = wf::transform
    (
        []( const std::string &text )
        {
            return std::string_view( text );
        }
    );
    (void)wf::run< int >( mediator, view, std::string( "temporary" ) );
#elif CASE == 2
    auto nested = wf::transform
    (
        []( const std::string &text ) -> std::expected< std::optional< std::tuple< std::span< const char > > >, int >
        {
            return std::optional{ std::tuple{ std::span< const char >( text ) } };
        }
    );
    (void)wf::run< int >( mediator, nested, std::string( "temporary" ) );
#elif CASE == 3
    auto length = wf::transform
    (
        []( std::string_view v )
        {
            return v.size();
        }
    );
    (void)wf::runAsync< int >( mediator, length, std::string_view( "not owned" ), stdexec::inline_scheduler{} );
#else
    auto       owner    = std::make_unique< int >( 21 );
    const int *identity = owner.get();
    auto       first    = wf::parallel
    (
        wf::transform
        (
            [identity]( const std::unique_ptr< int > &p )
            {
                return p.get() == identity ? *p : -100;
            }
        ),
        wf::transform
        (
            [identity]( const std::unique_ptr< int > &p )
            {
                return p.get() == identity ? *p * 2 : -200;
            }
        )
    );
    auto graph =
        wf::retain( first ) |
        wf::transform
        (
            []( auto values )
            {
                auto [pointer, observations] = std::move( values );
                return std::tuple{ std::move( pointer ), std::get< 0 >( observations ), std::get< 1 >( observations ) };
            }
        );
#if WORKFLOW_ASYNC
    auto complete =
        stdexec::sync_wait( wf::runAsync< int >( mediator, graph, std::move( owner ), stdexec::inline_scheduler{} ) );
    if( !complete )
    {
        return EXIT_FAILURE;
    }
    auto result = std::get< 0 >( std::move( *complete ) );
#else
    auto result = wf::run< int >( mediator, graph, std::move( owner ) );
#endif
    if( !result || owner )
    {
        return EXIT_FAILURE;
    }
    const auto &[pointer, a, b] = *result;
    if
    (
        pointer.get() != identity ||
        a != 21                   ||
        b != 42
    )
    {
        return EXIT_FAILURE;
    }
#endif
    return EXIT_SUCCESS;
}
