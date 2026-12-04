module;
#include <expected>
#include <meta>
#include <string>
#include <type_traits>

export module workflow.test.registered;
import cqrs;
import cqrs.workflow;

namespace wf = cqrs::workflow;

export namespace fixture
{
using R = std::expected< int, int >;
struct Context
{
    int         calls = 0;
    std::string policyTrace;
};

struct[[= cqrs::Query{}]]
Input
{
    using result_type = R;
    int n;
};
struct[[= cqrs::Query{}]]
Source
{
    using result_type = R;
    int n;
};
struct[[= cqrs::Query{}]]
Second
{
    using result_type = R;
    int n;
};

struct Track
{
    using cqrs_policy = cqrs::MandatoryPolicy;
};

struct[[= cqrs::Behavior{ 5 }]]
Monitor
{
    using policy_type = Track;

    template< typename Request >
    R handle
    (
        Request &,
        Context &context,
        auto next,
        Track
    )
    {
        const auto token = std::is_same_v< Request, Input > ? 'O' : std::is_same_v< Request, Source > ? 'S' : 'T';
        context.policyTrace += token;
        auto result = next();
        context.policyTrace += static_cast< char >( token - 'A' + 'a' );
        return result;
    }
};

[[= cqrs::Handler<>{}]]
R source
(
    const Source &request,
    Context      &context
)
{
    ++context.calls;
    if( request.n < 0 )
    {
        return std::unexpected( 83 );
    }
    return request.n + 1;
}
[[= cqrs::Handler<>{}]]
R second
(
    const Second &request,
    Context      &context
)
{
    ++context.calls;
    return request.n + 1;
}

[[= cqrs::Workflow< Input >{}]]
consteval auto fixtureWorkflow()
{
    return wf::invoke< Source >
    (
        []( const Input &request )
               {
                   return Source{ request.n };
               }
    ) |
           wf::invoke< Second >
           (
               []( int n )
               {
                   return Second{ n };
               }
           ) |
           wf::transform
           (
               []( int n )
               {
                   return n * 2;
               }
           );
}

}

export namespace workflowAlias = fixture;
