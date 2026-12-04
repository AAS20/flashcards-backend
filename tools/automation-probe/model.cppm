module;
#include <cstddef>
#include <string_view>

export module flashcards.automation.probe;

export namespace automationProbe
{

template< std::size_t N >
struct FixedString
{
    char value[N]{};

    constexpr FixedString( const char ( &input )[N] )
    {
        for( std::size_t i = 0; i < N; ++i )
        {
            value[i] = input[i];
        }
    }

    constexpr operator std::string_view() const
    {
        return { value, N - 1 };
    }
};

template< FixedString Name >
struct Policy
{
    static constexpr auto name = Name;
};

struct Marker
{
    int id;
};

struct[[= Marker{ 1 }]]
Record
{
    int        publicValue;
    const int &reference;

private:
    int hidden = 0;
};

using Alias = Record;

enum class State
{
    ready[[= Marker{ 2 }]]
};

int checked( [[= Marker{ 3 }]]
const int &value ) pre( value > 0 )
{
    return value;
}

inline int overloaded( int value )
{
    return value + 1;
}

inline int overloaded( double value )
{
    return static_cast< int >( value ) + 2;
}

template< typename T >
T twice( T value )
{
    return value + value;
}

template< typename Request = void >
struct Handler
{
    int handle( int value ) const
    {
        return value;
    }
};

} // namespace automationProbe
