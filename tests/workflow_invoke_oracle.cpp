#include <cstdlib>
#include <expected>
#include <type_traits>
#include <tuple>
#if WORKFLOW_ASYNC
#include <stdexec/execution.hpp>
import cqrs.workflow.execution;
#endif
import cqrs.workflow;
import errors;

namespace wf = cqrs::workflow;

struct ChildError
{
};
struct RootError
{
};
struct Boundary
{
};
struct Converted
{
    operator RootError() const
    {
        return {};
    }
};

template<>
struct errors::Converter< ChildError, RootError, Boundary >
{
#if CASE == 3
    static Converted apply( ChildError )
    {
        return {};
    }
#else
    static RootError apply( ChildError )
    {
        return {};
    }
#endif
};

struct Request
{
    using result_type = std::expected< int, ChildError >;
    int data;
};

struct Other
{
    int data;
        operator Request() const
    {
        return { data };
    }
};

struct Mediator
{
#if CASE == 2
    using Result = std::expected< short, ChildError >;
#else
    using Result = Request::result_type;
#endif

    Result send( Request request ) const
    {
        if( request.data < 0 )
        {
            return std::unexpected( ChildError{} );
        }
        return Result( request.data );
    }

#if WORKFLOW_ASYNC
    auto sendAsync
    (
        Request request,
        auto
    ) const
    {
        return stdexec::just( send( request ) );
    }
#endif
};

int main()
{
    const auto graph = wf::invokeWithError< Request, Boundary >
    (
        []( int n )
        {
#if CASE == 1
            return Other{ n };
#else
            return Request{ n };
#endif
        }
    );

    Mediator mediator;
    auto     run = [&]( int n )
    {
#if WORKFLOW_ASYNC
        return std::get< 0 >
        (
            *stdexec::sync_wait( wf::runAsync< RootError >( mediator, graph, n, stdexec::inline_scheduler{} ) )
        );
#else
        return wf::run< RootError >( mediator, graph, n );
#endif
    };
    static_assert( std::is_same_v< decltype( run( 7 ) ), std::expected< int, RootError > > );
    const auto good = run( 7 );
    return good && *good == 7 && !run( -1 ) ? EXIT_SUCCESS : EXIT_FAILURE;
}
