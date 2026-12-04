module;
#include <drogon/drogon.h>

#include <memory>
#include <set>
#include <string>
#include <utility>

module flashcards.presentation.http;
import :routing;
import :binding;
import flashcards.application;

namespace flashcards
{
using namespace drogon;
using namespace http;

void registerApi
(
    Application             &application,
    std::set< std::string > origins
)
{
    auto api = std::make_shared< Api >( std::move( origins ) );
    app().registerPostRoutingAdvice
    (
        []( const HttpRequestPtr &request )
        {
            request->attributes()->insert( "drogon.customCORShandling", true );
        }
    );

    registerGroups( api, application );

    // This server exposes only the API, even when launched from a directory with static files.
    auto missing = [api]
    (
        const HttpRequestPtr &request,
        Reply                &&reply
    )
    {
        api->handle
        (
            request,
            std::move( reply ),
            {},
            []
            {
                return HttpResponsePtr{};
            }
        );
    };
    app().setDefaultHandler( missing );
    app().registerHandlerViaRegex( R"(^/.*$)", std::move( missing ) );
}

} // namespace flashcards
