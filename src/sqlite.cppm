module;
#include <filesystem>
#include <mutex>

#include <sqlite3.h>

export module flashcards.infrastructure.sqlite;
export import flashcards.application.requests;

export namespace flashcards
{

class SqliteStore final : public Repository
{
public:
    SqliteStore( const std::filesystem::path &database, const std::filesystem::path &migrations );
    ~SqliteStore() override;

    std::unique_ptr< Transaction > begin( bool writable ) override;
    void                           checkHealth() override;

    std::vector< Deck >   listDecks() override;
    std::optional< Deck > findDeck( Id id ) override;
    bool                  deckExists( Id id ) override;
    Deck                  insertDeck
    (
        std::string_view name,
        std::string_view description
    ) override;
    std::optional< Deck > replaceDeck
    (
        Id               id,
        std::string_view name,
        std::string_view description
    ) override;
    bool                  removeDeck( Id id ) override;

    std::vector< Card >   listCards
    (
        Id   deckId,
        bool unlearnedOnly
    ) override;
    std::optional< Card > findCard( Id id ) override;
    Card                  insertCard
    (
        Id               deckId,
        std::string_view question,
        std::string_view answer
    ) override;
    Card                  reviseCard
    (
        Id               id,
        std::string_view question,
        std::string_view answer
    ) override;
    bool                  removeCard( Id id ) override;

    std::optional< Review >     findReview( std::string_view requestId ) override;
    Review                      insertReview
    (
        Id               cardId,
        std::string_view requestId,
        bool             remembered
    ) override;
    void                        removeReviews( Id cardId ) override;
    std::vector< CardProgress > listProgress( Id deckId ) override;
    Statistics                  statistics( Id deckId ) override;

private:
    struct Close
    {
        void operator()( sqlite3 *connection ) const noexcept;
    };

    void migrate( const std::filesystem::path &directory );

    std::unique_ptr< sqlite3, Close > m_database;
    std::mutex                        m_mutex;
};

} // namespace flashcards
