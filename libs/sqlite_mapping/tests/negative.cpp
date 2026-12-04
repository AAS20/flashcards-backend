#include <sqlite3.h>
#include <expected>
#include <meta>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

import sqlite_mapping;

#if CASE == 0
struct Target
{
    int value;
};
#elif CASE == 1
struct[[= sql::Row{}]]
Target
{
    std::string_view value;
};
#elif CASE == 2
struct[[= sql::Row{}]]
Target
{
    [[= sql::Column{ "x" }]]
    int one;
    [[= sql::Column{ "x" }]]
    int two;
};
#elif CASE == 3
struct[[= sql::Row{}]]
Target
{
    [[
        = sql::Ignore{},
        = sql::Field{}
    ]]
    int value;
};
#elif CASE == 4
struct Conversion
{
    using storage_type = int;
    static unsigned read( int )
    {
        return 1;
    }
};
struct[[= sql::Row{}]]
Target
{
    [[= sql::Converter< Conversion >{}]]
    int value;
};
#elif CASE == 5
struct[[= sql::Parameters{}]]
Target
{
    const char *value;
};
#endif

int main()
{
    sql::StatementView view( nullptr );
#if CASE == 5
    (void)view.bindNamed( Target{} );
#else
    (void)sql::one< Target >( view );
#endif
}
