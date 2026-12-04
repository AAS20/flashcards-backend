#include <atomic>
#include <cstdlib>
#include <expected>
#include <latch>
#include <memory>
#include <thread>
#include <exec/static_thread_pool.hpp>
#include <stdexec/execution.hpp>

import cqrs.execution;
import cqrs.execution.fixture;

namespace ex      = cqrs::execution;
namespace sx      = stdexec;
namespace fixture = async_fixture;

int main()
{
    exec::static_thread_pool caller( 1 );
    exec::static_thread_pool delayed( 1 );
    std::atomic< int >       trace{};
    std::atomic< int >       factories{};
    std::latch               entered( 1 );
    std::latch               release( 1 );
    fixture::Boundary        boundary{ entered, release, trace };
    const auto               session = [&]()
    {
        ++factories;
        return fixture::Context( delayed.get_scheduler(), boundary );
    };
    auto mediator = ex::makeMediator< fixture::Configuration >( session );
    auto work     = mediator.sendAsync( fixture::Read{ std::make_unique< int >( 40 ) }, caller.get_scheduler() );
    if( factories != 0 || trace != 0 )
    {
        return EXIT_FAILURE;
    }
    fixture::Result completed{ std::unexpected( 5 ) };
    std::jthread    waiter
    (
        [&]
        {
            auto result = sx::sync_wait( std::move( work ) );
            if( result )
            {
                completed = std::get< 0 >( std::move( *result ) );
            }
        }
    );
    entered.wait();
    auto reg = sx::sync_wait( mediator.sendAsync( fixture::Direct{ 86 }, caller.get_scheduler() ) );
    release.count_down();
    waiter.join();
    if
    (
        !reg                         ||
        std::get< 0 >( *reg ) != 172 ||
        completed != 41              ||
        trace != 4                   ||
        factories != 2
    )
    {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
