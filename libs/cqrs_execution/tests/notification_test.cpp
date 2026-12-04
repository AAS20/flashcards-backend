#include <atomic>
#include <cstdlib>
#include <expected>
#include <exception>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <tuple>
#include <exec/variant_sender.hpp>
#include <latch>
#include <meta>
#include <utility>
#include <exec/static_thread_pool.hpp>
#include <stdexec/execution.hpp>

import cqrs;
import cqrs.execution;

namespace ex = cqrs::execution;
namespace sx = stdexec;

namespace fixture
{

using Result = std::expected< void, int >;

enum class Ending
{
    business,
    error,
    stopped
};

struct[[= cqrs::Notification{}]]
Event
{
    using result_type = Result;
    bool   overlap;
    Ending ending{ Ending::business };
};

struct[[= cqrs::Notification{}]]
Empty
{
    using result_type = Result;
};

struct State
{
    std::atomic< int > factories{};
    std::atomic< int > first{};
    std::atomic< int > second{};
    std::latch         both{ 2 };
    std::latch         secondFinished{ 1 };
    std::latch         primaryReady{ 1 };
    std::latch         releaseSecond{ 1 };
    std::atomic< int > secondSettled{};
};

struct Context
{
    static constexpr bool                                                    parallelNotifications = true;
    decltype( std::declval< exec::static_thread_pool & >().get_scheduler() ) scheduler;
    State                                                                   &state;
};

[[
    = ex::SenderNotificationHandler<>{},
    = ex::IndependentSubscriber{}
]]
auto first
    (
        const Event &event,
        Context     &context
    )
{
    return sx::schedule( context.scheduler ) |
           sx::let_value
           (
               [&]
               {
                   using Choice = exec::variant_sender
                   <
                       decltype( sx::just( Result{} ) ),
                       decltype( sx::just_error( std::exception_ptr{} ) ),
                       decltype( sx::just_stopped() )
                   >;
                   ++context.state.first;
                   if( event.overlap )
                   {
                       context.state.both.arrive_and_wait();
                       if( event.ending == Ending::business )
                       {
                           context.state.secondFinished.wait();
                       }
                   }
                   if( event.ending == Ending::error )
                   {
                       context.state.primaryReady.count_down();
                       return Choice
                       (
                           sx::just_error( std::make_exception_ptr( std::runtime_error( "notification fixture" ) ) )
                       );
                   }
                   if( event.ending == Ending::stopped )
                   {
                       context.state.primaryReady.count_down();
                       return Choice( sx::just_stopped() );
                   }
                   return Choice( sx::just( Result( std::unexpected( 11 ) ) ) );
               }
           );
}

[[
    = cqrs::NotificationHandler<>{},
    = ex::IndependentSubscriber{}
]]
Result second
    (
        const Event &event,
        Context     &context
    )
{
    ++context.state.second;
    if( event.overlap )
    {
        context.state.both.arrive_and_wait();
        context.state.secondFinished.count_down();
        if( event.ending != Ending::business )
        {
            context.state.releaseSecond.wait();
        }
    }
    ++context.state.secondSettled;
    return std::unexpected( 22 );
}

using Config = cqrs::Configuration< Context, cqrs::Discovery< ^^fixture > >;
}

int main()
{
    // Dispatch workers can still unwind a cross-pool enqueue after its
    // receiver completed. Join the producers before destroying their target.
    exec::static_thread_pool nativeWorker( 1 );
    exec::static_thread_pool pool( 2 );
    auto                     scheduler = pool.get_scheduler();
    fixture::State           serial;
    auto                     first = ex::makeMediator< fixture::Config >
    (
        [&]
        {
            ++serial.factories;
            return fixture::Context{ scheduler, serial };
        }
    );
    auto work = first.publishAsync( fixture::Event{ false }, scheduler );
    if( serial.factories != 0 )
    {
        return EXIT_FAILURE;
    }
    auto failed = sx::sync_wait( std::move( work ) );
    if
    (
        !failed                                           ||
        std::get< 0 >( *failed ) != std::unexpected( 11 ) ||
        serial.first != 1                                 ||
        serial.second != 0                                ||
        serial.factories != 1
    )
    {
        return EXIT_FAILURE;
    }
    auto none = sx::sync_wait( first.publishAsync( fixture::Empty{}, scheduler ) );
    if
    (
        !none                   ||
        !std::get< 0 >( *none ) ||
        serial.factories != 1
    )
    {
        return EXIT_FAILURE;
    }

    for( int repetition = 0; repetition < 50; ++repetition )
    {
        fixture::State parallel;
        auto           dispatcher = ex::makeMediator< fixture::Config >
        (
            [&]
            {
                ++parallel.factories;
                return fixture::Context{ scheduler, parallel };
            }
        );
        auto stopped = sx::sync_wait( dispatcher.publishParallel( fixture::Event{ true }, scheduler ) );
        if
        (
            !stopped                                           ||
            std::get< 0 >( *stopped ) != std::unexpected( 11 ) ||
            parallel.first != 1                                ||
            parallel.second != 1                               ||
            parallel.factories != 2
        )
        {
            return EXIT_FAILURE;
        }
    }
    for( int repetition = 0; repetition < 50; ++repetition )
    {
        for( auto ending : { fixture::Ending::error, fixture::Ending::stopped } )
        {
            fixture::State     state;
            std::atomic< int > parent{};
            auto               dispatcher = ex::makeMediator< fixture::Config >
            (
                [&]
                {
                    ++state.factories;
                    return fixture::Context{ nativeWorker.get_scheduler(), state };
                }
            );
            std::jthread waiter
            (
                [&]
                {
                    try
                    {
                        const auto outcome =
                            sx::sync_wait( dispatcher.publishParallel( fixture::Event{ true, ending }, scheduler ) );
                        parent = outcome ? 3 : 2;
                    }
                    catch( const std::runtime_error &error )
                    {
                        parent = std::string_view( error.what() ) == "notification fixture" ? 1 : -1;
                    }
                }
            );
            state.primaryReady.wait();
            (void)sx::sync_wait( sx::schedule( nativeWorker.get_scheduler() ) );
            const bool early = parent != 0 || state.secondSettled != 0;
            state.releaseSecond.count_down();
            waiter.join();
            if
            (
                early                    ||
                state.first != 1         ||
                state.second != 1        ||
                state.secondSettled != 1 ||
                state.factories != 2     ||
                parent != ( ending == fixture::Ending::error ? 1 : 2 )
            )
            {
                return EXIT_FAILURE;
            }
        }
    }
    return EXIT_SUCCESS;
}
