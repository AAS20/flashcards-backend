#include <json/json.h>

#include <cstdlib>
#include <meta>
#include <vector>

import openapi;
import serialization;

struct NoHints
{
};
int main()
{
    Json::Value      document( Json::objectValue );
    openapi::Catalog catalog( document["components"]["schemas"] );
    if
    (
        !catalog.use< int, json::Direction::input >( "Number", NoHints{} ) ||
        !catalog.use< int, json::Direction::input >( "Number", NoHints{} )
    )
    {
        return EXIT_FAILURE;
    }
    const auto duplicate = catalog.use< int, json::Direction::output >( "Number", NoHints{} );
    if( duplicate || duplicate.error().code != openapi::IssueCode::duplicateSchema )
    {
        return EXIT_FAILURE;
    }
    document["values"].append( "a" );
    document["alias"]   = openapi::reference( "#/components/schemas/Number" );
    document["another"] = openapi::reference( "#/values/0" );
    if( !openapi::validateReferences( document ) )
    {
        return EXIT_FAILURE;
    }
    document["alias"]  = openapi::reference( "#/components/schemas/Missing" );
    const auto invalid = openapi::validateReferences( document );
    return invalid || invalid.error().code != openapi::IssueCode::unresolvedReference ? EXIT_FAILURE : EXIT_SUCCESS;
}
