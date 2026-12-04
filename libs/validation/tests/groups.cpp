#include <concepts>
#include <cstdlib>
#include <expected>
#include <meta>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

import validation;

namespace
{
struct Trim
{
    static std::expected< void, std::string > apply( std::string &text )
    {
        if( text.starts_with( ' ' ) )
        {
            text.erase( 0, 1 );
        }
        return {};
    }
};

using Normalize = validation::RuleSet< validation::Custom< Trim >{} >;
using Checked =
    validation::RuleSet< validation::Use< Normalize >{}, validation::MinLength{ 2 }, validation::MaxLength{ 3 } >;

struct[[
    = validation::RuleSource{},
    = validation::Use< Checked >{}
]]
Provider
{
};

struct Grouped
{
    [[
        = validation::Use< Provider >{},
        = validation::PathName{ "display_label" }
    ]]
    std::string text;
};

struct Direct
{
    [[
        = validation::Custom< Trim >{},
        = validation::MinLength{ 2 },
        = validation::MaxLength{ 3 },
        = validation::PathName{ "display_label" }
    ]]
    std::string text;
};

using Name  = validation::ValidatedValue< struct NameTag, std::string, Checked >;
using Title = validation::ValidatedValue< struct TitleTag, std::string, Checked >;

static_assert( !std::default_initializable< Name > && !std::constructible_from< Name, std::string > );
static_assert( std::same_as< decltype( std::declval< const Name & >().get() ), const std::string & > );
static_assert( !std::same_as< Name, Title > && !std::is_constructible_v< Name, Title > );
}

int main()
{
    Grouped grouped{ "  ab" };
    Direct  direct{ "  ab" };
    if
    (
        !validation::validate( grouped ) ||
        !validation::validate( direct )  ||
        grouped.text != " ab"            ||
        grouped.text != direct.text
    )
    {
        return EXIT_FAILURE;
    }
    Grouped    rejected{ " x" };
    const auto invalid = validation::validate( rejected );
    const auto typed   = Name::create( " ab" );
    if
    (
        invalid                                    ||
        invalid.error().size() != 1                ||
        invalid.error()[0].path != "display_label" ||
        !typed
    )
    {
        return EXIT_FAILURE;
    }
    auto original = *typed;
    auto moved    = std::move( original );
    return original.get() == "ab" && moved.get() == "ab" && moved.copyValue() == "ab" && !Name::create( " x" )
               ? EXIT_SUCCESS
               : EXIT_FAILURE;
}
