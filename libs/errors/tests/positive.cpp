#include <meta>
#include <optional>
#include <vector>
#include <memory>
#include <string>

import errors;
import errors.models;

namespace
{
struct Input
{
};
struct Output
{
};
struct Source
{
    std::unique_ptr< std::string > text;
};
struct Target
{
    std::unique_ptr< std::string > text;
};
}

template<>
struct errors::Converter< Source, Target, Input >
{
    static Target apply( Source &&value )
    {
        return { std::move( value.text ) };
    }
};

using errorFixtures::Code;
static_assert( errors::descriptor( Code::underlyingNameCanChange )->name == "invalid_input" );
static_assert( errors::descriptor( Code::missing )->domain == "fixtures" );
static_assert( errors::descriptor( Code::missing )->messageKey.value_or( "" ) == "not_present" );
static_assert( errors::descriptor( Code::missing )->severity == errors::Severity::warning );
static_assert( !errors::descriptor( static_cast< Code >( 0 ) ) );
static_assert( errors::ConvertibleAt< Target, Input, Source > );
static_assert( !errors::ConvertibleAt< Target, Output, Source > );
static_assert( !errors::ConvertibleAt< Target, Input, Source & > );

int main()
{
    errors::Result< void, Target >                   success;
    errors::Result< std::unique_ptr< int >, Target > owned = std::make_unique< int >( 42 );
    Source                                           source{ std::make_unique< std::string >( "owned" ) };
    auto                                             target = errors::convert< Target, Input >( std::move( source ) );
    const auto                                       survivesSource = []()
    {
        Source temporary{ std::make_unique< std::string >( 600, 'x' ) };
        return errors::convert< Target, Input >( std::move( temporary ) );
    }();
    if( !survivesSource.text || *survivesSource.text != std::string( 600, 'x' ) )
    {
        return 1;
    }
    return success && owned && **owned == 42 && !source.text && *target.text == "owned" ? 0 : 1;
}
