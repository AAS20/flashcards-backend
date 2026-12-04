#include <meta>
#include <vector>

import http.descriptors;

enum class Fault
{
    bad,
#if CASE == 3
    other = bad
#else
    other
#endif
};
enum class Foreign
{
    other
};

#if CASE == 0
using Actual = http::ErrorMap< Fault, http::ErrorBinding{ Fault::bad, 400 } >;
#elif CASE == 1
using Actual = http::ErrorMap< Fault, http::ErrorBinding{ Fault::bad, 400 }, http::ErrorBinding{ Fault::bad, 404 } >;
#elif CASE == 2
using Actual = http::ErrorMap< Fault, http::ErrorBinding{ Fault::bad, 299 }, http::ErrorBinding{ Fault::other, 404 } >;
#elif CASE == 3
using Actual = http::ErrorMap< Fault, http::ErrorBinding{ Fault::bad, 400 }, http::ErrorBinding{ Fault::other, 404 } >;
#elif CASE == 4
using Actual = http::
    ErrorMap< Fault, http::ErrorBinding{ Fault::bad, 400, "fixed", true }, http::ErrorBinding{ Fault::other, 404 } >;
#elif CASE == 5
using Actual =
    http::ErrorMap< Fault, http::ErrorBinding{ Foreign::other, 400 }, http::ErrorBinding{ Fault::other, 404 } >;
#endif
static_assert( sizeof( Actual ) > 0 );

int main()
{
}
