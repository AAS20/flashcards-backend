#include <meta>

import std;

struct Annotation
{
    int number;
};
[[= Annotation{ 7 }]]
int value( int input ) pre( input > 0 )
{
    return input;
}
static_assert( std::meta::extract< Annotation >( std::meta::annotations_of( ^^value ).front() ).number == 7 );

int main()
{
    const std::vector values{ value( 1 ) };
    return values.front() - 1;
}
