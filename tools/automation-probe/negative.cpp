#include <meta>
import flashcards.automation.probe;

using namespace automationProbe;
using namespace std::meta;

#if CASE == 0
consteval bool publicHidden()
{
    for( auto field : nonstatic_data_members_of( ^^Record, access_context::unprivileged() ) )
    {
        if( has_identifier( field ) && identifier_of( field ) == "hidden" )
        {
            return true;
        }
    }
    return false;
}
static_assert( publicHidden(), "probe: requested field is not publicly accessible" );
#else
static_assert
(
    type_of( parameters_of( ^^checked ).front() ) == ^^int,
    "probe: exact parameter type must be preserved"
);
#endif
int main()
{
}
