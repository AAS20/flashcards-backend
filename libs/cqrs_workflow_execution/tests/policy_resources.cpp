#include <array>
#include <concepts>
#include <cstdlib>
#include <expected>
#include <meta>
#include <span>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <exec/static_thread_pool.hpp>
#include <stdexec/execution.hpp>

import cqrs;
import cqrs.execution;
import cqrs.workflow;
import cqrs.workflow.execution;

namespace wf = cqrs::workflow;
namespace sx = stdexec;

namespace fixture
{

using Result = std::expected< int, int >;

struct[[= cqrs::Query{}]]
Read
{
    using result_type = Result;
    int         input;
    std::size_t lane;
};

struct CacheAccess
{
    using cqrs_policy = cqrs::MandatoryPolicy;
};

struct Scratch
{
    unsigned visits{};
};

struct Context
{
    const int &record;
    Scratch   &scratch;
};

struct[[= cqrs::Behavior{ 10 }]]
Cache
{
    using policy_type = CacheAccess;

    auto handle
    (
        Read &,
        Context &context,
        auto next,
        CacheAccess
    )
    {
        ++context.scratch.visits;
        return next();
    }
};

[[
    = cqrs::Handler<>{},
    = CacheAccess{}
]]
Result handle
(
    const Read &request,
    Context    &context
)
{
    return context.record + request.input;
}

using Config = cqrs::Configuration< Context, cqrs::Discovery< ^^fixture > >;

}

struct Map
{
    std::size_t lane;

    fixture::Read operator()( int input ) const
    {
        return { input, lane };
    }
};

struct Bindings
{
    fixture::Context                      context;
    std::array< wf::ParallelResource, 2 > resources;

    explicit Bindings( fixture::Context bindings )
        : context( bindings )
        , resources{ wf::ParallelResource::sharedRead( bindings.record ),
            wf::ParallelResource::isolated( bindings.scratch ) }
    {
    }
};

struct Adapter
{
    static constexpr bool parallelWorkflow = true;
    template< typename T >
    static constexpr auto     parallelEffect = std::same_as< T, fixture::Read > ? wf::ParallelEffect::read
                                               : std::same_as< T, Map >         ? wf::ParallelEffect::pure
                                                                                : wf::ParallelEffect::unknown;
    exec::static_thread_pool *pool;
    std::array< Bindings, 2 > branches;

    template< std::size_t Index, typename Node >
    auto parallelResources( std::integral_constant< std::size_t, Index >, const Node & ) const
        -> std::span< const wf::ParallelResource >
    {
        return branches[Index].resources;
    }

    auto sendAsync
    (
        fixture::Read request,
        auto
    ) const
    {
        const auto lane = request.lane;
        auto       core = cqrs::execution::makeMediator< fixture::Config >
        (
            [bindings = branches[lane].context]
            {
                return bindings;
            }
        );
        return std::move( core ).sendAsync( request, pool->get_scheduler_on_thread( lane ) );
    }
};

int main()
{
    exec::static_thread_pool pool( 2 );
    const int                sharedRecord = 40;
    fixture::Scratch         first, second;
    const auto graph = wf::parallel( wf::invoke< fixture::Read >( Map{ 0 } ), wf::invoke< fixture::Read >( Map{ 1 } ) );
    auto       run   = [&]( fixture::Scratch &right )
    {
        return sx::sync_wait
        (
            wf::runAsync< int >
            (
                Adapter{ &pool, { Bindings{ { sharedRecord, first } }, Bindings{ { sharedRecord, right } } } },
                graph,
                2,
                pool.get_scheduler()
            )
        );
    };
    try
    {
        (void)run( first );
        return EXIT_FAILURE;
    }
    catch( const std::invalid_argument &error )
    {
        if
        (
            std::string_view( error.what() ) != "cqrs workflow: conflicting parallel resource aliases" ||
            first.visits != 0
        )
        {
            return EXIT_FAILURE;
        }
    }
    const auto result = run( second );
    return result && std::get< 0 >( *result ) == std::tuple{ 42, 42 } && first.visits == 1 && second.visits == 1
               ? EXIT_SUCCESS
               : EXIT_FAILURE;
}
