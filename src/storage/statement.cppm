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

module flashcards.infrastructure.sqlite:statement;
import flashcards.application.requests;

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

class Statement
{
public:
    Statement
    (
        sqlite3    *database,
        const char *sql
    )
    {
        sqlite3_stmt *prepared = nullptr;
        const auto    code     = sqlite3_prepare_v2( database, sql, -1, &prepared, nullptr );
        m_statement.reset( prepared );
        check( code );
    }

    void bind
    (
        int index,
        Id  value
    )
    {
        check( sqlite3_bind_int64( m_statement.get(), index, value ) );
    }

    void bind
    (
        int              index,
        std::string_view value
    )
    {
        check( sqlite3_bind_text64
        (
            m_statement.get(),
            index,
            value.empty() ? "" : value.data(),
            value.size(),
            SQLITE_TRANSIENT,
            SQLITE_UTF8
        ) );
    }

    Id integer( int column ) const
    {
        return sqlite3_column_int64( m_statement.get(), column );
    }

    std::string text( int column ) const
    {
        const auto *bytes = reinterpret_cast< const char * >( sqlite3_column_text( m_statement.get(), column ) );
        if( !bytes )
        {
            throw StorageFailure( ErrorCode::internal, "Missing text value" );
        }
        return std::string( bytes, sqlite3_column_bytes( m_statement.get(), column ) );
    }

    bool isNull( int column ) const
    {
        return sqlite3_column_type( m_statement.get(), column ) == SQLITE_NULL;
    }

    bool step()
    {
        const auto code = sqlite3_step( m_statement.get() );
        if( code == SQLITE_ROW )
        {
            return true;
        }
        if( code == SQLITE_DONE )
        {
            return false;
        }
        fail( code );
    }

    void finish()
    {
        if( step() )
        {
            throw StorageFailure( ErrorCode::internal, "Unexpected storage row" );
        }
    }

    template< typename Read >
    auto many( Read read )
    {
        std::vector< std::invoke_result_t< Read, const Statement & > > rows;
        while( step() )
        {
            rows.push_back( read( *this ) );
        }
        return rows;
    }

    template< typename Read >
    auto one( Read read ) -> std::optional< std::invoke_result_t< Read, const Statement & > >
    {
        if( !step() )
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

    std::unique_ptr< sqlite3_stmt, Finalize > m_statement;
};

} // namespace flashcards::storage
