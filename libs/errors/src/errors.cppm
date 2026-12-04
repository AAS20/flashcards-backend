module;
#include <array>
#include <concepts>
#include <cstddef>
#include <expected>
#include <meta>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

export module errors;
export import :diagnostics;
import reflection;

export namespace errors
{
template< typename T, typename E >
using Result = std::expected< T, E >;

template< typename E >
using ErrorList = std::vector< E >;

enum class Category
{
    validation,
    business,
    notFound,
    conflict,
    authorization,
    unsupported,
    resource,
    infrastructure,
    execution,
    internal
};

enum class Severity
{
    info,
    warning,
    error
};

template< typename Code, typename Details = std::monostate >
struct Error
{
    Code code;
    [[no_unique_address]]
    Details details;
};

[[nodiscard]]
constexpr bool isIdentifier( std::string_view text )
{
    const auto letter = []( char value )
    {
        return value >= 'a' && value <= 'z';
    };
    if( text.empty() || !letter( text.front() ) )
    {
        return false;
    }
    for( char value : text )
    {
        if
        (
            !letter( value )                  &&
            !( value >= '0' && value <= '9' ) &&
            value != '_'
        )
        {
            return false;
        }
    }
    return true;
}

struct StableName
{
    char        characters[64]{};
    std::size_t length{};

    consteval explicit StableName( std::string_view text )
    {
        if( text.size() >= sizeof( characters ) || !isIdentifier( text ) )
        {
            throw "errors.metadata.invalid_identifier";
        }
        length = text.size();
        for( std::size_t i = 0; i < length; ++i )
        {
            characters[i] = text[i];
        }
    }

    [[nodiscard]]
    constexpr std::string_view view() const &
    {
        return length < sizeof( characters ) ? std::string_view( characters, length ) : std::string_view{};
    }

    std::string_view view() const && = delete;
};

struct ErrorDomain
{
    StableName name;

    consteval explicit ErrorDomain( std::string_view value )
        : name( value )
    {
    }
};

struct Name
{
    StableName value;

    consteval explicit Name( std::string_view text )
        : value( text )
    {
    }
};

struct MessageKey
{
    StableName value;

    consteval explicit MessageKey( std::string_view text )
        : value( text )
    {
    }
};

template< typename Code >
struct Descriptor
{
    Code                              value;
    std::string_view                  domain;
    std::string_view                  name;
    Category                          category;
    Severity                          severity;
    std::optional< std::string_view > messageKey;
};

template
<
    typename From,
    typename To,
    typename Boundary
>
struct Converter;

template
<
    typename To,
    typename Boundary,
    typename From
>
concept ConvertibleAt = requires( From &&value ) {
    {
        Converter< std::remove_cvref_t< From >, To, Boundary >::apply( std::forward< From >( value ) )
    } -> std::same_as< To >;
};

template
<
    typename To,
    typename Boundary,
    typename From
>
constexpr To convert( From &&value )
{
    static_assert( ConvertibleAt< To, Boundary, From >, "errors.conversion.missing_or_incompatible" );
    if constexpr( ConvertibleAt< To, Boundary, From > )
    {
        return Converter< std::remove_cvref_t< From >, To, Boundary >::apply( std::forward< From >( value ) );
    }
}
} // namespace errors

namespace errors::detail
{
template< typename T >
consteval T required( reflection::Info info )
{
    auto entries = reflection::annotationsOf< T >( info );
    if( entries.size() != 1 )
    {
        throw "errors.metadata.expected_unique_annotation";
    }
    return std::meta::extract< T >( entries.front() );
}

template< typename T >
consteval std::optional< T > optional( reflection::Info info )
{
    auto entries = reflection::annotationsOf< T >( info );
    if( entries.size() > 1 )
    {
        throw "errors.metadata.expected_unique_annotation";
    }
    if( entries.empty() )
    {
        return std::nullopt;
    }
    return std::meta::extract< T >( entries.front() );
}

template< typename Code >
struct Entry
{
    Code                        value;
    Name                        name;
    Category                    category;
    Severity                    severity;
    std::optional< MessageKey > messageKey;
};

template< typename Code >
consteval auto materialize()
{
    using namespace std::meta;
    static constexpr auto items = std::define_static_array( enumerators_of( ^^Code ) );
    if( items.empty() )
    {
        throw "errors.metadata.empty_domain";
    }
    std::array< std::optional< Entry< Code > >, items.size() > entries{};
    std::size_t                                                count = 0;
    template for( constexpr auto item : items )
    {
        const auto value = [:item:];
        const auto name  = required< Name >( item );
        const auto key   = optional< MessageKey >( item );
        if( !isIdentifier( name.value.view() ) || ( key && !isIdentifier( key->value.view() ) ) )
        {
            throw "errors.metadata.invalid_identifier";
        }
        const auto category = required< Category >( item );
        const auto severity = optional< Severity >( item ).value_or( Severity::error );
        if
        (
            category < Category::validation ||
            category > Category::internal   ||
            severity < Severity::info       ||
            severity > Severity::error
        )
        {
            throw "errors.metadata.invalid_category_or_severity";
        }
        for( std::size_t i = 0; i < count; ++i )
        {
            const auto &previous = *entries[i];
            if( previous.value == value || previous.name.value.view() == name.value.view() )
            {
                throw "errors.metadata.duplicate_value_or_name";
            }
        }
        entries[count++].emplace( value, name, category, severity, key );
    }
    return entries;
}

template< typename Code >
inline constexpr auto domain = [] consteval
{
    const auto value = required< ErrorDomain >( ^^Code );
    if( !isIdentifier( value.name.view() ) )
    {
        throw "errors.metadata.invalid_identifier";
    }
    return value;
}();

template< typename Code >
inline constexpr auto entries = materialize< Code >();
} // namespace errors::detail

export namespace errors
{
template< typename Code >
    requires std::is_enum_v< Code >
[[nodiscard]]
constexpr std::optional< Descriptor< Code > > descriptor( Code value )
{
    constexpr auto       &domain  = detail::domain< Code >;
    constexpr const auto &entries = detail::entries< Code >;
    for( const auto &slot : entries )
    {
        const auto &entry = *slot;
        if( entry.value == value )
        {
            return Descriptor< Code >{ value,
                domain.name.view(),
                entry.name.value.view(),
                entry.category,
                entry.severity,
                entry.messageKey ? std::optional( entry.messageKey->value.view() ) : std::nullopt };
        }
    }
    return std::nullopt;
}
} // namespace errors
