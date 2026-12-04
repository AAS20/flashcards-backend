module;
#include <cstddef>
#include <meta>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

export module mapping:metadata;
import errors;

export namespace mapping
{

struct Mappable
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

/// Structural name value usable in a C++26 annotation.
struct NamePath
{
    char        bytes[128]{};
    std::size_t length{};

    consteval NamePath( std::string_view value )
        : length( value.size() )
    {
        if( value.empty() || value.size() >= sizeof( bytes ) )
        {
            throw "mapping: invalid path size";
        }
        for( std::size_t index = 0; index < value.size(); ++index )
        {
            bytes[index] = value[index];
        }
    }

    template< std::size_t N >
    consteval NamePath( const char ( &value )[N] )
        : NamePath( std::string_view( value, N - 1 ) )
    {
    }

    constexpr std::string_view view() const &
    {
        return { bytes, length };
    }

    std::string_view view() const && = delete;
};

struct From
{
    NamePath path;
};

/// Select an explicit source subobject for a nested target projection.
struct Flatten
{
    NamePath group;
};

template< auto Value >
struct Default
{
    static constexpr auto value = Value;
};

template< typename Adapter >
struct Converter
{
    using adapter = Adapter;
};

enum class[[= errors::ErrorDomain{ "mapping" }]]
Code
{
    invalidValue[[
        = errors::Name{ "invalid_value" },
        = errors::Category::validation
    ]],
    outOfRange[[
        = errors::Name{ "out_of_range" },
        = errors::Category::validation
    ]],
    missingValue[[
        = errors::Name{ "missing_value" },
        = errors::Category::validation
    ]]
};

[[nodiscard]]
constexpr std::optional< errors::Descriptor< Code > > describe( Code code )
{
    return errors::descriptor( code );
}

struct Issue
{
    Code        code;
    std::string path;
};

enum class Mode
{
    owned,
    borrowed
};

template< std::size_t Depth = 32, std::size_t IssueLimit = 128 >
struct Limits
{
    static_assert( Depth > 0 && Depth <= 64 && IssueLimit > 0, "mapping: invalid depth or issue limit" );
    static constexpr auto depth  = Depth;
    static constexpr auto issues = IssueLimit;
};

} // namespace mapping
