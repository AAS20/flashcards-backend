#include <sqlite3.h>

#include <cstddef>
#include <cstdlib>
#include <expected>
#include <limits>
#include <memory>
#include <meta>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

import sqlite_mapping;

namespace
{
struct[[= sql::Parameters{}]]
Write
{
    std::string_view     text;
    std::optional< int > number;
    sql::Bytes           payload;
    bool                 flag;
};

struct[[= sql::Row{}]]
Item
{
    [[= sql::Column{ "body" }]]
    std::string data;
    bool                                    flag;
    std::optional< int >                    number;
    sql::Bytes                              payload;
};

struct[[= sql::Row{}]]
Number
{
    int value;
};

struct[[= sql::Row{}]]
Boolean
{
    bool value;
};

struct[[= sql::Row{}]]
SmallNumber
{
    signed char value;
};

struct Nonnegative
{
    int value;
};

struct Adapter
{
    using storage_type = int;

    static sql::Result< Nonnegative > read( int value )
    {
        if( value < 0 )
        {
            return std::unexpected( sql::Issue{ sql::Code::conversion, sql::Stage::read } );
        }
        return Nonnegative{ value };
    }

    static sql::Result< int > bind( const Nonnegative &value )
    {
        if( value.value < 0 )
        {
            return std::unexpected( sql::Issue{ sql::Code::conversion, sql::Stage::bind } );
        }
        return value.value;
    }
};

struct[[= sql::Parameters{}]]
CheckedInput
{
    [[= sql::Converter< Adapter >{}]]
    Nonnegative value;
};

struct[[= sql::Row{}]]
CheckedOutput
{
    [[= sql::Converter< Adapter >{}]]
    Nonnegative value;
};

using Db     = std::unique_ptr< sqlite3, decltype( &sqlite3_close ) >;
using Handle = std::unique_ptr< sqlite3_stmt, decltype( &sqlite3_finalize ) >;

Handle prepare
(
    sqlite3    *database,
    const char *sql
)
{
    sqlite3_stmt *statement{};
    if( sqlite3_prepare_v2( database, sql, -1, &statement, nullptr ) != SQLITE_OK )
    {
        return Handle( nullptr, sqlite3_finalize );
    }
    return Handle( statement, sqlite3_finalize );
}

bool checkEmptyReprepare
(
    sqlite3 *database,
    auto    read
)
{
    const auto execute = [database]( const char *sql )
    {
        return sqlite3_exec( database, sql, nullptr, nullptr, nullptr ) == SQLITE_OK;
    };
    for( bool change : { false, true } )
    {
        if( !execute( "DROP VIEW IF EXISTS reprepare_test; CREATE VIEW reprepare_test AS SELECT 1 AS value WHERE 0" ) )
        {
            return false;
        }
        auto statement = prepare( database, "SELECT * FROM reprepare_test" );
        if( !statement )
        {
            return false;
        }
        if( !execute
        (
            change ? "DROP VIEW reprepare_test; CREATE VIEW reprepare_test AS SELECT 2 AS other WHERE 0"
                       : "DROP VIEW reprepare_test; CREATE VIEW reprepare_test AS SELECT 2 AS value WHERE 0"
        ) )
        {
            return false;
        }
        sql::StatementView view( statement.get() );
        const auto         result = read( view );
        if
        (
            sqlite3_stmt_status( statement.get(), SQLITE_STMTSTATUS_REPREPARE, 0 ) == 0 ||
            ( change ? result || result.error().code != sql::Code::columnShape ||
                           result.error().stage != sql::Stage::read
                     : !result || !*result )
        )
        {
            return false;
        }
    }
    return true;
}
}

static_assert( sql::describe( sql::Code::columnShape )->name == "column_shape" );

int main()
{
    sqlite3 *raw{};
    if( sqlite3_open( ":memory:", &raw ) != SQLITE_OK )
    {
        return EXIT_FAILURE;
    }
    Db database( raw, sqlite3_close );
    if
    (
        !checkEmptyReprepare
    (
        raw,
        []( sql::StatementView &view )
            {
                return sql::many< Number >( view ).transform
                (
                    []( const auto &rows )
                    {
                        return rows.empty();
                    }
                );
            }
    ) ||
        !checkEmptyReprepare
        (
            raw,
            []( sql::StatementView &view )
            {
                return sql::optional< Number >( view ).transform
                (
                    []( const auto &row )
                    {
                        return !row;
                    }
                );
            }
        )
    )
    {
        return EXIT_FAILURE;
    }
    std::optional< Item > selected;
    if( sqlite3_exec
    (
        raw,
        "CREATE TABLE reset_test(value INTEGER UNIQUE); INSERT INTO reset_test VALUES(1);",
        nullptr,
        nullptr,
        nullptr
    ) != SQLITE_OK )
    {
        return EXIT_FAILURE;
    }
    {
        auto               prepared = prepare( raw, "INSERT INTO reset_test VALUES(:value)" );
        sql::StatementView view( prepared.get() );
        if( !view.bindNamed( CheckedInput{ { 1 } } ) || view.step() )
        {
            return EXIT_FAILURE;
        }
        const auto reset = view.reset();
        if
        (
            reset                                    ||
            reset.error().code != sql::Code::native  ||
            reset.error().stage != sql::Stage::reset ||
            view.step()                              ||
            !view.bindNamed( CheckedInput{ { 2 } } ) ||
            !sql::execute( view )
        )
        {
            return EXIT_FAILURE;
        }
    }
    {
        auto               prepared = prepare( raw, "INSERT INTO reset_test VALUES(1)" );
        sql::StatementView view( prepared.get() );
        if
        (
            view.step()                                                                                         ||
            view.reset()                                                                                        ||
            sqlite3_exec( raw, "DELETE FROM reset_test WHERE value=1", nullptr, nullptr, nullptr ) != SQLITE_OK ||
            !sql::execute( view )
        )
        {
            return EXIT_FAILURE;
        }
    }
    {
        auto prepared = prepare
        (
            raw,
            "SELECT :flag AS flag, :text AS body, :payload AS payload, :number + (:number - :number) AS number"
        );
        sql::StatementView view( prepared.get() );
        const std::string  bytes( "a\0b", 3 );
        if( !view.bindNamed( Write{ bytes, 42, {}, true } ) )
        {
            return EXIT_FAILURE;
        }
        auto row = sql::one< Item >( view );
        if
        (
            !row              ||
            !row->flag        ||
            row->number != 42 ||
            !row->payload.empty()
        )
        {
            return EXIT_FAILURE;
        }
        selected = std::move( *row );
    }
    if( selected->data != std::string( "a\0b", 3 ) )
    {
        return EXIT_FAILURE;
    }
    {
        auto               statement = prepare( raw, "SELECT ?1 AS value" );
        sql::StatementView view( statement.get() );
        if( view.bindAll( std::numeric_limits< unsigned long long >::max() ) || view.step() )
        {
            return EXIT_FAILURE;
        }
        if( !view.bindAll( 42 ) )
        {
            return EXIT_FAILURE;
        }
        auto row = sql::one< Number >( view );
        if( !row || row->value != 42 )
        {
            return EXIT_FAILURE;
        }
    }
    for( const char *request : { "SELECT :other AS value", "SELECT :value + :other AS value", "SELECT 2 AS value" } )
    {
        auto               prepared = prepare( raw, request );
        sql::StatementView view( prepared.get() );
        const auto         bound = view.bindNamed( CheckedInput{ { 9 } } );
        if
        (
            bound                                           ||
            bound.error().code != sql::Code::parameterShape ||
            view.step()
        )
        {
            return EXIT_FAILURE;
        }
    }
    {
        auto               statement = prepare( raw, "SELECT '42' AS value" );
        sql::StatementView view( statement.get() );
        const auto         row = sql::one< Number >( view );
        if( row || row.error().code != sql::Code::storageType )
        {
            return EXIT_FAILURE;
        }
    }
    for( const char *request : { "SELECT ?3 AS value", "SELECT ?1 + :x AS value", "SELECT :other AS value" } )
    {
        auto               prepared = prepare( raw, request );
        sql::StatementView view( prepared.get() );
        if( view.bindAll( 1 ) || view.step() )
        {
            return EXIT_FAILURE;
        }
    }
    for( const char *request :
        { "SELECT 1 AS value, 2 AS value", "SELECT 1 AS not_value", "SELECT 1 AS value, 2 AS extra" } )
    {
        auto               prepared = prepare( raw, request );
        sql::StatementView view( prepared.get() );
        const auto         result = sql::one< Number >( view );
        if( result || result.error().code != sql::Code::columnShape )
        {
            return EXIT_FAILURE;
        }
    }
    {
        auto               prepared = prepare( raw, "SELECT 2 AS value" );
        sql::StatementView view( prepared.get() );
        const auto         invalid = sql::one< Boolean >( view );
        if( invalid || invalid.error().code != sql::Code::range )
        {
            return EXIT_FAILURE;
        }
    }
    {
        auto               prepared = prepare( raw, "SELECT 500 AS value" );
        sql::StatementView view( prepared.get() );
        const auto         invalid = sql::one< SmallNumber >( view );
        if( invalid || invalid.error().code != sql::Code::range )
        {
            return EXIT_FAILURE;
        }
    }
    {
        auto               prepared = prepare( raw, "SELECT NULL AS value" );
        sql::StatementView view( prepared.get() );
        const auto         invalid = sql::one< Number >( view );
        if( invalid || invalid.error().code != sql::Code::storageType )
        {
            return EXIT_FAILURE;
        }
    }
    {
        auto               prepared = prepare( raw, "SELECT :value AS value" );
        sql::StatementView view( prepared.get() );
        const auto         rejected = view.bindNamed( CheckedInput{ { -1 } } );
        if
        (
            rejected                          ||
            rejected.error().field != "value" ||
            view.step()
        )
        {
            return EXIT_FAILURE;
        }
        if( !view.bindNamed( CheckedInput{ { 9 } } ) )
        {
            return EXIT_FAILURE;
        }
        const auto result = sql::one< CheckedOutput >( view );
        if( !result || result->value.value != 9 )
        {
            return EXIT_FAILURE;
        }
    }
    {
        auto               prepared = prepare( raw, "SELECT -1 AS value" );
        sql::StatementView view( prepared.get() );
        const auto         result = sql::one< CheckedOutput >( view );
        if
        (
            result                                       ||
            result.error().code != sql::Code::conversion ||
            result.error().field != "value"
        )
        {
            return EXIT_FAILURE;
        }
    }
    {
        auto               prepared = prepare( raw, "SELECT 1 AS value UNION ALL SELECT 2 AS value" );
        sql::StatementView view( prepared.get() );
        const auto         wrong = sql::optional< Number >( view );
        if( wrong || wrong.error().code != sql::Code::cardinality )
        {
            return EXIT_FAILURE;
        }
        if( !view.reset() )
        {
            return EXIT_FAILURE;
        }
        const auto rows = sql::many< Number >( view );
        if
        (
            !rows                   ||
            rows->size() != 2       ||
            ( *rows )[0].value != 1 ||
            ( *rows )[1].value != 2
        )
        {
            return EXIT_FAILURE;
        }
    }
    {
        auto prepared = prepare( raw, "SELECT :flag AS flag, :text AS body, :payload AS payload, :number AS number" );
        sql::StatementView view( prepared.get() );
        if( !view.bindNamed( Write{ "", std::nullopt, { std::byte( 123 ) }, false } ) )
        {
            return EXIT_FAILURE;
        }
        const auto row = sql::one< Item >( view );
        if
        (
            !row               ||
            row->flag          ||
            row->number        ||
            !row->data.empty() ||
            row->payload != sql::Bytes{ std::byte( 123 ) }
        )
        {
            return EXIT_FAILURE;
        }
    }
    return EXIT_SUCCESS;
}
