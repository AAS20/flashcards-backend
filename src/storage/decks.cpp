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
DeckRow
{
    Id                                            id;
    std::string                                   name;
    std::string                                   description;
    [[= sql::Column{ "created_at" }]]
    std::string createdAt;
    [[= sql::Column{ "updated_at" }]]
    std::string updatedAt;
};

struct[[= sql::Parameters{}]]
DeckWrite
{
    std::string_view name;
    std::string_view description;
};

} // namespace

std::vector< Deck > SqliteStore::listDecks()
{
    Statement query( m_database.get(), R"sql(
        SELECT id, name, description, created_at, updated_at FROM decks ORDER BY id
    )sql" );
    return mapping::project< std::vector< Deck > >( query.many< DeckRow >() );
}

std::optional< Deck > SqliteStore::findDeck( Id id )
{
    Statement query( m_database.get(), R"sql(
        SELECT id, name, description, created_at, updated_at FROM decks WHERE id = ?1
    )sql" );
    query.bindAll( id );
    return mapping::project< std::optional< Deck > >( query.one< DeckRow >() );
}

bool SqliteStore::deckExists( Id id )
{
    Statement query( m_database.get(), "SELECT 1 FROM decks WHERE id = ?1" );
    query.bindAll( id );
    return query
        .one
        (
            []( const Statement &row )
            {
                return row.integer( 0 );
            }
        )
        .has_value();
}

Deck SqliteStore::insertDeck
(
    std::string_view name,
    std::string_view description
)
{
    Statement query( m_database.get(), R"sql(
        INSERT INTO decks(name, description) VALUES (:name, :description)
        RETURNING id, name, description, created_at, updated_at
    )sql" );
    query.bindNamed( DeckWrite{ name, description } );
    return mapping::project< Deck >( query.required< DeckRow >() );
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
    query.bindAll
    (
        id,
        name,
        description
    );
    return mapping::project< std::optional< Deck > >( query.one< DeckRow >() );
}

bool SqliteStore::removeDeck( Id id )
{
    Statement query( m_database.get(), "DELETE FROM decks WHERE id = ?1" );
    query.bindAll( id );
    query.finish();
    return sqlite3_changes( m_database.get() ) != 0;
}

} // namespace flashcards
