module;
#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

export module validation:text;

export namespace validation
{

struct NotBlank
{
};
struct NotEmpty
{
};
struct MinLength
{
    std::size_t value;
};
struct MaxLength
{
    std::size_t value;
};
struct Min
{
    long double value;
};
struct Max
{
    long double value;
};
struct Range
{
    long double minimum, maximum;
};
struct Positive
{
};
struct NonNegative
{
};
struct Nested
{
};

/// Keeps reported field paths stable when an internal member is renamed.
template< std::size_t Size >
struct PathName
{
    char value[Size]{};

    constexpr PathName( const char ( &name )[Size] )
    {
        for( std::size_t index = 0; index < Size; ++index )
        {
            value[index] = name[index];
        }
    }
};

/// A field or object validator. Apply returns an expected result with an English or localized message.
template< typename Validator >
struct Custom
{
};

struct Violation
{
    std::string path;
    std::string code;
    std::string message;
};
using Errors = std::vector< Violation >;

struct Options
{
    bool fail_fast = false;
};

struct TextExtent
{
    std::size_t length;
    std::size_t first;
    std::size_t end;
    std::size_t trimmed_length;
};

/// Counts Unicode scalar values and finds the boundaries of non-whitespace text.
std::expected< TextExtent, std::string_view > inspect_text( std::string_view text );

} // namespace validation

namespace validation
{
namespace
{

std::optional< char32_t > decode
(
    std::string_view text,
    std::size_t      &offset
)
{
    contract_assert( offset < text.size() );
    const auto first = static_cast< unsigned char >( text[offset++] );
    if( first < 0x80 )
    {
        return first;
    }

    char32_t    codepoint;
    char32_t    minimum;
    std::size_t continuation;
    if( first >= 0xC2 && first <= 0xDF )
    {
        codepoint    = first & 0x1F;
        minimum      = 0x80;
        continuation = 1;
    }
    else if( first >= 0xE0 && first <= 0xEF )
    {
        codepoint    = first & 0x0F;
        minimum      = 0x800;
        continuation = 2;
    }
    else if( first >= 0xF0 && first <= 0xF4 )
    {
        codepoint    = first & 0x07;
        minimum      = 0x10000;
        continuation = 3;
    }
    else
    {
        return std::nullopt;
    }
    if( text.size() - offset < continuation )
    {
        return std::nullopt;
    }

    for( std::size_t n = 0; n < continuation; ++n )
    {
        const auto byte = static_cast< unsigned char >( text[offset++] );
        if( ( byte & 0xC0 ) != 0x80 )
        {
            return std::nullopt;
        }
        codepoint = ( codepoint << 6 ) | ( byte & 0x3F );
    }
    if
    (
        codepoint < minimum  ||
        codepoint > 0x10FFFF ||
        ( codepoint >= 0xD800 && codepoint <= 0xDFFF )
    )
    {
        return std::nullopt;
    }
    return codepoint;
}

bool whitespace( char32_t value )
{
    return ( value >= U'\t' && value <= U'\r' ) || value == 0x20 || value == 0x85 || value == 0xA0 || value == 0x1680 ||
           ( value >= 0x2000 && value <= 0x200A ) || value == 0x2028 || value == 0x2029 || value == 0x202F ||
           value == 0x205F || value == 0x3000 || value == 0xFEFF;
}

} // namespace

std::expected< TextExtent, std::string_view > inspect_text( std::string_view text )
{
    TextExtent  result{ 0, text.size(), 0, 0 };
    std::size_t first_character = 0;
    for( std::size_t offset = 0; offset < text.size(); )
    {
        const auto start     = offset;
        auto       codepoint = decode( text, offset );
        if( !codepoint )
        {
            return std::unexpected( "utf8" );
        }
        if( *codepoint == 0 )
        {
            return std::unexpected( "nul" );
        }
        if( !whitespace( *codepoint ) )
        {
            if( result.first == text.size() )
            {
                result.first    = start;
                first_character = result.length;
            }
            result.end            = offset;
            result.trimmed_length = result.length - first_character + 1;
        }
        ++result.length;
    }
    contract_assert( result.end <= text.size() );
    return result;
}

} // namespace validation
