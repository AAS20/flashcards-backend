#include <json/json.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <source_location>
#include <string_view>
#include <vector>

import serialization;
import serialization_test.models;

namespace
{
void check
(
    bool condition,
    std::source_location line = std::source_location::current()
)
{
    if( !condition )
    {
        std::fprintf
        (
            stderr,
            "Serialization check failed at line %u\n",
            line.line()
        );
        std::abort();
    }
}
}

namespace
{

void checkFloatingRange()
{
    constexpr auto limit = std::numeric_limits< double >::max();
    constexpr auto wide  = std::numeric_limits< long double >::max();
    const auto     exact = json::serialize( static_cast< long double >( limit ) );
    check( exact && exact->asDouble() == limit );
    for( const auto value : { std::numeric_limits< double >::infinity(),
             -std::numeric_limits< double >::infinity(),
             std::numeric_limits< double >::quiet_NaN() } )
    {
        const auto rejected = json::serialize( value );
        check( !rejected && rejected.error().front().code == json::Code::range );
    }
    if constexpr( wide > limit )
    {
        // A value just above DBL_MAX can round down to DBL_MAX if converted before checking.
        const auto above = std::nextafter( static_cast< long double >( limit ), wide );
        for( const auto value : { above, -above, wide, -wide } )
        {
            const auto rejected = json::serialize( std::vector< long double >{ value } );
            check
            (
                !rejected && rejected.error().front().code == json::Code::range &&
                rejected.error().front().path == "[0]"
            );
        }
    }
}

void checkComposition()
{
    using namespace test_serialization;
    auto encoded = json::serialize( Composition{ { Id{ 7 } }, Mode::second, 7, "secret", { { 4 } } } );
    check( encoded && ( *encoded )["id"].asString() == "7" );
    check( ( *encoded )["mode"].asString() == "second" );
    check( ( *encoded )["count"].asString() == "7" && ( *encoded )["z"].asInt() == 4 );
    check( !encoded->isMember( "credential" ) );
    check( json::deserialize< Composition >( *encoded ).error().front().code == json::Code::missing );
    ( *encoded )["credential"] = "secret";
    const auto decoded         = json::deserialize< Composition >( *encoded );
    check( decoded && decoded->id->value == 7 && decoded->mode == Mode::second );
    check( decoded->count == 7 && decoded->coordinates.z == 4 );
    for( const auto key : { "id", "mode", "z" } )
    {
        ( *encoded )[key] = Json::Value{};
    }
    encoded->removeMember( "count" );
    const auto absent = json::deserialize< Composition >( *encoded );
    check( absent && !absent->id && !absent->mode && absent->count == 3 && !absent->coordinates.z );
    check( json::serialize( *absent )->empty() );

    const auto input  = json::schema_of< Composition, json::Direction::input >();
    const auto output = json::schema_of< Composition >();
    check( input && output );
    const auto &inputFields  = ( *input )["properties"];
    const auto &outputFields = ( *output )["properties"];
    check( inputFields["id"]["anyOf"][0]["const"].asString() == "7" );
    check( inputFields["mode"]["anyOf"][1]["type"].asString() == "null" );
    check( inputFields["count"]["default"].asString() == "3" );
    check( inputFields["credential"]["writeOnly"].asBool() );
    check( ( *input )["required"].size() == 1 && ( *input )["required"][0].asString() == "credential" );
    check( outputFields["id"]["type"].asString() == "string" );
    check( outputFields["mode"]["enum"][1].asString() == "second" );
    check( outputFields["count"]["type"].asString() == "string" );
    check( outputFields["z"]["type"].asString() == "integer" );
    check( !outputFields.isMember( "credential" ) && !output->isMember( "required" ) );
}

}

int main()
{
    checkComposition();
    checkFloatingRange();
    using namespace test_serialization;
    const Projection projection{ 1, "Name", "secret", {}, 3, { 2, 3 }, { 7 }, Mode::second, 9, 100 };
    auto             wire = json::serialize( projection );
    check( wire && ( *wire )["user_id"].asInt() == 1 && ( *wire )["x"].asInt() == 2 );
    check( ( *wire )["mode"].asString() == "second" && ( *wire )["code"].asString() == "7" );
    for( const auto key : { "credential", "note", "ignored", "internal", "count" } )
    {
        check( !wire->isMember( key ) );
    }
    check( json::deserialize< Projection >( *wire ).error().front().code == json::Code::read_only );
    wire->removeMember( "user_id" );
    ( *wire )["credential"] = "input";
    ( *wire )["note"]       = Json::Value{};
    const auto decoded      = json::deserialize< Projection >( *wire );
    check( decoded && decoded->id == 0 && decoded->credential == "input" && decoded->count == 3 && !decoded->note );
    check( decoded->coords.y == 3 && decoded->mode == Mode::second && decoded->code.value == 7 );
    ( *wire )["internal"] = 1;
    check( json::deserialize< Projection >( *wire ).error().front().code == json::Code::unknown );
    wire->removeMember( "internal" );
    wire->removeMember( "name" );
    check( json::deserialize< Projection >( *wire ).error().front().code == json::Code::missing );
    ( *wire )["name"] = "Name";
    ( *wire )["code"] = "bad";
    check( json::deserialize< Projection >( *wire ).error().front().path == "code" );

    const Sample sample{ true, 4, 1.5, { { 1, 2 } }, { 10, 11 }, { { "m", {} }, { "n", 2 } }, Mode::first };
    auto         serialized = json::serialize( sample );
    check( serialized && json::serialize( *json::deserialize< Sample >( *serialized ) ) == serialized );

    auto invalid             = *serialized;
    invalid["flag"]          = 1;
    invalid["small"]         = -1;
    invalid["numeric_enum"]  = 17;
    invalid["items"][0]["x"] = 0.5;
    invalid["pair"]          = Json::Value( Json::arrayValue );
    auto errors              = json::deserialize< Sample >( invalid );
    check( !errors && errors.error().size() == 5 && errors.error()[2].path == "items[0].x" );
    check( !json::deserialize< unsigned char >( Json::Value( 256 ) ) );
    check( !json::deserialize< int >( Json::Value( 1.0 ) ) );
    check( json::serialize( std::string_view( "temporary" ) )->asString() == "temporary" );
    check( !json::deserialize< Sample >( Json::Value( Json::arrayValue ) ) );
    check( json::deserialize< Lenient >( invalid )->name == "sample" );

    const auto input_schema  = json::schema_of< Projection, json::Direction::input >();
    const auto output_schema = json::schema_of< Projection >();
    check( input_schema && output_schema );
    check( !( *input_schema )["properties"].isMember( "user_id" ) );
    check( ( *input_schema )["properties"]["credential"]["writeOnly"].asBool() );
    check( ( *input_schema )["properties"]["note"]["anyOf"][1]["type"].asString() == "null" );
    check( ( *input_schema )["properties"]["count"]["default"].asInt() == 3 );
    check( ( *input_schema )["properties"]["code"]["const"].asString() == "7" );
    check( ( *output_schema )["properties"].isMember( "x" ) );
    check( !( *output_schema )["properties"].isMember( "credential" ) );
}
