#include <cstdlib>
#include <exception>
#include <expected>
#include <latch>
#include <memory>
#include <tuple>
#include <type_traits>
#include <utility>
#include <exec/static_thread_pool.hpp>
#include <stdexec/execution.hpp>

import cqrs.execution;

namespace ex = cqrs::execution;
namespace sx = stdexec;
using Result = std::expected< int, int >;

struct Read
{
    using result_type = Result;
    std::unique_ptr< int > payload;
};

struct Session
{
    unsigned &destroyed;

    ~Session()
    {
        ++destroyed;
    }

    Result send( Read request ) const
    {
        return *request.payload + 1;
    }
};

struct Terminal
{
    void *owner{};
    void ( *destroy )( void * ) noexcept {};
    unsigned   received{};
    unsigned   contextsDestroyed{};
    int        answer{};
    bool       reentered{};
    std::latch done{ 1 };
};

struct Receiver
{
    using receiver_concept = sx::receiver_tag;
    Terminal *probe;

    auto get_env() const noexcept
    {
        return sx::env<>();
    }

    void set_value( Result result ) && noexcept
    {
        // Keep only the external state from here: the callback destroys this
        // receiver and the operation that holds it before returning.
        Terminal &external = *probe;
        ++external.received;
        external.answer = result.value_or( -1 );
        external.destroy( std::exchange( external.owner, nullptr ) );

        unsigned cleanup = 0;
        auto     inner   = sx::sync_wait
        (
            ex::scheduleSend
            (
                sx::inline_scheduler{},
                [&]
                {
                    return Session{ cleanup };
                },
                Read{ std::make_unique< int >( 6 ) }
            )
        );
        external.reentered = inner && std::get< 0 >( *inner ) == 7 && cleanup == 1;
        external.done.count_down();
    }

    void set_error( std::exception_ptr ) && noexcept
    {
        Terminal &external = *probe;
        ++external.received;
        external.destroy( std::exchange( external.owner, nullptr ) );
        external.done.count_down();
    }

    void set_stopped() && noexcept
    {
        std::move( *this ).set_error( {} );
    }
};

template< typename Scheduler >
bool exercise( Scheduler scheduler )
{
    Terminal probe;
    auto     work = ex::scheduleSend
    (
        scheduler,
        [&]
        {
            return Session{ probe.contextsDestroyed };
        },
        Read{ std::make_unique< int >( 41 ) }
    );
    using Operation = decltype( sx::connect( std::move( work ), Receiver{ &probe } ) );
    auto *operation = new Operation( sx::connect( std::move( work ), Receiver{ &probe } ) );
    probe.owner     = operation;
    probe.destroy   = []( void *pointer ) noexcept
    {
        delete static_cast< Operation * >( pointer );
    };
    sx::start( *operation );
    probe.done.wait();
    return !probe.owner && probe.received == 1 && probe.contextsDestroyed == 1 && probe.answer == 42 && probe.reentered;
}

int main()
{
    exec::static_thread_pool pool( 2 );
    return exercise( sx::inline_scheduler{} ) && exercise( pool.get_scheduler() ) ? EXIT_SUCCESS : EXIT_FAILURE;
}
