#include <stdexcept>
#include <gtest/gtest.h>
#include <sqlite3.h>

#include <barrier>
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <future>

import cqrs;
import flashcards.application;
import flashcards.application.behaviors;
import flashcards.infrastructure.sqlite;

namespace flashcards
{
namespace
{

constexpr auto uuidA = "af140486-5f0a-4872-8abc-111111111111";
constexpr auto uuidB = "af140486-5f0a-4872-8abc-222222222222";
constexpr auto uuidC = "af140486-5f0a-4872-8abc-333333333333";
constexpr auto uuidD = "af140486-5f0a-4872-8abc-444444444444";

class TemporaryDirectory
{
public:
    TemporaryDirectory()
    {
        auto name = ( std::filesystem::temp_directory_path() / "flashcards-test-XXXXXX" ).string();
        if( mkdtemp( name.data() ) == nullptr )
        {
            throw std::runtime_error( "Could not create isolated test directory" );
        }
        path = std::move( name );
    }

    ~TemporaryDirectory()
    {
        std::error_code ignored;
        std::filesystem::remove_all( path, ignored );
    }

    std::filesystem::path path;
};

class RawDb
{
public:
    explicit RawDb( const std::filesystem::path &path )
    {
        const auto code = sqlite3_open( path.c_str(), &m_db );
        if( code != SQLITE_OK )
        {
            sqlite3_close( m_db );
            throw std::runtime_error( "Could not open inspection database" );
        }
        if( execute( "PRAGMA foreign_keys = ON" ) != SQLITE_OK )
        {
            sqlite3_close( m_db );
            throw std::runtime_error( "Could not enable foreign keys" );
        }
    }

    ~RawDb()
    {
        sqlite3_close( m_db );
    }
    RawDb( const RawDb & )            = delete;
    RawDb &operator=( const RawDb & ) = delete;

    int execute( const char *sql )
    {
        char      *error = nullptr;
        const auto code  = sqlite3_exec( m_db, sql, nullptr, nullptr, &error );
        sqlite3_free( error );
        return code;
    }

    Id scalar( const char *sql )
    {
        sqlite3_stmt *statement = nullptr;
        const auto    prepared  = sqlite3_prepare_v2( m_db, sql, -1, &statement, nullptr );
        std::unique_ptr< sqlite3_stmt, decltype( &sqlite3_finalize ) > guard( statement, sqlite3_finalize );
        if( prepared != SQLITE_OK || sqlite3_step( statement ) != SQLITE_ROW )
        {
            throw std::runtime_error( "Could not query scalar" );
        }
        return sqlite3_column_int64( statement, 0 );
    }

private:
    sqlite3 *m_db = nullptr;
};

class SqliteTest : public testing::Test
{
protected:
    TemporaryDirectory          temp;
    const std::filesystem::path db = temp.path / "test.db";
    SqliteStore                 store{ db, FLASHCARDS_TEST_MIGRATIONS };
    Application                 app{ store };
};

TEST_F( SqliteTest, AllCrudOperationsAndAscendingNonReusedIds )
{
    ASSERT_TRUE( app.send( Health{} ) );
    EXPECT_TRUE( app.send( ListDecks{} ).value().empty() );

    const auto one = app.send( CreateDeck{ "  Тема  ", "Описание" } ).value();
    const auto two = app.send( CreateDeck{ "Тема", "" } ).value();
    EXPECT_LT( one.id, two.id );
    EXPECT_EQ( one.name, "Тема" );
    EXPECT_TRUE( one.createdAt.ends_with( "Z" ) );
    const auto decks = app.send( ListDecks{} ).value();
    ASSERT_EQ( decks.size(), 2 );
    EXPECT_EQ( decks.front().id, one.id );
    EXPECT_EQ( decks.back().id, two.id );
    EXPECT_EQ( app.send( GetDeck{ one.id } )->description, "Описание" );

    const auto card      = app.send( CreateCard{ one.id, " Вопрос ", " Ответ " } ).value();
    const auto duplicate = app.send( CreateCard{ one.id, "Вопрос", "Ответ" } ).value();
    EXPECT_LT( card.id, duplicate.id );
    EXPECT_EQ( card.deckId, one.id );
    EXPECT_EQ( card.question, "Вопрос" );
    EXPECT_EQ( card.answer, "Ответ" );
    EXPECT_EQ( card.revision, 1 );
    EXPECT_EQ( app.send( GetCard{ card.id } )->id, card.id );

    const auto changedDeck = app.send( UpdateDeck{ one.id, " Новое имя ", "" } ).value();
    EXPECT_EQ( changedDeck.id, one.id );
    EXPECT_EQ( changedDeck.createdAt, one.createdAt );
    EXPECT_EQ( changedDeck.name, "Новое имя" );

    const auto changedCard = app.send( UpdateCard{ card.id, "Новый вопрос", "Ответ" } ).value();
    EXPECT_EQ( changedCard.id, card.id );
    EXPECT_EQ( changedCard.deckId, one.id );
    EXPECT_EQ( changedCard.createdAt, card.createdAt );
    EXPECT_EQ( changedCard.revision, 2 );
    const auto cards = app.send( ListCards{ one.id } ).value();
    ASSERT_EQ( cards.size(), 2 );
    EXPECT_EQ( cards.front().id, card.id );
    EXPECT_EQ( cards.back().id, duplicate.id );

    EXPECT_TRUE( app.send( DeleteCard{ card.id } ) );
    EXPECT_EQ( app.send( GetCard{ card.id } ).error().code, ErrorCode::notFound );
    EXPECT_TRUE( app.send( DeleteDeck{ one.id } ) );
    EXPECT_EQ( app.send( GetDeck{ one.id } ).error().code, ErrorCode::notFound );
    EXPECT_EQ( app.send( GetCard{ duplicate.id } ).error().code, ErrorCode::notFound );
    EXPECT_TRUE( app.send( DeleteDeck{ two.id } ) );
    EXPECT_GT( app.send( CreateDeck{ "Следующий набор", "" } )->id, two.id );
}

TEST_F( SqliteTest, RejectsInvalidInputsAndAbsentParents )
{
    EXPECT_EQ( app.send( CreateDeck{ "\t\u00a0", "" } ).error().code, ErrorCode::invalidInput );
    EXPECT_EQ( app.send( CreateDeck{ std::string( 101, 'a' ), "" } ).error().code, ErrorCode::invalidInput );
    EXPECT_TRUE( app.send( ListDecks{} ).value().empty() );
    EXPECT_EQ( app.send( CreateCard{ 999, "Вопрос", "Ответ" } ).error().code, ErrorCode::notFound );
    EXPECT_EQ( app.send( ListCards{ 999 } ).error().code, ErrorCode::notFound );
    EXPECT_EQ( app.send( Study{ 999, "all" } ).error().code, ErrorCode::notFound );
    EXPECT_EQ( app.send( GetStatistics{ 999 } ).error().code, ErrorCode::notFound );
    EXPECT_EQ( app.send( Study{ 999, "other" } ).error().code, ErrorCode::invalidInput );
    EXPECT_EQ( app.send( AddReview{ 999, uuidA, 1, true } ).error().code, ErrorCode::notFound );

    const auto deck = app.send( CreateDeck{ "Тема", "" } ).value();
    EXPECT_EQ( app.send( CreateCard{ deck.id, "", "Ответ" } ).error().code, ErrorCode::invalidInput );
    EXPECT_EQ(
        app.send( CreateCard{ deck.id, "Вопрос", std::string( 2001, 'a' ) } ).error().code,
        ErrorCode::invalidInput
    );
    EXPECT_TRUE( app.send( ListCards{ deck.id } ).value().empty() );

    RawDb raw( db );
    EXPECT_EQ(
        raw.execute( "INSERT INTO cards(deck_id, question, answer) VALUES (999, 'x', 'y')" ),
        SQLITE_CONSTRAINT
    );
    EXPECT_EQ(
        raw.execute( "INSERT INTO cards(deck_id, question, answer, revision) VALUES (1, 'x', 'y', 0)" ),
        SQLITE_CONSTRAINT
    );
    EXPECT_EQ( raw.execute( "INSERT INTO decks(id, name) VALUES (9007199254740992, 'too large')" ), SQLITE_CONSTRAINT );
    EXPECT_EQ( raw.scalar( "SELECT count(*) FROM cards" ), 0 );
}

TEST_F( SqliteTest, StudyAndStatisticsUseLatestReviewId )
{
    const auto deck = app.send( CreateDeck{ "Тема", "" } ).value();
    EXPECT_TRUE( app.send( Study{ deck.id, "all" } ).value().empty() );
    EXPECT_TRUE( app.send( Study{ deck.id, "unlearned" } ).value().empty() );
    EXPECT_EQ( app.send( GetStatistics{ deck.id } )->total, 0 );

    const auto first  = app.send( CreateCard{ deck.id, "1", "a" } ).value();
    const auto second = app.send( CreateCard{ deck.id, "2", "b" } ).value();
    const auto third  = app.send( CreateCard{ deck.id, "3", "c" } ).value();
    EXPECT_EQ( app.send( GetStatistics{ deck.id } )->newCount, 3 );
    EXPECT_EQ( app.send( Study{ deck.id, "unlearned" } )->size(), 3 );

    ASSERT_TRUE( app.send( AddReview{ first.id, uuidA, 1, true } ) );
    ASSERT_TRUE( app.send( AddReview{ second.id, uuidB, 1, false } ) );
    ASSERT_TRUE( app.send( AddReview{ third.id, uuidC, 1, true } ) );

    const auto stats = app.send( GetStatistics{ deck.id } ).value();
    EXPECT_EQ( stats.total, 3 );
    EXPECT_EQ( stats.newCount, 0 );
    EXPECT_EQ( stats.rememberedCount, 2 );
    EXPECT_EQ( stats.forgottenCount, 1 );
    EXPECT_EQ( stats.reviewCount, 3 );
    const auto unlearned = app.send( Study{ deck.id, "unlearned" } ).value();
    ASSERT_EQ( unlearned.size(), 1 );
    EXPECT_EQ( unlearned.front().id, second.id );

    RawDb raw( db );
    ASSERT_EQ(
        raw.execute( "UPDATE reviews SET reviewed_at = '9999-12-31T23:59:59Z' WHERE remembered = 0" ),
        SQLITE_OK
    );
    ASSERT_TRUE( app.send( AddReview{ second.id, uuidD, 1, true } ) );
    EXPECT_TRUE( app.send( Study{ deck.id, "unlearned" } ).value().empty() );
    EXPECT_EQ( app.send( Study{ deck.id, "all" } )->size(), 3 );
    EXPECT_EQ( app.send( GetStatistics{ deck.id } )->rememberedCount, 3 );
    EXPECT_EQ( app.send( GetStatistics{ deck.id } )->reviewCount, 4 );
}

TEST_F( SqliteTest, AggregatedStatisticsMatchReferenceAndStayWithinDeck )
{
    const auto first   = app.send( CreateDeck{ "Тема", "" } ).value();
    const auto empty   = app.send( CreateDeck{ "Пустая", "" } ).value();
    const auto other   = app.send( CreateDeck{ "Другая", "" } ).value();
    const auto card    = app.send( CreateCard{ first.id, "1", "a" } ).value();
    const auto fresh   = app.send( CreateCard{ first.id, "2", "b" } ).value();
    const auto foreign = app.send( CreateCard{ other.id, "3", "c" } ).value();

    ASSERT_TRUE( app.send( AddReview{ card.id, uuidA, card.revision, true } ) );
    ASSERT_TRUE( app.send( AddReview{ card.id, uuidB, card.revision, false } ) );
    ASSERT_TRUE( app.send( AddReview{ foreign.id, uuidC, foreign.revision, true } ) );
    ASSERT_NE( card.id, fresh.id );

    for( const auto id : { first.id, empty.id, other.id } )
    {
        const auto actual = app.send( GetStatistics{ id } );
        ASSERT_TRUE( actual );
        const auto reference = calculateStatistics( store.listProgress( id ) );
        EXPECT_EQ( actual->total, reference.total );
        EXPECT_EQ( actual->newCount, reference.newCount );
        EXPECT_EQ( actual->rememberedCount, reference.rememberedCount );
        EXPECT_EQ( actual->forgottenCount, reference.forgottenCount );
        EXPECT_EQ( actual->reviewCount, reference.reviewCount );
    }

    ASSERT_TRUE( app.send( DeleteDeck{ first.id } ) );
    EXPECT_EQ( app.send( GetStatistics{ first.id } ).error().code, ErrorCode::notFound );
}

TEST_F( SqliteTest, IdenticalEditPreservesReviewAndChangedContentInvalidatesIt )
{
    const auto deck  = app.send( CreateDeck{ "Тема", "" } ).value();
    const auto card  = app.send( CreateCard{ deck.id, "Вопрос", "Ответ" } ).value();
    const auto first = app.send( AddReview{ card.id, uuidA, card.revision, true } ).value();
    EXPECT_TRUE( first.inserted );
    const auto same = app.send( UpdateCard{ card.id, " Вопрос\n", "\u00a0Ответ " } ).value();
    EXPECT_EQ( same.revision, card.revision );
    EXPECT_EQ( same.updatedAt, card.updatedAt );
    EXPECT_EQ( app.send( GetStatistics{ deck.id } )->reviewCount, 1 );

    ASSERT_TRUE( app.send( UpdateDeck{ deck.id, "Новое имя", "" } ) );
    EXPECT_EQ( app.send( GetStatistics{ deck.id } )->reviewCount, 1 );

    const auto revised = app.send( UpdateCard{ card.id, "Вопрос", "Уточнённый ответ" } ).value();
    EXPECT_EQ( revised.revision, card.revision + 1 );
    EXPECT_EQ( app.send( GetStatistics{ deck.id } )->reviewCount, 0 );
    EXPECT_EQ( app.send( GetStatistics{ deck.id } )->newCount, 1 );
    EXPECT_EQ( app.send( AddReview{ card.id, uuidA, card.revision, true } ).error().code, ErrorCode::staleRevision );
    EXPECT_EQ( app.send( GetStatistics{ deck.id } )->reviewCount, 0 );
    const auto newReview = app.send( AddReview{ card.id, uuidA, revised.revision, false } ).value();
    EXPECT_TRUE( newReview.inserted );
    EXPECT_GT( newReview.review.id, first.review.id );
}

TEST_F( SqliteTest, UuidReplayExactMatchAndCascadingDeletes )
{
    const auto deck   = app.send( CreateDeck{ "Тема", "" } ).value();
    const auto first  = app.send( CreateCard{ deck.id, "1", "a" } ).value();
    const auto second = app.send( CreateCard{ deck.id, "2", "b" } ).value();

    const auto saved  = app.send( AddReview{ first.id, uuidA, 1, true } ).value();
    const auto replay = app.send( AddReview{ first.id, "AF140486-5F0A-4872-8ABC-111111111111", 1, true } ).value();
    EXPECT_FALSE( replay.inserted );
    EXPECT_EQ( replay.review.id, saved.review.id );
    EXPECT_EQ( replay.review.reviewedAt, saved.review.reviewedAt );

    EXPECT_EQ( app.send( AddReview{ first.id, uuidA, 1, false } ).error().code, ErrorCode::requestConflict );
    EXPECT_EQ( app.send( AddReview{ second.id, uuidA, 1, true } ).error().code, ErrorCode::requestConflict );
    EXPECT_EQ( app.send( GetStatistics{ deck.id } )->reviewCount, 1 );

    ASSERT_TRUE( app.send( AddReview{ second.id, uuidB, 1, true } ) );
    RawDb raw( db );
    ASSERT_TRUE( app.send( DeleteCard{ first.id } ) );
    EXPECT_EQ( app.send( AddReview{ first.id, uuidA, 1, true } ).error().code, ErrorCode::notFound );
    EXPECT_EQ( app.send( GetStatistics{ deck.id } )->reviewCount, 1 );
    EXPECT_EQ( raw.scalar( "SELECT count(*) FROM reviews" ), 1 );

    ASSERT_TRUE( app.send( DeleteDeck{ deck.id } ) );
    EXPECT_EQ( raw.scalar( "SELECT count(*) FROM cards" ), 0 );
    EXPECT_EQ( raw.scalar( "SELECT count(*) FROM reviews" ), 0 );
}

TEST_F( SqliteTest, ConcurrentUuidRequestsInsertOnlyOnceAcrossConnections )
{
    const auto   deck = app.send( CreateDeck{ "Тема", "" } ).value();
    const auto   card = app.send( CreateCard{ deck.id, "Вопрос", "Ответ" } ).value();
    SqliteStore  otherStore( db, FLASHCARDS_TEST_MIGRATIONS );
    Application  other( otherStore );
    std::barrier start( 2 );

    auto run = std::async
    (
        std::launch::async,
        [&]
        {
            start.arrive_and_wait();
            return other.send( AddReview{ card.id, uuidA, 1, true } );
        }
    );
    start.arrive_and_wait();
    const auto one = app.send( AddReview{ card.id, uuidA, 1, true } );
    const auto two = run.get();

    ASSERT_TRUE( one );
    ASSERT_TRUE( two );
    EXPECT_NE( one->inserted, two->inserted );
    EXPECT_EQ( one->review.id, two->review.id );
    EXPECT_EQ( app.send( GetStatistics{ deck.id } )->reviewCount, 1 );
}

TEST_F( SqliteTest, ConcurrentEditAndReviewNeverLeaveAnOldRating )
{
    const auto   deck = app.send( CreateDeck{ "Тема", "" } ).value();
    const auto   card = app.send( CreateCard{ deck.id, "Вопрос", "Ответ" } ).value();
    SqliteStore  otherStore( db, FLASHCARDS_TEST_MIGRATIONS );
    Application  other( otherStore );
    std::barrier start( 2 );

    auto run = std::async
    (
        std::launch::async,
        [&]
        {
            start.arrive_and_wait();
            return other.send( AddReview{ card.id, uuidA, 1, true } );
        }
    );
    start.arrive_and_wait();
    const auto edit   = app.send( UpdateCard{ card.id, "Новый вопрос", "Ответ" } );
    const auto review = run.get();

    ASSERT_TRUE( edit );
    EXPECT_EQ( edit->revision, 2 );
    if( review )
    {
        EXPECT_TRUE( review->inserted );
    }
    else
    {
        EXPECT_EQ( review.error().code, ErrorCode::staleRevision );
    }
    EXPECT_EQ( app.send( GetStatistics{ deck.id } )->reviewCount, 0 );
}

TEST_F( SqliteTest, DbFailureAfterUpdatingCardRollsBackRevisionAndReviews )
{
    const auto deck = app.send( CreateDeck{ "Тема", "" } ).value();
    const auto card = app.send( CreateCard{ deck.id, "Вопрос", "Ответ" } ).value();
    ASSERT_TRUE( app.send( AddReview{ card.id, uuidA, 1, true } ) );
    RawDb raw( db );
    ASSERT_EQ(
        raw.execute( R"sql(
        CREATE TRIGGER reject_review_delete BEFORE DELETE ON reviews
        BEGIN SELECT RAISE(ABORT, 'synthetic failure'); END;
    )sql" ),
        SQLITE_OK
    );

    const auto failed = app.send( UpdateCard{ card.id, "Новый вопрос", "Ответ" } );
    ASSERT_FALSE( failed );
    EXPECT_EQ( failed.error().code, ErrorCode::internal );
    EXPECT_EQ( app.send( GetCard{ card.id } )->question, card.question );
    EXPECT_EQ( app.send( GetCard{ card.id } )->revision, 1 );
    EXPECT_EQ( app.send( GetStatistics{ deck.id } )->reviewCount, 1 );

    ASSERT_EQ( raw.execute( "DROP TRIGGER reject_review_delete" ), SQLITE_OK );
    EXPECT_TRUE( app.send( UpdateCard{ card.id, "Новый вопрос", "Ответ" } ) );
    EXPECT_EQ( app.send( GetStatistics{ deck.id } )->reviewCount, 0 );
}

TEST_F( SqliteTest, UnavailableDbIsNotAnEmptyCollectionAndValidationRunsFirst )
{
    RawDb raw( db );
    ASSERT_EQ( raw.execute( "BEGIN EXCLUSIVE" ), SQLITE_OK );

    std::vector< std::string > actions;
    Application                observed
    (
        store,
        [&]( std::string_view action )
        {
            actions.emplace_back( action );
        }
    );
    EXPECT_EQ( observed.send( CreateDeck{ "\t", "" } ).error().code, ErrorCode::invalidInput );
    EXPECT_EQ( actions, std::vector< std::string >{ "CreateDeck" } );

    const auto health = observed.send( Health{} );
    ASSERT_FALSE( health );
    EXPECT_EQ( health.error().code, ErrorCode::unavailable );
    const auto decks = observed.send( ListDecks{} );
    ASSERT_FALSE( decks );
    EXPECT_EQ( decks.error().code, ErrorCode::unavailable );
    ASSERT_EQ( raw.execute( "ROLLBACK" ), SQLITE_OK );
    EXPECT_TRUE( observed.send( Health{} ) );
}

TEST_F( SqliteTest, FailedCommitDoesNotSaveTheOperation )
{
    RawDb reader( db );
    ASSERT_EQ( reader.execute( "BEGIN" ), SQLITE_OK );
    EXPECT_EQ( reader.scalar( "SELECT count(*) FROM decks" ), 0 );

    const auto result = app.send( CreateDeck{ "Will roll back", "" } );
    ASSERT_FALSE( result );
    EXPECT_EQ( result.error().code, ErrorCode::unavailable );
    ASSERT_EQ( reader.execute( "ROLLBACK" ), SQLITE_OK );
    EXPECT_TRUE( app.send( ListDecks{} ).value().empty() );
    EXPECT_TRUE( app.send( CreateDeck{ "After recovery", "" } ) );
}

TEST_F( SqliteTest, ThrowingDiagnosticSinksNeverHideOrReplayACommit )
{
    unsigned                   legacyCalls = 0;
    std::vector< std::string > events;
    Application                observed
    (
        store,
        [&]( std::string_view request )
        {
            EXPECT_EQ( request, "CreateDeck" );
            ++legacyCalls;
            throw std::runtime_error( "unexported legacy diagnostic canary" );
        },
        [&]( std::string_view event )
        {
            events.emplace_back( event );
            if( event.ends_with( " us" ) || event.ends_with( " succeeded" ) )
            {
                throw std::runtime_error( "unexported terminal diagnostic canary" );
            }
        }
    );

    const auto committed = observed.send( CreateDeck{ "Only once", "" } );
    ASSERT_TRUE( committed );
    EXPECT_EQ( legacyCalls, 1 );
    ASSERT_EQ( events.size(), 3 );
    EXPECT_EQ( events[0], "CreateDeck started" );
    EXPECT_TRUE( events[1].ends_with( " us" ) );
    EXPECT_EQ( events[2], "CreateDeck succeeded" );

    const auto invalid = observed.send( CreateDeck{ "   ", "" } );
    ASSERT_FALSE( invalid );
    EXPECT_EQ( invalid.error().code, ErrorCode::invalidInput );
    EXPECT_EQ( legacyCalls, 2 );
    ASSERT_EQ( events.size(), 6 );
    EXPECT_EQ( events.back(), "CreateDeck rejected" );
    EXPECT_FALSE( invalid.error().message.contains( "canary" ) );

    const auto decks = app.send( ListDecks{} );
    ASSERT_TRUE( decks );
    ASSERT_EQ( decks->size(), 1 );
    EXPECT_EQ( decks->front().id, committed->id );
}

TEST_F( SqliteTest, PipelineReportsTimingAndRejectsNestedTransactions )
{
    std::vector< std::string > events;
    application::Logger        diagnostics = [&]( std::string_view event )
    {
        events.emplace_back( event );
    };
    Application observed( store, {}, diagnostics );
    ASSERT_TRUE( observed.send( Health{} ) );
    ASSERT_EQ( events.size(), 3 );
    EXPECT_EQ( events.front(), "Health started" );
    EXPECT_TRUE( events[1].starts_with( "Health " ) );
    EXPECT_TRUE( events[1].ends_with( " us" ) );
    EXPECT_EQ( events.back(), "Health succeeded" );

    RawDb raw( db );
    ASSERT_EQ( raw.execute( "BEGIN EXCLUSIVE" ), SQLITE_OK );
    events.clear();
    EXPECT_EQ( observed.send( Health{} ).error().code, ErrorCode::unavailable );
    ASSERT_EQ( events.size(), 3 );
    EXPECT_EQ( events.back(), "Health rejected" );
    ASSERT_EQ( raw.execute( "ROLLBACK" ), SQLITE_OK );

    application::Context active{ store, diagnostics, diagnostics, true };
    CreateDeck           command{ "Nested", "" };
    bool                 invoked = false;
    const auto           nested  = behaviors::Transaction{}.handle
    (
        command,
        active,
        [&]() -> Result< Deck >
        {
            invoked = true;
            return store.insertDeck( command.name, command.description );
        },
        cqrs::Transactional{}
    );
    ASSERT_FALSE( nested );
    EXPECT_FALSE( invoked );
    EXPECT_EQ( nested.error().code, ErrorCode::internal );
    EXPECT_TRUE( observed.send( ListDecks{} ).value().empty() );
}

TEST( SqlitePersistence, ReopenDoesNotResetDataOrMigrationVersion )
{
    TemporaryDirectory temp;
    const auto         db = temp.path / "persist.db";
    Id                 id = 0;
    {
        SqliteStore store( db, FLASHCARDS_TEST_MIGRATIONS );
        Application app( store );
        id              = app.send( CreateDeck{ "Сохранённый набор", "" } )->id;
        const auto card = app.send( CreateCard{ id, "Вопрос", "Ответ" } ).value();
        ASSERT_TRUE( app.send( AddReview{ card.id, uuidA, 1, true } ) );
    }
    {
        SqliteStore store( db, FLASHCARDS_TEST_MIGRATIONS );
        Application app( store );
        EXPECT_EQ( app.send( GetDeck{ id } )->name, "Сохранённый набор" );
        EXPECT_EQ( app.send( GetStatistics{ id } )->reviewCount, 1 );
        EXPECT_EQ( RawDb( db ).scalar( "PRAGMA user_version" ), 1 );
    }
}

TEST( SqliteMigration, FailureRollsBackAndStopsStartup )
{
    TemporaryDirectory temp;
    const auto         db = temp.path / "bad.db";
    {
        std::ofstream script( temp.path / "0001_initial.sql" );
        script << "CREATE TABLE partial_data(x);";
    }

    EXPECT_THROW( ( SqliteStore{ db, temp.path } ), std::runtime_error );
    RawDb raw( db );
    EXPECT_EQ( raw.scalar( "PRAGMA user_version" ), 0 );
    EXPECT_EQ( raw.scalar( "SELECT count(*) FROM sqlite_schema WHERE name = 'partial_data'" ), 0 );
}

TEST( SqliteMigration, RejectsMalformedDatabaseAndUnknownVersion )
{
    TemporaryDirectory temp;
    const auto         malformed = temp.path / "malformed.db";
    {
        std::ofstream file( malformed );
        file << "Not a SQLite database";
    }
    EXPECT_THROW( ( SqliteStore{ malformed, FLASHCARDS_TEST_MIGRATIONS } ), StorageFailure );

    const auto newer = temp.path / "newer.db";
    RawDb      raw( newer );
    ASSERT_EQ( raw.execute( "PRAGMA user_version = 99" ), SQLITE_OK );
    EXPECT_THROW( ( SqliteStore{ newer, FLASHCARDS_TEST_MIGRATIONS } ), std::runtime_error );
    EXPECT_EQ( raw.scalar( "PRAGMA user_version" ), 99 );
}

} // namespace
} // namespace flashcards
