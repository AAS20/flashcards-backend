module;
#include <algorithm>
#include <expected>
#include <meta>
#include <optional>
#include <vector>
#include <span>
#include <string>
#include <string_view>

module flashcards.domain;
import validation;
import errors;

namespace flashcards
{
namespace
{

bool isHex( char value )
{
    return ( value >= '0' && value <= '9' ) || ( value >= 'a' && value <= 'f' ) || ( value >= 'A' && value <= 'F' );
}

} // namespace

std::optional< errors::Descriptor< ErrorCode > > describeError( ErrorCode code )
{
    return errors::descriptor( code );
}

bool validId( Id value )
{
    return value >= 1 && value <= maxSafeInteger;
}

CardStatus cardStatus( std::optional< bool > lastRemembered )
{
    if( !lastRemembered )
    {
        return CardStatus::fresh;
    }
    return *lastRemembered ? CardStatus::remembered : CardStatus::forgotten;
}

Statistics calculateStatistics( std::span< const CardProgress > progress )
{
    Statistics stats;
    for( const auto &card : progress )
    {
        ++stats.total;
        stats.reviewCount += card.reviewCount;
        switch( cardStatus( card.lastRemembered ) )
        {
        case CardStatus::fresh:
            ++stats.newCount;
            break;
        case CardStatus::remembered:
            ++stats.rememberedCount;
            break;
        case CardStatus::forgotten:
            ++stats.forgottenCount;
            break;
        }
    }
    contract_assert( stats.total == stats.newCount + stats.rememberedCount + stats.forgottenCount );
    return stats;
}

std::expected< std::string, std::string > validateText
(
    std::string_view value,
    std::size_t      maximum,
    bool             required
)
{
    auto extent = validation::inspect_text( value );
    if( !extent )
    {
        return std::unexpected( extent.error() == "nul" ? "Нулевой символ недопустим" : "Некорректный текст UTF-8" );
    }
    auto length = required ? extent->trimmed_length : extent->length;
    if( required && length == 0 )
    {
        return std::unexpected( "Обязательное поле" );
    }
    if( length > maximum )
    {
        return std::unexpected( "Максимальная длина — " + std::to_string( maximum ) + " символов" );
    }
    if( required )
    {
        value = value.substr( extent->first, extent->end - extent->first );
    }
    return std::string( value );
}

std::expected< std::string, std::string > normalizeUuid( std::string_view value )
{
    if( value.size() != 36 )
    {
        return std::unexpected( "Ожидается UUID" );
    }
    for( std::size_t index = 0; index < value.size(); ++index )
    {
        const bool separator = index == 8 || index == 13 || index == 18 || index == 23;
        if( separator ? value[index] != '-' : !isHex( value[index] ) )
        {
            return std::unexpected( "Ожидается UUID" );
        }
    }
    std::string normalized( value );
    std::ranges::transform
    (
        normalized,
        normalized.begin(),
        []( char digit )
        {
            return digit >= 'A' && digit <= 'F' ? static_cast< char >( digit + ( 'a' - 'A' ) ) : digit;
        }
    );
    return normalized;
}

} // namespace flashcards
