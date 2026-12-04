#include <meta>
#include <vector>

import reflection;
import reflection.models;

using namespace reflectionModels;

struct FieldShapes
{
    unsigned namedBits : 2;
    unsigned : 0;
    int                 &alias;
    static constexpr int shared = 7;

private:
    int hidden = 0;
};

int unnamedParameter( const int &, double );
static_assert( reflection::publicFields< FieldShapes >().size() == 2 );
static_assert( std::meta::is_bit_field( reflection::findField< FieldShapes >( "namedBits" ) ) );
static_assert( std::meta::type_of( reflection::findField< FieldShapes >( "alias" ) ) == ^^int & );
static_assert( reflection::findField< FieldShapes >( "hidden" ) == std::meta::info{} );
static_assert( reflection::findField< FieldShapes >( "shared" ) == std::meta::info{} );
static_assert( !std::meta::has_identifier( reflection::parameters( ^^unnamedParameter )[0].declaration ) );
static_assert( reflection::parameters ( ^^unnamedParameter )[1].position == 1 );

consteval bool verify()
{
    using namespace std::meta;
    if( reflection::canonicalType( ^^Alias ) != ^^Record || reflection::unqualifiedType( ^^const int & ) != ^^int )
    {
        throw "type checks";
    }
    const auto annotation = reflection::uniqueAnnotation< Mark >( ^^Alias );
    if
    (
        extract< Mark >( annotation ).order != 1                               ||
        reflection::templateAnnotationFamily( ^^Record, ^^Family ).size() != 1 ||
        reflection::publicFields< Record >().size() != 1                       ||
        reflection::findField< Record >( "hidden" ) != info{}                  ||
        reflection::findField< Record >( "publicValue" ) == info{}
    )
    {
        throw "field and annotation checks";
    }
    const auto matches = reflection::discover
    (
        { ^^reflectionModels, ^^nested },
        []( info entity ) consteval
        {
            return reflection::hasAnnotation< Mark >( entity );
        }
    );
    if( matches.size() != 3 )
    {
        throw "wrong discovery size";
    }
    std::vector< info > functions;
    bool                record = false;
    for( const auto entity : matches )
    {
        if( entity == ^^Record )
        {
            record = true;
        }
        else if( is_function( entity ) )
        {
            functions.push_back( entity );
        }
    }
    if
    (
        !record                      ||
        functions.size() != 2        ||
        functions[0] == functions[1] ||
        reflection::qualifiedKey( functions[0] ) == reflection::qualifiedKey( functions[1] )
    )
    {
        throw "wrong discovery identities";
    }
    const auto first  = reflection::parameters( functions[0] ).front();
    const auto second = reflection::parameters( functions[1] ).front();
    return first.position == 0 && second.position == 0 &&
           ( first.exactType == ^^const int & || second.exactType == ^^const int & );
}

static_assert( verify() );

int main()
{
}
