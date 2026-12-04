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

constexpr int busyTimeoutMs = 500;

class SqliteTransaction final : public Transaction
{
public:
    SqliteTransaction( sqlite3 *database, std::mutex &mutex, bool writable )
        : m_database( database )
        , m_lock( mutex )
    {
        // Acquire the database's writer reservation before reading or modifying anything.
        execute( m_database, writable ? "BEGIN IMMEDIATE" : "BEGIN" );
    }

    ~SqliteTransaction() override
    {
        if( m_state == State::active )
        {
            (void)tryRollback();
        }
    }

    void commit() override
    {
        execute( m_database, "COMMIT" );
        m_state = State::committed;
    }

    bool tryRollback() noexcept override
    {
        if( m_state == State::active && sqlite3_exec( m_database, "ROLLBACK", nullptr, nullptr, nullptr ) == SQLITE_OK )
        {
            m_state = State::rolledBack;
        }
        return m_state == State::rolledBack;
    }

private:
    sqlite3                       *m_database;
    std::unique_lock< std::mutex > m_lock;
    enum class State
    {
        active,
        committed,
        rolledBack
    };
    State m_state{ State::active };
};

} // namespace

SqliteStore::SqliteStore
(
    const std::filesystem::path &database,
    const std::filesystem::path &migrations
)
{
    sqlite3   *connection = nullptr;
    const auto code       = sqlite3_open_v2
    (
        database.c_str(),
        &connection,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
        nullptr
    );
    m_database.reset( connection );
    check( code );
    check( sqlite3_busy_timeout( m_database.get(), busyTimeoutMs ) );
    execute( m_database.get(), "PRAGMA foreign_keys = ON" );
    const auto enabled = Statement( m_database.get(), "PRAGMA foreign_keys" )
                             .required
                             (
                                 []( const Statement &row )
                                 {
                                     return row.integer( 0 );
                                 }
                             );
    if( enabled != 1 )
    {
        throw std::runtime_error( "SQLite foreign keys are unavailable" );
    }
    migrate( migrations );
}

SqliteStore::~SqliteStore() = default;

void SqliteStore::Close::operator()( sqlite3 *connection ) const noexcept
{
    sqlite3_close_v2( connection );
}

void SqliteStore::migrate( const std::filesystem::path &directory )
{
    constexpr std::array migrations{ "0001_initial.sql" };
    auto                 transaction = begin( true );
    const auto           version     = Statement( m_database.get(), "PRAGMA user_version" )
                                           .required
                                           (
                                               []( const Statement &row )
                                               {
                                     return row.integer( 0 );
                                               }
                                           );
    if( version < 0 || version > static_cast< Id >( migrations.size() ) )
    {
        throw std::runtime_error( "Unsupported SQLite schema version" );
    }

    for( auto next = static_cast< std::size_t >( version ); next < migrations.size(); ++next )
    {
        std::ifstream input( directory / migrations[next], std::ios::binary );
        if( !input )
        {
            throw std::runtime_error( "Cannot open required database migration" );
        }
        const std::string sql{ std::istreambuf_iterator< char >( input ), std::istreambuf_iterator< char >() };
        if( input.bad() || sql.empty() )
        {
            throw std::runtime_error( "Cannot read required database migration" );
        }
        execute( m_database.get(), sql.c_str() );
        const auto setVersion = "PRAGMA user_version = " + std::to_string( next + 1 );
        execute( m_database.get(), setVersion.c_str() );
    }
    checkHealth();
    transaction->commit();
}

std::unique_ptr< Transaction > SqliteStore::begin( bool writable )
{
    return std::make_unique< SqliteTransaction >( m_database.get(), m_mutex, writable );
}

void SqliteStore::checkHealth()
{
    Statement( m_database.get(), R"sql(
        SELECT EXISTS(SELECT id FROM decks),
               EXISTS(SELECT id FROM cards),
               EXISTS(SELECT id FROM reviews)
    )sql" )
        .required
        (
            []( const Statement &row )
            {
                return row.integer( 0 );
            }
        );
}

} // namespace flashcards
