#pragma once

#include <expected>
#include <functional>
#include <memory>
#include <meta>
#include <string>
#include <utility>
#include <stdexec/execution.hpp>

import cqrs;
import cqrs.execution;
import cqrs.workflow;
import cqrs.workflow.execution;

namespace wf = cqrs::workflow;
namespace sx = stdexec;

namespace fixture
{

using Result = std::expected< int, int >;

struct[[= cqrs::Query{}]]
Root
{
    using result_type = Result;
    std::unique_ptr< int > input;
};

struct[[= cqrs::Query{}]]
Nested
{
    using result_type = Result;
    int input;
};

struct[[= cqrs::Query{}]]
Read
{
    using result_type = Result;
    int input;
};

struct[[= cqrs::Query{}]]
Native
{
    using result_type = Result;
    int input;
};

struct Context
{
    std::string &events;
    explicit Context( std::string &events )
        : events( events )
    {
        events += 'C';
    }
    Context( Context && ) = delete;
    ~Context()
    {
        events += 'D';
    }
};

struct Track
{
    using cqrs_policy = cqrs::MandatoryPolicy;
};

struct[[= cqrs::Behavior{ 10 }]]
TrackBehavior
{
    using policy_type = Track;

    auto handle
    (
        Read &,
        Context &context,
        auto next,
        Track
    )
    {
        context.events += 'R';
        auto result = next();
        context.events += 'r';
        return result;
    }

    template< typename Request >
    auto wrap
    (
        Request &,
        Context &context,
        auto next,
        Track
    )
    {
        context.events += 'S';
        return next() | sx::then
        (
            [&context]( Result result )
                            {
                                context.events += 's';
                                return result;
                            }
        );
    }
};

[[= cqrs::Handler<>{}]]
inline Result read( const Read &request )
{
    return request.input + 1;
}

[[= cqrs::SenderHandler{}]]
inline auto native
(
    const Native &request,
    Context      &context
)
{
    context.events += 'N';
    return sx::just( request.input < 0 ? Result( std::unexpected( 83 ) ) : Result( request.input * 2 ) );
}

[[= cqrs::Workflow< Nested >{}]]
consteval auto nestedGraph()
{
    return wf::sequence
    (
        wf::invoke< Read >
        (
            []( Nested request )
            {
                return Read{ request.input };
            }
        ),
        wf::invoke< Native >
        (
            []( int input )
            {
                return Native{ input };
            }
        )
    );
}

[[= cqrs::Workflow< Root >{}]]
consteval auto rootGraph()
{
    return wf::invoke< Nested >
    (
        []( Root request )
        {
            return Nested{ *request.input };
        }
    );
}

using Policies = cqrs::PolicySettings< cqrs::DefaultPolicies< Track{} >, cqrs::RequiredPolicies< Track > >;
using Config   = cqrs::Configuration< Context, cqrs::Discovery< ^^fixture >, Policies >;

}
