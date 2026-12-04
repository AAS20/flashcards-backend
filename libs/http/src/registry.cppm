module;
#include <algorithm>
#include <array>
#include <concepts>
#include <expected>
#include <meta>
#include <string_view>
#include <utility>
#include <vector>

export module http.descriptors:registry;
import :path;
import :annotations;
import :parameters;
import reflection;

namespace http::detail
{

using namespace std::meta;

struct Response
{
    unsigned status;
    info     payload;
    bool     successful;
};

struct Endpoint
{
    info                     entity;
    Route                    route;
    Text                     operation;
    Text                     summary{ "" };
    Text                     tag{ "" };
    Text                     description{ "" };
    PathShape                shape;
    std::vector< Parameter > slots;
    std::vector< Response >  responses;
    info                     adapter = ^^void;
};

template< typename Annotation >
consteval Annotation only
(
    info       function,
    const char *diagnostic
)
{
    const auto values = annotations_of_with_type( function, ^^Annotation );
    if( values.size() != 1 )
    {
        throw diagnostic;
    }
    return extract< Annotation >( values.front() );
}

template< typename Annotation >
consteval Text maybeText( info function )
{
    const auto values = annotations_of_with_type( function, ^^Annotation );
    if( values.size() > 1 )
    {
        throw "http: duplicate documentation annotation";
    }
    return values.empty() ? Text{ "" } : extract< Annotation >( values.front() ).value;
}

consteval Endpoint endpoint( info function )
{
    if( !is_function( function ) )
    {
        throw "http: endpoint must be a concrete free function";
    }
    Endpoint plan{ function,
        only< Route >( function, "http: expected exactly one route annotation" ),
        only< OperationId >( function, "http: expected exactly one operation ID" ).value,
        maybeText< Summary >( function ),
        maybeText< Tag >( function ),
        maybeText< Description >( function ),
        {},
        {},
        {} };
    if( !isIdentifier( plan.operation.view() ) || methodName( plan.route.method ).empty() )
    {
        throw "http: invalid method or operation ID";
    }
    plan.shape = parsePath( plan.route.path.view() );
    plan.slots = parameters( function, plan.route, plan.shape );

    const auto returned = dealias( return_type_of( function ) );
    if( !has_template_arguments( returned ) || template_of( returned ) != ^^std::expected )
    {
        throw "http: controller must return std::expected";
    }
    const auto valueType = dealias( template_arguments_of( returned ).front() );

    const auto appendResponse = [&]( unsigned code, info payload, bool successful ) consteval
    {
        if( successful ? ( code < 200 || code > 299 ) : ( code < 400 || code > 599 ) )
        {
            throw "http: invalid response status";
        }
        if( successful && ( ( code == 204 ) != (payload == ^^void)) )
        {
            throw "http: response payload does not match status";
        }
        if( std::ranges::contains( plan.responses, code, &Response::status ) )
        {
            throw "http: duplicate response status";
        }
        plan.responses.push_back( { code, payload, successful } );
    };

    unsigned successes = 0;
    for( auto annotation : reflection::annotations( function ) )
    {
        const auto type = canonicalType( annotation );
        if( !has_template_arguments( type ) )
        {
            continue;
        }
        const auto family = template_of( type );
        if( family == ^^Success || family == ^^Failure )
        {
            const auto arguments  = template_arguments_of( type );
            const auto code       = extract< unsigned >( arguments.front() );
            const auto payload    = dealias( arguments[1] );
            const bool successful = family == ^^Success;
            appendResponse
            (
                code,
                payload,
                successful
            );
            successes += successful;
        }
        else if( family == ^^FailureSet )
        {
            const auto arguments = template_arguments_of( type );
            for( std::size_t index = 1; index < arguments.size(); ++index )
            {
                appendResponse
                (
                    extract< unsigned >( arguments[index] ),
                    dealias( arguments[0] ),
                    false
                );
            }
        }
        else if( family == ^^ResponseAdapter )
        {
            if( plan.adapter != ^^void )
            {
                throw "http: duplicate response adapter";
            }
            plan.adapter = dealias( template_arguments_of( type ).front() );
        }
    }
    if( successes == 0 )
    {
        throw "http: missing success response";
    }
    if
    (
        plan.adapter == (^^void) &&
        (
        successes != 1 || std::ranges::any_of
                            (
                                plan.responses,
                                [&]( const auto &response ) consteval
                                                  {
                                                      return response.successful && response.payload != valueType;
                                                  }
                            )
    )
    )
    {
        throw "http: response adapter required for a different success shape";
    }
    return plan;
}

template< info... Roots >
consteval auto inventory()
{
    return reflection::discover
    (
        { Roots... },
        []( info item ) consteval
        {
            return !annotations_of_with_type( item, ^^Route ).empty();
        }
    );
}

consteval bool matchingPaths
(
    const Endpoint &left,
    const Endpoint &right
)
{
    return left.route.path.view() == right.route.path.view();
}

consteval info pathType
(
    const Endpoint   &plan,
    std::string_view name
)
{
    for( const auto &slot : plan.slots )
    {
        if( slot.source == Source::path && slot.name.view() == name )
        {
            return dealias( remove_cvref( slot.type ) );
        }
    }
    return ^^void;
}

consteval void checkSharedPath
(
    const Endpoint &left,
    const Endpoint &right
)
{
    for( std::size_t index = 0; index < left.shape.count; ++index )
    {
        if( left.shape.segments[index].kind == SegmentKind::placeholder )
        {
            const auto part = left.shape.spelling( left.route.path.view(), index );
            if( pathType( left, part ) != pathType( right, part ) )
            {
                throw "http: incomplete or incompatible path group binding";
            }
        }
    }
}

template< info Function >
consteval bool validateAdapter()
{
    constexpr auto marker = endpoint( Function ).adapter;
    if constexpr( marker != ^^void )
    {
        using Adapter             = [:marker:];
        constexpr auto returnType = dealias( return_type_of( Function ) );
        constexpr auto payload    = dealias( template_arguments_of( returnType ).front() );
        using Input               = [:payload:];
        if constexpr
        (
            !std::same_as< Input, void > &&
            requires( const Input &value ) {
                          { Adapter::status( value ) } -> std::same_as< unsigned >;
                          Adapter::payload( value );
                      }
        )
        {
            using Output    = decltype( Adapter::payload( std::declval< const Input & >() ) );
            const auto plan = endpoint( Function );
            for( const auto &response : plan.responses )
            {
                if( response.successful && response.payload != dealias( ^^Output ) )
                {
                    throw "http: response adapter payload type does not match";
                }
            }
        }
        else
        {
            throw "http: invalid response adapter signature";
        }
    }
    return true;
}

consteval auto inspectRoutes( const auto &entities )
{
    std::vector< Endpoint > plans;
    for( auto entity : entities )
    {
        auto plan = endpoint( entity );
        for( const auto &prior : plans )
        {
            if( prior.operation.view() == plan.operation.view() )
            {
                throw "http: duplicate operation ID";
            }
            if( matchingPaths( prior, plan ) )
            {
                if( prior.route.method == plan.route.method )
                {
                    throw "http: duplicate method and route";
                }
                checkSharedPath( prior, plan );
            }
            else if( routesOverlap( prior.route.path.view(), prior.shape, plan.route.path.view(), plan.shape ) )
            {
                throw "http: ambiguous route shapes";
            }
        }
        plans.push_back( std::move( plan ) );
    }
    const auto less = []( const Endpoint &left, const Endpoint &right ) consteval
    {
        if( left.route.path.view() != right.route.path.view() )
        {
            return left.route.path.view() < right.route.path.view();
        }
        return left.route.method < right.route.method;
    };
    for( std::size_t index = 1; index < plans.size(); ++index )
    {
        auto entry    = std::move( plans[index] );
        auto position = index;
        while( position && less( entry, plans[position - 1] ) )
        {
            plans[position] = std::move( plans[position - 1] );
            --position;
        }
        plans[position] = std::move( entry );
    }
    return plans;
}

} // namespace http::detail

export namespace http
{

template< std::meta::info... Roots >
struct Registry
{
    static constexpr auto entities = std::define_static_array( detail::inventory< Roots... >() );
    static constexpr auto size     = entities.size();

    static consteval auto inspect()
    {
        return detail::inspectRoutes( entities );
    }

    template< std::meta::info Entity >
    static consteval auto describe()
    {
        return detail::endpoint( Entity );
    }

    static consteval auto canonicallyOrdered()
    {
        const auto                     plans = inspect();
        std::vector< std::meta::info > result;
        result.reserve( plans.size() );
        for( const auto &plan : plans )
        {
            result.push_back( plan.entity );
        }
        return result;
    }

    static constexpr auto orderedEntities = std::define_static_array( canonicallyOrdered() );

private:
    static consteval bool validate()
    {
        (void)inspect();
        template for( constexpr auto entity : entities )
        {
            static_assert( detail::validateAdapter< entity >() );
        }
        return true;
    }
    static_assert( validate() );
};

} // namespace http
