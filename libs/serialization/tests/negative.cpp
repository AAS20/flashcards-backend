#include <json/json.h>
#include <string_view>

import serialization;

struct Codec
{
};
struct Unannotated
{
    int value;
};
struct[[= json::Serializable{}]]
Flattened
{
    int id;
};

struct[[
    = json::Serializable{},
    = json::Deserializable{}
]]
Bad
{
#if CASE == 1
    [[= json::Name( "a" )]]
    int renamed;
    int                         a;
#elif CASE == 2
    [[
        = json::ReadOnly{},
        = json::WriteOnly{}
    ]]
    int access;
#elif CASE == 3
    [[= json::Converter< Codec >{}]]
    int invalid_codec;
#elif CASE == 4
    [[= json::Flatten{}]]
    Flattened flattened;
    int                             id;
#elif CASE == 5
    Unannotated missing_converter;
#elif CASE == 6
    std::string_view borrowing;
#elif CASE == 7
    [[= json::OmitIfNull{}]]
    int not_nullable;
#elif CASE == 8
    [[
        = json::Required{},
        = json::Default{ 3 }
    ]]
    int redundant;
#elif CASE == 9
    [[
        = json::ReadOnly{},
        = json::Required{}
    ]]
    int inaccessible;
#elif CASE == 10
    [[
        = json::Name( "nested" ),
        = json::Flatten{}
    ]]
    Flattened flattened;
#else
    int *pointer;
#endif
};

int main()
{
#if CASE == 6
    return json::deserialize< Bad >( Json::Value( Json::objectValue ) ).has_value();
#else
    return json::serialize( Bad{} ).has_value();
#endif
}
