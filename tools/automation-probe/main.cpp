#include <meta>
#include <string_view>
#include <type_traits>

import flashcards.automation.probe;

namespace
{
using namespace std::meta;
using namespace automationProbe;

template< info Entity >
consteval int marker()
{
    return extract< Marker >( annotations_of_with_type( Entity, ^^Marker ).front() ).id;
}

constexpr auto parameters = std::define_static_array( parameters_of( ^^checked ) );
constexpr auto fields =
    std::define_static_array( nonstatic_data_members_of( ^^Record, access_context::unprivileged() ) );
constexpr auto twiceInt = substitute
(
    ^^twice,
    {
        ^^int }
);

static_assert( dealias( ^^Alias ) == ^^Record );
static_assert( marker< ^^Record >() == 1 );
static_assert( marker< ^^State::ready >() == 2 );
static_assert( marker< parameters.front() >() == 3 );
static_assert( type_of( parameters.front() ) == ^^const int & );
static_assert( fields.size() == 2 );
static_assert( identifier_of( fields[0] ) == "publicValue" );
static_assert( identifier_of( fields[1] ) == "reference" );
static_assert( type_of( fields[1] ) == ^^const int & );
static_assert( std::is_same_v< decltype( Handler{} ), Handler< void > > );
static_assert( is_function( ^^Handler<>::handle ) );
static_assert( std::string_view( Policy< "read" >::name ) == "read" );
}

int main()
{
    auto overload = static_cast< int ( * )( int ) >( &automationProbe::overloaded );
    return overload( 2 ) == 3 && [:twiceInt:]( 3 ) == 6 && automationProbe::checked( 1 ) == 1 ? 0 : 1;
}
