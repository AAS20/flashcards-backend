module;
#include <sqlite3.h>

#include <meta>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

module flashcards.infrastructure.sqlite;
import :statement;
import sqlite_mapping;
import mapping;

namespace flashcards
{

namespace
{

using storage::Statement;

struct[[= sql::Row{}]]
CardRow
{
    Id                                            id;
    [[= sql::Column{ "deck_id" }]]
    Id             deckId;
    std::string                                   question;
    std::string                                   answer;
    Id                                            revision;
    [[= sql::Column{ "created_at" }]]
    std::string createdAt;
    [[= sql::Column{ "updated_at" }]]
    std::string updatedAt;
};

} // namespace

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
    query.bindAll( deckId, unlearnedOnly );
    return mapping::project< std::vector< Card > >( query.many< CardRow >() );
}

std::optional< Card > SqliteStore::findCard( Id id )
{
    Statement query( m_database.get(), R"sql(
        SELECT id, deck_id, question, answer, revision, created_at, updated_at FROM cards WHERE id = ?1
    )sql" );
    query.bindAll( id );
    return mapping::project< std::optional< Card > >( query.one< CardRow >() );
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
    query.bindAll
    (
        deckId,
        question,
        answer
    );
    return mapping::project< Card >( query.required< CardRow >() );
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
    query.bindAll
    (
        id,
        question,
        answer
    );
    return mapping::project< Card >( query.required< CardRow >() );
}

bool SqliteStore::removeCard( Id id )
{
    Statement query( m_database.get(), "DELETE FROM cards WHERE id = ?1" );
    query.bindAll( id );
    query.finish();
    return sqlite3_changes( m_database.get() ) != 0;
}

} // namespace flashcards
