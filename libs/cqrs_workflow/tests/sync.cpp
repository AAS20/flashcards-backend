#include <array>
#include <concepts>
#include <cstdlib>
#include <expected>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <vector>

import cqrs.workflow;
namespace wf = cqrs::workflow;

struct First
{
    using result_type = std::expected< int, int >;
    int n;
};
struct Second
{
    using result_type = std::expected< int, int >;
    int n;
};
struct Audit
{
    using result_type = std::expected< void, int >;
    int n;
};

struct Mediator
{
    int                calls{};
    First::result_type send( First value )
    {
        ++calls;
        if( value.n < 0 )
        {
            return std::unexpected( 83 );
        }
        return value.n * 2;
    }
    Second::result_type send( Second value )
    {
        ++calls;
        return value.n + 1;
    }
    Audit::result_type send( Audit )
    {
        ++calls;
        return {};
    }
};

int main()
{
    Mediator mediator;
    auto     first = wf::invoke< First >
    (
        []( const auto &box )
        {
            return First{ *box };
        }
    );
    auto second = wf::invoke< Second >
    (
        []( int n )
        {
            return Second{ n };
        }
    );
    auto voidCall = wf::invoke< Audit >
    (
        []( int n )
        {
            return Audit{ n };
        }
    );
    auto       combined = first | wf::parallel( second, voidCall ) |
                          wf::transform
                          (
                              []( std::tuple< int, wf::Unit > values )
                              {
                            return std::get< 0 >( values );
                              }
                          );
    const auto a        = wf::run< int >( mediator, combined, std::make_unique< int >( 20 ) );
    const auto b        = wf::run< int >( mediator, combined, std::make_unique< int >( -1 ) );
    if
    (
        a != 41                    ||
        b != std::unexpected( 83 ) ||
        mediator.calls != 4
    )
    {
        return EXIT_FAILURE;
    }
    auto ret = wf::retain
    (
        wf::transform
        (
            []( const auto &x )
            {
                return *x + 1;
            }
        )
    );
    auto owned = wf::run< int >( mediator, ret, std::make_unique< int >( 18 ) );
    if
    (
        !owned                         ||
        *std::get< 0 >( *owned ) != 18 ||
        std::get< 1 >( *owned ) != 19
    )
    {
        return EXIT_FAILURE;
    }
    auto choose = wf::branch
    (
        []( int n )
        {
            return n > 0;
        },
        second,
        wf::transform
        (
            []( int n )
            {
                return n - 1;
            }
        )
    );
    if( wf::run< int >( mediator, choose, -4 ) != -5 )
    {
        return EXIT_FAILURE;
    }
    struct Start
    {
    };
    struct A
    {
    };
    struct B
    {
    };
    struct Outer
    {
    };
    struct End
    {
    };
    auto graph = wf::graph
    (
        wf::node< End >
        (
            wf::transform
            (
                []( auto inputs )
                {
                    return std::get< 0 >( inputs ) + std::get< 1 >( inputs );
                }
            ),
            wf::from< B, Outer >()
        ),
        wf::node< B >( second, wf::from< A >() ),
        wf::node< A >( second, wf::from< Start >() ),
        wf::node< Outer >
        (
            wf::transform
            (
                []( auto inputs )
                {
                    return std::get< 0 >( inputs ) * std::get< 1 >( inputs );
                }
            ),
            wf::from< Start, A >()
        ),
        wf::node< Start >( first, wf::input() ),
        wf::output< End >()
    );
    static_assert( wf::graphPlan< decltype( graph ) >().order[0] == 4 );
    constexpr auto bounds = wf::validatePlan< decltype( graph ) >();
    static_assert( bounds.nodes == 7 && bounds.depth == 2 && bounds.edges == 12 );

    if( wf::run< int >( mediator, graph, std::make_unique< int >( 4 ) ) != 82 )
    {
        return EXIT_FAILURE;
    }
    auto dot     = wf::toDot( wf::describe( graph ) );
    auto mermaid = wf::toMermaid( wf::describe( graph ) );
    if
    (
        dot != wf::toDot( wf::describe( graph ) )           ||
        dot.find( "root_4 -> root_2" ) == std::string::npos ||
        mermaid.find( "root_2 -->|data| root_1" ) == std::string::npos
    )
    {
        return EXIT_FAILURE;
    }

    auto each = wf::forEach< 2 >
    (
        second,
        []
        (
            std:: size_t,
            std:: size_t
        )
        {
            return 73;
        }
    );
    auto collection = wf::run< int >( mediator, each, std::vector{ 4, 6 } );
    if( !collection || *collection != std::vector{ 5, 7 } )
    {
        return EXIT_FAILURE;
    }
    if( wf::run< int >( mediator, each, std::vector{ 2, 4, 6 } ) != std::unexpected( 73 ) )
    {
        return EXIT_FAILURE;
    }
    auto recover = wf::recover
    (
        first,
        []( int error )
        {
            return error == 83;
        },
        wf::transform
        (
            []( const auto &issues )
            {
                return -*issues.input + issues.error;
            }
        )
    );
    if( wf::run< int >( mediator, recover, std::make_unique< int >( -7 ) ) != 90 )
    {
        return EXIT_FAILURE;
    }
    int  terminal = 0;
    auto scoped   = wf::finally
    (
        first,
        [&]( wf::Terminal status ) noexcept
        {
            terminal = ( status == wf::Terminal::businessFailure ? 1 : -1 );
        }
    );
    if( wf::run< int >( mediator, scoped, std::make_unique< int >( -7 ) ) != std::unexpected( 83 ) || terminal != 1 )
    {
        return EXIT_FAILURE;
    }
    enum class Key
    {
        next,
        unknown
    };
    auto variant = wf::switchOn
    (
        []( int value )
        {
            return value > 0 ? Key::next : Key::unknown;
        },
        wf::transform
        (
            []( int )
            {
                return -1;
            }
        ),
        wf::caseOf< Key::next >( second )
    );
    if( wf::run< int >( mediator, variant, 5 ) != 6 || wf::run< int >( mediator, variant, -2 ) != -1 )
    {
        return EXIT_FAILURE;
    }
    auto increment = wf::transform
    (
        []( int n )
        {
            return n + 1;
        }
    );
    auto explicitSequence = wf::sequence( wf::sequence( increment, increment ), increment );
    auto pipedSequence    = increment | increment | increment;
    static_assert( std::same_as< decltype( explicitSequence ), decltype( pipedSequence ) > );
    if
    (
        wf::toDot( wf::describe( explicitSequence ) ) != wf::toDot( wf::describe( pipedSequence ) ) ||
        wf::run< int >( mediator, explicitSequence, 4 ) != wf::run< int >( mediator, pipedSequence, 4 )
    )
    {
        return EXIT_FAILURE;
    }
    std::array< wf::Terminal, 3 > terminals{};
    std::size_t                   completionCount = 0;
    auto                          finalizer       = wf::finally
    (
        wf::transform
        (
            []( int v ) -> std::expected< int, int >
            {
                if( v == 0 )
                {
                    throw std::runtime_error( "workflow primary" );
                }
                if( v < 0 )
                {
                    return std::unexpected( 9 );
                }
                return v + 1;
            }
        ),
        [&]( wf::Terminal status ) noexcept
        {
            if( completionCount < terminals.size() )
            {
                terminals[completionCount] = status;
            }
            ++completionCount;
        }
    );
    if
    (
        wf::run< int >( mediator, finalizer, 4 ) != 5 ||
        wf::run< int >( mediator, finalizer, -2 ) != std::unexpected( 9 )
    )
    {
        return EXIT_FAILURE;
    }
    try
    {
        (void)wf::run< int >( mediator, finalizer, 0 );
        return EXIT_FAILURE;
    }
    catch( const std::runtime_error &error )
    {
        if( std::string_view( error.what() ) != "workflow primary" )
        {
            return EXIT_FAILURE;
        }
    }
    if
    (
        completionCount != 3 ||
        terminals != std::array{ wf::Terminal::success, wf::Terminal::businessFailure, wf::Terminal::exception }
    )
    {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
