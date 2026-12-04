#pragma once

// Test-only reader and deferred-constraint fixture for the example's two disposable databases.
// No existing database path is accepted from a user or opened with CREATE.
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <sqlite3.h>

namespace executionProbe
{
using Row      = std::vector< std::string >;
using Table    = std::vector< Row >;
using Snapshot = std::vector< Table >;

class Database
{
public:
    explicit Database( const std::filesystem::path &path )
    {
        sqlite3  *raw    = nullptr;
        const int status = sqlite3_open_v2( path.c_str(), &raw, SQLITE_OPEN_READWRITE, nullptr );
        db_.reset( raw );
        if( status != SQLITE_OK )
        {
            throw std::runtime_error( "cannot open disposable verification database" );
        }
    }

    Table read( const char *sql ) const
    {
        sqlite3_stmt *raw      = nullptr;
        const int     prepared = sqlite3_prepare_v2( db_.get(), sql, -1, &raw, nullptr );
        const std::unique_ptr< sqlite3_stmt, decltype( &sqlite3_finalize ) > statement( raw, sqlite3_finalize );
        if( prepared != SQLITE_OK )
        {
            throw std::runtime_error( "cannot prepare verification query" );
        }
        Table result;
        int   status;
        while( ( status = sqlite3_step( statement.get() ) ) == SQLITE_ROW )
        {
            Row row;
            for( int i = 0; i < sqlite3_column_count( statement.get() ); ++i )
            {
                if( sqlite3_column_type( statement.get(), i ) == SQLITE_NULL )
                {
                    throw std::runtime_error( "unexpected null in fixture" );
                }
                const auto *text = sqlite3_column_text( statement.get(), i );
                if( !text )
                {
                    throw std::runtime_error( "unexpected missing fixture text" );
                }
                row.emplace_back
                (
                    reinterpret_cast< const char * >( text ),
                    sqlite3_column_bytes( statement.get(), i )
                );
            }
            result.push_back( std::move( row ) );
        }
        if( status != SQLITE_DONE )
        {
            throw std::runtime_error( "failed to finish verification query" );
        }
        return result;
    }

    Snapshot snapshot() const
    {
        // Time differs across independent DBs. Validate timestamp parse/order instead of comparing wall clocks.
        if( read( "PRAGMA integrity_check" ) != Table{ { "ok" } } || !read( "PRAGMA foreign_key_check" ).empty() )
        {
            throw std::runtime_error( "fixture database integrity failure" );
        }
        auto bad = read
        (
            "SELECT (SELECT count(*) FROM decks WHERE julianday(created_at) IS NULL OR julianday(updated_at) IS NULL OR created_at>updated_at)"
            "+(SELECT count(*) FROM cards WHERE julianday(created_at) IS NULL OR julianday(updated_at) IS NULL OR created_at>updated_at)"
            "+(SELECT count(*) FROM reviews WHERE julianday(reviewed_at) IS NULL)"
        );
        if( bad != Table{ { "0" } } )
        {
            throw std::runtime_error( "invalid fixture time" );
        }
        return { read( "SELECT id,name,description FROM decks ORDER BY id" ),
            read( "SELECT id,deck_id,question,answer,revision FROM cards ORDER BY id" ),
            read( "SELECT id,card_id,request_id,remembered FROM reviews ORDER BY id" ),
            read( "SELECT name,seq FROM sqlite_sequence ORDER BY name" ) };
    }

    void injectCommitFailure() const
    {
        const char *sql = R"sql(
            CREATE TABLE test_parent(id INTEGER PRIMARY KEY);
            CREATE TABLE test_child(id INTEGER REFERENCES test_parent(id) DEFERRABLE INITIALLY DEFERRED);
            CREATE TRIGGER test_late_fault AFTER INSERT ON decks WHEN NEW.name='commit-fault'
            BEGIN INSERT INTO test_child VALUES(-1); END;
        )sql";
        if( sqlite3_exec( db_.get(), sql, nullptr, nullptr, nullptr ) != SQLITE_OK )
        {
            throw std::runtime_error( "failed to install disposable commit fixture" );
        }
    }

private:
    std::unique_ptr< sqlite3, decltype( &sqlite3_close_v2 ) > db_{ nullptr, sqlite3_close_v2 };
};
}
