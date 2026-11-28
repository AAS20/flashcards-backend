module;
#include <drogon/drogon.h>
#include <drogon/utils/Utilities.h>
#include <json/json.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <expected>
#include <functional>
#include <iostream>
#include <memory>
#include <string_view>
#include <syncstream>
#include <utility>
#include <vector>

module flashcards.presentation.http;
import :codec;
import :routing;
import flashcards.application;
import flashcards.presentation.dto;

namespace flashcards
{
namespace
{

using namespace drogon;
using namespace http;

void registerDeckRoutes
(
    const std::shared_ptr< Api > &api,
    Application                  &application
)
{
    route
    (
        api,
        "/api/decks",
        { Get, Post },
        [&application]( const HttpRequestPtr &request )
        {
            if( request->method() == Get )
            {
                return toResponse( application.send( ListDecks{} ) );
            }
            return withJson< wire::DeckInput >
            (
                request,
                [&]( wire::DeckInput input )
                {
                    return toResponse
                    (
                        application.send( CreateDeck{ std::move( input.name ), std::move( input.description ) } ),
                        k201Created
                    );
                }
            );
        }
    );

    routeWithId
    (
        api,
        "/api/decks/{1}",
        { Get, Put, Delete },
        [&application]
        (
            const HttpRequestPtr &request,
            Id                   id
        )
        {
            if( request->method() == Get )
            {
                return toResponse( application.send( GetDeck{ id } ) );
            }
            if( request->method() == Delete )
            {
                return toResponse( application.send( DeleteDeck{ id } ) );
            }
            return withJson< wire::DeckInput >
            (
                request,
                [&]( wire::DeckInput input )
                {
                    return toResponse
                    (
                        application.send( UpdateDeck{ id, std::move( input.name ), std::move( input.description ) } )
                    );
                }
            );
        }
    );

    routeWithId
    (
        api,
        "/api/decks/{1}/cards",
        { Get, Post },
        [&application]
        (
            const HttpRequestPtr &request,
            Id                   id
        )
        {
            if( request->method() == Get )
            {
                return toResponse( application.send( ListCards{ id } ) );
            }
            return withJson< wire::CardInput >
            (
                request,
                [&]( wire::CardInput input )
                {
                    return toResponse
                    (
                        application.send( CreateCard{ id, std::move( input.question ), std::move( input.answer ) } ),
                        k201Created
                    );
                }
            );
        }
    );
}

void registerCardRoutes
(
    const std::shared_ptr< Api > &api,
    Application                  &application
)
{
    routeWithId
    (
        api,
        "/api/cards/{1}",
        { Get, Put, Delete },
        [&application]
        (
            const HttpRequestPtr &request,
            Id                   id
        )
        {
            if( request->method() == Get )
            {
                return toResponse( application.send( GetCard{ id } ) );
            }
            if( request->method() == Delete )
            {
                return toResponse( application.send( DeleteCard{ id } ) );
            }
            return withJson< wire::CardInput >
            (
                request,
                [&]( wire::CardInput input )
                {
                    return toResponse
                    (
                        application.send( UpdateCard{ id, std::move( input.question ), std::move( input.answer ) } )
                    );
                }
            );
        }
    );
}

void registerStudyRoutes
(
    const std::shared_ptr< Api > &api,
    Application                  &application
)
{
    routeWithId
    (
        api,
        "/api/decks/{1}/study",
        { Get },
        [&application]
        (
            const HttpRequestPtr &request,
            Id                   id
        )
        {
            return toResponse( application.send( Study{ id, request->getParameter( "mode" ) } ) );
        }
    );
    routeWithId
    (
        api,
        "/api/decks/{1}/statistics",
        { Get },
        [&application]
        (
            const HttpRequestPtr &,
            Id id
        )
        {
            return toResponse( application.send( GetStatistics{ id } ) );
        }
    );
    routeWithId
    (
        api,
        "/api/cards/{1}/reviews",
        { Post },
        [&application]
        (
            const HttpRequestPtr &request,
            Id                   id
        )
        {
            return withJson< wire::ReviewInput >
            (
                request,
                [&]( wire::ReviewInput input )
                {
                    return toResponse( application.send
                    (
                        AddReview{ id, std::move( input.requestId ), input.revision, input.remembered }
                    ) );
                }
            );
        }
    );
}

} // namespace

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

    route
    (
        api,
        "/health",
        { Get },
        [&application]( const HttpRequestPtr & )
        {
            auto result = application.send( Health{} );
            if( !result )
            {
                return toResponse( result.error() );
            }
            return replyDto( wire::Health{}, k200OK );
        }
    );

    registerDeckRoutes( api, application );
    registerCardRoutes( api, application );
    registerStudyRoutes( api, application );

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
