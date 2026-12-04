module;
#include <drogon/drogon.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <meta>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

module flashcards.presentation.http:binding;
import :codec;
import :routing;
import flashcards.application;
import flashcards.presentation.descriptor_registry;
import http.descriptors;
import injection;

namespace flashcards::http
{

using namespace drogon;
using ApplicationBindings = injection::Resolver< Application, injection::Bindings< injection::Self< Application > > >;
using HttpPlan            = http_plans::Registry;
using Info                = std::meta::info;

struct NoBody
{
};

constexpr HttpMethod transportMethod( ::http::Method method )
{
    switch( method )
    {
    case ::http::Method::get:
        return Get;
    case ::http::Method::post:
        return Post;
    case ::http::Method::put:
        return Put;
    case ::http::Method::remove:
        return Delete;
    }
    return Invalid;
}

template< Info Entity >
consteval Info bodyType()
{
    const auto plan = HttpPlan::template describe< Entity >();
    for( const auto &slot : plan.slots )
    {
        if( slot.source == ::http::Source::body )
        {
            return std::meta::dealias( std::meta::remove_cvref( slot.type ) );
        }
    }
    return ^^void;
}

template< Info Entity >
consteval auto successStatuses()
{
    const auto              plan = HttpPlan::template describe< Entity >();
    std::vector< unsigned > statuses;
    for( auto response : plan.responses )
    {
        if( response.successful )
        {
            statuses.push_back( response.status );
        }
    }
    return statuses;
}

template< Info Entity, typename Result >
HttpResponsePtr replyEndpoint( Result &&result )
{
    if( !result )
    {
        return toResponse( result.error() );
    }
    using Value                    = typename std::remove_cvref_t< Result >::value_type;
    constexpr auto        adapter  = HttpPlan::template describe< Entity >().adapter;
    static constexpr auto statuses = std::define_static_array( successStatuses< Entity >() );
    if constexpr( std::is_void_v< Value > )
    {
        static_assert( statuses.size() == 1 && statuses.front() == 204 );
        return noContent();
    }
    else if constexpr( adapter != ^^void )
    {
        using Adapter     = [:adapter:];
        const auto status = Adapter::status( *result );
        if( !std::ranges::contains( statuses, status ) )
        {
            return toResponse( TransportIssue{ TransportCode::internal } );
        }
        return replyDto( Adapter::payload( *result ), static_cast< HttpStatusCode >( status ) );
    }
    else
    {
        static_assert( statuses.size() == 1 );
        return replyDto( *result, static_cast< HttpStatusCode >( statuses.front() ) );
    }
}

template
<
    Info Entity,
    std::size_t Index,
    typename Body
>
decltype( auto ) argument
(
    Application          &application,
    const HttpRequestPtr &request,
    Id                   id,
    const Body           &body
)
{
    static constexpr auto slots = std::define_static_array( HttpPlan::template describe< Entity >().slots );
    constexpr auto        slot  = slots[Index];
    using Argument              = [:slot.type:];
    if constexpr( slot.source == ::http::Source::inject )
    {
        static_assert( ApplicationBindings::template available< Argument > );
        return ApplicationBindings::template get< Argument >( application );
    }
    else if constexpr( slot.source == ::http::Source::path )
    {
        static_assert( std::same_as< Argument, Id > );
        return id;
    }
    else if constexpr( slot.source == ::http::Source::query )
    {
        // Preserve the existing Drogon semantics for missing, empty and repeated Study mode.
        static_assert( std::same_as< Argument, std::string > && !slot.hasDefault );
        static constexpr auto name = slot.name;
        return std::string( request->getParameter( std::string( name.view() ) ) );
    }
    else
    {
        static_assert( slot.source == ::http::Source::body && std::same_as< Argument, const Body & > );
        return ( body );
    }
}

template
<
    Info Entity,
    typename Body,
    std::size_t... Position
>
HttpResponsePtr invokeEndpoint
(
    Application          &application,
    const HttpRequestPtr &request,
    Id                    id,
    const Body           &body,
    std::index_sequence< Position... >
)
{
    // Body decoding and path validation already completed. Own values; keep only
    // scoped references to the application and decoded body while calling.
    std::tuple< decltype( argument< Entity, Position >( application, request, id, body ) )... > frame{
        argument< Entity, Position >( application, request, id, body )...
    };
    return std::apply
    (
        []( auto &&...arguments )
        {
            return replyEndpoint< Entity >( [:Entity:]( std::forward< decltype( arguments ) >( arguments )... ) );
        },
        std::move( frame )
    );
}

template< Info Entity >
HttpResponsePtr dispatchEndpoint
(
    Application          &application,
    const HttpRequestPtr &request,
    Id                   id
)
{
    constexpr auto body  = bodyType< Entity >();
    constexpr auto count = HttpPlan::template describe< Entity >().slots.size();
    if constexpr( body == ^^void )
    {
        return invokeEndpoint< Entity >( application, request, id, NoBody{}, std::make_index_sequence< count >{} );
    }
    else
    {
        using Value = [:body:];
        return withJson< Value >
        (
            request,
            [&]( const Value &input )
            {
                return invokeEndpoint< Entity >( application, request, id, input, std::make_index_sequence< count >{} );
            }
        );
    }
}

template< std::size_t Group, std::size_t Position = 0 >
HttpResponsePtr dispatchGroup
(
    Application          &application,
    const HttpRequestPtr &request,
    Id                   id
)
{
    constexpr auto group = http_plans::routeGroups.groups[Group];
    if constexpr( Position == group.count )
    {
        return toResponse( TransportIssue{ TransportCode::internal } );
    }
    else
    {
        constexpr auto operation = group.operations[Position];
        constexpr auto mode      = transportMethod( http_plans::operations[operation].route.method );
        if( request->method() == mode )
        {
            return dispatchEndpoint< HttpPlan::orderedEntities[operation] >( application, request, id );
        }
        return dispatchGroup< Group, Position + 1 >( application, request, id );
    }
}

template< std::size_t Group >
void registerGroup
(
    const std::shared_ptr< Api > &api,
    Application                  &application
)
{
    constexpr auto group = http_plans::routeGroups.groups[Group];
    static_assert( group.shape.placeholders <= 1, "Flashcards supports at most one Id per route" );

    Methods methods;
    methods.reserve( group.count );
    for( std::size_t position = 0; position < group.count; ++position )
    {
        methods.push_back( transportMethod( http_plans::operations[group.operations[position]].route.method ) );
    }
    const auto path = ::http::positionalPattern( group.path.view(), group.shape );
    if constexpr( group.shape.placeholders == 0 )
    {
        route
        (
            api,
            path,
            std::move( methods ),
            [&application]( const HttpRequestPtr &request )
            {
                return dispatchGroup< Group >( application, request, 0 );
            }
        );
    }
    else
    {
        routeWithId
        (
            api,
            path,
            std::move( methods ),
            [&application]
            (
                const HttpRequestPtr &request,
                Id                   id
            )
            {
                return dispatchGroup< Group >( application, request, id );
            }
        );
    }
}

void registerGroups
(
    const std::shared_ptr< Api > &api,
    Application                  &application
)
{
    [&]< std::size_t... Group >( std::index_sequence< Group... > )
    {
        ( registerGroup< Group >( api, application ), ... );
    }( std::make_index_sequence< http_plans::routeGroups.count >{} );
}

} // namespace flashcards::http
