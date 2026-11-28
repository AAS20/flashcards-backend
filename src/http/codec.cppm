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

module flashcards.presentation.http:codec;
import flashcards.application;
import flashcards.presentation.dto;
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

HttpResponsePtr invalid( const std::map< std::string, std::string > &fields = {} )
{
    return fail
    (
        k400BadRequest,
        "invalid_input",
        "Некорректные данные",
        fields
    );
}

HttpResponsePtr toResponse( const Error &error )
{
    switch( error.code )
    {
    case ErrorCode::invalidInput:
        return fail
        (
            k400BadRequest,
            "invalid_input",
            error.message.c_str(),
            error.fields
        );
    case ErrorCode::notFound:
        return fail
        (
            k404NotFound,
            "not_found",
            error.message.c_str()
        );
    case ErrorCode::staleRevision:
        return fail
        (
            k409Conflict,
            "stale_revision",
            error.message.c_str()
        );
    case ErrorCode::requestConflict:
        return fail
        (
            k409Conflict,
            "request_conflict",
            error.message.c_str()
        );
    case ErrorCode::unavailable:
        return fail
        (
            k503ServiceUnavailable,
            "unavailable",
            "База данных временно недоступна"
        );
    case ErrorCode::internal:
        return fail
        (
            k500InternalServerError,
            "internal",
            "Внутренняя ошибка сервера"
        );
    }
    return fail
    (
        k500InternalServerError,
        "internal",
        "Внутренняя ошибка сервера"
    );
}

HttpResponsePtr noContent()
{
    auto response = HttpResponse::newHttpResponse();
    response->setStatusCode( k204NoContent );
    return response;
}

template< typename T >
HttpResponsePtr toResponse
(
    Result< T > result,
    HttpStatusCode status = k200OK
)
{
    if( !result )
    {
        return toResponse( result.error() );
    }
    if constexpr( std::is_void_v< T > )
    {
        return noContent();
    }
    else if constexpr( std::is_same_v< T, ReviewOutcome > )
    {
        return replyDto( wire::project( result->review ), result->inserted ? k201Created : k200OK );
    }
    else
    {
        return replyDto( wire::project( *result ), status );
    }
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

std::expected< Json::Value, HttpResponsePtr > readJson( const HttpRequestPtr &request )
{
    std::string_view header = request->getHeader( "content-type" );
    if( lowerAscii( trimAscii( header.substr( 0, header.find( ';' ) ) ) ) != "application/json" )
    {
        return std::unexpected
        (
            fail( k415UnsupportedMediaType, "unsupported_media_type", "Ожидается Content-Type application/json" )
        );
    }
    Json::CharReaderBuilder builder;
    Json::CharReaderBuilder::strictMode( &builder.settings_ );
    builder["stackLimit"] = 32;
    const std::unique_ptr< Json::CharReader > reader( builder.newCharReader() );
    auto                                      body = request->body();
    Json::Value                               input;
    if( body.empty() )
    {
        return std::unexpected( invalid() );
    }
    try
    {
        if( !reader->parse( body.data(), body.data() + body.size(), &input, nullptr ) || !input.isObject() )
        {
            return std::unexpected( invalid() );
        }
    }
    catch( const Json::Exception & )
    {
        return std::unexpected( invalid() );
    }

    return input;
}

HttpResponsePtr bodyError( const json::Error &error )
{
    std::map< std::string, std::string > fields;
    for( const auto &issue : error )
    {
        if( issue.path.empty() || issue.code == json::Code::unknown )
        {
            return invalid();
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
    return invalid( fields );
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
        return raw.error();
    }
    auto typed = json::deserialize< Dto >( *raw );
    return typed ? handler( std::move( *typed ) ) : bodyError( typed.error() );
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
