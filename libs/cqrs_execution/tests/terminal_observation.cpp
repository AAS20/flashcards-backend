#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <expected>
#include <latch>
#include <meta>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>
#include <exec/static_thread_pool.hpp>
#include <exec/variant_sender.hpp>
#include <stdexec/execution.hpp>

import cqrs;
import cqrs.execution;

namespace ex = cqrs::execution;
namespace sx = stdexec;

namespace fixture
{
enum class Path
{
    ok,
    badInput,
    business,
    error,
    stopped,
    lateStop
};
using Result = std::expected< int, int >;

struct[[= cqrs::Query{}]]
Read
{
    using result_type = Result;
    Path mode;
};

struct Observed
{
    using cqrs_policy = cqrs::MandatoryPolicy;
};
struct Validated
{
    using cqrs_policy = cqrs::MandatoryPolicy;
};

struct State
{
    std::array< std::atomic< unsigned >, 4 > seen{};
    std::atomic< unsigned >                  validations{};
    std::atomic< unsigned >                  handlers{};
    std::atomic< unsigned >                  destroyed{};
    std::latch                               entered{ 1 };
    std::latch                               release{ 1 };
    std::atomic< bool >                      wrongOrder{};
};

struct Context
{
    State &state;
    explicit Context( State &owner )
        : state( owner )
    {
    }
    Context( const Context & ) = delete;
    ~Context()
    {
        ++state.destroyed;
    }
};

struct[[= cqrs::BehaviorFor< Observed >{ 10 }]]
Observe
{
    auto wrap
    (
        Read &,
        Context &context,
        auto next,
        Observed
    )
    {
        return ex::observe
        (
            next(),
            [&state = context.state]
            (
                ex::Completion                      terminal,
                std::chrono::steady_clock::duration elapsed
            ) noexcept
            {
                if( elapsed < std::chrono::steady_clock::duration::zero() || state.validations != 1 )
                {
                    state.wrongOrder = true;
                }
                ++state.seen[static_cast< unsigned >( terminal )];
            }
        );
    }
};

struct[[= cqrs::BehaviorFor< Validated >{ 20 }]]
Validate
{
    auto wrap
    (
        Read &request,
        Context &context,
        auto next,
        Validated
    )
    {
        return ex::validated< Result >
        (
            request,
            [&state = context.state]( Read &input ) -> std::expected< void, int >
            {
                ++state.validations;
                if( input.mode == Path::badInput )
                {
                    return std::unexpected( 3 );
                }
                return {};
            },
            next
        );
    }
};

[[= ex::SenderHandler<>{}]]
auto handle
(
    const Read &request,
    Context    &context
)
{
    const auto mode = request.mode;
    return sx::read_env( sx::get_stop_token ) |
           sx::let_value
           (
               [mode, &state = context.state]( auto &token )
               {
                   using Choice = exec::variant_sender
                   <
                       decltype( sx::just( Result{} ) ),
                       decltype( sx::just_error( std::exception_ptr{} ) ),
                       decltype( sx::just_stopped() )
                   >;
                   ++state.handlers;
                   switch( mode )
                   {
                   case Path::lateStop:
                       state.entered.count_down();
                       state.release.wait();
                       if( !token.stop_requested() )
                       {
                           state.wrongOrder = true;
                       }
                       return Choice( sx::just_stopped() );
                   case Path::stopped:
                       return Choice( sx::just_stopped() );
                   case Path::error:
                       return Choice
                       (
                           sx::just_error( std::make_exception_ptr( std::runtime_error( "terminal fixture" ) ) )
                       );
                   case Path::business:
                       return Choice( sx::just( Result( std::unexpected( 7 ) ) ) );
                   default:
                       return Choice( sx::just( Result( 42 ) ) );
                   }
               }
           );
}

using Policies = cqrs::
    PolicySettings< cqrs::DefaultPolicies< Observed{}, Validated{} >, cqrs::RequiredPolicies< Observed, Validated > >;
using Config = cqrs::Configuration< Context, cqrs::Discovery< ^^fixture >, Policies >;
}

namespace
{
struct MoveOnce
{
    bool moved = false;
    MoveOnce() = default;
    MoveOnce( MoveOnce &&other )
        : moved( true )
    {
        if( other.moved )
        {
            throw std::runtime_error( "terminal result move" );
        }
    }
};

bool observesThrowingResultMoveOnce()
{
    using Result = std::expected< MoveOnce, int >;
    std::array< unsigned, 4 > seen{};
    auto                      child = sx::just() | sx::then
    (
        []
                                                       {
                                      return Result( std::in_place );
                                                       }
    );
    auto                      work  = ex::observe
    (
        std::move( child ),
        [&]
        (
            ex::Completion              completion,
            std::chrono::steady_clock:: duration
        ) noexcept
        {
            ++seen[static_cast< unsigned >( completion )];
        }
    );
    try
    {
        (void)sx::sync_wait( std::move( work ) );
    }
    catch( const std::runtime_error &error )
    {
        return std::string_view( error.what() ) == "terminal result move" &&
               seen == std::array< unsigned, 4 >{ 0, 0, 1, 0 };
    }
    return false;
}
}

int main()
{
    if( !observesThrowingResultMoveOnce() )
    {
        return EXIT_FAILURE;
    }
    using fixture::Path;
    exec::static_thread_pool pool( 2 );
    for( auto mode : { Path::ok, Path::badInput, Path::business, Path::error, Path::stopped, Path::lateStop } )
    {
        fixture::State state;
        auto           mediator = ex::makeMediator< fixture::Config >
        (
            [&]
            {
                return fixture::Context( state );
            }
        );
        auto                    work = mediator.sendAsync( fixture::Read{ mode }, pool.get_scheduler() );
        sx::inplace_stop_source source;
        std::jthread            stopper;
        if( mode == Path::lateStop )
        {
            stopper = std::jthread
            (
                [&]
                {
                    state.entered.wait();
                    (void)source.request_stop();
                    state.release.count_down();
                }
            );
        }
        ex::Completion expected = ex::Completion::accepted;
        try
        {
            const auto outcome =
                sx::sync_wait( sx::write_env( std::move( work ), sx::prop{ sx::get_stop_token, source.get_token() } ) );
            if( mode == Path::stopped || mode == Path::lateStop )
            {
                expected = ex::Completion::stopped;
                if( outcome )
                {
                    return EXIT_FAILURE;
                }
            }
            else if( mode == Path::badInput || mode == Path::business )
            {
                expected       = ex::Completion::rejected;
                const int code = mode == Path::badInput ? 3 : 7;
                if( !outcome || std::get< 0 >( *outcome ) != std::unexpected( code ) )
                {
                    return EXIT_FAILURE;
                }
            }
            else if
            (
                mode != Path::ok ||
                !outcome         ||
                std::get< 0 >( *outcome ) != 42
            )
            {
                return EXIT_FAILURE;
            }
        }
        catch( const std::runtime_error &error )
        {
            if( mode != Path::error || std::string_view( error.what() ) != "terminal fixture" )
            {
                return EXIT_FAILURE;
            }
            expected = ex::Completion::error;
        }
        if
        (
            state.wrongOrder       ||
            state.validations != 1 ||
            state.destroyed != 1   ||
            state.handlers != ( mode == Path::badInput ? 0u : 1u )
        )
        {
            return EXIT_FAILURE;
        }
        for( unsigned index = 0; index < state.seen.size(); ++index )
        {
            if( state.seen[index] != ( index == static_cast< unsigned >( expected ) ? 1u : 0u ) )
            {
                return EXIT_FAILURE;
            }
        }
    }
    return EXIT_SUCCESS;
}
