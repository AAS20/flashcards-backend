#include <json/json.h>

#include <algorithm>
#include <iostream>
#include <string>
#include <string_view>

import http.descriptors;
import flashcards.presentation.descriptor_registry;

consteval bool groupedInventory()
{
    const auto &routes  = flashcards::http_plans::routeGroups;
    std::size_t visited = 0;
    for( std::size_t group = 0; group < routes.count; ++group )
    {
        const auto &value = routes.groups[group];
        for( std::size_t position = 0; position < value.count; ++position )
        {
            const auto &current = flashcards::http_plans::operations[value.operations[position]];
            if( current.route.path.view() != value.path.view() )
            {
                return false;
            }
            if( position != 0 )
            {
                const auto before = flashcards::http_plans::operations[value.operations[position - 1]].route.method;
                if( before >= current.route.method )
                {
                    return false;
                }
            }
            ++visited;
        }
    }
    return routes.count == 8 && visited == 14;
}
static_assert( groupedInventory() );

int main()
{
    Json::Value output( Json::objectValue );
    for( const auto &operation : flashcards::http_plans::operations )
    {
        auto &row          = output[std::string( operation.route.path.view() )]
                                   [std::string( http::methodName( operation.route.method ) )];
        row["id"]          = std::string( operation.id.view() );
        row["tag"]         = std::string( operation.tag.view() );
        row["summary"]     = std::string( operation.summary.view() );
        row["description"] = std::string( operation.description.view() );
        row["body"]        = operation.body;
        row["pattern"]     = http::positionalPattern( operation.route.path.view(), operation.shape );
        row["parameters"]  = Json::Value( Json::arrayValue );
        for( std::size_t index = 0; index < operation.parameterCount; ++index )
        {
            const auto &slot = operation.parameters[index];
            Json::Value binding( Json::objectValue );
            switch( slot.source )
            {
            case http::Source::path:
                binding["in"] = "path";
                break;
            case http::Source::query:
                binding["in"] = "query";
                break;
            case http::Source::header:
                binding["in"] = "header";
                break;
            case http::Source::cookie:
                binding["in"] = "cookie";
                break;
            default:
                return 1;
            }
            binding["name"]     = std::string( slot.name.view() );
            binding["required"] = slot.required;
            row["parameters"].append( std::move( binding ) );
        }
        row["statuses"] = Json::Value( Json::arrayValue );
        for( std::size_t index = 0; index < operation.statusCount; ++index )
        {
            row["statuses"].append( operation.statuses[index] );
        }
    }
    std::cout << output << '\n';
}
