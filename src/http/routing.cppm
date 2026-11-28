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

module flashcards.presentation.http:routing;
import :codec;
import flashcards.application;

namespace flashcards::http
{

using namespace drogon;

using Reply   = std::function< void( const HttpResponsePtr & ) >;
using Methods = std::vector< HttpMethod >;

std::string allowHeader( const Methods &methods )
{
    std::string value;
    for( auto method : methods )
    {
        value += to_string_view( method );
        value += ", ";
    }
    return value + "OPTIONS";
}

HttpResponsePtr methodNotAllowed( const Methods &methods )
{
    auto response = fail( k405MethodNotAllowed, "method_not_allowed", "Недопустимый метод" );
    response->addHeader( "Allow", allowHeader( methods ) );
    return response;
}

bool preflightHeadersAllowed( std::string_view headers )
{
    while( !headers.empty() )
    {
        auto comma = headers.find( ',' );
        if( lowerAscii( trimAscii( headers.substr( 0, comma ) ) ) != "content-type" )
        {
            return false;
        }
        if( comma == std::string_view::npos )
        {
            return true;
        }
        headers.remove_prefix( comma + 1 );
    }
    return true;
}

HttpResponsePtr options
(
    const HttpRequestPtr &request,
    const Methods        &methods,
    bool                 originAllowed
)
{
    const auto &requestedMethod = request->getHeader( "access-control-request-method" );
    if( !requestedMethod.empty() )
    {
        if( !originAllowed || !preflightHeadersAllowed( request->getHeader( "access-control-request-headers" ) ) )
        {
            return fail
            (
                k403Forbidden,
                "origin_forbidden",
                "Запрос CORS не разрешён"
            );
        }
        if( std::ranges::none_of
        (
            methods,
            [&]( auto method )
                {
                    return to_string_view( method ) == requestedMethod;
                }
        ) )
        {
            return methodNotAllowed( methods );
        }
    }
    auto response = noContent();
    auto allow    = allowHeader( methods );
    response->addHeader( "Allow", allow );
    if( originAllowed )
    {
        response->addHeader( "Access-Control-Allow-Methods", std::move( allow ) );
        response->addHeader( "Access-Control-Allow-Headers", "Content-Type" );
        if( request->getHeader( "access-control-request-private-network" ) == "true" )
        {
            response->addHeader( "Access-Control-Allow-Private-Network", "true" );
        }
    }
    return response;
}

class Api
{
public:
    explicit Api( std::set< std::string > origins )
        : m_origins( std::move( origins ) )
    {
    }

    template< typename Handler >
    void handle
    (
        const HttpRequestPtr &request,
        Reply                &&reply,
        const Methods        &methods,
        Handler              handler
    ) const
    {
        const auto start         = std::chrono::steady_clock::now();
        auto       origin        = request->getHeader( "origin" );
        const bool originAllowed = m_origins.contains( origin );
        const auto response      = dispatch( request, methods, originAllowed, std::move( handler ) );
        auto       requestId     = drogon::utils::getUuid();
        decorate
        (
            request,
            response,
            requestId,
            originAllowed,
            std::move( origin )
        );
        logResponse
        (
            request,
            response,
            start,
            std::move( requestId )
        );
        reply( response );
    }

private:
    template< typename Handler >
    static HttpResponsePtr dispatch
    (
        const HttpRequestPtr &request,
        const Methods        &methods,
        bool                 originAllowed,
        Handler              handler
    )
    {
        try
        {
            if( methods.empty() )
            {
                return fail
                (
                    k404NotFound,
                    "not_found",
                    "Ресурс не найден"
                );
            }
            else if( request->method() == Options )
            {
                return options
                (
                    request,
                    methods,
                    originAllowed
                );
            }
            else if( request->isHead() || std::ranges::find( methods, request->method() ) == methods.end() )
            {
                return methodNotAllowed( methods );
            }
            else
            {
                return handler();
            }
        }
        catch( const std::exception & )
        {
            return fail
            (
                k500InternalServerError,
                "internal",
                "Внутренняя ошибка сервера"
            );
        }
    }

    static void decorate
    (
        const HttpRequestPtr  &request,
        const HttpResponsePtr &response,
        const std::string     &requestId,
        bool                  originAllowed,
        std::string           origin
    )
    {
        response->addHeader( "X-Request-ID", requestId );
        response->addHeader( "X-Content-Type-Options", "nosniff" );
        response->addHeader( "Cache-Control", "no-store" );
        response->addHeader
        (
            "Vary",
            request->method() == Options ? "Origin, Access-Control-Request-Method, Access-Control-Request-Headers, "
                                           "Access-Control-Request-Private-Network"
                                         : "Origin"
        );
        if( originAllowed )
        {
            response->addHeader( "Access-Control-Allow-Origin", std::move( origin ) );
            response->addHeader( "Access-Control-Expose-Headers", "X-Request-ID" );
        }
    }

    static void logResponse
    (
        const HttpRequestPtr                  &request,
        const HttpResponsePtr                 &response,
        std::chrono::steady_clock::time_point start,
        std::string                           requestId
    )
    {
        Json::Value entry( Json::objectValue );
        entry["method"] = request->isHead() ? "HEAD" : request->methodString();
        entry["path"]   = request->path();
        entry["status"] = static_cast< int >( response->statusCode() );
        entry["duration_ms"] =
            std::chrono::duration< double, std::milli >( std::chrono::steady_clock::now() - start ).count();
        entry["request_id"] = std::move( requestId );
        Json::StreamWriterBuilder writer;
        writer["indentation"] = "";
        std::osyncstream( std::clog ) << Json::writeString( writer, entry ) << '\n';
    }

    std::set< std::string > m_origins;
};

template< typename Handler >
void route
(
    const std::shared_ptr< Api > &api,
    const std::string            &path,
    Methods                      methods,
    Handler                      handler
)
{
    app().registerHandler
    (
        path,
        [
            api,
            methods = std::move( methods ),
            handler
        ]
        (
            const HttpRequestPtr &request,
            Reply                &&reply
        )
        {
            api->handle
            (
                request,
                std::move( reply ),
                methods,
                [&]
                {
                    return handler( request );
                }
            );
        }
    );
}

template< typename Handler >
void routeWithId
(
    const std::shared_ptr< Api > &api,
    const std::string            &path,
    Methods                      methods,
    Handler                      handler
)
{
    app().registerHandler
    (
        path,
        [
            api,
            methods = std::move( methods ),
            handler
        ]
            (
                const HttpRequestPtr &request,
                Reply                &&reply,
                std::string          idText
            )
        {
            api->handle
            (
                request,
                std::move( reply ),
                methods,
                [&]
                {
                    auto id = parseId( idText );
                    return id ? handler( request, *id )
                              : invalid( { { "id", "Ожидается положительное безопасное целое число" } } );
                }
            );
        }
    );
}

} // namespace flashcards::http
