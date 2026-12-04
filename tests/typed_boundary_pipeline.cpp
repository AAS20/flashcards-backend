#include <cstdlib>
#include <expected>
#include <meta>
#include <string>
#include <utility>
#include <vector>
#include <json/json.h>

import errors;
import injection;
import mapping;
import serialization;
import validation;

enum class Stage
{
    decode,
    map,
    validate
};

struct BoundaryError
{
    Stage       stage;
    std::string path;
    bool        operator==( const BoundaryError & ) const = default;
};

struct Projection
{
};

template<>
struct errors::Converter< json::Error, BoundaryError, Projection >
{
    static BoundaryError apply( json::Error &&error )
    {
        return { Stage::decode, std::move( error.front().path ) };
    }
};

template<>
struct errors::Converter< mapping::Issues, BoundaryError, Projection >
{
    static BoundaryError apply( mapping::Issues &&error )
    {
        return { Stage::map, std::move( error.issues.front().path ) };
    }
};

template<>
struct errors::Converter< validation::Errors, BoundaryError, Projection >
{
    static BoundaryError apply( validation::Errors &&error )
    {
        return { Stage::validate, std::move( error.front().path ) };
    }
};

struct[[= json::Deserializable{}]]
Input
{
    [[= json::Required{}]]
    std::string name;
    [[= json::Required{}]]
    int         count;
};

struct Nonnegative
{
    static std::expected< int, mapping::Code > apply( const int &count )
    {
        if( count < 0 )
        {
            return std::unexpected( mapping::Code::outOfRange );
        }
        return count;
    }
};

struct[[= mapping::Mappable{}]]
Command
{
    [[= validation::NotBlank{}]]
    std::string      name;
    [[= mapping::Converter< Nonnegative >{}]]
    int count;
};

struct Sink
{
    unsigned calls{};
};
struct Missing
{
};
struct Context
{
    Sink &sink;
};
struct Access
{
    static Sink &get( Context &context )
    {
        return context.sink;
    }
};
using Bindings = injection::Resolver< Context, injection::Bindings< injection::Accessor< Sink, Access > > >;
static_assert( Bindings::available< Sink & > && !Bindings::available< Missing & > );

std::expected< int, BoundaryError > pipeline
(
    const Json::Value &body,
    Context           &context
)
{
    auto input = json::deserialize< Input >( body );
    if( !input )
    {
        return std::unexpected( errors::convert< BoundaryError, Projection >( std::move( input ).error() ) );
    }
    auto command = mapping::map< Command >( *input );
    if( !command )
    {
        return std::unexpected( errors::convert< BoundaryError, Projection >( std::move( command ).error() ) );
    }
    auto checked = validation::validate( *command );
    if( !checked )
    {
        return std::unexpected( errors::convert< BoundaryError, Projection >( std::move( checked ).error() ) );
    }
    ++Bindings::get< Sink & >( context ).calls;
    return command->count;
}

int main()
{
    Sink        sink;
    Context     context{ sink };
    Json::Value payload( Json::objectValue );
    payload["name"] = "Valid name";
    if( pipeline( payload, context ) != std::unexpected( BoundaryError{ Stage::decode, "count" } ) )
    {
        return EXIT_FAILURE;
    }
    payload["count"] = -1;
    if( pipeline( payload, context ) != std::unexpected( BoundaryError{ Stage::map, "count" } ) )
    {
        return EXIT_FAILURE;
    }
    payload["count"] = 7;
    payload["name"]  = " ";
    if( pipeline( payload, context ) != std::unexpected( BoundaryError{ Stage::validate, "name" } ) || sink.calls != 0 )
    {
        return EXIT_FAILURE;
    }
    payload["name"] = "Valid name";
    return pipeline( payload, context ) == 7 && sink.calls == 1 ? EXIT_SUCCESS : EXIT_FAILURE;
}
