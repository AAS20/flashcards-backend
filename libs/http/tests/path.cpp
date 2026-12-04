#include <cstdlib>
#include <expected>
#include <meta>
#include <vector>
#include <string_view>

import http.descriptors;

static_assert( http::parsePath( "/" ).count == 0 );
static_assert( http::parsePath( "/api/decks/{id}/cards" ).placeholders == 1 );
static_assert( http::parsePath( "/x/{entry}/" ).trailingSlash );
static_assert( http::routesOverlap( "/x/{id}", http::parsePath( "/x/{id}" ), "/x/top", http::parsePath( "/x/top" ) ) );
static_assert
(
    !http::routesOverlap( "/x/top", http::parsePath( "/x/top" ), "/x/bottom", http::parsePath( "/x/bottom" ) )
);

namespace endpoints
{
struct Dependencies
{
};

[[
    = http::Route{ http::Method::get, "/api/decks/{id}" },
    = http::OperationId{ "readDeck" },
    = http::Tag{ "Decks" },
    = http::Summary{ "Read deck" },
    = http::Success< 200, int >{},
    = http::Failure< 404, std::string >{}
]]
std::expected< int, bool > read
(
    [[= http::Path{ "id" }]]
    int id,
    [[= http::Inject{}]]
    Dependencies &
)
{
    return id;
}

[[
    = http::Route{ http::Method::put, "/api/decks/{id}" },
    = http::OperationId{ "writeDeck" },
    = http::Success< 204 >{}
]]
std::expected< void, bool > write
(
    [[= http::Path{ "id" }]]
    int,
    [[= http::Body{}]]
    const std::string &
)
{
    return {};
}
}

using Registry = http::Registry< ^^endpoints >;
static_assert( Registry::size == 2 );
static_assert
(
    [] consteval
    {
        const auto plans = Registry::inspect();
        for( const auto &plan : plans )
        {
            if( plan.operation.view() == "writeDeck" )
            {
                return plan.slots.size() == 2 && plan.slots[1].source == http::Source::body &&
                       plan.responses.size() == 1 && plan.responses[0].status == 204;
            }
        }
        return false;
    }()
);

int main()
{
    constexpr auto path = std::string_view( "/api/decks/{deck_id}/{card_id}/" );
    return http::positionalPattern( path, http::parsePath( path ) ) == "/api/decks/{1}/{2}/" ? EXIT_SUCCESS
                                                                                             : EXIT_FAILURE;
}
