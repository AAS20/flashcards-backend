module;
#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>

export module cqrs.workflow:diagram_text;

namespace cqrs::workflow::detail
{

constexpr bool diagramLetter( unsigned char value )
{
    return ( value >= 'a' && value <= 'z' ) || ( value >= 'A' && value <= 'Z' );
}

constexpr bool diagramDigit( unsigned char value )
{
    return value >= '0' && value <= '9';
}

inline bool validDiagramId( std::string_view id )
{
    if
    (
        id.empty()      ||
        id.size() > 256 ||
        ( !diagramLetter( id.front() ) && id.front() != '_' )
    )
    {
        return false;
    }
    for( unsigned char byte : id )
    {
        if
        (
            !diagramLetter( byte ) &&
            !diagramDigit( byte )  &&
            byte != '_'
        )
        {
            return false;
        }
    }
    return true;
}

enum class TextFormat
{
    dot,
    mermaid
};

inline std::string diagramText
(
    std::string_view value,
    TextFormat       format
)
{
    if( value.size() > 256 )
    {
        throw std::length_error( "cqrs workflow: diagram label exceeds 256 bytes" );
    }
    std::string escaped;
    for( unsigned char byte : value )
    {
        if
        (
            byte < 32    &&
            byte != '\n' &&
            byte != '\r' &&
            byte != '\t'
        )
        {
            throw std::invalid_argument( "cqrs workflow: unsupported diagram label control character" );
        }
        if( format == TextFormat::mermaid )
        {
            if
            (
                byte < 128             &&
                !diagramLetter( byte ) &&
                !diagramDigit( byte )  &&
                byte != ' '
            )
            {
                escaped += "#" + std::to_string( byte ) + ";";
            }
            else
            {
                escaped += static_cast< char >( byte );
            }
        }
        else
        {
            switch( byte )
            {
            case '"':
                escaped += "\\\"";
                break;
            case '\\':
                escaped += "\\\\";
                break;
            case '\n':
                escaped += "\\n";
                break;
            case '\r':
                escaped += "\\r";
                break;
            case '\t':
                escaped += "    ";
                break;
            default:
                escaped += static_cast< char >( byte );
                break;
            }
        }
    }
    return escaped;
}

}
