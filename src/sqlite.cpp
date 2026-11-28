module;
#include <sqlite3.h>

#include <array>
#include <fstream>
#include <iterator>
#include <filesystem>
#include <mutex>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

module flashcards.infrastructure.sqlite;
import :statement;

namespace flashcards
{
namespace
{

using namespace storage;

Deck readDeck( const Statement &row )
{
    return { row.integer( 0 ), row.text( 1 ), row.text( 2 ), row.text( 3 ), row.text( 4 ) };
}

Card readCard( const Statement &row )
{
    return { row.integer( 0 ),
        row.integer( 1 ),
        row.text( 2 ),
        row.text( 3 ),
        row.integer( 4 ),
        row.text( 5 ),
        row.text( 6 ) };
}

Review readReview( const Statement &row )
{
    return { row.integer( 0 ), row.integer( 1 ), row.text( 2 ), row.integer( 3 ) == 1, row.text( 4 ) };
}

CardProgress readProgress( const Statement &row )
{
    std::optional< bool > remembered;
    if( !row.isNull( 0 ) )
    {
        remembered = row.integer( 0 ) == 1;
    }
    return { remembered, row.integer( 1 ) };
}

} // namespace

std::vector< Deck > SqliteStore::listDecks()
{
    return Statement( m_database.get(), R"sql(
        SELECT id, name, description, created_at, updated_at FROM decks ORDER BY id
    )sql" )
        .many( readDeck );
}

std::optional< Deck > SqliteStore::findDeck( Id id )
{
    Statement query( m_database.get(), R"sql(
        SELECT id, name, description, created_at, updated_at FROM decks WHERE id = ?1
    )sql" );
    query.bind( 1, id );
    return query.one( readDeck );
}

Deck SqliteStore::insertDeck
(
    std::string_view name,
    std::string_view description
)
{
    Statement query( m_database.get(), R"sql(
        INSERT INTO decks(name, description) VALUES (?1, ?2)
        RETURNING id, name, description, created_at, updated_at
    )sql" );
    query.bind( 1, name );
    query.bind( 2, description );
    return query.required( readDeck );
}

std::optional< Deck > SqliteStore::replaceDeck
(
    Id               id,
    std::string_view name,
    std::string_view description
)
{
    Statement query( m_database.get(), R"sql(
        UPDATE decks
        SET name = ?2, description = ?3, updated_at = strftime('%Y-%m-%dT%H:%M:%fZ', 'now')
        WHERE id = ?1
        RETURNING id, name, description, created_at, updated_at
    )sql" );
    query.bind( 1, id );
    query.bind( 2, name );
    query.bind( 3, description );
    return query.one( readDeck );
}

bool SqliteStore::removeDeck( Id id )
{
    Statement query( m_database.get(), "DELETE FROM decks WHERE id = ?1" );
    query.bind( 1, id );
    query.finish();
    return sqlite3_changes( m_database.get() ) != 0;
}

std::vector< Card > SqliteStore::listCards
(
    Id   deckId,
    bool unlearnedOnly
)
{
    Statement query( m_database.get(), R"sql(
        SELECT c.id, c.deck_id, c.question, c.answer, c.revision, c.created_at, c.updated_at
        FROM cards AS c
        WHERE c.deck_id = ?1
          AND (?2 = 0 OR COALESCE((
              SELECT r.remembered FROM reviews AS r
              WHERE r.card_id = c.id ORDER BY r.id DESC LIMIT 1
          ), 0) = 0)
        ORDER BY c.id
    )sql" );
    query.bind( 1, deckId );
    query.bind( 2, static_cast< Id >( unlearnedOnly ) );
    return query.many( readCard );
}

std::optional< Card > SqliteStore::findCard( Id id )
{
    Statement query( m_database.get(), R"sql(
        SELECT id, deck_id, question, answer, revision, created_at, updated_at FROM cards WHERE id = ?1
    )sql" );
    query.bind( 1, id );
    return query.one( readCard );
}

Card SqliteStore::insertCard
(
    Id               deckId,
    std::string_view question,
    std::string_view answer
)
{
    Statement query( m_database.get(), R"sql(
        INSERT INTO cards(deck_id, question, answer) VALUES (?1, ?2, ?3)
        RETURNING id, deck_id, question, answer, revision, created_at, updated_at
    )sql" );
    query.bind( 1, deckId );
    query.bind( 2, question );
    query.bind( 3, answer );
    return query.required( readCard );
}

Card SqliteStore::reviseCard
(
    Id               id,
    std::string_view question,
    std::string_view answer
)
{
    Statement query( m_database.get(), R"sql(
        UPDATE cards
        SET question = ?2, answer = ?3, revision = revision + 1,
            updated_at = strftime('%Y-%m-%dT%H:%M:%fZ', 'now')
        WHERE id = ?1
        RETURNING id, deck_id, question, answer, revision, created_at, updated_at
    )sql" );
    query.bind( 1, id );
    query.bind( 2, question );
    query.bind( 3, answer );
    return query.required( readCard );
}

bool SqliteStore::removeCard( Id id )
{
    Statement query( m_database.get(), "DELETE FROM cards WHERE id = ?1" );
    query.bind( 1, id );
    query.finish();
    return sqlite3_changes( m_database.get() ) != 0;
}

std::optional< Review > SqliteStore::findReview( std::string_view requestId )
{
    Statement query( m_database.get(), R"sql(
        SELECT id, card_id, request_id, remembered, reviewed_at FROM reviews WHERE request_id = ?1
    )sql" );
    query.bind( 1, requestId );
    return query.one( readReview );
}

Review SqliteStore::insertReview
(
    Id               cardId,
    std::string_view requestId,
    bool             remembered
)
{
    Statement query( m_database.get(), R"sql(
        INSERT INTO reviews(card_id, request_id, remembered) VALUES (?1, ?2, ?3)
        RETURNING id, card_id, request_id, remembered, reviewed_at
    )sql" );
    query.bind( 1, cardId );
    query.bind( 2, requestId );
    query.bind( 3, static_cast< Id >( remembered ) );
    return query.required( readReview );
}

void SqliteStore::removeReviews( Id cardId )
{
    Statement query( m_database.get(), "DELETE FROM reviews WHERE card_id = ?1" );
    query.bind( 1, cardId );
    query.finish();
}

std::vector< CardProgress > SqliteStore::listProgress( Id deckId )
{
    Statement query( m_database.get(), R"sql(
        SELECT (SELECT r.remembered FROM reviews AS r
                WHERE r.card_id = c.id ORDER BY r.id DESC LIMIT 1),
               (SELECT count(*) FROM reviews AS r WHERE r.card_id = c.id)
        FROM cards AS c
        WHERE c.deck_id = ?1
    )sql" );
    query.bind( 1, deckId );
    return query.many( readProgress );
}

} // namespace flashcards
