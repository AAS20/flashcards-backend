#include <meta>
#include <optional>
#include <vector>

import errors;

#if CASE == 0
enum class[[= errors::ErrorDomain{ "test" }]]
Code
{
    missing[[= errors::Name{ "missing" }]]
};
constexpr auto rejected = errors::descriptor( Code::missing );
#elif CASE == 1
enum class[[= errors::ErrorDomain{ "test" }]]
Code
{
    left[[
        = errors::Name{ "left" },
        = errors::Category::internal
    ]]   = 1,
    right[[
        = errors::Name{ "right" },
        = errors::Category::internal
    ]] = 1
};
constexpr auto rejected = errors::descriptor( Code::left );
#elif CASE == 2
constexpr auto rejected = errors::Name{ "Not valid" };
#elif CASE == 3 || CASE == 4
struct From
{
};
struct To
{
};
struct Boundary
{
};
#if CASE == 4
template<>
struct errors::Converter< From, To, Boundary >
{
    static int apply( From );
};
#endif
auto rejected()
{
    return errors::convert< To, Boundary >( From{} );
}
#elif CASE == 5 || CASE == 6
enum class[[= errors::ErrorDomain{ "test" }]]
Code
{
    left[[
        = errors::Name{ "same" },
        = errors::Category::internal
    ]] = 1,
#if CASE == 5
    right[[
        = errors::Name{ "same" },
        = errors::Category::internal
    ]] = 2,
#else
    right[[
        = errors::Name{ "right" },
        = errors::Category::internal,
        = errors::Category::internal
    ]] = 2,
#endif
};
constexpr auto rejected = errors::descriptor( Code::left );
#elif CASE == 7 || CASE == 8
struct Source
{
};
struct Middle
{
};
struct Target
{
};
struct Boundary
{
};
template<>
struct errors::Converter< Source, Middle, Boundary >
{
    static Middle apply( Source )
    {
        return {};
    }
};
template<>
struct errors::Converter< Middle, Target, Boundary >
{
    static Target apply( Middle )
    {
        return {};
    }
};
auto rejected()
{
#if CASE == 7
    return errors::convert< Target, Boundary >( Source{} );
#else
    return errors::convert< Middle, Boundary >( std::vector< Source >{ Source{}, Source{} } );
#endif
}
#endif

int main()
{
}
