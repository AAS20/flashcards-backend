#include <json/json.h>
#include <fstream>
#include <meta>
#include <sstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

import flashcards.tools.openapi;

int main
(
    int  argc,
    char **argv
)
{
    if( argc != 3 )
    {
        std::cerr << "Usage: flashcards-openapi DOCUMENT_JSON OUTPUT_YAML\n";
        return 2;
    }
    try
    {
        std::ifstream source( argv[1] );
        if( !source )
        {
            throw std::runtime_error( "Cannot open OpenAPI document metadata" );
        }
        Json::CharReaderBuilder parser;
        Json::Value             document;
        if( !Json::parseFromStream( parser, source, &document, nullptr ) || !document.isObject() )
        {
            throw std::runtime_error( "Invalid OpenAPI document metadata" );
        }
        flashcards::documentation::populate( document );
        Json::StreamWriterBuilder writer;
        writer["indentation"] = "  ";
        writer["emitUTF8"]    = true;
        std::ostringstream bytes;
        std::istringstream formatted( Json::writeString( writer, document ) );
        for( std::string line; std::getline( formatted, line ); )
        {
            line.erase( line.find_last_not_of( " \t" ) + 1 );
            bytes << line << '\n';
        }
        const auto generated = std::move( bytes ).str();
        {
            std::ifstream existing( argv[2], std::ios::binary );
            if( existing )
            {
                std::ostringstream previous;
                previous << existing.rdbuf();
                if( previous.str() == generated )
                {
                    return 0; // Do not invalidate downstream builds for identical bytes.
                }
            }
        }
        std::ofstream output( argv[2], std::ios::binary | std::ios::trunc );
        output << generated;
        output.close();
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
