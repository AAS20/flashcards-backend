#include <meta>
#include <type_traits>

struct Request
{
    int field;
};

template< typename T >
struct Handler
{
};

[[= Handler< Request >{}]]
int value( const Request &request ) pre( request.field > 0 ) post( result : result > 0 )
{
    static constexpr auto members = std::define_static_array
    (
        std::meta::nonstatic_data_members_of( ^^Request, std::meta::access_context::unprivileged() )
    );
    template for( constexpr auto member : members )
    {
        using Type = [:std::meta::type_of( member ):];
        static_assert( std::is_integral_v< Type > );
        contract_assert( request.[:member:] > 0 );
        return request.[:member:];
    }
    return 0;
}

int main()
{
    return value( { 1 } ) - 1;
}
