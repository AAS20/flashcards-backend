#include <json/json.h>

#include <expected>
#include <meta>
#include <optional>
#include <vector>
#include <string>

import cqrs;
import errors;
import serialization;
import validation;

namespace example
{

struct[[
    = json::Serializable{},
    = json::Deserializable{}
]]
Query
{
    using result_type = std::expected< std::string, bool >;
    [[
        = json::Required{},
        = validation::NotBlank{}
    ]]
    std::string value;
};

enum class[[= errors::ErrorDomain{ "consumer" }]]
ExampleCode
{
    absent[[
        = errors::Name{ "absent" },
        = errors::Category::notFound
    ]] = 5
};

static_assert( errors::descriptor( ExampleCode::absent )->name == "absent" );

struct Context
{
};

[[= cqrs::Handler< Query >{}]]
Query::result_type execute( const Query &query )
{
    return query.value;
}

}

int main()
{
    using namespace example;
    Context                                                      context;
    cqrs::Mediator< cqrs::Catalog< Query >, Context, ^^example > mediator( context );
    const Query                                                  original{ "value" };
    const auto                                                   wire = json::serialize( original );
    if( !wire || ( *wire )["value"].asString() != "value" )
    {
        return 1;
    }
    auto decoded = json::deserialize< Query >( *wire );
    if
    (
        !decoded                          ||
        !validation::validate( *decoded ) ||
        mediator.send( *decoded ) != "value"
    )
    {
        return 2;
    }
    decoded->value = " ";
    return validation::validate( *decoded ) ? 3 : 0;
}
