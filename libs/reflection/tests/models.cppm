export module reflection.models;

export namespace reflectionModels
{
struct Mark
{
    int order;
};

template< typename T >
struct Family
{
};

struct[[
    = Mark{ 1 },
    = Family< int >{}
]]
Record
{
    int publicValue;

private:
    int hidden = 0;
};

using Alias = Record;

namespace nested
{
[[= Mark{ 2 }]]
inline int function( const int &value )
{
    return value;
}

[[= Mark{ 3 }]]
inline int function( double value )
{
    return static_cast< int >( value );
}
} // namespace nested
} // namespace reflectionModels
