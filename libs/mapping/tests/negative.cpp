#include <meta>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

import mapping;

#if CASE == 0
struct Source
{
    int unrelated;
};
struct[[= mapping::Mappable{}]]
Target
{
    int value;
};
#elif CASE == 1
struct Source
{
    int first;
    int second;
};
struct[[= mapping::Mappable{}]]
Target
{
    [[
        = mapping::From{ "first" },
        = mapping::From{ "second" }
    ]]
    int value;
};
#elif CASE == 2
struct Source
{
    long long value;
};
struct[[= mapping::Mappable{}]]
Target
{
    int value;
};
#elif CASE == 3
enum class First
{
    one
};
enum class Second
{
    one
};
struct Source
{
    First value;
};
struct[[= mapping::Mappable{}]]
Target
{
    Second value;
};
#elif CASE == 4
struct Source
{
    std::optional< int > value;
};
struct[[= mapping::Mappable{}]]
Target
{
    int value;
};
#elif CASE == 5
struct Bad
{
    static unsigned apply( const int & )
    {
        return 1U;
    }
};
struct Source
{
    int value;
};
struct[[= mapping::Mappable{}]]
Target
{
    [[= mapping::Converter< Bad >{}]]
    int value;
};
#elif CASE == 6 || CASE == 10
struct Source
{
    std::string value;
};
struct[[= mapping::Mappable{}]]
Target
{
    std::string_view value;
};
#elif CASE == 7
struct Source
{
    int value;
};
class[[= mapping::Mappable{}]]
Target
{
    int value;
};
#elif CASE == 8
class Source
{
    int value;
};
struct[[= mapping::Mappable{}]]
Target
{
    int value;
};
#elif CASE == 9
struct Source
{
    std::vector< Source > values;
};
struct[[= mapping::Mappable{}]]
Target
{
    std::vector< Target > values;
};
#elif CASE == 11
struct Source
{
    int value;
};
struct[[
    = mapping::Mappable{},
    = mapping::ExplicitFields{}
]]
Target
{
    [[= mapping::From{ "value" }]]
    int unselected;
};
#elif CASE == 12
struct Source
{
    int *value;
};
struct[[= mapping::Mappable{}]]
Target
{
    int *value;
};
#elif CASE == 13
struct Source
{
    int value;
};
struct[[= mapping::Mappable{}]]
Target
{
    [[
        = mapping::Ignore{},
        = mapping::Required{}
    ]]
    int value;
};
#elif CASE == 14
struct Source
{
    long long different;
};
struct[[= mapping::Mappable{}]]
Target
{
    [[= mapping::Default< 1U >{}]]
    int value;
};
#elif CASE == 15
struct Source
{
    int highest;
};
struct[[= mapping::Mappable{}]]
Target
{
    [[= mapping::From{ "highest.subfield" }]]
    int value;
};
#endif

int main()
{
#if CASE == 6
    auto output = mapping::borrow< Target >( Source{} );
#else
    using Plan = mapping::Plan< Target, Source, mapping::Mode::owned, mapping::Limits< 5 > >;
    static_assert( Plan::infallible || !Plan::infallible );
#endif
}
