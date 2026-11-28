module;
#include <json/json.h>

#include <algorithm>
#include <cmath>
#include <concepts>
#include <expected>
#include <limits>
#include <meta>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

export module serialization:decoding;
import :metadata;

namespace json::detail
{

using namespace std::meta;

template< typename T, info Member = root >
Result< T > decode
(
    const Value      &value,
    std::string_view path,
    unsigned         depth,
    UnknownFields    policy
);

template< typename T >
Result< T > integer
(
    const Value      &value,
    std::string_view path
)
{
    if( value.type() != Json::intValue && value.type() != Json::uintValue )
    {
        return fail
        (
            Code::type,
            path,
            "integer",
            kind( value ),
            "Expected an integer"
        );
    }
    static_assert( sizeof( T ) <= sizeof( Json::UInt64 ), "serialization: unsupported integer width" );
    if constexpr( std::is_signed_v< T > )
    {
        if( value.isInt64() )
        {
            const auto integer = value.asInt64();
            if( integer >= std::numeric_limits< T >::lowest() && integer <= std::numeric_limits< T >::max() )
            {
                return static_cast< T >( integer );
            }
        }
    }
    else
    {
        if( value.isUInt64() && value.asUInt64() <= std::numeric_limits< T >::max() )
        {
            return static_cast< T >( value.asUInt64() );
        }
    }
    return fail
    (
        Code::range,
        path,
        "representable integer",
        kind( value ),
        "Integer is outside the allowed range"
    );
}

template< typename T >
Result< T > decode_object
(
    const Value     &input,
    std::string_view path,
    unsigned         depth,
    UnknownFields    policy,
    bool             inspect_unknown = true
)
{
    static_assert( unique_names< T >(), "serialization: duplicate JSON names" );
    static_assert( std::default_initializable< T >, "serialization: DTO must be default initializable" );
    if( !input.isObject() )
    {
        return fail
        (
            Code::type,
            path,
            "object",
            kind( input ),
            "Expected an object"
        );
    }
    if( depth > max_depth )
    {
        return fail
        (
            Code::depth,
            path,
            {},
            {},
            "Maximum nesting exceeded"
        );
    }
    if constexpr( has< ^^T, Unknown >() )
    {
        policy = option< ^^T, Unknown >().policy;
    }
    if( inspect_unknown && policy == UnknownFields::reject )
    {
        static constexpr auto known = known_names< T >();
        for( const auto &key : input.getMemberNames() )
        {
            if( std::ranges::find( known, std::string_view( key ) ) == known.end() )
            {
                return fail
                (
                    Code::unknown,
                    child( path, key ),
                    {},
                    kind( input[key] ),
                    "Unknown field"
                );
            }
        }
    }
    T     output{};
    Error errors;
    template for( constexpr auto member : members< T > )
    {
        using Field = FieldDescriptor< member >;
        if constexpr( Field::template included< T > )
        {
            using M = typename Field::Type;
            if constexpr( Field::flatten )
            {
                static_assert( has< ^^M, Deserializable >(), "serialization: Flatten requires a deserializable DTO" );
                auto decoded = decode_object< M >( input, path, depth + 1, policy, false );
                if( decoded )
                {
                    output.[:member:] = std::move( *decoded );
                }
                else
                {
                    for( auto &issue : decoded.error() )
                    {
                        errors.push_back( std::move( issue ) );
                    }
                }
            }
            else
            {
                const std::string key( Field::jsonName );
                const auto        field_path = child( path, key );
                if constexpr( !Field::input )
                {
                    if( input.isMember( key ) )
                    {
                        errors.push_back( { Code::read_only, field_path, {}, {}, "Field is read-only" } );
                    }
                }
                else
                {
                    static_assert( !std::is_const_v< M >, "serialization: cannot assign a constant field" );
                    if( input.isMember( key ) )
                    {
                        auto decoded = decode< M, member >( input[key], field_path, depth + 1, policy );
                        if( decoded )
                        {
                            output.[:member:] = std::move( *decoded );
                        }
                        else
                        {
                            for( auto &issue : decoded.error() )
                            {
                                errors.push_back( std::move( issue ) );
                            }
                        }
                    }
                    else if constexpr( Field::required )
                    {
                        errors.push_back( { Code::missing, field_path, {}, {}, "Required field" } );
                    }
                    else if constexpr( Field::hasDefault )
                    {
                        output.[:member:] = Field::defaultValue();
                    }
                }
            }
        }
    }
    if( !errors.empty() )
    {
        return std::unexpected( std::move( errors ) );
    }
    return output;
}

template< typename T, info Member >
Result< T > decode
(
    const Value      &input,
    std::string_view path,
    unsigned         depth,
    UnknownFields    policy
)
{
    if( depth > max_depth )
    {
        return fail
        (
            Code::depth,
            path,
            {},
            {},
            "Maximum nesting exceeded"
        );
    }
    constexpr auto selected = selectedCodec< T, Member >();
    if constexpr( selected != root )
    {
        using Codec = [:selected:];
        static_assert
        (
            requires {
                { Codec::deserialize( input ) } -> std::same_as< Result< T > >;
            },
            "serialization: invalid converter deserialize signature"
        );
        return at( Codec::deserialize( input ), path );
    }
    else if constexpr( std::same_as< T, bool > )
    {
        if( input.isBool() )
        {
            return input.asBool();
        }
        return fail
        (
            Code::type,
            path,
            "boolean",
            kind( input ),
            "Expected a Boolean"
        );
    }
    else if constexpr( std::integral< T > )
    {
        return integer< T >( input, path );
    }
    else if constexpr( std::floating_point< T > )
    {
        if( !input.isNumeric() )
        {
            return fail
            (
                Code::type,
                path,
                "number",
                kind( input ),
                "Expected a number"
            );
        }
        const auto value = input.asDouble();
        if( std::isfinite( value ) && std::abs( value ) <= std::numeric_limits< T >::max() )
        {
            return static_cast< T >( value );
        }
        return fail
        (
            Code::range,
            path,
            "finite representable number",
            kind( input ),
            "Number is outside the allowed range"
        );
    }
    else if constexpr( std::same_as< T, std::string > )
    {
        if( input.isString() )
        {
            return input.asString();
        }
        return fail
        (
            Code::type,
            path,
            "string",
            kind( input ),
            "Expected a string"
        );
    }
    else if constexpr( std::is_enum_v< T > )
    {
        if constexpr( string_enum< T, Member > )
        {
            if( !input.isString() )
            {
                return fail
                (
                    Code::type,
                    path,
                    "enum name",
                    kind( input ),
                    "Expected an enum name"
                );
            }
            const auto name = input.asString();
            template for( constexpr auto entry : enumerators< T > )
            {
                if( name == identifier_of( entry ) )
                {
                    return [:entry:];
                }
            }
        }
        else
        {
            using Number = std::underlying_type_t< T >;
            auto result  = integer< Number >( input, path );
            if( !result )
            {
                return std::unexpected( std::move( result.error() ) );
            }
            template for( constexpr auto entry : enumerators< T > )
            {
                if( *result == static_cast< Number >( [:entry:] ) )
                {
                    return [:entry:];
                }
            }
        }
        return fail
        (
            Code::enumeration,
            path,
            "known enum value",
            kind( input ),
            "Unknown enum value"
        );
    }
    else if constexpr( Shape< T >::kind == 1 )
    {
        if( input.isNull() )
        {
            return T{};
        }
        auto result = decode< typename Shape< T >::value, optionalPayload< Member > >( input, path, depth + 1, policy );
        if( !result )
        {
            return std::unexpected( std::move( result.error() ) );
        }
        return T( std::move( *result ) );
    }
    else if constexpr( Shape< T >::kind == 2 || Shape< T >::kind == 3 )
    {
        if( !input.isArray() )
        {
            return fail
            (
                Code::type,
                path,
                "array",
                kind( input ),
                "Expected an array"
            );
        }
        if constexpr( Shape< T >::kind == 3 )
        {
            if( input.size() != Shape< T >::extent )
            {
                return fail
                (
                    Code::range,
                    path,
                    "fixed array length",
                    "array",
                    "Unexpected array length"
                );
            }
        }
        T output{};
        if constexpr( Shape< T >::kind == 2 )
        {
            output.reserve( input.size() );
        }
        for( Json::ArrayIndex i = 0; i < input.size(); ++i )
        {
            auto value = decode< typename Shape< T >::value >( input[i], element( path, i ), depth + 1, policy );
            if( !value )
            {
                return std::unexpected( std::move( value.error() ) );
            }
            if constexpr( Shape< T >::kind == 2 )
            {
                output.push_back( std::move( *value ) );
            }
            else
            {
                output[i] = std::move( *value );
            }
        }
        return output;
    }
    else if constexpr( Shape< T >::kind == 4 )
    {
        if( !input.isObject() )
        {
            return fail
            (
                Code::type,
                path,
                "object",
                kind( input ),
                "Expected an object"
            );
        }
        T result;
        for( const auto &key : input.getMemberNames() )
        {
            auto value = decode< typename Shape< T >::value >( input[key], child( path, key ), depth + 1, policy );
            if( !value )
            {
                return std::unexpected( std::move( value.error() ) );
            }
            result.emplace( key, std::move( *value ) );
        }
        return result;
    }
    else if constexpr( has< ^^T, Deserializable >() )
    {
        return decode_object< T >( input, path, depth, policy );
    }
    else
    {
        static_assert( unsupported< T >, "serialization: unsupported input type or missing Deserializable/Converter" );
    }
}

} // namespace json::detail

export namespace json
{

/// Parses a JsonCpp value into a fresh object. Errors never expose a partial DTO.
template< typename T >
Result< T > deserialize
(
    const Json::Value &value,
    UnknownFields policy = UnknownFields::reject
)
{
    return detail::decode< T >( value, {}, 0, policy );
}

} // namespace json
