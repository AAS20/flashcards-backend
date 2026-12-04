module;
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>

export module flashcards.domain;
import errors;
import mapping;

export namespace flashcards
{

using Id                           = std::int64_t;
inline constexpr Id maxSafeInteger = 9'007'199'254'740'991;

enum class[[= errors::ErrorDomain{ "flashcards" }]]
ErrorCode
{
    invalidInput[[
        = errors::Name{ "invalid_input" },
        = errors::Category::validation
    ]],
    notFound[[
        = errors::Name{ "not_found" },
        = errors::Category::notFound
    ]],
    staleRevision[[
        = errors::Name{ "stale_revision" },
        = errors::Category::conflict
    ]],
    requestConflict[[
        = errors::Name{ "request_conflict" },
        = errors::Category::conflict
    ]],
    unavailable[[
        = errors::Name{ "unavailable" },
        = errors::Category::resource
    ]],
    internal[[
        = errors::Name{ "internal" },
        = errors::Category::internal
    ]],
};

[[nodiscard]]
std::optional< errors::Descriptor< ErrorCode > > describeError( ErrorCode code );

struct Error
{
    ErrorCode                            code;
    std::string                          message;
    std::map< std::string, std::string > fields{};
};

template< typename T >
using Result = errors::Result< T, Error >;

struct[[= mapping::Mappable{}]]
Deck
{
    Id          id;
    std::string name;
    std::string description;
    std::string createdAt;
    std::string updatedAt;
};

struct[[= mapping::Mappable{}]]
Card
{
    Id          id;
    Id          deckId;
    std::string question;
    std::string answer;
    Id          revision;
    std::string createdAt;
    std::string updatedAt;
};

struct[[= mapping::Mappable{}]]
Review
{
    Id          id;
    Id          cardId;
    std::string requestId;
    bool        remembered;
    std::string reviewedAt;
};

struct ReviewOutcome
{
    Review review;
    bool   inserted;
};

struct Statistics
{
    Id total           = 0;
    Id newCount        = 0;
    Id rememberedCount = 0;
    Id forgottenCount  = 0;
    Id reviewCount     = 0;
};

enum class CardStatus
{
    fresh,
    remembered,
    forgotten
};

struct[[= mapping::Mappable{}]]
CardProgress
{
    std::optional< bool > lastRemembered;
    Id                    reviewCount;
};

[[nodiscard]]
bool validId( Id value );
[[nodiscard]]
CardStatus cardStatus( std::optional< bool > lastRemembered );
[[nodiscard]]
Statistics calculateStatistics( std::span< const CardProgress > progress );

// Returns the normalized text or a field-level validation message.
[[nodiscard]]
std::expected< std::string, std::string > validateText
(
    std::string_view value,
    std::size_t      maximum,
    bool             required
);
[[nodiscard]]
std::expected< std::string, std::string > normalizeUuid( std::string_view value );

} // namespace flashcards
