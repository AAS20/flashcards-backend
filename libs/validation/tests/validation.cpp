#include <cstdlib>
#include <cstdio>
#include <source_location>
#include <expected>
#include <string>
#include <vector>

import validation;
import validation_test.models;

namespace test_validation
{

void check
(
    bool value,
    std::source_location location = std::source_location::current()
)
{
    if( !value )
    {
        std::fprintf
        (
            stderr,
            "Validation check failed at line %u\n",
            location.line()
        );
        std::abort();
    }
}

} // namespace test_validation

int main()
{
    using namespace test_validation;
    const Input valid{ 1, 10, 4.5, { 1, 2 }, { { "🌿я" } } };
    check( validation::validate( valid ).has_value() );
    const Input invalid{ 11, -1, 0.5, {}, { { "\u00a0" }, { "🌿яя" } } };
    const auto  result = validation::validate( invalid );
    check( !result && result.error().size() == 7 );
    check( result.error().at( 4 ).path == "entries[0].name" );
    check( result.error().at( 6 ).message == "Reversed bounds" );
    check( validation::validate( invalid, { .fail_fast = true } ).error().size() == 1 );
    check( !validation::inspect_text( "\xC0\xAF" ) );
    const Input bounds{ 0, 11, 10, { 1, 2 }, {} };
    const auto  numbers = validation::validate( bounds );
    check( !numbers && numbers.error().size() == 3 );
    check( numbers.error()[0].code == "min" && numbers.error()[1].code == "positive" );
    check( numbers.error()[2].code == "max" );
    const Optional absent{};
    check( !validation::validate( absent ) );
}
