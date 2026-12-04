module;
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

export module flashcards.application.requests;
export import flashcards.domain;
import validation;
import cqrs;
import mapping;

export namespace flashcards
{

namespace rules
{

struct Identifier
{
    static constexpr Id                       minimum = 1;
    static constexpr Id                       maximum = maxSafeInteger;
    static std::expected< void, std::string > apply( Id value )
    {
        if( !validId( value ) )
        {
            return std::unexpected( "Ожидается положительное безопасное целое число" );
        }
        return {};
    }
};

template< std::size_t Limit, bool Required >
struct Text
{
    static constexpr auto                     maxLength = Limit;
    static constexpr auto                     required  = Required;
    static std::expected< void, std::string > apply( std::string &value )
    {
        auto result = validateText( value, Limit, Required );
        if( !result )
        {
            return std::unexpected( std::move( result.error() ) );
        }
        value = std::move( *result );
        return {};
    }
};
using DeckName        = Text< 100, true >;
using DeckDescription = Text< 1000, false >;
using CardText        = Text< 2000, true >;

struct Uuid
{
    static std::expected< void, std::string > apply( std::string &value )
    {
        auto result = normalizeUuid( value );
        if( !result )
        {
            return std::unexpected( std::move( result.error() ) );
        }
        value = std::move( *result );
        return {};
    }
};

struct StudyMode
{
    static std::expected< void, std::string > apply( const std::string &value )
    {
        if( value != "all" && value != "unlearned" )
        {
            return std::unexpected( "Допустимы all и unlearned" );
        }
        return {};
    }
};

using IdentifierRules      = validation::RuleSet< validation::Custom< Identifier >{} >;
using DeckNameRules        = validation::RuleSet< validation::Custom< DeckName >{} >;
using DeckDescriptionRules = validation::RuleSet< validation::Custom< DeckDescription >{} >;
using CardTextRules        = validation::RuleSet< validation::Custom< CardText >{} >;
using UuidRules            = validation::RuleSet< validation::Custom< Uuid >{} >;
using StudyModeRules       = validation::RuleSet< validation::Custom< StudyMode >{} >;

} // namespace rules

struct[[= cqrs::Query{}]]
Health
{
    using result_type = Result< void >;
};

struct[[= cqrs::Query{}]]
ListDecks
{
    using result_type = Result< std::vector< Deck > >;
};

struct[[
    = cqrs::Command{},
    = mapping::Mappable{}
]]
CreateDeck
{
    using result_type = Result< Deck >;
    [[= validation::Use< rules::DeckNameRules >{}]]
    std::string        name;
    [[= validation::Use< rules::DeckDescriptionRules >{}]]
    std::string description;
};

struct[[= cqrs::Query{}]]
GetDeck
{
    using result_type = Result< Deck >;
    [[= validation::Use< rules::IdentifierRules >{}]]
    Id id;
};

struct[[
    = cqrs::Command{},
    = mapping::Mappable{}
]]
UpdateDeck
{
    using result_type = Result< Deck >;
    [[= mapping::Ignore{}]][[= validation::Use< rules::IdentifierRules >{}]]
    Id id;
    [[= validation::Use< rules::DeckNameRules >{}]]
    std::string                 name;
    [[= validation::Use< rules::DeckDescriptionRules >{}]]
    std::string          description;
};

struct[[= cqrs::Command{}]]
DeleteDeck
{
    using result_type = Result< void >;
    [[= validation::Use< rules::IdentifierRules >{}]]
    Id id;
};

struct[[= cqrs::Query{}]]
ListCards
{
    using result_type = Result< std::vector< Card > >;
    [[
        = validation::Use< rules::IdentifierRules >{},
        = validation::PathName{ "deck_id" }
    ]]
    Id deckId;
};

struct[[
    = cqrs::Command{},
    = mapping::Mappable{}
]]
CreateCard
{
    using result_type = Result< Card >;
    [[= mapping::Ignore{}]][[
        = validation::Use< rules::IdentifierRules >{},
        = validation::PathName{ "deck_id" }
    ]]
    Id
                                                                deckId;
    [[= validation::Use< rules::CardTextRules >{}]]
    std::string question;
    [[= validation::Use< rules::CardTextRules >{}]]
    std::string answer;
};

struct[[= cqrs::Query{}]]
GetCard
{
    using result_type = Result< Card >;
    [[= validation::Use< rules::IdentifierRules >{}]]
    Id id;
};

struct[[
    = cqrs::Command{},
    = mapping::Mappable{}
]]
UpdateCard
{
    using result_type = Result< Card >;
    [[= mapping::Ignore{}]][[= validation::Use< rules::IdentifierRules >{}]]
    Id id;
    [[= validation::Use< rules::CardTextRules >{}]]
    std::string                 question;
    [[= validation::Use< rules::CardTextRules >{}]]
    std::string                 answer;
};

struct[[= cqrs::Command{}]]
DeleteCard
{
    using result_type = Result< void >;
    [[= validation::Use< rules::IdentifierRules >{}]]
    Id id;
};

struct[[= cqrs::Query{}]]
Study
{
    using result_type = Result< std::vector< Card > >;
    [[
        = validation::Use< rules::IdentifierRules >{},
        = validation::PathName{ "deck_id" }
    ]]
    Id deckId;
    [[= validation::Use< rules::StudyModeRules >{}]]
    std::string                                mode;
};

struct[[
    = cqrs::Command{},
    = mapping::Mappable{}
]]
AddReview
{
    using result_type = Result< ReviewOutcome >;
    [[= mapping::Ignore{}]][[
        = validation::Use< rules::IdentifierRules >{},
        = validation::PathName{ "card_id" }
    ]]
    Id
                                                                                                      cardId;
    [[
        = validation::Use< rules::UuidRules >{},
        = validation::PathName{ "request_id" }
    ]]
    std::string requestId;
    [[= validation::Use< rules::IdentifierRules >{}]]
    Id                                              revision;
    bool                                                                                              remembered;
};

struct[[= cqrs::Query{}]]
GetStatistics
{
    using result_type = Result< Statistics >;
    [[
        = validation::Use< rules::IdentifierRules >{},
        = validation::PathName{ "deck_id" }
    ]]
    Id deckId;
};

class StorageFailure : public std::runtime_error
{
public:
    StorageFailure( ErrorCode kind, const char *message )
        : std::runtime_error( message )
        , kind( kind )
    {
    }
    ErrorCode kind;
};

class Transaction
{
public:
    virtual ~Transaction() = default;
    virtual void commit()  = 0;

    /// Return true only if this owner can attest a successful rollback.
    virtual bool tryRollback() noexcept
    {
        return false;
    }
};

class Repository
{
public:
    virtual ~Repository() = default;

    virtual std::unique_ptr< Transaction > begin( bool writable ) = 0;
    virtual void                           checkHealth()          = 0;

    virtual std::vector< Deck >   listDecks()       = 0;
    virtual std::optional< Deck > findDeck( Id id ) = 0;
    virtual bool                  deckExists( Id id )
    {
        return findDeck( id ).has_value();
    }
    virtual Deck                  insertDeck( std::string_view name, std::string_view description )         = 0;
    virtual std::optional< Deck > replaceDeck( Id id, std::string_view name, std::string_view description ) = 0;
    virtual bool                  removeDeck( Id id )                                                       = 0;

    virtual std::vector< Card >   listCards( Id deckId, bool unlearnedOnly )                                  = 0;
    virtual std::optional< Card > findCard( Id id )                                                           = 0;
    virtual Card                  insertCard( Id deckId, std::string_view question, std::string_view answer ) = 0;
    virtual Card                  reviseCard( Id id, std::string_view question, std::string_view answer )     = 0;
    virtual bool                  removeCard( Id id )                                                         = 0;

    virtual std::optional< Review >     findReview( std::string_view requestId )                               = 0;
    virtual Review                      insertReview( Id cardId, std::string_view requestId, bool remembered ) = 0;
    virtual void                        removeReviews( Id cardId )                                             = 0;
    virtual std::vector< CardProgress > listProgress( Id deckId )                                              = 0;
    virtual Statistics                  statistics( Id deckId )
    {
        return calculateStatistics( listProgress( deckId ) );
    }
};

namespace application
{

inline auto deckMissing()
{
    return std::unexpected( Error{ ErrorCode::notFound, "Набор не найден" } );
}
inline auto cardMissing()
{
    return std::unexpected( Error{ ErrorCode::notFound, "Карточка не найдена" } );
}

using Logger = std::function< void( std::string_view ) >;

using DeckNameValue = validation::ValidatedValue< struct DeckNameTag, std::string, rules::DeckNameRules >;
using DeckDescriptionValue =
    validation::ValidatedValue< struct DeckDescriptionTag, std::string, rules::DeckDescriptionRules >;
using CardQuestionValue    = validation::ValidatedValue< struct CardQuestionTag, std::string, rules::CardTextRules >;
using CardAnswerValue      = validation::ValidatedValue< struct CardAnswerTag, std::string, rules::CardTextRules >;
using ReviewRequestIdValue = validation::ValidatedValue< struct ReviewRequestIdTag, std::string, rules::UuidRules >;
using PositiveId           = validation::ValidatedValue< struct PositiveIdTag, Id, rules::IdentifierRules >;

struct PreparedDeck
{
    DeckNameValue        name;
    DeckDescriptionValue description;
};

struct PreparedCard
{
    CardQuestionValue question;
    CardAnswerValue   answer;
};

template< typename Value >
struct Preparation
{
    const Value *value = nullptr;
};

using DeckPreparation = Preparation< PreparedDeck >;
using CardPreparation = Preparation< PreparedCard >;

struct Context
{
    Repository     &repository;
    const Logger   &logger;
    const Logger   &diagnostics;
    bool            transactionActive = false;
    DeckPreparation deckPreparation{};
    CardPreparation cardPreparation{};
};

[[nodiscard]]
inline Error storageError( ErrorCode code )
{
    if( code == ErrorCode::unavailable )
    {
        return { code, "Хранилище временно недоступно" };
    }
    return { ErrorCode::internal, "Внутренняя ошибка сервера" };
}

} // namespace application
} // namespace flashcards
