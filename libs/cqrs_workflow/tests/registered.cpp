#include <cstdlib>
#include <expected>
#include <meta>
#include <tuple>

import cqrs;
import cqrs.workflow;

namespace wf = cqrs::workflow;

import workflow.test.registered;
namespace fixture
{
using Policies = cqrs::PolicySettings< cqrs::DefaultPolicies< Track{} >, cqrs::RequiredPolicies< Track > >;
using Config   = cqrs::Configuration< Context, cqrs::Discovery< ^^fixture, ^^workflowAlias >, Policies >;
}

int main()
{
    fixture::Context                context;
    wf::Mediator< fixture::Config > mediator( context );
    if
    (
        mediator.send( fixture::Input{ 19 } ) != 42                    ||
        mediator.send( fixture::Input{ -1 } ) != std::unexpected( 83 ) ||
        context.calls != 3                                             ||
        context.policyTrace != "OSsTtoOSso"
    )
    {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
