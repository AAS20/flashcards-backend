#include <expected>
#include <meta>
#include <exec/inline_scheduler.hpp>

import cqrs;
import cqrs.workflow;
import cqrs.workflow.execution;

namespace wf = cqrs::workflow;
namespace fixture
{

struct Context
{
};

struct[[= cqrs::Query{}]]
Root
{
    using result_type = std::expected< int, int >;
};

#if CASE == 1
struct[[= cqrs::Command{}]]
Write
{
    using result_type = std::expected< int, int >;
};

[[= cqrs::Handler<>{}]]
Write::result_type write( const Write & )
{
    return 1;
}
#endif

[[= cqrs::Workflow< Root >{}]]
consteval auto root()
{
#if CASE == 1
    return wf::invoke< Write >
    (
        []( Root )
        {
            return Write{};
        }
    );
#else
    return wf::transform
    (
        []( Root )
        {
            return true;
        }
    );
#endif
}

using Config = cqrs::Configuration< Context, cqrs::Discovery< ^^fixture > >;

}

int main()
{
    auto mediator = wf::makeAsyncMediator< fixture::Config >
    (
        []
        {
            return fixture::Context{};
        }
    );
    (void)mediator.sendAsync( fixture::Root{}, exec::inline_scheduler{} );
}
