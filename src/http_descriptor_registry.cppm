module;
#include <array>
#include <meta>
#include <vector>

export module flashcards.presentation.descriptor_registry;
import http.descriptors;
import flashcards.application;
import flashcards.presentation.discovery;

export namespace flashcards::http_plans
{

using Registry = ::http::Registry< ^^flashcards::controllers >;
static_assert( sizeof( Registry ) > 0 );

struct BindingView
{
    ::http::Source source{};
    ::http::Text   name{ "" };
    bool           required{};
};

struct OperationView
{
    ::http::Route                 route{ ::http::Method::get, "" };
    ::http::PathShape             shape{};
    ::http::Text                  id{ "" };
    ::http::Text                  tag{ "" };
    ::http::Text                  summary{ "" };
    ::http::Text                  description{ "" };
    std::array< BindingView, 16 > parameters{};
    std::size_t                   parameterCount = 0;
    std::array< unsigned, 24 >    statuses{};
    std::size_t                   statusCount = 0;
    bool                          body        = false;
};

consteval auto stableInventory()
{
    const auto                                  plans = Registry::inspect();
    std::array< OperationView, Registry::size > output{};
    for( std::size_t index = 0; index < plans.size(); ++index )
    {
        const auto &plan         = plans[index];
        auto       &row          = output[index];
        row.route                = plan.route;
        row.shape                = plan.shape;
        row.id                   = plan.operation;
        row.tag                  = plan.tag;
        row.summary              = plan.summary;
        row.description          = plan.description;
        bool applicationInjected = false;
        using AppReference       = Application &;
        for( const auto &parameter : plan.slots )
        {
            if( parameter.source == ::http::Source::body )
            {
                row.body = true;
            }
            else if( parameter.source == ::http::Source::inject )
            {
                if
                (
                    applicationInjected ||
                    std::meta::dealias( parameter.type ) != std::meta::dealias( ^^AppReference )
                )
                {
                    throw "flashcards: controller must inject exactly one Application reference";
                }
                applicationInjected = true;
            }
            else
            {
                if( row.parameterCount == row.parameters.size() )
                {
                    throw "flashcards: descriptor audit parameter capacity exceeded";
                }
                row.parameters[row.parameterCount++] = { parameter.source,
                    parameter.name,
                    !( parameter.optional || parameter.hasDefault ) };
            }
        }
        if( !applicationInjected )
        {
            throw "flashcards: missing controller Application reference";
        }
        for( const auto &response : plan.responses )
        {
            if( row.statusCount == row.statuses.size() )
            {
                throw "flashcards: descriptor audit response capacity exceeded";
            }
            row.statuses[row.statusCount++] = response.status;
        }
    }
    return output;
}

inline constexpr auto operations = stableInventory();

struct RouteGroup
{
    ::http::Text                 path{ "" };
    ::http::PathShape            shape{};
    std::array< std::size_t, 4 > operations{};
    std::size_t                  count = 0;
};

struct RouteGroups
{
    std::array< RouteGroup, operations.size() > groups{};
    std::size_t                                 count = 0;
};

consteval RouteGroups groupRoutes()
{
    RouteGroups result;
    for( std::size_t index = 0; index < operations.size(); ++index )
    {
        const auto &row = operations[index];
        if( !result.count || result.groups[result.count - 1].path.view() != row.route.path.view() )
        {
            auto &group = result.groups[result.count++];
            group.path  = row.route.path;
            group.shape = row.shape;
        }
        auto &group = result.groups[result.count - 1];
        if( group.count == group.operations.size() )
        {
            throw "flashcards: excessive methods for one route";
        }
        group.operations[group.count++] = index;
    }
    return result;
}

inline constexpr auto routeGroups = groupRoutes();

} // namespace flashcards::http_plans
