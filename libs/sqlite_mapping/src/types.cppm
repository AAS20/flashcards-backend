module;
#include <cstddef>
#include <expected>
#include <meta>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

export module sqlite_mapping:types;
import errors;

export namespace sql
{

enum class[[= errors::ErrorDomain{ "sqlite_mapping" }]]
Code
{
    native[[
        = errors::Name{ "native" },
        = errors::Category::infrastructure
    ]],
    invalidStatement[[
        = errors::Name{ "invalid_statement" },
        = errors::Category::internal
    ]],
    parameterShape[[
        = errors::Name{ "parameter_shape" },
        = errors::Category::internal
    ]],
    columnShape[[
        = errors::Name{ "column_shape" },
        = errors::Category::internal
    ]],
    storageType[[
        = errors::Name{ "storage_type" },
        = errors::Category::internal
    ]],
    range[[
        = errors::Name{ "range" },
        = errors::Category::internal
    ]],
    conversion[[
        = errors::Name{ "conversion" },
        = errors::Category::internal
    ]],
    cardinality[[
        = errors::Name{ "cardinality" },
        = errors::Category::internal
    ]]
};

constexpr std::optional< errors::Descriptor< Code > > describe( Code code )
{
    return errors::descriptor( code );
}

enum class Stage
{
    shape,
    bind,
    read,
    step,
    reset
};

struct Issue
{
    Code        code;
    Stage       stage;
    int         primary{};
    int         extended{};
    std::string field{};
};

template< typename T >
using Result = errors::Result< T, Issue >;

struct Row
{
};
struct Parameters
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
struct AllowExtraColumns
{
};

template< std::size_t N >
struct Name
{
    char bytes[N]{};

    consteval Name( const char ( &source )[N] )
    {
        for( std::size_t index = 0; index < N; ++index )
        {
            bytes[index] = source[index];
        }
    }

    constexpr std::string_view view() const &
    {
        return { bytes, N - 1 };
    }
};

template< std::size_t N >
struct Column
{
    Name< N > text;
    consteval Column( const char ( &source )[N] )
        : text( source )
    {
    }
};

template< std::size_t N >
struct Parameter
{
    Name< N > text;
    consteval Parameter( const char ( &source )[N] )
        : text( source )
    {
    }
};

template< typename Adapter >
struct Converter
{
};

using Bytes = std::vector< std::byte >;

} // namespace sql
