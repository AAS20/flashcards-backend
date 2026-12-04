module;
#include <json/json.h>

#include <cmath>
#include <concepts>
#include <expected>
#include <limits>
#include <meta>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

export module serialization:encoding;
import :metadata;

namespace json::detail
{

using namespace std::meta;

template< info Member = root, typename T >
Result< Value > encode
(
    const T          &value,
    std::string_view path,
    unsigned         depth
);

template< typename T >
Result< Value > encode_object
(
    const T          &object,
    std::string_view path,
    unsigned         depth
)
{
    static_assert( unique_names< T >(), "serialization: duplicate JSON names" );
    Value output( Json::objectValue );
    template for( constexpr auto member : members< T > )
    {
        using Field = FieldDescriptor< member >;
        if constexpr( Field::template included< T > && Field::output )
        {
            const auto &value = object.[:member:];
            bool        omit  = false;
            if constexpr( Field::omitNull )
            {
                omit = !value;
            }
            if constexpr( Field::omitDefault )
            {
                omit = omit || value == Field::defaultValue();
            }
            if( !omit )
            {
                if constexpr( Field::flatten )
                {
                    auto result = encode< member >( value, path, depth + 1 );
                    if( !result )
                    {
                        return std::unexpected( std::move( result.error() ) );
                    }
                    for( const auto &key : result->getMemberNames() )
                    {
                        output[key] = std::move( ( *result )[key] );
                    }
                }
                else
                {
                    const std::string key( Field::jsonName );
                    auto              result = encode< member >( value, child( path, key ), depth + 1 );
                    if( !result )
                    {
                        return std::unexpected( std::move( result.error() ) );
                    }
                    output[key] = std::move( *result );
                }
            }
        }
    }
    return output;
}

template< info Member, typename T >
Result< Value > encode
(
    const T          &value,
    std::string_view path,
    unsigned         depth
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
                { Codec::serialize( value ) } -> std::same_as< Result< Value > >;
            },
            "serialization: invalid converter serialize signature"
        );
        return at( Codec::serialize( value ), path );
    }
    else if constexpr( std::same_as< T, bool > )
    {
        return Value( value );
    }
    else if constexpr( std::integral< T > )
    {
        static_assert( sizeof( T ) <= sizeof( Json::UInt64 ), "serialization: unsupported integer width" );
        if constexpr( std::is_signed_v< T > )
        {
            return Value( Json::Int64( value ) );
        }
        else
        {
            return Value( Json::UInt64( value ) );
        }
    }
    else if constexpr( std::floating_point< T > )
    {
        if( !std::isfinite( value ) )
        {
            return fail
            (
                Code::range,
                path,
                "finite number",
                "non-finite",
                "Non-finite number"
            );
        }
        constexpr auto limit = std::numeric_limits< double >::max();
        if( value < -limit || value > limit )
        {
            return fail
            (
                Code::range,
                path,
                "finite number representable as double",
                "out of range",
                "Number exceeds the JSON real range"
            );
        }
        return Value( static_cast< double >( value ) );
    }
    else if constexpr( std::same_as< T, std::string > || std::same_as< T, std::string_view > )
    {
        return Value( std::string( value ) );
    }
    else if constexpr( std::is_enum_v< T > )
    {
        template for( constexpr auto entry : enumerators< T > )
        {
            if( value == [:entry:] )
            {
                if constexpr( string_enum< T, Member > )
                {
                    return Value( std::string( identifier_of( entry ) ) );
                }
                else
                {
                    return encode
                    (
                        static_cast< std::underlying_type_t< T > >( value ),
                        path,
                        depth
                    );
                }
            }
        }
        return fail
        (
            Code::enumeration,
            path,
            "known enum value",
            {},
            "Unknown enum value"
        );
    }
    else if constexpr( Shape< T >::kind == 1 )
    {
        if( !value )
        {
            return Value( Json::nullValue );
        }
        return encode< optionalPayload< Member > >( *value, path, depth + 1 );
    }
    else if constexpr( Shape< T >::kind == 2 || Shape< T >::kind == 3 )
    {
        Value       output( Json::arrayValue );
        std::size_t index = 0;
        for( const auto &item : value )
        {
            auto entry = encode( item, element( path, index++ ), depth + 1 );
            if( !entry )
            {
                return std::unexpected( std::move( entry.error() ) );
            }
            output.append( std::move( *entry ) );
        }
        return output;
    }
    else if constexpr( Shape< T >::kind == 4 )
    {
        Value output( Json::objectValue );
        for( const auto &[key, item] : value )
        {
            auto entry = encode( item, child( path, key ), depth + 1 );
            if( !entry )
            {
                return std::unexpected( std::move( entry.error() ) );
            }
            output[key] = std::move( *entry );
        }
        return output;
    }
    else if constexpr( has< ^^T, Serializable >() )
    {
        return encode_object
        (
            value,
            path,
            depth
        );
    }
    else
    {
        static_assert( unsupported< T >, "serialization: unsupported output type or missing Serializable/Converter" );
    }
}

} // namespace json::detail

export namespace json
{

/// Maps an explicitly opted-in DTO or a supported value to the JsonCpp representation.
template< typename T >
Result< Json::Value > serialize( const T &value )
{
    return detail::encode
    (
        value,
        {},
        0
    );
}

} // namespace json
