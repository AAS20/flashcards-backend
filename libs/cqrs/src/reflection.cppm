module;
#include <algorithm>
#include <concepts>
#include <cstddef>
#include <expected>
#include <meta>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

export module cqrs:reflection;
import :policies;

namespace cqrs::detail
{

using namespace std::meta;
enum class Kind
{
    request,
    notification
};
struct Binding
{
    info entity, message;
    Kind kind;
};
struct BehaviorBinding
{
    info entity;
    int  priority;
};

// Reflection-containing elements are consteval-only. Keep sorting inside constant evaluation.
template< typename T, typename Less >
consteval void stable_order
(
    std::vector< T > &values,
    Less             less
)
{
    for( std::size_t i = 1; i < values.size(); ++i )
    {
        auto entry    = values[i];
        auto position = i;
        while( position > 0 && less( entry, values[position - 1] ) )
        {
            values[position] = values[position - 1];
            --position;
        }
        values[position] = entry;
    }
}

consteval void collect
(
    info                root,
    std::vector< info > &entities
)
{
    if( !is_namespace( root ) )
    {
        throw "cqrs: discovery root must be a namespace";
    }
    for( auto member : members_of( root, access_context::unchecked() ) )
    {
        if( is_namespace( member ) )
        {
            collect( member, entities );
        }
        else if( is_function( member ) || is_type( member ) )
        {
            member = dealias( member );
            if( std::ranges::find( entities, member ) == entities.end() && !annotations_of( member ).empty() )
            {
                entities.push_back( member );
            }
        }
    }
}

template< info... Roots >
consteval auto entities()
{
    std::vector< info > values;
    ( collect( Roots, values ), ... );
    return values;
}

consteval auto qualified_name( info entity )
{
    std::string name;
    if( has_parent( entity ) )
    {
        name = std::string( display_string_of( parent_of( entity ) ) ) + "::";
    }
    if( has_identifier( entity ) )
    {
        name += identifier_of( entity );
    }
    return name;
}

consteval auto discover( std::vector< info > entities )
{
    std::vector< Binding > bindings;
    for( auto entity : entities )
    {
        bool found = false;
        for( auto annotation : annotations_of( entity ) )
        {
            const auto type = type_of( annotation );
            if( !has_template_arguments( type ) )
            {
                continue;
            }
            const auto marker = template_of( type );
            if( marker != ^^Handler &&marker != ^^NotificationHandler )
            {
                continue;
            }
            if( found || !annotations_of_with_type( entity, ^^Behavior ).empty() )
            {
                throw "cqrs: conflicting handler annotations";
            }
            if( !is_function( entity ) && !is_class_type( entity ) )
            {
                throw "cqrs: handler must be a function or class";
            }
            bindings.push_back
            (
                { entity,
                    template_arguments_of( type ).front(),
                    marker == ^^Handler ? Kind::request : Kind::notification }
            );
            found = true;
        }
    }
    stable_order
    (
        bindings,
        []( Binding a, Binding b ) consteval
        {
            return qualified_name( a.entity ) < qualified_name( b.entity );
        }
    );
    return bindings;
}

consteval auto behaviors( std::vector< info > entities )
{
    std::vector< BehaviorBinding > found;
    for( auto entity : entities )
    {
        auto labels = annotations_of_with_type( entity, ^^Behavior );
        if( labels.empty() )
        {
            continue;
        }
        if( labels.size() != 1 || !is_class_type( entity ) )
        {
            throw "cqrs: invalid Behavior annotation";
        }
        found.push_back( { entity, extract< Behavior >( labels.front() ).priority } );
    }
    // Equal priorities follow qualified names, with discovery order breaking identical names.
    stable_order
    (
        found,
        []( BehaviorBinding a, BehaviorBinding b ) consteval
        {
            if( a.priority != b.priority )
            {
                return a.priority < b.priority;
            }
            return qualified_name( a.entity ) < qualified_name( b.entity );
        }
    );
    return found;
}

template
<
    info Entity,
    typename Context,
    typename Message
>
consteval bool invocable()
{
    using Input = const Message &;
    if constexpr( is_function( Entity ) )
    {
        auto parameters = parameters_of( Entity );
        if( parameters.size() == 1 )
        {
            return dealias( type_of( parameters[0] ) ) == dealias( ^^Input );
        }
        if( parameters.size() != 2 )
        {
            return false;
        }
        using Dependency               = Context &;
        const auto     first           = dealias( type_of( parameters[0] ) );
        const auto     second          = dealias( type_of( parameters[1] ) );
        constexpr auto input_type      = dealias( ^^Input );
        constexpr auto dependency_type = dealias( ^^Dependency );
        return ( first == input_type && second == dependency_type ) ||
               ( first == dependency_type && second == input_type );
    }
    else
    {
        using Bound = [:Entity:];
        if constexpr( !std::default_initializable< Bound > && !std::constructible_from< Bound, Context & > )
        {
            return false;
        }
        else
        {
            return requires( Bound handler, Input value ) { handler.handle( value ); };
        }
    }
}

template
<
    info Entity,
    typename Context,
    typename Message
>
decltype( auto ) invoke
(
    Context       &context,
    const Message &message
)
{
    if constexpr( is_function( Entity ) )
    {
        using Input                      = const Message &;
        static constexpr auto parameters = std::define_static_array( parameters_of( Entity ) );
        if constexpr( parameters.size() == 1 )
        {
            return [:Entity:]( message );
        }
        else if constexpr( dealias( type_of( parameters[0] ) ) == dealias( ^^Input ) )
        {
            return [:Entity:]( message, context );
        }
        else
        {
            return [:Entity:]( context, message );
        }
    }
    else
    {
        using Bound = [:Entity:];
        if constexpr( std::constructible_from< Bound, Context & > )
        {
            return Bound( context ).handle( message );
        }
        else
        {
            return Bound{}.handle( message );
        }
    }
}

template< typename T >
struct Expected : std::false_type
{
};
template< typename T, typename E >
struct Expected< std::expected< T, E > > : std::true_type
{
};

template< typename Event, typename = void >
struct NotificationResult
{
    using type = std::expected< void, std::monostate >;
};
template< typename Event >
struct NotificationResult< Event, std::void_t< typename Event::result_type > >
{
    using type = typename Event::result_type;
};

} // namespace cqrs::detail
