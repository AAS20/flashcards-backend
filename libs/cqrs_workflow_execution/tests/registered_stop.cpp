#include "registered_fixture.hpp"

#include <exception>

struct QueuedReceiver
{
    using receiver_concept = sx::receiver_tag;
    sx::run_loop          &loop;
    sx::inplace_stop_token token;
    unsigned              &completions;
    bool                  &stopped;

    auto get_env() const noexcept
    {
        return sx::env{ sx::prop{ sx::get_stop_token, token } };
    }

    void set_value( fixture::Result ) && noexcept
    {
        ++completions;
        loop.finish();
    }

    void set_error( std::exception_ptr ) && noexcept
    {
        ++completions;
        loop.finish();
    }

    void set_stopped() && noexcept
    {
        stopped = true;
        ++completions;
        loop.finish();
    }
};

bool registeredStopBeforeStart()
{
    std::string events;
    auto        mediator = wf::makeAsyncMediator< fixture::Config >
    (
        [&events]
        {
            return fixture::Context( events );
        }
    );
    sx::run_loop            loop;
    sx::inplace_stop_source source;
    unsigned                completions = 0;
    bool                    stopped     = false;
    auto queued = mediator.sendAsync( fixture::Root{ std::make_unique< int >( 1 ) }, loop.get_scheduler() );
    auto operation =
        sx::connect( std::move( queued ), QueuedReceiver{ loop, source.get_token(), completions, stopped } );
    if( !events.empty() || completions )
    {
        return false;
    }
    sx::start( operation );
    if( !events.empty() || completions )
    {
        return false;
    }
    (void)source.request_stop();
    loop.run();
    if
    (
        !events.empty()  ||
        completions != 1 ||
        !stopped
    )
    {
        return false;
    }
    return true;
}
