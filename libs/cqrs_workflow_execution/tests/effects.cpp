#include <array>
#include <concepts>
#include <cstdlib>
#include <expected>
#include <span>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <stdexec/execution.hpp>

import cqrs;
import cqrs.workflow;
import cqrs.workflow.execution;

namespace wf = cqrs::workflow;
namespace sx = stdexec;
using Result = std::expected< int, int >;

struct[[= cqrs::Query{}]]
Read
{
    using result_type = Result;
    int         count;
    std::size_t lane;
};

struct[[= cqrs::Query{}]]
Unknown
{
    using result_type = Result;
    int         count;
    std::size_t lane;
};

struct Write
{
    using result_type            = Result;
    static constexpr bool writes = true;
    int                   count;
    std::size_t           lane;
};

template< typename Request >
struct Map
{
    int        *runs;
    std::size_t lane;

    Request operator()( int input ) const
    {
        ++*runs;
        return { input, lane };
    }
};

struct Mediator
{
    static constexpr bool parallelWorkflow = true;

    template< typename T >
    static constexpr auto parallelEffect =
        std::same_as< T, Read > || std::same_as< T, Write > ? wf::ParallelEffect::read
        : std::same_as< T, Map< Read > > || std::same_as< T, Map< Unknown > > || std::same_as< T, Map< Write > >
            ? wf::ParallelEffect::pure
            : wf::ParallelEffect::unknown;

    std::array< wf::ParallelResource, 1 > first;
    std::array< wf::ParallelResource, 1 > second;
    std::array< const int *, 2 >          values;
    int                                  *calls;
    bool                                  empty;

#if CASE != 3
    template< std::size_t Index, typename Node >
    auto parallelResources( std::integral_constant< std::size_t, Index >, const Node & ) const
        -> std::span< const wf::ParallelResource >
    {
        if( empty && Index == 1 )
        {
            return {};
        }
        return Index == 0 ? first : second;
    }
#endif

    auto sendAsync
    (
        auto request,
        auto
    ) const
    {
        ++*calls;
        return sx::just( Result( request.count + *values[request.lane] ) );
    }
};

int main()
{
    const int one = 11, two = 17;
    int       mapped{}, sent{};
#if CASE == 1
    using First = Unknown;
#elif CASE == 2
    using First = Write;
#else
    using First = Read;
#endif
    const auto graph = wf::parallel
    (
        wf::invoke< First >( Map< First >{ &mapped, 0 } ),
        wf::invoke< Read >( Map< Read >{ &mapped, 1 } )
    );
    auto go = [&]
    (
        const int &left,
        const int &right,
        bool isolated,
        bool empty = false
    )
    {
        const auto first = isolated ? wf::ParallelResource::isolated( left ) : wf::ParallelResource::sharedRead( left );
        const auto second = wf::ParallelResource::sharedRead( right );
        return sx::sync_wait
        (
            wf::runAsync< int >
            (
                Mediator{ { first }, { second }, { &left, &right }, &sent, empty },
                graph,
                7,
                sx::inline_scheduler{}
            )
        );
    };
    for( bool empty : { false, true } )
    {
        try
        {
            (void)go( one, one, true, empty );
            return EXIT_FAILURE;
        }
        catch( const std::invalid_argument &error )
        {
            const std::string_view expected = empty ? "cqrs workflow: invalid parallel resource binding count"
                                                    : "cqrs workflow: conflicting parallel resource aliases";
            if
            (
                mapped != 0 ||
                sent != 0   ||
                error.what() != expected
            )
            {
                return EXIT_FAILURE;
            }
        }
    }
    const auto disjoint = go( one, two, true );
    const auto shared   = go( one, one, false );
    if
    (
        !disjoint   ||
        !shared     ||
        mapped != 4 ||
        sent != 4
    )
    {
        return EXIT_FAILURE;
    }
    return std::get< 0 >( *disjoint ) == std::tuple{ 18, 24 } && std::get< 0 >( *shared ) == std::tuple{ 18, 18 }
               ? EXIT_SUCCESS
               : EXIT_FAILURE;
}
