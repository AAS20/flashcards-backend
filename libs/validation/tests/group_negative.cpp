#include <meta>
#include <expected>
#include <string>
#include <utility>
#include <vector>

import validation;

#if CASE == 0
using Group = validation::RuleSet< validation::Min{ 2 }, validation::Min{ 3 } >;
#elif CASE == 1
struct Group;
struct[[
    = validation::RuleSource{},
    = validation::Use< Group >{}
]]
Group
{
};
#elif CASE == 2
using Group = validation::RuleSet< validation::Min{ 4 }, validation::Max{ 3 } >;
#elif CASE == 3
struct Group
{
};
#elif CASE == 4
struct Alien
{
};
using Group = validation::RuleSet< Alien{} >;
#elif CASE == 5
struct Mutable
{
    static std::expected< void, std::string > apply( int &value )
    {
        ++value;
        return {};
    }
};
using Group = validation::RuleSet< validation::Custom< Mutable >{} >;
#elif CASE == 6
struct Object
{
    [[
        = validation::PathName{ "first_name" },
        = validation::PathName{ "second_name" }
    ]]
    int value;
};
#else
using Group  = validation::RuleSet< validation::Positive{} >;
using Strong = validation::ValidatedValue< struct IdentifierTag, int, Group >;
#endif

int main()
{
#if CASE == 5
    const int value = 2;
    (void)validation::validateValue< Group >( value );
#elif CASE == 6
    Object value{};
    (void)validation::validate( value );
#elif CASE == 7
    Strong value( 1 );
#elif CASE == 8
    auto created = Strong::create( 1 );
    (void)std::move( *created ).get();
#else
    int value = 2;
    (void)validation::validateValue< Group >( value );
#endif
}
