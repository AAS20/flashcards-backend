#include <cstdlib>
#include <contracts>

namespace
{

int checked( int value ) pre( value > 0 ) post( result : result > 0 )
{
    contract_assert( value != 3 );
    return value == 2 ? 0 : value;
}

} // namespace

int main
(
    int  argc,
    char **argv
)
{
    if( argc != 2 )
    {
        return 2;
    }
    return checked( std::atoi( argv[1] ) ) == 1 ? 0 : 3;
}
