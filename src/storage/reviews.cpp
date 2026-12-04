module;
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
ReviewRow
{
    Id                                             id;
    [[= sql::Column{ "card_id" }]]
    Id              cardId;
    [[= sql::Column{ "request_id" }]]
    std::string  requestId;
    bool                                           remembered;
    [[= sql::Column{ "reviewed_at" }]]
    std::string reviewedAt;
};

struct[[= sql::Row{}]]
ProgressRow
{
    [[= sql::Column{ "last_remembered" }]]
    std::optional< bool > lastRemembered;
    [[= sql::Column{ "review_count" }]]
    Id                       reviewCount;
};

struct[[= sql::Row{}]]
StatisticsRow
{
    Id                                     total;
    Id                                     reviewed;
    Id                                     remembered;
    [[= sql::Column{ "review_count" }]]
    Id reviewCount;
};

} // namespace

std::optional< Review > SqliteStore::findReview( std::string_view requestId )
{
    Statement query( m_database.get(), R"sql(
        SELECT id, card_id, request_id, remembered, reviewed_at FROM reviews WHERE request_id = ?1
    )sql" );
    query.bindAll( requestId );
    return mapping::project< std::optional< Review > >( query.one< ReviewRow >() );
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
    query.bindAll
    (
        cardId,
        requestId,
        remembered
    );
    return mapping::project< Review >( query.required< ReviewRow >() );
}

void SqliteStore::removeReviews( Id cardId )
{
    Statement query( m_database.get(), "DELETE FROM reviews WHERE card_id = ?1" );
    query.bindAll( cardId );
    query.finish();
}

std::vector< CardProgress > SqliteStore::listProgress( Id deckId )
{
    Statement query( m_database.get(), R"sql(
        SELECT (SELECT r.remembered FROM reviews AS r
                WHERE r.card_id = c.id ORDER BY r.id DESC LIMIT 1) AS last_remembered,
               (SELECT count(*) FROM reviews AS r WHERE r.card_id = c.id) AS review_count
        FROM cards AS c
        WHERE c.deck_id = ?1
    )sql" );
    query.bindAll( deckId );
    return mapping::project< std::vector< CardProgress > >( query.many< ProgressRow >() );
}

Statistics SqliteStore::statistics( Id deckId )
{
    // Largest review ID is the latest review, even if its timestamp is older.
    Statement query( m_database.get(), R"sql(
        SELECT count(*) AS total,
               count(latest.id) AS reviewed,
               coalesce(sum(latest.remembered), 0) AS remembered,
               coalesce(sum((SELECT count(*) FROM reviews AS r WHERE r.card_id = c.id)), 0) AS review_count
        FROM cards AS c
        LEFT JOIN reviews AS latest ON latest.id = (
            SELECT r.id FROM reviews AS r WHERE r.card_id = c.id ORDER BY r.id DESC LIMIT 1
        )
        WHERE c.deck_id = ?1
    )sql" );
    query.bindAll( deckId );
    const auto row = query.required< StatisticsRow >();
    return { row.total, row.total - row.reviewed, row.remembered, row.reviewed - row.remembered, row.reviewCount };
}

} // namespace flashcards
