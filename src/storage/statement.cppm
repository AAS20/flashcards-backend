module;
#include <sqlite3.h>

#include <array>
#include <fstream>
#include <iterator>
#include <filesystem>
#include <mutex>
#include <memory>
#include <meta>
#include <optional>
#include <type_traits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

module flashcards.infrastructure.sqlite:statement;
import flashcards.application.requests;
import sqlite_mapping;

namespace flashcards::storage
{

[[noreturn]]
void fail( int code )
{
    switch( code & 0xFF )
    {
    case SQLITE_BUSY:
    case SQLITE_LOCKED:
    case SQLITE_IOERR:
    case SQLITE_FULL:
    case SQLITE_CANTOPEN:
    case SQLITE_PROTOCOL:
    case SQLITE_READONLY:
    case SQLITE_CORRUPT:
    case SQLITE_NOTADB:
    case SQLITE_INTERRUPT:
        throw StorageFailure( ErrorCode::unavailable, sqlite3_errstr( code ) );
    default:
        throw StorageFailure( ErrorCode::internal, sqlite3_errstr( code ) );
    }
}

void check( int code )
{
    if( code != SQLITE_OK )
    {
        fail( code );
    }
}

void execute
(
    sqlite3    *database,
    const char *sql
)
{
    check( sqlite3_exec( database, sql, nullptr, nullptr, nullptr ) );
}

[[noreturn]]
void fail( const sql::Issue &issue )
{
    if( issue.code == sql::Code::native )
    {
        fail( issue.extended );
    }
    throw StorageFailure( ErrorCode::internal, "Invalid storage statement shape or value" );
}

template< typename T >
T requireSql( sql::Result< T > result )
{
    if( !result )
    {
        fail( result.error() );
    }
    if constexpr( !std::is_void_v< T > )
    {
        return std::move( *result );
    }
}

class Statement
{
public:
    Statement( sqlite3 *database, const char *sql )
        : m_statement( prepare( database, sql ) )
        , m_view( m_statement.get() )
    {
    }

    template< typename... Arguments >
    void bindAll( const Arguments &...arguments )
    {
        requireSql( m_view.bindAll( arguments... ) );
    }

    template< typename Parameters >
    void bindNamed( const Parameters &parameters )
    {
        requireSql( m_view.bindNamed( parameters ) );
    }

    void finish()
    {
        requireSql( sql::execute( m_view ) );
    }

    template< typename Row >
    auto many()
    {
        return requireSql( sql::many< Row >( m_view ) );
    }
    template< typename Row >
    auto one()
    {
        return requireSql( sql::optional< Row >( m_view ) );
    }
    template< typename Row >
    auto required()
    {
        return requireSql( sql::one< Row >( m_view ) );
    }

    Id integer( int column ) const
    {
        return requireSql( sql::readColumn< Id >( m_view, column ) );
    }

    // Existing PRAGMA/health scalar helpers remain explicitly positional.
    template< typename Read >
    auto one( Read read ) -> std::optional< std::invoke_result_t< Read, const Statement & > >
    {
        if( !requireSql( m_view.step() ) )
        {
            return std::nullopt;
        }
        auto row = read( *this );
        finish();
        return row;
    }

    template< typename Read >
    auto required( Read read )
    {
        auto row = one( read );
        if( !row )
        {
            throw StorageFailure( ErrorCode::internal, "Expected storage row" );
        }
        return std::move( *row );
    }

private:
    struct Finalize
    {
        void operator()( sqlite3_stmt *statement ) const noexcept
        {
            sqlite3_finalize( statement );
        }
    };
    using Handle = std::unique_ptr< sqlite3_stmt, Finalize >;

    static Handle prepare
    (
        sqlite3    *database,
        const char *sql
    )
    {
        sqlite3_stmt *prepared = nullptr;
        const auto    code     = sqlite3_prepare_v2( database, sql, -1, &prepared, nullptr );
        Handle        guard( prepared );
        check( code );
        return guard;
    }

    Handle             m_statement;
    sql::StatementView m_view;
};

} // namespace flashcards::storage
