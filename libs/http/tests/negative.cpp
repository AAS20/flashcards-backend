#include <expected>
#include <meta>
#include <optional>
#include <string>
#include <vector>

import http.descriptors;

namespace cases
{
using http::Method;
struct Context
{
};

#if CASE == 20
struct[[
    = http::Route{ Method::get, "/x" },
    = http::OperationId{ "work" }
]]
NotFunction
{
};
#else
struct NoAdapter
{
};
#if CASE == 0
[[= http::Route{ Method::get, "x" }]]
#elif CASE == 1
[[= http::Route{ Method::get, "/{id}/{id}" }]]
#elif CASE == 10 || CASE == 11 || CASE == 4 || CASE == 19 || CASE == 21
[[= http::Route{ Method::get, "/x/{id}" }]]
#elif CASE == 18
[[= http::Route{ Method::get, "/%78" }]]
#elif CASE == 6
[[= http::Route{ Method::post, "/x" }]]
#else
[[= http::Route{ Method::get, "/x" }]]
#endif
    [[= http::OperationId{ "work" }]]
#if CASE == 12
    [[= http::Success< 204, int >{}]]
#elif CASE == 13
    [[= http::Success< 200, std::string >{}]]
#else
    [[= http::Success< 200, int >{}]]
#endif
#if CASE == 22
    [[= http::ResponseAdapter< NoAdapter >{}]]
#elif CASE == 23
    [[= http::Route{ Method::post, "/x" }]]
#endif
#if CASE == 15
    int
#else
    std::expected< int, bool >
#endif
        first
        (
#if CASE == 2
            [[= http::Query{ "q" }]]
            int,
            [[= http::Query{ "q" }]]
            int
#elif CASE == 3
            int
#elif CASE == 4
        [[= http::Path{ "id" }]]
        std::optional< int >
#elif CASE == 5
        [[= http::Body{}]]
        const int &
#elif CASE == 6
        [[= http::Body{}]]
        const int &,
            [[= http::Body{}]]
        const int &
#elif CASE == 7
        [[
            = http::Query{ "id" },
            = http::Header{ "id" }
        ]]
        int
#elif CASE == 10 || CASE == 11 || CASE == 21
        [[= http::Path{ "id" }]]
        int
#elif CASE == 14
        [[= http::Inject{}]]
        Context
#elif CASE == 16
        [[= http::Header{ "X-Id" }]]
        int,
            [[= http::Header{ "x-id" }]]
        int
#elif CASE == 17
        [[
            = http::Query{ "id" },
            = http::Default< 1U >{}
        ]]
        int
#elif CASE == 19
        [[= http::Path{ "other" }]]
        int
#endif
        )
{
    return 0;
}
#endif

#if ( CASE >= 8 && CASE <= 11 ) || CASE == 21
#if CASE == 10
[[= http::Route{ Method::put, "/x/{another}" }]]
#elif CASE == 11
[[= http::Route{ Method::put, "/x/static" }]]
#elif CASE == 21
[[= http::Route{ Method::put, "/x/{id}" }]]
#elif CASE == 9
[[= http::Route{ Method::get, "/y" }]]
#else
[[= http::Route{ Method::get, "/x" }]]
#endif
#if CASE == 9
    [[= http::OperationId{ "work" }]]
#else
    [[= http::OperationId{ "other" }]]
#endif
    [[= http::Success< 200, int >{}]]
    std::expected< int, bool > second
    (
#if CASE == 10
            [[= http::Path{ "another" }]]
            int
#elif CASE == 21
            [[= http::Path{ "id" }]]
            std::string
#endif
        )
{
    return 0;
}
#endif
}

static_assert( sizeof( http::Registry< ^^cases > ) > 0 );

int main()
{
}
