module;
#include <algorithm>
#include <cstddef>
#include <meta>
#include <string>
#include <string_view>
#include <vector>

export module reflection;

export namespace reflection
{
using Info = std::meta::info;

consteval Info canonicalType( Info type )
{
    if( !std::meta::is_type( type ) )
    {
        throw "reflection: expected type";
    }
    return std::meta::dealias( type );
}

consteval Info unqualifiedType( Info type )
{
    return std::meta::remove_cvref( canonicalType( type ) );
}

consteval Info canonicalEntity( Info entity )
{
    return std::meta::dealias( entity );
}

consteval auto annotations( Info entity )
{
    return std::meta::annotations_of( canonicalEntity( entity ) );
}

template< typename Marker >
consteval auto annotationsOf( Info entity )
{
    return std::meta::annotations_of_with_type( canonicalEntity( entity ), ^^Marker );
}

template< typename Marker >
consteval bool hasAnnotation( Info entity )
{
    return !annotationsOf< Marker >( entity ).empty();
}

template< typename Marker >
consteval Info uniqueAnnotation( Info entity )
{
    const auto matches = annotationsOf< Marker >( entity );
    if( matches.size() > 1 )
    {
        throw "reflection: duplicate annotation";
    }
    return matches.empty() ? Info{} : matches.front();
}

consteval auto templateAnnotationFamily
(
    Info entity,
    Info family
)
{
    std::vector< Info > matches;
    for( const auto annotation : annotations( entity ) )
    {
        const auto type = unqualifiedType( std::meta::type_of( annotation ) );
        if( std::meta::has_template_arguments( type ) && std::meta::template_of( type ) == family )
        {
            matches.push_back( annotation );
        }
    }
    return matches;
}

template< typename T >
consteval auto publicFields()
{
    return std::meta::nonstatic_data_members_of( canonicalType( ^^T ), std::meta::access_context::unprivileged() );
}

template< typename T >
consteval Info findField( std::string_view name )
{
    Info match{};
    for( auto field : publicFields< T >() )
    {
        if( !std::meta::has_identifier( field ) || std::meta::identifier_of( field ) != name )
        {
            continue;
        }
        if( match != Info{} )
        {
            throw "reflection: ambiguous field name";
        }
        match = field;
    }
    return match;
}

struct Parameter
{
    Info        declaration;
    Info        exactType;
    Info        underlyingType;
    std::size_t position;
};

consteval auto parameters( Info callable )
{
    if( !std::meta::is_function( callable ) )
    {
        throw "reflection: expected a concrete function";
    }
    if( std::meta::is_deleted( callable ) )
    {
        throw "reflection: deleted callable";
    }
    if( !std::meta::is_accessible( callable, std::meta::access_context::unprivileged() ) )
    {
        throw "reflection: inaccessible callable";
    }
    std::vector< Parameter > output;
    for( auto parameter : std::meta::parameters_of( callable ) )
    {
        const auto exact = std::meta::type_of( parameter );
        output.push_back( { parameter, exact, unqualifiedType( exact ), output.size() } );
    }
    return output;
}

consteval std::string qualifiedKey( Info entity )
{
    entity = canonicalEntity( entity );
    std::string key( std::meta::display_string_of( entity ) );
    if( std::meta::is_function( entity ) )
    {
        key += ":";
        key += std::meta::display_string_of( std::meta::type_of( entity ) );
    }
    return key;
}

} // namespace reflection

namespace reflection::detail
{
struct Traversal
{
    std::vector< Info > scopes;
    std::vector< Info > entities;
    std::vector< Info > matches;
    std::size_t         limit;
};

template< typename Selector >
consteval void visit
(
    Info      scope,
    Traversal &state,
    Selector  &select
)
{
    scope = canonicalEntity( scope );
    if( !std::meta::is_namespace( scope ) )
    {
        throw "reflection: discovery root must be a namespace";
    }
    if( std::ranges::contains( state.scopes, scope ) )
    {
        return;
    }
    if( state.scopes.size() >= state.limit )
    {
        throw "reflection: discovery limit exceeded";
    }
    state.scopes.push_back( scope );
    for( auto member : std::meta::members_of( scope, std::meta::access_context::unchecked() ) )
    {
        if( std::meta::is_namespace( member ) )
        {
            visit
            (
                member,
                state,
                select
            );
            continue;
        }
        if( !std::meta::is_type( member ) && !std::meta::is_function( member ) )
        {
            continue;
        }
        member = canonicalEntity( member );
        if( std::ranges::contains( state.entities, member ) )
        {
            continue;
        }
        if( state.entities.size() >= state.limit )
        {
            throw "reflection: discovery limit exceeded";
        }
        state.entities.push_back( member );
        if( select( member ) )
        {
            state.matches.push_back( member );
        }
    }
}
} // namespace reflection::detail

export namespace reflection
{
template< typename Selector >
consteval auto discover
(
    std::vector< Info > roots,
    Selector select,
    std::size_t limit = 8192
)
{
    detail::Traversal state{ {}, {}, {}, limit };
    for( const auto scope : roots )
    {
        detail::visit
        (
            scope,
            state,
            select
        );
    }
    return state.matches;
}
} // namespace reflection
