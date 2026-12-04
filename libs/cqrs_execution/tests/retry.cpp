#include <cstdlib>
#include <expected>
#include <exception>
#include <string_view>
#include <exec/variant_sender.hpp>
#include <stdexcept>
#include <utility>
#include <stdexec/execution.hpp>

import cqrs;
import cqrs.execution;

namespace ex = cqrs::execution;
namespace sx = stdexec;
using R      = std::expected< int, int >;

struct[[= cqrs::Query{}]]
Input
{
    using result_type = R;
    int value;
};

struct Write
{
    using result_type            = R;
    static constexpr bool writes = true;
#if CASE == 1
    static constexpr bool retry_safe = true;
#endif
};

int main()
{
#if CASE == 1 || CASE == 2
    (void)ex::retrySafe
    (
        Write{},
        []( Write )
        {
            return sx::just( R{ 1 } );
        },
        []( int )
        {
            return cqrs::RetryDecision::transient;
        },
        5
    );
#endif
    int  attempts  = 0;
    auto transient = [&attempts]( Input seed ) -> R
    {
        if( seed.value != 42 )
        {
            throw std::logic_error( "mutated seed" );
        }
        ++seed.value;
        return ++attempts == 4096 ? R{ seed.value } : R{ std::unexpected( 2 ) };
    };
    auto classify = []( int error )
    {
        return error == 2 ? cqrs::RetryDecision::transient : cqrs::RetryDecision::uncertainCommit;
    };
    auto result = sx::sync_wait
    (
        ex::retrySafe
        (
            Input{ 42 },
            [&]( Input seed )
            {
                return sx::just( transient( seed ) );
            },
            classify,
            4096
        )
    );
    if
    (
        !result                        ||
        std::get< 0 >( *result ) != 43 ||
        attempts != 4096
    )
    {
        return EXIT_FAILURE;
    }
    attempts       = 0;
    auto uncertain = sx::sync_wait
    (
        ex::retrySafe
        (
            Input{ 42 },
            [&]( Input )
            {
                ++attempts;
                return sx::just( R{ std::unexpected( 88 ) } );
            },
            classify,
            5
        )
    );
    if
    (
        !uncertain                                           ||
        std::get< 0 >( *uncertain ) != std::unexpected( 88 ) ||
        attempts != 1
    )
    {
        return EXIT_FAILURE;
    }
    attempts = 0;
    sx::inplace_stop_source source;
    auto                    stop = ex::retrySafe
    (
        Input{ 42 },
        [&]( Input )
        {
            ++attempts;
            return sx::just( R{ std::unexpected( 2 ) } );
        },
        [&]( int )
        {
            (void)source.request_stop();
            return cqrs::RetryDecision::transient;
        },
        5
    );
    auto stopped =
        sx::sync_wait( sx::write_env( std::move( stop ), sx::prop{ sx::get_stop_token, source.get_token() } ) );
    if( stopped || attempts != 1 )
    {
        return EXIT_FAILURE;
    }

    int decisions = 0;
    for( bool infrastructure : { false, true } )
    {
        attempts  = 0;
        auto work = ex::retrySafe
        (
            Input{ 42 },
            [&]( Input )
            {
                ++attempts;
                using Value   = decltype( sx::just( R{} ) );
                using Error   = decltype( sx::just_error( std::exception_ptr{} ) );
                using Stopped = decltype( sx::just_stopped() );
                using Choice  = exec::variant_sender< Value, Error, Stopped >;
                return infrastructure
                           ? Choice
                           (
                               sx::just_error
                                 (
                                     std::make_exception_ptr( std::runtime_error( "retry terminal fixture" ) )
                                 )
                           )
                           : Choice( sx::just_stopped() );
            },
            [&]( int )
            {
                ++decisions;
                return cqrs::RetryDecision::transient;
            },
            5
        );
        try
        {
            if( sx::sync_wait( std::move( work ) ) || infrastructure )
            {
                return EXIT_FAILURE;
            }
        }
        catch( const std::runtime_error &error )
        {
            if( !infrastructure || std::string_view( error.what() ) != "retry terminal fixture" )
            {
                return EXIT_FAILURE;
            }
        }
        if( attempts != 1 || decisions != 0 )
        {
            return EXIT_FAILURE;
        }
    }

    Input owned{ 2 };
    int   called = 0;
    auto  set    = []( Input &i ) -> std::expected< void, int >
    {
        i.value *= 5;
        return {};
    };
    auto next = [&]
    {
        ++called;
        return sx::just( R{ owned.value } );
    };
    ex::Completion seen   = ex::Completion::stopped;
    auto           record = [&]
    (
        ex::Completion status,
        auto
    ) noexcept
    {
        seen = status;
    };
    auto valid = sx::sync_wait( ex::observe( ex::validated< R >( owned, set, next ), record ) );
    if
    (
        !valid                        ||
        std::get< 0 >( *valid ) != 10 ||
        called != 1                   ||
        seen != ex::Completion::accepted
    )
    {
        return EXIT_FAILURE;
    }
    auto invalid = sx::sync_wait
    (
        ex::observe
        (
            ex::validated< R >
            (
                owned,
                []( Input & ) -> std::expected< void, int >
                {
                    return std::unexpected( 91 );
                },
                next
            ),
            record
        )
    );
    if
    (
        !invalid                                           ||
        std::get< 0 >( *invalid ) != std::unexpected( 91 ) ||
        called != 1                                        ||
        seen != ex::Completion::rejected
    )
    {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
