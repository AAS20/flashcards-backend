module;
#include <json/json.h>
#include <array>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

export module serialization_test.models;
import serialization;

export namespace test_serialization
{

enum class Mode
{
    first,
    second
};
struct Id
{
    int value;
};

struct IdCodec
{
    static json::Result< Json::Value > serialize( Id id )
    {
        return Json::Value( std::to_string( id.value ) );
    }
    static json::Result< Id > deserialize( const Json::Value &value )
    {
        if( value.isString() && value.asString() == "7" )
        {
            return Id{ 7 };
        }
        return std::unexpected( json::Error{ { json::Code::custom, "", "7", "", "Expected ID 7" } } );
    }
    static Json::Value schema( json::Direction )
    {
        Json::Value result( Json::objectValue );
        result["type"]  = "string";
        result["const"] = "7";
        return result;
    }
};

struct[[
    = json::Serializable{},
    = json::Deserializable{}
]]
Coordinates
{
    int x;
    int y;
};

struct[[
    = json::Serializable{},
    = json::Deserializable{},
    = json::ExplicitFields{}
]]
Projection
{
    [[
        = json::Field{},
        = json::Name( "user_id" ),
        = json::ReadOnly{}
    ]]
    int id;
    [[
        = json::Field{},
        = json::Required{}
    ]]
    std::string                    name;
    [[
        = json::Field{},
        = json::WriteOnly{}
    ]]
    std::string                   credential;
    [[
        = json::Field{},
        = json::OmitIfNull{}
    ]]
    std::optional< std::string > note;
    [[
        = json::Field{},
        = json::OmitIfDefault{},
        = json::Default{ 3 }
    ]]
    int count;
    [[
        = json::Field{},
        = json::Flatten{}
    ]]
    Coordinates                     coords;
    [[
        = json::Field{},
        = json::Converter< IdCodec >{}
    ]]
    Id                 code;
    [[
        = json::Field{},
        = json::EnumAsString{}
    ]]
    Mode                       mode;
    [[
        = json::Field{},
        = json::Ignore{}
    ]]
    int                              ignored;
    int                                                                      internal;
};

struct OptionalIdCodec
{
    static json::Result< Json::Value > serialize( const std::optional< Id > &id )
    {
        if( !id )
        {
            return Json::Value{};
        }
        return IdCodec::serialize( *id );
    }

    static json::Result< std::optional< Id > > deserialize( const Json::Value &value )
    {
        if( value.isNull() )
        {
            return std::optional< Id >{};
        }
        return IdCodec::deserialize( value ).transform
        (
            []( Id id )
            {
                return std::optional< Id >( id );
            }
        );
    }

    static Json::Value schema( json::Direction direction )
    {
        auto schema = IdCodec::schema( direction );
        if( direction == json::Direction::output )
        {
            return schema;
        }
        Json::Value input( Json::objectValue );
        Json::Value null( Json::objectValue );
        null["type"] = "null";
        input["anyOf"].append( std::move( schema ) );
        input["anyOf"].append( std::move( null ) );
        return input;
    }
};

struct NumericTextCodec
{
    static json::Result< Json::Value > serialize( int value )
    {
        return Json::Value( std::to_string( value ) );
    }

    static json::Result< int > deserialize( const Json::Value &value )
    {
        if( value.isString() && value.asString() == "7" )
        {
            return 7;
        }
        if( value.isString() && value.asString() == "3" )
        {
            return 3;
        }
        return std::unexpected( json::Error{ { json::Code::custom, "", "3 or 7", "", "Expected numeric text" } } );
    }

    static Json::Value schema( json::Direction )
    {
        Json::Value shape( Json::objectValue );
        shape["type"] = "string";
        shape["enum"].append( "3" );
        shape["enum"].append( "7" );
        return shape;
    }
};

struct[[
    = json::Serializable{},
    = json::Deserializable{}
]]
OptionalCoordinates
{
    [[= json::OmitIfNull{}]]
    std::optional< int > z;
};

struct[[
    = json::Serializable{},
    = json::Deserializable{}
]]
Composition
{
    [[
        = json::OmitIfNull{},
        = json::Converter< OptionalIdCodec >{}
    ]]
    std::optional< Id >           id;
    [[
        = json::OmitIfNull{},
        = json::EnumAsString{}
    ]]
    std::optional< Mode >                         mode;
    [[
        = json::OmitIfDefault{},
        = json::Default{ 3 },
        = json::Converter< NumericTextCodec >{}
    ]]
    int count = 3;
    [[
        = json::Required{},
        = json::WriteOnly{}
    ]]
    std::string                                        credential;
    [[= json::Flatten{}]]
    OptionalCoordinates                                                        coordinates;
};

struct[[
    = json::Serializable{},
    = json::Deserializable{}
]]
Sample
{
    bool                                          flag;
    unsigned                                      small;
    double                                        measure;
    std::vector< Coordinates >                    items;
    std::array< int, 2 >                          pair;
    std::map< std::string, std::optional< int > > map;
    Mode                                          numeric_enum;
};

struct[[
    = json::Deserializable{},
    = json::Unknown{ json::UnknownFields::ignore }
]]
Lenient
{
    [[= json::Default{ json::FixedString{ "sample" } }]]
    std::string name;
};

} // namespace test_serialization
