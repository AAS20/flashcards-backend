#include <meta>

import reflection;

namespace fixtures
{
struct Marker
{
    int value;
};

struct[[
    = Marker{ 1 },
    = Marker{ 2 }
]]
Duplicate
{
};
struct Callables
{
    static int removed( int ) = delete;
    template< typename T >
    static T parametric( T value )
    {
        return value;
    }

    static consteval std::meta::info hiddenInfo()
    {
        return ^^Callables::hidden;
    }

private:
    static int hidden( int );
};
} // namespace fixtures

#if CASE == 0
constexpr auto rejected = reflection::uniqueAnnotation< fixtures::Marker >( ^^fixtures::Duplicate );
#elif CASE == 1
constexpr auto rejected = reflection::discover
(
    { ^^int },
    []( std::meta::info )
    {
        return true;
    }
).size();
#elif CASE == 2
constexpr auto rejected = reflection::discover
(
    { ^^fixtures },
    []( std::meta::info )
    {
        return true;
    },
    0
)
                              .size();
#elif CASE == 3
constexpr auto rejected = reflection::parameters( ^^fixtures::Duplicate ).size();
#elif CASE == 4
constexpr auto rejected = reflection::parameters( ^^fixtures::Callables::removed ).size();
#elif CASE == 5
constexpr auto rejected = reflection::parameters( fixtures::Callables::hiddenInfo() ).size();
#elif CASE == 6
constexpr auto rejected = reflection::parameters( ^^fixtures::Callables::parametric ).size();
#endif

int main()
{
}
