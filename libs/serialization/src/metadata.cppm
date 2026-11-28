module;
#include <json/json.h>

#include <algorithm>
#include <array>
#include <concepts>
#include <expected>
#include <limits>
#include <map>
#include <meta>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

export module serialization:metadata;

export namespace json
{

struct Serializable
{
};
struct Deserializable
{
};
struct ExplicitFields
{
};
struct Field
{
};
struct Ignore
{
};
struct Required
{
};
struct ReadOnly
{
};
struct WriteOnly
{
};
struct OmitIfNull
{
};
struct OmitIfDefault
{
};
struct EnumAsString
{
};
struct Flatten
{
};

template< std::size_t N >
struct FixedString
{
    char value[N]{};
    constexpr FixedString( const char ( &text )[N] )
    {
        std::copy_n
        (
            text,
            N,
            value
        );
    }
    constexpr operator std::string_view() const
    {
        return { value, N - 1 };
    }
};

template< std::size_t N >
struct Name
{
    FixedString< N > value;
    constexpr Name( const char ( &text )[N] )
        : value( text )
    {
    }
};
template< typename T >
struct Default
{
    T value;
};
template< typename Codec >
struct Converter
{
};

enum class UnknownFields
{
    reject,
    ignore
};
struct Unknown
{
    UnknownFields policy;
};
enum class Direction
{
    input,
    output
};
enum class Code
{
    type,
    missing,
    unknown,
    read_only,
    range,
    enumeration,
    depth,
    custom
};

struct Issue
{
    Code        code;
    std::string path;
    std::string expected;
    std::string actual;
    std::string message;
    bool        operator==( const Issue & ) const = default;
};
using Error = std::vector< Issue >;
template< typename T >
using Result = std::expected< T, Error >;

} // namespace json

namespace json::detail
{

using namespace std::meta;
using Value                         = Json::Value;
inline constexpr auto     root      = info{};
inline constexpr unsigned max_depth = 64;

template< typename >
inline constexpr bool unsupported = false;
template< typename T >
using Bare = std::remove_cvref_t< T >;

template< typename T >
struct Shape
{
    static constexpr int kind = 0;
};
template< typename T >
struct Shape< std::optional< T > >
{
    static constexpr int kind = 1;
    using value               = T;
};
template< typename T, typename Allocator >
struct Shape< std::vector< T, Allocator > >
{
    static constexpr int kind = 2;
    using value               = T;
};
template< typename T, std::size_t N >
struct Shape< std::array< T, N > >
{
    static constexpr int  kind   = 3;
    static constexpr auto extent = N;
    using value                  = T;
};
template
<
    typename T,
    typename Compare,
    typename Allocator
>
struct Shape< std::map< std::string, T, Compare, Allocator > >
{
    static constexpr int kind = 4;
    using value               = T;
};

template< info Entity, typename Marker >
consteval bool has()
{
    if constexpr( Entity == root )
    {
        return false;
    }
    else
    {
        constexpr auto count = annotations_of_with_type( dealias( Entity ), ^^Marker ).size();
        static_assert( count <= 1, "serialization: repeated annotation" );
        return count == 1;
    }
}

template< info Entity, typename Marker >
consteval Marker option()
{
    return extract< Marker >( annotations_of_with_type( dealias( Entity ), ^^Marker ).front() );
}

template< info Entity, info Template >
consteval info marker()
{
    if constexpr( Entity == root )
    {
        return {};
    }
    else
    {
        info result{};
        for( auto annotation : annotations_of( dealias( Entity ) ) )
        {
            auto type = remove_cv( type_of( annotation ) );
            if( has_template_arguments( type ) && template_of( type ) == Template )
            {
                if( result != root )
                {
                    throw "serialization: repeated annotation";
                }
                result = annotation;
            }
        }
        return result;
    }
}

template< info Member >
consteval std::string_view name()
{
    constexpr auto label = marker< Member, ^^Name >();
    if constexpr( label == root )
    {
        return identifier_of( Member );
    }
    else
    {
        using Label                = [:remove_cv( type_of( label ) ):];
        static constexpr auto text = extract< Label >( label );
        static_assert( std::string_view( text.value ).size() > 0, "serialization: empty JSON name" );
        static_assert
        (
            std::string_view( text.value ).find( '\0' ) == std::string_view::npos,
            "serialization: JSON name must not contain NUL"
        );
        return text.value;
    }
}

template< info Member, typename T >
constexpr T default_value()
{
    constexpr auto label = marker< Member, ^^Default >();
    if constexpr( label == root )
    {
        return T{};
    }
    else
    {
        using D              = [:remove_cv( type_of( label ) ):];
        constexpr auto value = extract< D >( label ).value;
        static_assert( requires { T( value ); }, "serialization: incompatible default value" );
        if constexpr( std::integral< T > && std::is_arithmetic_v< decltype( value ) > )
        {
            constexpr auto lower = static_cast< long double >( std::numeric_limits< T >::lowest() );
            constexpr auto upper = static_cast< long double >( std::numeric_limits< T >::max() );
            static_assert
            (
                value >= lower && value <= upper && static_cast< T >( value ) == value,
                "serialization: default value is outside integer range or fractional"
            );
        }
        return T( value );
    }
}

template< typename T, info Member >
consteval info codec()
{
    constexpr auto field = marker< Member, ^^Converter >();
    if constexpr( field != root )
    {
        return template_arguments_of( type_of( field ) ).front();
    }
    else if constexpr( std::is_class_v< T > || std::is_enum_v< T > )
    {
        constexpr auto label = marker< ^^T, ^^Converter >();
        if constexpr( label != root )
        {
            return template_arguments_of( type_of( label ) ).front();
        }
    }
    return {};
}

template< typename T >
inline constexpr auto members =
    std::define_static_array( nonstatic_data_members_of( ^^T, access_context::unprivileged() ) );

template< typename T >
consteval bool supportsStringEnum()
{
    if constexpr( Shape< T >::kind == 1 )
    {
        return std::is_enum_v< typename Shape< T >::value >;
    }
    return std::is_enum_v< T >;
}

template< info Member >
struct FieldDescriptor
{
    using Type                         = [:type_of( Member ):];
    static constexpr auto member       = Member;
    static constexpr auto jsonName     = name< Member >();
    static constexpr bool input        = !has< Member, ReadOnly >();
    static constexpr bool output       = !has< Member, WriteOnly >();
    static constexpr bool required     = has< Member, Required >();
    static constexpr bool nullable     = Shape< Type >::kind == 1;
    static constexpr bool omitNull     = has< Member, OmitIfNull >();
    static constexpr bool omitDefault  = has< Member, OmitIfDefault >();
    static constexpr bool hasDefault   = marker< Member, ^^Default >() != root;
    static constexpr bool flatten      = has< Member, Flatten >();
    static constexpr bool enumAsString = has< Member, EnumAsString >();
    static constexpr auto converter    = codec< Type, Member >();

    template< typename Owner >
    static constexpr bool included =
        !has< Member, Ignore >() && ( !has< ^^Owner, ExplicitFields >() || has< Member, Field >() );

    static constexpr Type defaultValue()
    {
        return default_value< Member, Type >();
    }

    static consteval void validate()
    {
        static_assert( input || output, "serialization: conflicting access annotations" );
        static_assert
        (
            !required || ( input && !hasDefault ),
            "serialization: required field cannot have a default or be read-only"
        );
        static_assert( !omitNull || nullable, "serialization: OmitIfNull requires std::optional" );
        static_assert
        (
            !enumAsString || supportsStringEnum< Type >(),
            "serialization: EnumAsString requires an enum or optional enum"
        );
        static_assert( !enumAsString || converter == root, "serialization: EnumAsString cannot override a converter" );
        if constexpr( omitDefault )
        {
            static_assert
            (
                requires( const Type &value ) {
                    { value == defaultValue() } -> std::convertible_to< bool >;
                },
                "serialization: OmitIfDefault requires equality"
            );
        }
        if constexpr( flatten )
        {
            static_assert
            (
                ( has< ^^Type, Serializable >() || has< ^^Type, Deserializable >() ) && converter == root &&
                    marker< Member, ^^Name >() == root && !omitNull && !omitDefault && input && output && !required &&
                    !hasDefault,
                "serialization: invalid Flatten field"
            );
        }
    }
};

template< typename T >
consteval auto keys()
{
    std::vector< std::string_view > names;
    template for( constexpr auto member : members< T > )
    {
        using Field = FieldDescriptor< member >;
        if constexpr( Field::template included< T > )
        {
            Field::validate();
            if constexpr( Field::flatten )
            {
                for( auto key : keys< typename Field::Type >() )
                {
                    names.push_back( key );
                }
            }
            else
            {
                names.push_back( Field::jsonName );
            }
        }
    }
    return names;
}

template< typename T >
consteval bool unique_names()
{
    const auto names = keys< T >();
    for( std::size_t i = 0; i < names.size(); ++i )
    {
        for( std::size_t earlier = 0; earlier < i; ++earlier )
        {
            if( names[earlier] == names[i] )
            {
                return false;
            }
        }
    }
    return true;
}

template< typename T >
consteval auto known_names()
{
    std::array< std::string_view, keys< T >().size() > names{};
    std::ranges::copy( keys< T >(), names.begin() );
    return names;
}

inline std::string child
(
    std::string_view path,
    std::string_view field
)
{
    if( field.empty() )
    {
        return std::string( path );
    }
    return path.empty() ? std::string( field ) : std::string( path ) + "." + std::string( field );
}
inline std::string element
(
    std::string_view path,
    std::size_t      index
)
{
    return std::string( path ) + "[" + std::to_string( index ) + "]";
}

inline std::string_view kind( const Value &value )
{
    switch( value.type() )
    {
    case Json::nullValue:
        return "null";
    case Json::intValue:
    case Json::uintValue:
        return "integer";
    case Json::realValue:
        return "number";
    case Json::stringValue:
        return "string";
    case Json::booleanValue:
        return "boolean";
    case Json::arrayValue:
        return "array";
    case Json::objectValue:
        return "object";
    }
    return "unknown";
}

inline auto fail
(
    Code             code,
    std::string_view path,
    std::string_view expected,
    std::string_view actual,
    std::string_view message
)
{
    return std::unexpected
    (
        Error{ { code, std::string( path ), std::string( expected ), std::string( actual ), std::string( message ) } }
    );
}

template< typename T >
Result< T > at
(
    Result< T >      result,
    std::string_view path
)
{
    if( !result )
    {
        for( auto &issue : result.error() )
        {
            issue.path = child( path, issue.path );
        }
    }
    return result;
}

template< typename T, info Member >
inline constexpr bool string_enum = has< Member, EnumAsString >() || has< ^^T, EnumAsString >();

template< info Member >
inline constexpr auto optionalPayload = has< Member, EnumAsString >() ? Member : root;

template< typename T, info Member >
consteval info selectedCodec()
{
    if constexpr( Member != root )
    {
        if constexpr( std::same_as< T, typename FieldDescriptor< Member >::Type > )
        {
            return FieldDescriptor< Member >::converter;
        }
    }
    return codec< T, Member >();
}

template< typename T >
inline constexpr auto enumerators = std::define_static_array( enumerators_of( ^^T ) );

} // namespace json::detail
