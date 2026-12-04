#include "registered_fixture.hpp"

#include <cstdlib>
#include <exec/inline_scheduler.hpp>

bool registeredStopBeforeStart();

int main()
{
    std::string events;
    auto        mediator = wf::makeAsyncMediator< fixture::Config >
    (
        [&events]
        {
            return fixture::Context( events );
        }
    );
    if( !registeredStopBeforeStart() )
    {
        return EXIT_FAILURE;
    }
    auto success = mediator.sendAsync( fixture::Root{ std::make_unique< int >( 20 ) }, exec::inline_scheduler{} );
    static_assert( cqrs::execution::SenderOf< decltype( success ), fixture::Result > );
    if( !events.empty() )
    {
        return EXIT_FAILURE;
    }
    auto first = sx::sync_wait( std::move( success ) );
    if
    (
        !first                        ||
        std::get< 0 >( *first ) != 42 ||
        events != "CSSRrSNsssD"
    )
    {
        return EXIT_FAILURE;
    }
    events.clear();
    auto second =
        sx::sync_wait( mediator.sendAsync( fixture::Root{ std::make_unique< int >( -3 ) }, exec::inline_scheduler{} ) );
    return second && std::get< 0 >( *second ) == std::unexpected( 83 ) && events == "CSSRrSNsssD" ? EXIT_SUCCESS
                                                                                                  : EXIT_FAILURE;
}
