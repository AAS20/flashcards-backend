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

} // namespace rules

struct Health
{
    using result_type            = Result< void >;
    static constexpr bool writes = false;
};

struct ListDecks
{
    using result_type            = Result< std::vector< Deck > >;
    static constexpr bool writes = false;
};

struct CreateDeck
{
    using result_type                                                       = Result< Deck >;
    static constexpr bool                                            writes = true;
    [[= validation::Custom< rules::DeckName >{}]]
    std::string        name;
    [[= validation::Custom< rules::DeckDescription >{}]]
    std::string description;
};

struct GetDeck
{
    using result_type                                         = Result< Deck >;
    static constexpr bool                              writes = false;
    [[= validation::Custom< rules::Identifier >{}]]
    Id id;
};

struct UpdateDeck
{
    using result_type                                                       = Result< Deck >;
    static constexpr bool                                            writes = true;
    [[= validation::Custom< rules::Identifier >{}]]
    Id               id;
    [[= validation::Custom< rules::DeckName >{}]]
    std::string        name;
    [[= validation::Custom< rules::DeckDescription >{}]]
    std::string description;
};

struct DeleteDeck
{
    using result_type                                         = Result< void >;
    static constexpr bool                              writes = true;
    [[= validation::Custom< rules::Identifier >{}]]
    Id id;
};

struct ListCards
{
    using result_type = Result< std::vector< Card > >;
    static constexpr bool                                                                     writes = false;
    [[
        = validation::Custom< rules::Identifier >{},
        = validation::PathName{ "deck_id" }
    ]]
    Id deckId;
};

struct CreateCard
{
    using result_type                                                                                = Result< Card >;
    static constexpr bool                                                                     writes = true;
    [[
        = validation::Custom< rules::Identifier >{},
        = validation::PathName{ "deck_id" }
    ]]
    Id deckId;
    [[= validation::Custom< rules::CardText >{}]]
    std::string                                 question;
    [[= validation::Custom< rules::CardText >{}]]
    std::string                                 answer;
};

struct GetCard
{
    using result_type                                         = Result< Card >;
    static constexpr bool                              writes = false;
    [[= validation::Custom< rules::Identifier >{}]]
    Id id;
};

struct UpdateCard
{
    using result_type                                                = Result< Card >;
    static constexpr bool                                     writes = true;
    [[= validation::Custom< rules::Identifier >{}]]
    Id        id;
    [[= validation::Custom< rules::CardText >{}]]
    std::string question;
    [[= validation::Custom< rules::CardText >{}]]
    std::string answer;
};

struct DeleteCard
{
    using result_type                                         = Result< void >;
    static constexpr bool                              writes = true;
    [[= validation::Custom< rules::Identifier >{}]]
    Id id;
};

struct Study
{
    using result_type = Result< std::vector< Card > >;
    static constexpr bool                                                                     writes = false;
    [[
        = validation::Custom< rules::Identifier >{},
        = validation::PathName{ "deck_id" }
    ]]
    Id deckId;
    [[= validation::Custom< rules::StudyMode >{}]]
    std::string                                mode;
};

struct AddReview
{
    using result_type = Result< ReviewOutcome >;
    static constexpr bool                                                                           writes = true;
    [[
        = validation::Custom< rules::Identifier >{},
        = validation::PathName{ "card_id" }
    ]]
    Id       cardId;
    [[
        = validation::Custom< rules::Uuid >{},
        = validation::PathName{ "request_id" }
    ]]
    std::string requestId;
    [[= validation::Custom< rules::Identifier >{}]]
    Id                                              revision;
    bool                                                                                            remembered;
};

struct GetStatistics
{
    using result_type = Result< Statistics >;
    static constexpr bool                                                                     writes = false;
    [[
        = validation::Custom< rules::Identifier >{},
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
};

class Repository
{
public:
    virtual ~Repository() = default;

    virtual std::unique_ptr< Transaction > begin( bool writable ) = 0;
    virtual void                           checkHealth()          = 0;

    virtual std::vector< Deck >   listDecks()                                                               = 0;
    virtual std::optional< Deck > findDeck( Id id )                                                         = 0;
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

struct Context
{
    Repository   &repository;
    const Logger &logger;
    const Logger &diagnostics;
    bool          transactionActive = false;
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
