#include <json/json.h>
#include <fstream>
#include <meta>
#include <sstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

import flashcards.presentation.dto;
import serialization;

namespace
{

template< typename Dto, json::Direction Mode = json::Direction::output >
void add
(
    Json::Value &schemas,
    const char  *name
)
{
    auto generated = json::schema_of< Dto, Mode >( flashcards::wire::SchemaHints{ Mode } );
    if( !generated )
    {
        throw std::runtime_error( "Cannot generate schema for " + std::string( name ) );
    }
    schemas[name] = std::move( *generated );
}

void generate( Json::Value &document )
{
    using namespace flashcards::wire;
    auto &schemas = document["components"]["schemas"];
    add< DeckInput, json::Direction::input >( schemas, "DeckInput" );
    add< CardInput, json::Direction::input >( schemas, "CardInput" );
    add< ReviewInput, json::Direction::input >( schemas, "ReviewInput" );
    add< Deck >( schemas, "Deck" );
    add< Card >( schemas, "Card" );
    add< Review >( schemas, "Review" );
    add< Statistics >( schemas, "Statistics" );
    add< Error >( schemas, "Error" );
    add< Health >( schemas, "Health" );

    // Operations can continue to use shared components for identifiers and formats.
    schemas["PositiveInteger"]           = schemas["Deck"]["properties"]["id"];
    schemas["Timestamp"]                 = schemas["Deck"]["properties"]["created_at"];
    schemas["Timestamp"]["description"]  = "ISO 8601, UTC, формируется сервером";
    schemas["RequestId"]                 = schemas["ReviewInput"]["properties"]["request_id"];
    schemas["RequestId"]["description"]  = "UUID действия. Сервер приводит шестнадцатеричные буквы к нижнему регистру.";
    schemas["Statistics"]["description"] = "total = new_count + remembered_count + forgotten_count.";
}

} // namespace

int main
(
    int  argc,
    char **argv
)
{
    if( argc != 3 )
    {
        std::cerr << "Usage: flashcards-openapi OPERATIONS_JSON OUTPUT_YAML\n";
        return 2;
    }
    try
    {
        std::ifstream source( argv[1] );
        if( !source )
        {
            throw std::runtime_error( "Cannot open OpenAPI operation metadata" );
        }
        Json::CharReaderBuilder parser;
        Json::Value             document;
        if( !Json::parseFromStream( parser, source, &document, nullptr ) || !document.isObject() )
        {
            throw std::runtime_error( "Invalid OpenAPI operation metadata" );
        }
        generate( document );
        Json::StreamWriterBuilder writer;
        writer["indentation"] = "  ";
        writer["emitUTF8"]    = true;
        std::ofstream      output( argv[2] );
        std::istringstream formatted( Json::writeString( writer, document ) );
        for( std::string line; std::getline( formatted, line ); )
        {
            line.erase( line.find_last_not_of( " \t" ) + 1 );
            output << line << '\n';
        }
        if( !output )
        {
            throw std::runtime_error( "Cannot write OpenAPI document" );
        }
    }
    catch( const std::exception &error )
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
