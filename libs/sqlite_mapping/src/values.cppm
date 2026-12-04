module;
#include <sqlite3.h>

#include <cmath>
#include <concepts>
#include <cstddef>
#include <expected>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

export module sqlite_mapping:values;
import :types;

namespace sql::detail
{

using Owned = std::variant< std::monostate, sqlite3_int64, double, std::string, Bytes >;

inline Issue failure
(
    Code code,
    Stage stage,
    std::string_view name = {}
)
{
    return { code, stage, 0, 0, std::string( name ) };
}

inline Issue native
(
    sqlite3_stmt *statement,
    Stage stage,
    int fallback,
    std::string_view name = {}
)
{
    sqlite3 *database = statement ? sqlite3_db_handle( statement ) : nullptr;
    auto     extended = database ? sqlite3_extended_errcode( database ) : fallback;
    if
    (
        extended == SQLITE_OK  ||
        extended == SQLITE_ROW ||
        extended == SQLITE_DONE
    )
    {
        extended = fallback;
    }
    return { Code::native, stage, extended & 0xFF, extended, std::string( name ) };
}

template< typename T >
struct Optional
{
    static constexpr bool value = false;
    using Element               = T;
};
template< typename T >
struct Optional< std::optional< T > >
{
    static constexpr bool value = true;
    using Element               = T;
};

template< typename T >
inline constexpr bool bindable = []
{
    using V = std::remove_cvref_t< T >;
    if constexpr( Optional< V >::value )
    {
        return bindable< typename Optional< V >::Element >;
    }
    return std::integral< V > || std::same_as< V, float > || std::same_as< V, double > ||
           std::same_as< V, std::string > || std::same_as< V, std::string_view > || std::same_as< V, Bytes > ||
           std::same_as< V, std::span< const std::byte > >;
}();

template< typename T >
inline constexpr bool readable = []
{
    using V = std::remove_cvref_t< T >;
    if constexpr( Optional< V >::value )
    {
        return readable< typename Optional< V >::Element >;
    }
    return std::integral< V > || std::same_as< V, float > || std::same_as< V, double > ||
           std::same_as< V, std::string > || std::same_as< V, Bytes >;
}();

template< typename Target, typename Source >
constexpr bool fits( Source source )
{
    constexpr auto target = std::numeric_limits< Target >::digits;
    constexpr auto span   = std::numeric_limits< Source >::digits;
    if constexpr( std::is_signed_v< Source > == std::is_signed_v< Target > )
    {
        if constexpr( target >= span )
        {
            return true;
        }
        else
        {
            return source >= static_cast< Source >( std::numeric_limits< Target >::lowest() ) &&
                   source <= static_cast< Source >( std::numeric_limits< Target >::max() );
        }
    }
    else if constexpr( std::is_signed_v< Source > )
    {
        if( source < 0 )
        {
            return false;
        }
        if constexpr( target >= span )
        {
            return true;
        }
        else
        {
            return source <= static_cast< Source >( std::numeric_limits< Target >::max() );
        }
    }
    else if constexpr( target >= span )
    {
        return true;
    }
    else
    {
        return source <= static_cast< Source >( std::numeric_limits< Target >::max() );
    }
}

template< typename T >
Result< Owned > encode
(
    const T &value,
    std::string_view name = {}
)
{
    using V = std::remove_cvref_t< T >;
    static_assert( bindable< V >, "sqlite_mapping: unsupported parameter type" );
    if constexpr( Optional< V >::value )
    {
        if( !value )
        {
            return Owned{ std::monostate{} };
        }
        return encode( *value, name );
    }
    else if constexpr( std::same_as< V, bool > )
    {
        return Owned{ sqlite3_int64( value ? 1 : 0 ) };
    }
    else if constexpr( std::integral< V > )
    {
        if( !fits< sqlite3_int64 >( value ) )
        {
            return std::unexpected( failure( Code::range, Stage::bind, name ) );
        }
        return Owned{ sqlite3_int64( value ) };
    }
    else if constexpr( std::floating_point< V > )
    {
        if( !std::isfinite( value ) )
        {
            return std::unexpected( failure( Code::range, Stage::bind, name ) );
        }
        return Owned{ double( value ) };
    }
    else if constexpr( std::same_as< V, std::string > || std::same_as< V, std::string_view > )
    {
        return Owned{ std::string( value ) };
    }
    else
    {
        return Owned{ Bytes( value.begin(), value.end() ) };
    }
}

inline int bindOne
(
    sqlite3_stmt *statement,
    int          index,
    const Owned  &value
)
{
    return std::visit
    (
        [&]( const auto &item )
        {
            using T = std::remove_cvref_t< decltype( item ) >;
            if constexpr( std::same_as< T, std::monostate > )
            {
                return sqlite3_bind_null( statement, index );
            }
            else if constexpr( std::same_as< T, sqlite3_int64 > )
            {
                return sqlite3_bind_int64
                (
                    statement,
                    index,
                    item
                );
            }
            else if constexpr( std::same_as< T, double > )
            {
                return sqlite3_bind_double
                (
                    statement,
                    index,
                    item
                );
            }
            else if constexpr( std::same_as< T, std::string > )
            {
                return sqlite3_bind_text64
                (
                    statement,
                    index,
                    item.c_str(),
                    item.size(),
                    SQLITE_TRANSIENT,
                    SQLITE_UTF8
                );
            }
            else
            {
                static const std::byte empty{};
                return sqlite3_bind_blob64
                (
                    statement,
                    index,
                    item.empty() ? &empty : item.data(),
                    item.size(),
                    SQLITE_TRANSIENT
                );
            }
        },
        value
    );
}

template< typename T >
Result< T > readOne
(
    sqlite3_stmt     *statement,
    int              index,
    std::string_view name
)
{
    static_assert( readable< T >, "sqlite_mapping: row member must use an owning supported type" );
    const auto type = sqlite3_column_type( statement, index );
    if constexpr( Optional< T >::value )
    {
        if( type == SQLITE_NULL )
        {
            return T{};
        }
        auto item = readOne< typename Optional< T >::Element >( statement, index, name );
        if( !item )
        {
            return std::unexpected( std::move( item.error() ) );
        }
        return T( std::in_place, std::move( *item ) );
    }
    else if constexpr( std::integral< T > )
    {
        if( type != SQLITE_INTEGER )
        {
            return std::unexpected( failure( Code::storageType, Stage::read, name ) );
        }
        const auto value = sqlite3_column_int64( statement, index );
        if constexpr( std::same_as< T, bool > )
        {
            if( value != 0 && value != 1 )
            {
                return std::unexpected( failure( Code::range, Stage::read, name ) );
            }
            return value == 1;
        }
        else
        {
            if( !fits< T >( value ) )
            {
                return std::unexpected( failure( Code::range, Stage::read, name ) );
            }
            return static_cast< T >( value );
        }
    }
    else if constexpr( std::floating_point< T > )
    {
        if( type != SQLITE_FLOAT )
        {
            return std::unexpected( failure( Code::storageType, Stage::read, name ) );
        }
        const auto value = sqlite3_column_double( statement, index );
        if
        (
            !std::isfinite( value )                    ||
            value < std::numeric_limits< T >::lowest() ||
            value > std::numeric_limits< T >::max()
        )
        {
            return std::unexpected( failure( Code::range, Stage::read, name ) );
        }
        return static_cast< T >( value );
    }
    else if constexpr( std::same_as< T, std::string > )
    {
        if( type != SQLITE_TEXT )
        {
            return std::unexpected( failure( Code::storageType, Stage::read, name ) );
        }
        const auto data = sqlite3_column_text( statement, index );
        if( !data )
        {
            return std::unexpected( native( statement, Stage::read, SQLITE_NOMEM, name ) );
        }
        return std::string( reinterpret_cast< const char * >( data ), sqlite3_column_bytes( statement, index ) );
    }
    else
    {
        if( type != SQLITE_BLOB )
        {
            return std::unexpected( failure( Code::storageType, Stage::read, name ) );
        }
        const auto data = static_cast< const std::byte * >( sqlite3_column_blob( statement, index ) );
        const auto size = sqlite3_column_bytes( statement, index );
        if( !data )
        {
            if( size == 0 && sqlite3_errcode( sqlite3_db_handle( statement ) ) != SQLITE_NOMEM )
            {
                return T{};
            }
            return std::unexpected( native( statement, Stage::read, SQLITE_NOMEM, name ) );
        }
        return T( data, data + size );
    }
}

} // namespace sql::detail
