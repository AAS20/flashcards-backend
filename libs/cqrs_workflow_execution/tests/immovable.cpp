#include <cstdlib>
#include <expected>
#include <memory>
#include <tuple>
#include <type_traits>
#include <utility>
#include <exec/static_thread_pool.hpp>
#include <stdexec/execution.hpp>

import cqrs.workflow;
import cqrs.workflow.execution;

namespace wf = cqrs::workflow;
namespace sx = stdexec;
using Result = std::expected< int, int >;

struct Data
{
    int       value;
    unsigned *destroyed;

    ~Data()
    {
        ++*destroyed;
    }
};

struct Read
{
    using result_type              = Result;
    static constexpr bool   writes = false;
    std::unique_ptr< Data > payload;
};

struct ImmutableSender
{
    using sender_concept        = sx::sender_tag;
    using completion_signatures = sx::completion_signatures< sx::set_value_t( Result ) >;

    std::unique_ptr< Data > payload;
    unsigned               *started;

    template< typename Receiver >
    struct Operation
    {
        using operation_state_concept = sx::operation_state_tag;
        Receiver                receiver;
        std::unique_ptr< Data > payload;
        unsigned               *started;

        Operation( Receiver r, std::unique_ptr< Data > data, unsigned *calls )
            : receiver( std::move( r ) )
            , payload( std::move( data ) )
            , started( calls )
        {
        }
        Operation( Operation && )      = delete;
        Operation( const Operation & ) = delete;

        void start() & noexcept
        {
            ++*started;
            sx::set_value( std::move( receiver ), Result( payload->value ) );
        }
    };

    template< typename Receiver >
    auto connect( Receiver receiver ) && -> Operation< Receiver >
    {
        static_assert( !std::is_move_constructible_v< Operation< Receiver > > );
        return { std::move( receiver ), std::move( payload ), started };
    }
};

struct Adapter
{
    unsigned *started;

    auto sendAsync
    (
        Read message,
        auto
    ) const
    {
        return ImmutableSender{ std::move( message.payload ), started };
    }
};

template< typename Scheduler >
bool probe( Scheduler scheduler )
{
    unsigned started = 0, destroyed = 0;
    auto     graph = wf::invoke< Read >() | wf::transform
    (
        []( int n )
                                                {
                                                return n + 1;
                                                }
    );
    {
        auto operation = wf::runAsync< int >
        (
            Adapter{ &started },
            graph,
            Read{ std::make_unique< Data >( 41, &destroyed ) },
            scheduler
        );
        if( started || destroyed )
        {
            return false;
        }
        const auto result = sx::sync_wait( std::move( operation ) );
        if( !result || std::get< 0 >( *result ) != 42 )
        {
            return false;
        }
    }
    return started == 1 && destroyed == 1;
}

int main()
{
    exec::static_thread_pool pool( 2 );
    return probe( sx::inline_scheduler{} ) && probe( pool.get_scheduler() ) ? EXIT_SUCCESS : EXIT_FAILURE;
}
