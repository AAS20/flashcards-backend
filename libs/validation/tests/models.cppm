module;
#include <expected>
#include <optional>
#include <string>
#include <vector>

export module validation_test.models;
import validation;

export namespace test_validation
{

struct CrossField
{
    static std::expected< void, std::string > apply( const auto &value )
    {
        if( value.minimum > value.maximum )
        {
            return std::unexpected( "Reversed bounds" );
        }
        return {};
    }
};

struct Entry
{
    [[
        = validation::NotBlank{},
        = validation::MaxLength{ 2 }
    ]]
    std::string name;
};
struct[[= validation::Custom< CrossField >{}]]
Input
{
    [[
        = validation::Min{ 1 },
        = validation::Positive{}
    ]]
    int                      minimum;
    [[
        = validation::Max{ 10 },
        = validation::NonNegative{}
    ]]
    int                  maximum;
    [[= validation::Range{ 1, 10 }]]
    double                                         value;
    [[
        = validation::MinLength{ 2 },
        = validation::NotEmpty{}
    ]]
    std::vector< int > IDs;
    [[= validation::Nested{}]]
    std::vector< Entry >                                 entries;
};
struct Optional
{
    [[= validation::NotEmpty{}]]
    std::optional< int > value;
};

} // namespace test_validation
