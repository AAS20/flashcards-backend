#include <cstdlib>
#include <expected>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <string>
#include <utility>
#if WORKFLOW_ASYNC
#include <stdexec/execution.hpp>
#include <exec/variant_sender.hpp>
import cqrs.workflow.execution;
#endif
import cqrs.workflow;
import errors;

namespace wf = cqrs::workflow;
struct Origin
{
    int                            code;
    std::unique_ptr< std::string > detail;
};
struct Root
{
    int         code;
    std::string detail;
    bool        operator==( const Root & ) const = default;
};
struct Boundary
{
};
struct WrongBoundary
{
};
using Result = std::expected< int, Root >;

template<>
struct errors::Converter< Origin, Root, Boundary >
{
    static Root apply( Origin &&error )
    {
        return { error.code, std::move( *error.detail ) };
    }
};

struct Child
{
    using result_type = std::expected< void, Origin >;
    int                   value;
    static constexpr bool writes = false;
};
struct Medium
{
    using result_type = Result;
    int input;
};
struct Mediator
{
    int               *calls;
    Child::result_type send( Child request )
    {
        ++*calls;
        if( request.value == -99 )
        {
            throw std::runtime_error( "workflow infrastructure fixture" );
        }
        if( request.value < 0 )
        {
            return std::unexpected( Origin{ -request.value, std::make_unique< std::string >( "owned detail" ) } );
        }
        return {};
    }
#if WORKFLOW_ASYNC
    auto sendAsync
    (
        Child request,
        auto
    )
    {
        using Choice = exec::
            variant_sender< decltype( stdexec::just( Child::result_type{} ) ), decltype( stdexec::just_stopped() ) >;
        if( request.value == 99 )
        {
            ++*calls;
            return Choice( stdexec::just_stopped() );
        }
        return Choice( stdexec::just( send( request ) ) );
    }
#endif
    wf::TraceError workflowErrorId( const Root &error ) const noexcept
    {
        return { 13, static_cast< unsigned >( error.code ) };
    }
};

template< typename Graph >
auto audited
(
    Mediator                              &m,
    const Graph                           &graph,
    int                                   input,
    const std::shared_ptr< wf::TraceLog > &trace
)
{
#if WORKFLOW_ASYNC
    auto outcome =
        stdexec::sync_wait( wf::runAsyncTraced< Root >( m, graph, input, stdexec::inline_scheduler{}, trace ) );
    if( !outcome )
    {
        std::abort();
    }
    return std::get< 0 >( std::move( *outcome ) );
#else
    return wf::runTraced< Root >( m, graph, input, *trace );
#endif
}

int main()
{
    int      calls = 0, fallbacks = 0, classified = 0;
    Mediator mediator{ &calls };
    auto     map = []( int n )
    {
        return Child{ n };
    };
#if CASE == 1
    auto child = wf::invoke< Child >( map );
#elif CASE == 2
    auto child = wf::invokeWithError< Child, WrongBoundary >( map );
#else
    auto child = wf::invokeWithError< Child, Boundary >( map );
#endif
    auto primary = child | wf::transform
    (
        []( wf::Unit )
                               {
                                   return 9;
                               }
    );
    auto graph   = wf::recover
    (
        primary,
        [&]( const Root &failure )
        {
            ++classified;
            return failure.code == 2;
        },
        wf::transform
        (
            [&]( const wf::RecoveryInput< int, Root > &args ) -> Result
            {
                ++fallbacks;
                if( args.error.detail != "owned detail" )
                {
                    return std::unexpected( Root{ 99, "lost detail" } );
                }
                return std::unexpected( Root{ 4, "secondary" } );
            }
        )
    );
    auto good       = audited( mediator, graph, 1, std::make_shared< wf::TraceLog >() );
    auto notMatched = audited( mediator, graph, -3, std::make_shared< wf::TraceLog >() );
    auto events     = std::make_shared< wf::TraceLog >();
    auto failed     = audited( mediator, graph, -2, events );
    if
    (
        good != 9                                                  ||
        notMatched != std::unexpected( Root{ 3, "owned detail" } ) ||
        failed != std::unexpected( Root{ 4, "secondary" } )        ||
        calls != 3                                                 ||
        fallbacks != 1
    )
    {
        return EXIT_FAILURE;
    }
    bool original = false, secondary = false;
    for( const auto &event : events->snapshot().events )
    {
        if( event.error.domain != 13 || event.state != wf::TraceState::rejected )
        {
            continue;
        }
        original |= event.path.id() == "root_0_0" && event.error.code == 2;
        secondary |= event.path.id() == "root_1" && event.error.code == 4;
    }
    if
    (
        !original  ||
        !secondary ||
        classified != 2
    )
    {
        return EXIT_FAILURE;
    }
    try
    {
        (void)audited( mediator, graph, -99, std::make_shared< wf::TraceLog >() );
        return EXIT_FAILURE;
    }
    catch( const std::runtime_error &error )
    {
        if( std::string_view( error.what() ) != "workflow infrastructure fixture" )
        {
            return EXIT_FAILURE;
        }
    }
#if WORKFLOW_ASYNC
    const auto stopped = stdexec::sync_wait
    (
        wf::runAsyncTraced< Root >
        (
            mediator,
            graph,
            99,
            stdexec::inline_scheduler{},
            std::make_shared< wf::TraceLog >()
        )
    );
    if( stopped || calls != 5 )
    {
        return EXIT_FAILURE;
    }
#else
    if( calls != 4 )
    {
        return EXIT_FAILURE;
    }
#endif
    return fallbacks == 1 && classified == 2 ? EXIT_SUCCESS : EXIT_FAILURE;
}
