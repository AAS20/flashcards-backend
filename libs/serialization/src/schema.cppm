module;
#include <json/json.h>

#include <algorithm>
#include <concepts>
#include <expected>
#include <limits>
#include <meta>
#include <string>
#include <type_traits>
#include <utility>

export module serialization:schema;
import :metadata;
import :encoding;

namespace json::detail
{

using namespace std::meta;

struct NoSchemaHints
{
    template< info >
    void operator()( Value & ) const
    {
    }
};

template
<
    typename T,
    Direction Mode,
    info Member = root,
    typename Hints
>
Result< Value > shape
(
    unsigned    depth,
    const Hints &hints
);

template
<
    typename T,
    Direction Mode,
    typename Hints
>
Result< Value > object_schema
(
    unsigned    depth,
    const Hints &hints
)
{
    static_assert( unique_names< T >(), "serialization: duplicate JSON names" );
    Value output( Json::objectValue );
    output["type"]       = "object";
    output["properties"] = Value( Json::objectValue );
    Value required( Json::arrayValue );
    if constexpr( Mode == Direction::input )
    {
        output["additionalProperties"] = []
        {
            if constexpr( has< ^^T, Unknown >() )
            {
                return option< ^^T, Unknown >().policy == UnknownFields::ignore;
            }
            return false;
        }();
    }
    else
    {
        output["additionalProperties"] = false;
    }
    template for( constexpr auto member : members< T > )
    {
        using Field = FieldDescriptor< member >;
        if constexpr( Field::template included< T > && ( Mode == Direction::input ? Field::input : Field::output ) )
        {
            auto property = shape< typename Field::Type, Mode, member >( depth + 1, hints );
            if( !property )
            {
                return std::unexpected( std::move( property.error() ) );
            }
            if constexpr( Field::flatten )
            {
                for( const auto &key : ( *property )["properties"].getMemberNames() )
                {
                    output["properties"][key] = std::move( ( *property )["properties"][key] );
                }
                const auto &nested_required = std::as_const( *property )["required"];
                for( const auto &key : nested_required )
                {
                    required.append( key );
                }
            }
            else
            {
                const std::string key( Field::jsonName );
                if constexpr( !Field::input )
                {
                    ( *property )["readOnly"] = true;
                }
                if constexpr( !Field::output )
                {
                    ( *property )["writeOnly"] = true;
                }
                if constexpr( Field::hasDefault )
                {
                    auto value = encode< member >( Field::defaultValue(), {}, depth );
                    if( !value )
                    {
                        return std::unexpected( std::move( value.error() ) );
                    }
                    ( *property )["default"] = std::move( *value );
                }
                hints.template operator()< member >( *property );
                output["properties"][key] = std::move( *property );
                if constexpr( Mode == Direction::input ? Field::required : ( !Field::omitNull && !Field::omitDefault ) )
                {
                    required.append( key );
                }
            }
        }
    }
    if( !required.empty() )
    {
        output["required"] = std::move( required );
    }
    return output;
}

template
<
    typename T,
    Direction Mode,
    info Member,
    typename Hints
>
Result< Value > shape
(
    unsigned    depth,
    const Hints &hints
)
{
    if( depth > max_depth )
    {
        return fail
        (
            Code::depth,
            {},
            {},
            {},
            "Recursive or excessively deep schema"
        );
    }
    Value          output( Json::objectValue );
    constexpr auto selected = selectedCodec< T, Member >();
    if constexpr( selected != root )
    {
        using Codec = [:selected:];
        static_assert
        (
            requires {
                { Codec::schema( Mode ) } -> std::same_as< Value >;
            },
            "serialization: invalid converter schema signature"
        );
        return Codec::schema( Mode );
    }
    else if constexpr( std::same_as< T, bool > )
    {
        output["type"] = "boolean";
    }
    else if constexpr( std::integral< T > )
    {
        output["type"]    = "integer";
        output["minimum"] = *encode( std::numeric_limits< T >::lowest(), {}, 0 );
        output["maximum"] = *encode( std::numeric_limits< T >::max(), {}, 0 );
    }
    else if constexpr( std::floating_point< T > )
    {
        output["type"] = "number";
    }
    else if constexpr( std::same_as< T, std::string > || std::same_as< T, std::string_view > )
    {
        static_assert
        (
            Mode == Direction::output || !std::same_as< T, std::string_view >,
            "serialization: string_view is output-only"
        );
        output["type"] = "string";
    }
    else if constexpr( std::is_enum_v< T > )
    {
        output["type"] = string_enum< T, Member > ? "string" : "integer";
        auto values    = Value( Json::arrayValue );
        template for( constexpr auto entry : enumerators< T > )
        {
            // Clang 23 splits an unqualified splice used as a call argument.
            // clang-format off
            auto value = encode< Member >( [:entry:], {}, 0 );
            // clang-format on
            if( value && std::ranges::find( values, *value ) == values.end() )
            {
                values.append( std::move( *value ) );
            }
        }
        output["enum"] = values;
    }
    else if constexpr( Shape< T >::kind == 1 )
    {
        auto nested = shape< typename Shape< T >::value, Mode, optionalPayload< Member > >( depth + 1, hints );
        if constexpr( Mode == Direction::output && has< Member, OmitIfNull >() )
        {
            return nested;
        }
        if( !nested )
        {
            return nested;
        }
        Value null( Json::objectValue );
        null["type"] = "null";
        output["anyOf"].append( std::move( *nested ) );
        output["anyOf"].append( std::move( null ) );
    }
    else if constexpr( Shape< T >::kind > 1 )
    {
        auto nested = shape< typename Shape< T >::value, Mode >( depth + 1, hints );
        if( !nested )
        {
            return nested;
        }
        if constexpr( Shape< T >::kind == 4 )
        {
            output["type"]                 = "object";
            output["additionalProperties"] = std::move( *nested );
        }
        else
        {
            output["type"]  = "array";
            output["items"] = std::move( *nested );
            if constexpr( Shape< T >::kind == 3 )
            {
                output["minItems"] = Json::UInt64( Shape< T >::extent );
                output["maxItems"] = Json::UInt64( Shape< T >::extent );
            }
        }
    }
    else if constexpr( Mode == Direction::input ? has< ^^T, Deserializable >() : has< ^^T, Serializable >() )
    {
        return object_schema< T, Mode >( depth, hints );
    }
    else
    {
        static_assert( unsupported< T >, "serialization: unsupported schema type" );
    }
    return output;
}

} // namespace json::detail

export namespace json
{

/// Generates the JSON Schema projection for the selected wire direction.
/// The optional metadata adapter can add application constraints without library coupling.
template
<
    typename T,
    Direction Mode = Direction::output,
    typename Hints = detail::NoSchemaHints
>
Result< Json::Value > schema_of( const Hints &hints = {} )
{
    return detail::shape< T, Mode >( 0, hints );
}

} // namespace json
