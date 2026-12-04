module;
#include <json/json.h>

#include <memory>
#include <meta>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

export module flashcards.tools.openapi;
import flashcards.presentation.dto;
import flashcards.presentation.descriptor_registry;
import http.descriptors;
import openapi;
import serialization;

namespace
{

using namespace std::meta;
using Registry  = flashcards::http_plans::Registry;
using Text      = http::Text;
using Direction = json::Direction;

template< typename Annotation >
consteval Annotation optionalMetadata( info entity )
{
    const auto values = annotations_of_with_type( entity, ^^Annotation );
    if( values.size() > 1 )
    {
        throw "openapi: duplicate documentation annotation";
    }
    return values.empty() ? Annotation{} : extract< Annotation >( values.front() );
}

template< info Type, Direction Mode >
Json::Value schemaOf( openapi::Catalog &catalog )
{
    using T = [:Type:];
    if constexpr( has_template_arguments( Type ) && template_of( Type ) == ^^std::vector )
    {
        constexpr auto argument = dealias( template_arguments_of( Type ).front() );
        Json::Value    array( Json::objectValue );
        array["type"]  = "array";
        array["items"] = schemaOf< argument, Mode >( catalog );
        return array;
    }
    else
    {
        constexpr auto marked = annotations_of_with_type( Type, ^^http::SchemaName ).size();
        if constexpr( marked != 0 )
        {
            static_assert( marked == 1, "openapi: duplicate schema name annotation" );
            static constexpr auto tag =
                extract< http::SchemaName >( annotations_of_with_type( Type, ^^http::SchemaName ).front() );
            const auto name = std::string( tag.value.view() );
            if( auto status = catalog.use< T, Mode >( name, flashcards::wire::SchemaHints{ Mode } ); !status )
            {
                throw std::runtime_error( "Cannot register schema: " + status.error().detail );
            }
            return openapi::reference( "#/components/schemas/" + name );
        }
        else
        {
            auto schema = json::schema_of< T, Mode >( flashcards::wire::SchemaHints{ Mode } );
            if( !schema )
            {
                throw std::runtime_error( "Cannot generate inline schema" );
            }
            return std::move( *schema );
        }
    }
}

Json::Value example( std::string_view encoded )
{
    Json::CharReaderBuilder builder;
    Json::CharReaderBuilder::strictMode( &builder.settings_ );
    auto        reader = std::unique_ptr< Json::CharReader >( builder.newCharReader() );
    Json::Value value;
    if( !reader->parse( encoded.data(), encoded.data() + encoded.size(), &value, nullptr ) )
    {
        throw std::runtime_error( "Invalid JSON example annotation" );
    }
    return value;
}

std::string_view errorRef( unsigned status )
{
    switch( status )
    {
    case 400:
        return "InvalidInput";
    case 404:
        return "NotFound";
    case 413:
        return "PayloadTooLarge";
    case 415:
        return "UnsupportedMediaType";
    case 500:
        return "InternalError";
    case 503:
        return "Unavailable";
    default:
        return {};
    }
}

template< info Entity, std::size_t Position >
Json::Value response
(
    const Json::Value &components,
    openapi::Catalog  &catalog
)
{
    static constexpr auto responses     = std::define_static_array( Registry::template describe< Entity >().responses );
    constexpr auto        item          = responses[Position];
    constexpr auto        status        = item.status;
    constexpr auto        successful    = item.successful;
    constexpr bool        hasPayload    = item.payload != ^^void;
    static constexpr auto documentation = optionalMetadata< http::ResponseDoc< status > >( Entity );
    Json::Value           content( Json::objectValue );
    if constexpr( item.payload != ^^void )
    {
        content["application/json"]["schema"] = schemaOf< item.payload, Direction::output >( catalog );
        if( !documentation.exampleJson.view().empty() )
        {
            content["application/json"]["example"] = example( documentation.exampleJson.view() );
        }
    }
    auto reference = documentation.reference.view();
    if
    (
        !successful       &&
        reference.empty() &&
        documentation.description.view().empty()
    )
    {
        reference = errorRef( status );
    }
    if( !reference.empty() )
    {
        const auto  key   = std::string( reference );
        const auto &named = components["responses"][key];
        if
        (
            !named.isObject() ||
            ( hasPayload ? named["content"]["application/json"]["schema"] != content["application/json"]["schema"]
                         : named.isMember( "content" ) )
        )
        {
            throw std::runtime_error( "Shared response schema no longer matches controller payload: " + key );
        }
        return openapi::reference( "#/components/responses/" + std::string( reference ) );
    }
    if( documentation.description.view().empty() )
    {
        throw std::runtime_error( "Missing response description" );
    }
    Json::Value json( Json::objectValue );
    json["description"] = std::string( documentation.description.view() );
    if constexpr( item.payload != ^^void )
    {
        json["content"] = std::move( content );
    }
    return json;
}

template< info Entity, std::size_t Position >
void parameter
(
    const Json::Value &components,
    Json::Value       &path,
    Json::Value       &operation,
    openapi::Catalog  &catalog
)
{
    static constexpr auto slots      = std::define_static_array( Registry::template describe< Entity >().slots );
    static constexpr auto parameters = std::define_static_array( parameters_of( Entity ) );
    constexpr auto        slot       = slots[Position];
    static constexpr auto kind       = slot.source;
    static constexpr auto name       = slot.name;
    constexpr auto        type       = dealias( remove_cvref( slot.type ) );
    if constexpr( kind == http::Source::inject )
    {
        return;
    }
    else if constexpr( kind == http::Source::path )
    {
        static_assert( name.view() == "id" );
        if( !path.isMember( "parameters" ) )
        {
            path["parameters"] = Json::Value( Json::arrayValue );
            path["parameters"].append( openapi::reference( "#/components/parameters/Id" ) );
        }
    }
    else if constexpr( kind == http::Source::body )
    {
        const auto            shape = schemaOf< type, Direction::input >( catalog );
        static constexpr auto docs  = optionalMetadata< http::BodyDoc >( Entity );
        if( !docs.reference.view().empty() )
        {
            const auto  key   = std::string( docs.reference.view() );
            const auto &named = components["requestBodies"][key];
            if
            (
                !named.isObject()           ||
                !named["required"].asBool() ||
                named["content"]["application/json"]["schema"] != shape
            )
            {
                throw std::runtime_error( "Shared body schema no longer matches controller input: " + key );
            }
            operation["requestBody"] =
                openapi::reference( "#/components/requestBodies/" + std::string( docs.reference.view() ) );
        }
        else
        {
            auto &body       = operation["requestBody"];
            body["required"] = true;
            auto &json       = body["content"]["application/json"];
            json["schema"]   = shape;
            if( !docs.exampleJson.view().empty() )
            {
                json["example"] = example( docs.exampleJson.view() );
            }
        }
    }
    else
    {
        Json::Value entry( Json::objectValue );
        entry["name"] = std::string( name.view() );
        entry["in"]   = kind == http::Source::query ? "query" : ( kind == http::Source::header ? "header" : "cookie" );
        constexpr auto required           = !( slot.optional || slot.hasDefault );
        entry["required"]                 = required;
        static constexpr auto description = optionalMetadata< http::Description >( parameters[Position] ).value;
        if( !description.view().empty() )
        {
            entry["description"] = std::string( description.view() );
        }
        constexpr auto value = slot.optional ? dealias( template_arguments_of( type ).front() ) : type;
        entry["schema"]      = schemaOf< value, Direction::input >( catalog );
        static constexpr auto choices =
            std::define_static_array( annotations_of_with_type( parameters[Position], ^^http::Choice ) );
        template for( constexpr auto choice : choices )
        {
            static constexpr auto extracted = extract< http::Choice >( choice ).value;
            entry["schema"]["enum"].append( std::string( extracted.view() ) );
        }
        if constexpr( slot.hasDefault )
        {
            using Value        = [:value:];
            const auto element = json::serialize( std::meta::extract< Value >( slot.defaultValue ) );
            if( !element )
            {
                throw std::runtime_error( "Cannot serialize parameter default" );
            }
            entry["schema"]["default"] = *element;
        }
        operation["parameters"].append( std::move( entry ) );
    }
}

template< info Entity, std::size_t Position >
consteval unsigned responseStatus()
{
    return Registry::template describe< Entity >().responses[Position].status;
}

template< std::size_t Index >
void emit
(
    Json::Value      &document,
    openapi::Catalog &catalog
)
{
    static constexpr auto entity     = Registry::orderedEntities[Index];
    const auto           &record     = flashcards::http_plans::operations[Index];
    const auto           &components = std::as_const( document )["components"];
    auto                 &path       = document["paths"][std::string( record.route.path.view() )];
    auto                 &operation  = path[std::string( http::methodName( record.route.method ) )];
    operation["operationId"]         = std::string( record.id.view() );
    operation["summary"]             = std::string( record.summary.view() );
    operation["tags"].append( std::string( record.tag.view() ) );
    if( !record.description.view().empty() )
    {
        operation["description"] = std::string( record.description.view() );
    }
    constexpr auto slotCount     = Registry::template describe< entity >().slots.size();
    constexpr auto responseCount = Registry::template describe< entity >().responses.size();
    [&]< std::size_t... Position >( std::index_sequence< Position... > )
    {
        ( parameter< entity, Position >( components, path, operation, catalog ), ... );
    }( std::make_index_sequence< slotCount >{} );
    [&]< std::size_t... Position >( std::index_sequence< Position... > )
    {
        ( ( operation["responses"][std::to_string( responseStatus< entity, Position >() )] =
                  response< entity, Position >( components, catalog ) ),
            ... );
    }( std::make_index_sequence< responseCount >{} );
}

} // namespace

export namespace flashcards::documentation
{
void populate( Json::Value &document )
{
    if( document.isMember( "paths" ) )
    {
        throw std::runtime_error( "Document metadata must not contain a second route inventory" );
    }
    auto            &schemas = document["components"]["schemas"];
    openapi::Catalog catalog( schemas );
    [&]< std::size_t... Index >( std::index_sequence< Index... > )
    {
        ( emit< Index >( document, catalog ), ... );
    }( std::make_index_sequence< Registry::size >{} );
    schemas["PositiveInteger"]           = schemas["Deck"]["properties"]["id"];
    schemas["Timestamp"]                 = schemas["Deck"]["properties"]["created_at"];
    schemas["Timestamp"]["description"]  = "ISO 8601, UTC, формируется сервером";
    schemas["RequestId"]                 = schemas["ReviewInput"]["properties"]["request_id"];
    schemas["RequestId"]["description"]  = "UUID действия. Сервер приводит шестнадцатеричные буквы к нижнему регистру.";
    schemas["Statistics"]["description"] = "total = new_count + remembered_count + forgotten_count.";
    if( auto resolved = openapi::validateReferences( document ); !resolved )
    {
        throw std::runtime_error( "Unresolved component: " + resolved.error().detail );
    }
}
}
