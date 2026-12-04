#include <cstdlib>
#include <expected>
#include <exec/static_thread_pool.hpp>
#include <stdexec/execution.hpp>

import cqrs.execution;

struct Input
{
    using result_type = std::expected< int, int >;
    int x;
};

struct Session
{
    Input::result_type send( Input input )
    {
        return 2 * input.x;
    }
};

int main()
{
    exec::static_thread_pool pool( 1 );
    auto                     work = cqrs::execution::scheduleSend
    (
        pool.get_scheduler(),
        []
        {
            return Session{};
        },
        Input{ 21 }
    );
    auto result = stdexec::sync_wait( std::move( work ) );
    return result && std::get< 0 >( *result ) == 42 ? EXIT_SUCCESS : EXIT_FAILURE;
}
