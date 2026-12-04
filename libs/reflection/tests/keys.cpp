#include <algorithm>
#include <array>
#include <cstdio>
#include <meta>
#include <string>
#include <string_view>
#include <type_traits>

import reflection;

namespace left
{
int same( int );
using Name = int;
}
namespace right
{
int same( int );
}

template< std::meta::info Entity >
consteval std::string_view key()
{
    return std::define_static_string( reflection::qualifiedKey( Entity ) );
}

// Only ordinary immutable strings cross from constant evaluation to runtime.
constexpr auto a = key< ^^left::same >();
constexpr auto b = key< ^^right::same >();
static_assert( a != b );
static_assert( key< ^^left::Name >() == key< ^^int >() );

int main
(
    int argc,
    char **
)
{
    std::array< std::string_view, 2 > publicKeys = argc == 1 ? std::array{ a, b } : std::array{ b, a };
    std::ranges::sort( publicKeys );
    for( const auto name : publicKeys )
    {
        std::puts( name.data() );
    }
}
