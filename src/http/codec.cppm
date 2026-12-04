module;
#include <drogon/drogon.h>
#include <drogon/utils/Utilities.h>
#include <json/json.h>

#include <algorithm>
#include <array>
#include <map>
#include <meta>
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

module flashcards.presentation.http:codec;
import flashcards.application;
import flashcards.presentation.dto;
import flashcards.presentation.error_projection;
import serialization;

namespace flashcards::http
{

using namespace drogon;

HttpResponsePtr replyJson
(
    Json::Value    value,
    HttpStatusCode status
)
{
    auto reply = HttpResponse::newHttpJsonResponse( std::move( value ) );
    reply->setStatusCode( status );
    return reply;
}

template< typename Dto >
HttpResponsePtr replyDto
(
    const Dto      &value,
    HttpStatusCode status
)
{
    auto body = json::serialize( value );
    if( body )
    {
        return replyJson( std::move( *body ), status );
    }

    auto response = HttpResponse::newHttpResponse();
    response->setStatusCode( k500InternalServerError );
    response->setContentTypeCode( CT_APPLICATION_JSON );
    response->setBody( R"({"code":"internal","message":"Внутренняя ошибка сервера"})" );
    return response;
}

HttpResponsePtr fail
(
    HttpStatusCode                              status,
    const char                                 *code,
    const char                                 *message,
    const std::map< std::string, std::string > &fields = {}
)
{
    return replyDto( wire::Error{ code, message, fields.empty() ? std::nullopt : std::optional( fields ) }, status );
}

enum class TransportCode
{
    invalidPath,
    malformedBody,
    decodeIssue,
    unsupportedMediaType,
    methodNotAllowed,
    notFound,
    originForbidden,
    internal
};

struct TransportIssue
{
    TransportCode                        code;
    std::map< std::string, std::string > fields{};
};

HttpResponsePtr toResponse( const TransportIssue &issue )
{
    switch( issue.code )
    {
    case TransportCode::invalidPath:
    case TransportCode::malformedBody:
    case TransportCode::decodeIssue:
        return fail
        (
            k400BadRequest,
            "invalid_input",
            "Некорректные данные",
            issue.fields
        );
    case TransportCode::unsupportedMediaType:
        return fail
        (
            k415UnsupportedMediaType,
            "unsupported_media_type",
            "Ожидается Content-Type application/json"
        );
    case TransportCode::methodNotAllowed:
        return fail
        (
            k405MethodNotAllowed,
            "method_not_allowed",
            "Недопустимый метод"
        );
    case TransportCode::notFound:
        return fail
        (
            k404NotFound,
            "not_found",
            "Ресурс не найден"
        );
    case TransportCode::originForbidden:
        return fail
        (
            k403Forbidden,
            "origin_forbidden",
            "Запрос CORS не разрешён"
        );
    case TransportCode::internal:
        break;
    }
    return fail
    (
        k500InternalServerError,
        "internal",
        "Внутренняя ошибка сервера"
    );
}

HttpResponsePtr toResponse( const Error &error )
{
    const auto projection = projectError( error );
    return replyDto( projection.body, static_cast< HttpStatusCode >( projection.status ) );
}

HttpResponsePtr noContent()
{
    auto response = HttpResponse::newHttpResponse();
    response->setStatusCode( k204NoContent );
    return response;
}

std::string_view trimAscii( std::string_view value )
{
    auto first = value.find_first_not_of( " \t" );
    return first == std::string_view::npos ? std::string_view{}
                                           : value.substr( first, value.find_last_not_of( " \t" ) - first + 1 );
}

std::string lowerAscii( std::string_view value )
{
    std::string result( value );
    for( auto &ch : result )
    {
        if( ch >= 'A' && ch <= 'Z' )
        {
            ch = static_cast< char >( ch - 'A' + 'a' );
        }
    }
    return result;
}

std::expected< Json::Value, TransportIssue > readJson( const HttpRequestPtr &request )
{
    std::string_view header = request->getHeader( "content-type" );
    if( lowerAscii( trimAscii( header.substr( 0, header.find( ';' ) ) ) ) != "application/json" )
    {
        return std::unexpected( TransportIssue{ TransportCode::unsupportedMediaType } );
    }
    Json::CharReaderBuilder builder;
    Json::CharReaderBuilder::strictMode( &builder.settings_ );
    builder["stackLimit"] = 32;
    const std::unique_ptr< Json::CharReader > reader( builder.newCharReader() );
    auto                                      body = request->body();
    Json::Value                               input;
    if( body.empty() )
    {
        return std::unexpected( TransportIssue{ TransportCode::malformedBody } );
    }
    try
    {
        if( !reader->parse( body.data(), body.data() + body.size(), &input, nullptr ) || !input.isObject() )
        {
            return std::unexpected( TransportIssue{ TransportCode::malformedBody } );
        }
    }
    catch( const Json::Exception & )
    {
        return std::unexpected( TransportIssue{ TransportCode::malformedBody } );
    }

    return input;
}

TransportIssue bodyError( const json::Error &error )
{
    std::map< std::string, std::string > fields;
    for( const auto &issue : error )
    {
        if( issue.path.empty() || issue.code == json::Code::unknown )
        {
            return { TransportCode::decodeIssue };
        }
        if( issue.code == json::Code::missing )
        {
            fields[issue.path] = "Обязательное поле";
        }
        else if( issue.code == json::Code::range )
        {
            fields[issue.path] = "Число вне допустимого диапазона";
        }
        else
        {
            fields[issue.path] = "Недопустимый тип значения";
        }
    }
    return { TransportCode::decodeIssue, std::move( fields ) };
}

template< typename Dto, typename Handler >
HttpResponsePtr withJson
(
    const HttpRequestPtr &request,
    Handler              handler
)
{
    auto raw = readJson( request );
    if( !raw )
    {
        return toResponse( raw.error() );
    }
    auto typed = json::deserialize< Dto >( *raw );
    return typed ? handler( std::move( *typed ) ) : toResponse( bodyError( typed.error() ) );
}

std::optional< Id > parseId( std::string_view value )
{
    Id id{};
    const auto [end, error] = std::from_chars( value.data(), value.data() + value.size(), id );
    if
    (
        error != std::errc{}               ||
        end != value.data() + value.size() ||
        !validId( id )
    )
    {
        return {};
    }
    return id;
}

} // namespace flashcards::http
