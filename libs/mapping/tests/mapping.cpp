#include <array>
#include <cstdlib>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

import mapping;

namespace
{
struct Inner
{
    std::string name;
    int         score;
};
struct Source
{
    Inner                person;
    std::optional< int > absent;
    std::vector< Inner > people;
    std::array< int, 2 > range;
    std::string          secret;
    std::optional< int > maybe;
    int                  count;
};

struct[[= mapping::Mappable{}]]
Guest
{
    std::string name;
    long long   score;
};

struct[[
    = mapping::Mappable{},
    = mapping::ExplicitFields{}
]]
Card
{
    [[
        = mapping::Field{},
        = mapping::From{ "person.name" }
    ]]
    std::string display;
    [[
        = mapping::Field{},
        = mapping::Flatten{ "person" }
    ]]
    Guest         profile;
    [[
        = mapping::Field{},
        = mapping::Default< 9 >{}
    ]]
    int                absent;
    [[= mapping::Field{}]]
    std::vector< Guest >                            people;
    [[= mapping::Field{}]]
    std::array< long long, 2 >                      range;
    std::string                                                            secret = "not-copied";
    [[= mapping::Field{}]]
    std::optional< long long >                      maybe;
    [[= mapping::Field{}]]
    std::optional< int >                            count;
    [[
        = mapping::Field{},
        = mapping::Default< 11 >{}
    ]]
    int               extra;
};

struct[[= mapping::Mappable{}]]
View
{
    [[= mapping::From{ "person.name" }]]
    std::string_view name;
};

struct Positive
{
    static std::expected< long long, mapping::Code > apply( const int &number )
    {
        if( number < 0 )
        {
            return std::unexpected( mapping::Code::outOfRange );
        }
        return number;
    }
};

struct[[= mapping::Mappable{}]]
Checked
{
    [[= mapping::Converter< Positive >{}]]
    long long score;
};

struct[[= mapping::Mappable{}]]
Batch
{
    std::vector< Checked > people;
};
}

static_assert( mapping::describe( mapping::Code::outOfRange )->name == "out_of_range" );

int main()
{
    Source source{ { "Fox", 4 }, {}, { { "Fox", -4 }, { "Dot", -5 } }, { 1, 2 }, "private", {}, 5 };
    auto   card           = mapping::project< Card >( source );
    auto   view           = mapping::borrow< View >( source );
    source.person.name[0] = 'B';
    if
    (
        card.display != "Fox"       ||
        view.name != "Box"          ||
        card.profile.score != 4     ||
        card.absent != 9            ||
        card.people.size() != 2     ||
        card.range[1] != 2          ||
        card.secret != "not-copied" ||
        card.maybe.has_value()      ||
        card.count != 5             ||
        card.extra != 11
    )
    {
        return EXIT_FAILURE;
    }
    const auto rejected = mapping::map< Batch, mapping::Limits< 32, 1 > >( source );
    if
    (
        rejected                            ||
        !rejected.error().truncated         ||
        rejected.error().issues.size() != 1 ||
        rejected.error().issues.front().path != "people[0].score"
    )
    {
        return EXIT_FAILURE;
    }
    source.people[0].score = 4;
    source.people[1].score = 5;
    source.maybe           = 6;
    auto accepted          = mapping::map< Batch >( source );
    auto present           = mapping::project< Card >( source );
    return accepted && accepted->people[0].score == 4 && accepted->people[1].score == 5 && present.maybe == 6
               ? EXIT_SUCCESS
               : EXIT_FAILURE;
}
