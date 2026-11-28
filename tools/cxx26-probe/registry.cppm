module;
#include <drogon/HttpResponse.h>
#include <meta>

export module flashcards_probe.registry;
export import flashcards_probe.handler;

namespace probe
{

template< typename Request >
consteval std::meta::info find_handler()
{
    std::meta::info match{};
    for( auto member : std::meta::members_of( ^^handlers, std::meta::access_context::unchecked() ) )
    {
        if
        (
            std::meta::is_function( member ) &&
            !std::meta::annotations_of_with_type( member, ^^Handler< Request > ).empty()
        )
        {
            if( match != std::meta::info{} )
            {
                throw "duplicate handler";
            }
            match = member;
        }
    }
    if( match == std::meta::info{} )
    {
        throw "missing handler";
    }
    return match;
}

export template< typename Request >
drogon::HttpResponsePtr send( const Request &request )
{
    return [:find_handler< Request >():]( request );
}

} // namespace probe
