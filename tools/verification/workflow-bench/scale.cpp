#include <cstddef>
#include <cstdlib>
#include <utility>
import cqrs.workflow;

namespace wf = cqrs::workflow;

template< std::size_t Index >
struct Step
{
    unsigned operator()( unsigned n ) const noexcept
    {
        return n + static_cast< unsigned >( Index % 5 + 1 );
    }
};

template< std::size_t... Index >
auto chain( std::index_sequence< Index... > )
{
    return wf::sequence( wf::transform( Step< Index >{} )... );
}
int main()
{
    auto           graph = chain( std::make_index_sequence< SCALE >{} );
    constexpr auto shape = wf::validatePlan< decltype( graph ) >();
    static_assert( shape.nodes == SCALE + 1 );
    return shape.nodes == SCALE + 1 ? EXIT_SUCCESS : EXIT_FAILURE;
}
