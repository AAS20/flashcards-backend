module;
#include <atomic>
#include <expected>
#include <latch>
#include <memory>
#include <utility>
#include <exec/static_thread_pool.hpp>
#include <stdexec/execution.hpp>

export module cqrs.execution.fixture;

import cqrs;
import cqrs.execution;

namespace sx = stdexec;
namespace ex = cqrs::execution;

export namespace async_fixture
{

struct Boundary
{
    std::latch         &entered;
    std::latch         &release;
    std::atomic< int > &trace;
};

// Identity and lifetime are deliberately visible to the test but the actual
// handler is discovered from this separate named module.
struct Context
{
    using Scheduler = decltype( std::declval< exec::static_thread_pool & >().get_scheduler() );
    Scheduler second;
    Boundary &boundary;
    Context( Scheduler next, Boundary &b )
        : second( std::move( next ) )
        , boundary( b )
    {
    }
    Context( const Context & ) = delete;
};

using Result = std::expected< int, int >;

struct[[= cqrs::Query{}]]
Read
{
    using result_type = Result;
    std::unique_ptr< int > number;
};

struct[[= cqrs::Query{}]]
Direct
{
    using result_type = Result;
    int number;
};

struct Observe
{
    using cqrs_policy = cqrs::MandatoryPolicy;
};

struct Normalize
{
    using cqrs_policy = cqrs::MandatoryPolicy;
};

struct[[= cqrs::BehaviorFor< Observe >{ 10 }]]
Observer
{
    auto wrap
    (
        Read &,
        Context &context,
        auto next,
        Observe
    )
    {
        context.boundary.trace.store( 1 );
        return sx::then
        (
            next(),
            [&context]( Result result )
            {
                if( context.boundary.trace.exchange( 4 ) != 3 )
                {
                    return Result( std::unexpected( 98 ) );
                }
                return result;
            }
        );
    }
};

struct[[= cqrs::BehaviorFor< Normalize >{ 20 }]]
Normalizer
{
    auto wrap
    (
        Read &request,
        Context &context,
        auto next,
        Normalize
    )
    {
        if( context.boundary.trace.exchange( 2 ) != 1 )
        {
            *request.number = -100;
        }
        else
        {
            *request.number += 1;
        }
        return next();
    }
};

[[
    = ex::SenderHandler<>{},
    = Observe{},
    = Normalize{}
]]
auto delayed
(
    const Read &request,
    Context    &context
)
{
    return sx::schedule( context.second ) | sx::then
    (
        [&request, &context]() -> Result
                                                {
                                                    if( context.boundary.trace.exchange( 3 ) != 2 )
                                                    {
                                                        return std::unexpected( 99 );
                                                    }
                                                    context.boundary.entered.count_down();
                                                    context.boundary.release.wait();
                                                    return *request.number;
                                                }
    );
}

[[= cqrs::Handler<>{}]]
Result direct( const Direct &message )
{
    return message.number * 2;
}

using Configuration = cqrs::Configuration< Context, cqrs::Discovery< ^^async_fixture > >;

}
