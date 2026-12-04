module;
#include <algorithm>
#include <concepts>
#include <cstddef>
#include <expected>
#include <meta>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

export module cqrs:reflection;
import :policies;
import reflection;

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
    bool native;
    bool workflow;
    bool independent;
};
struct BehaviorBinding
{
    info entity;
    info policy;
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

template< info... Roots >
consteval auto entities()
{
    static_assert( ( is_namespace( Roots ) && ... ), "cqrs: discovery root must be a namespace" );
    return reflection::discover
    (
        { Roots... },
        []( info entity ) consteval
        {
            return !reflection::annotations( entity ).empty();
        }
    );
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

enum class MessageKind
{
    absent,
    command,
    query,
    notification
};

consteval MessageKind messageKind( info entity )
{
    const auto commands      = annotations_of_with_type( entity, ^^Command ).size();
    const auto queries       = annotations_of_with_type( entity, ^^Query ).size();
    const auto notifications = annotations_of_with_type( entity, ^^Notification ).size();
    if( commands + queries + notifications > 1 )
    {
        throw "cqrs: conflicting message annotations";
    }
    if( commands + queries + notifications == 0 )
    {
        return MessageKind::absent;
    }
    if
    (
        !is_type( entity )       ||
        !is_class_type( entity ) ||
        !is_complete_type( entity )
    )
    {
        throw "cqrs: message marker requires a complete class type";
    }
    return notifications ? MessageKind::notification : ( commands ? MessageKind::command : MessageKind::query );
}

consteval auto inventory
(
    const std::vector< info > &entities,
    bool                      events
)
{
    std::vector< info > messages;
    for( auto entity : entities )
    {
        const auto kind = messageKind( entity );
        if( events ? kind == MessageKind::notification
                   : ( kind == MessageKind::command || kind == MessageKind::query ) )
        {
            messages.push_back( entity );
        }
    }
    stable_order
    (
        messages,
        []( info a, info b ) consteval
        {
            return qualified_name( a ) < qualified_name( b );
        }
    );
    return messages;
}

consteval auto inferMessage
(
    info       entity,
    const auto &messages
)
{
    info callable = entity;
    if( is_type( entity ) && is_class_type( entity ) )
    {
        callable = {};
        for( auto member : members_of( entity, access_context::unchecked() ) )
        {
            if
            (
                !has_identifier( member )           ||
                identifier_of( member ) != "handle" ||
                ( !is_function( member ) && !is_template( member ) )
            )
            {
                continue;
            }
            if( callable != info{} || is_template( member ) )
            {
                throw "cqrs: ambiguous inferred class handle; use Handler<Message>";
            }
            if
            (
                !is_public( member )       ||
                is_static_member( member ) ||
                is_deleted( member )
            )
            {
                throw "cqrs: inferred class handle must be public, non-static and callable";
            }
            callable = member;
        }
        if( callable == info{} || parameters_of( callable ).size() != 1 )
        {
            throw "cqrs: inferred class handle requires one message parameter";
        }
    }
    else if( !is_function( entity ) )
    {
        throw "cqrs: inferred handler must be a non-template function or class";
    }
    info message{};
    for( auto parameter : parameters_of( callable ) )
    {
        const auto type = dealias( remove_cvref( type_of( parameter ) ) );
        if( std::ranges::find( messages, type ) != messages.end() )
        {
            if( message != info{} )
            {
                throw "cqrs: inferred handler has multiple message parameters";
            }
            const auto signature = dealias( type_of( parameter ) );
            const auto referent  = remove_reference( signature );
            if
            (
                !is_lvalue_reference_type( signature ) ||
                !is_const_type( referent )             ||
                is_volatile_type( referent )
            )
            {
                throw "cqrs: invalid handler parameters; inferred message needs const Message&";
            }
            message = type;
        }
    }
    if( message == info{} )
    {
        throw "cqrs: inferred handler has no catalog message parameter";
    }
    return message;
}

consteval auto discover
(
    const std::vector< info > &entities,
    const auto                &requests,
    const auto                &events
)
{
    std::vector< Binding > bindings;
    for( auto entity : entities )
    {
        bool found = false;
        for( auto annotation : reflection::annotations( entity ) )
        {
            const auto type = type_of( annotation );
            if( !has_template_arguments( type ) )
            {
                continue;
            }
            const auto marker = template_of( type );
            if
            (
                marker != ^^Handler       &&
                marker != ^^SenderHandler &&
                marker != ^^Workflow      &&
                marker !=
                ^^NotificationHandler &&
                marker != ^^SenderNotificationHandler
            )
            {
                continue;
            }
            if( found || !reflection::annotationsOf< Behavior >( entity ).empty() )
            {
                throw "cqrs: conflicting handler annotations";
            }
            if( !is_function( entity ) && !is_class_type( entity ) )
            {
                throw "cqrs: handler must be a function or class";
            }
            const bool notification = marker == ( ^^NotificationHandler ) || marker == ( ^^SenderNotificationHandler );
            auto       message      = dealias( template_arguments_of( type ).front() );
            const bool workflow     = marker == ( ^^Workflow );
            if( workflow && ( !is_function( entity ) || !parameters_of( entity ).empty() ) )
            {
                throw "cqrs workflow: a workflow factory must be a parameterless function";
            }
            if( message == ^^void )
            {
                message = notification ? inferMessage( entity, events ) : inferMessage( entity, requests );
            }
            bindings.push_back
            (
                { entity,
                    message,
                    notification ? Kind::notification : Kind::request,
                    marker == ( ^^SenderHandler ) || marker == ( ^^SenderNotificationHandler ),
                    workflow,
                    !reflection::annotationsOf< IndependentSubscriber >( entity ).empty() }
            );
            found = true;
        }
    }
    stable_order
    (
        bindings,
        []( Binding a, Binding b ) consteval
        {
            const auto left  = qualified_name( a.entity );
            const auto right = qualified_name( b.entity );
            return left != right ? left < right
                                 : reflection::qualifiedKey( a.entity ) < reflection::qualifiedKey( b.entity );
        }
    );
    return bindings;
}

template< info Entity >
consteval auto behaviorAnnotation()
{
    static constexpr auto annotations = std::define_static_array( reflection::annotations( Entity ) );
    BehaviorBinding       binding{ {}, ^^void, 0 };
    bool                  hasHandler = false;
    template for( constexpr auto label : annotations )
    {
        constexpr auto type   = dealias( remove_cv( type_of( label ) ) );
        constexpr auto family = has_template_arguments( type ) ? template_of( type ) : info{};
        if constexpr
        (
            family == ( ^^Workflow )        ||
            family == ^^Handler             ||
            family == ^^SenderHandler       ||
            family == ^^NotificationHandler ||
            family == ( ^^SenderNotificationHandler )
        )
        {
            hasHandler = true;
        }
        else if constexpr( type == ^^Behavior || family == ^^BehaviorFor )
        {
            if
            (
                binding.entity != info{} ||
                !is_type( Entity )       ||
                !is_class_type( Entity )
            )
            {
                throw "cqrs: invalid Behavior annotation";
            }
            using Label      = [:type:];
            binding.entity   = Entity;
            binding.priority = extract< Label >( label ).priority;
            if constexpr( family == ^^BehaviorFor )
            {
                constexpr auto selected = dealias( template_arguments_of( type ).front() );
                static_assert( selected != ^^void, "cqrs: invalid behavior policy_type" );
                binding.policy = selected;
            }
        }
    }
    if( binding.entity != info{} && hasHandler )
    {
        throw "cqrs: conflicting handler annotations";
    }
    return binding;
}

template< info... Roots >
consteval auto behaviors()
{
    static constexpr auto          foundEntities = std::define_static_array( entities< Roots... >() );
    std::vector< BehaviorBinding > found;
    template for( constexpr auto entity : foundEntities )
    {
        constexpr auto binding = behaviorAnnotation< entity >();
        if constexpr( binding.entity != info{} )
        {
            found.push_back( binding );
        }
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

template< info Parameter >
using ParameterType = [:dealias( type_of( Parameter ) ):];

template
<
    typename Dependencies,
    typename Arg,
    typename Context
>
consteval bool availableDependency()
{
    if constexpr( std::is_void_v< Dependencies > )
    {
        return std::same_as< Arg, Context & >;
    }
    else
    {
        return Dependencies::template available< Arg >;
    }
}

template< typename Context, typename Dependencies >
consteval bool validDependencies()
{
    if constexpr( std::is_void_v< Dependencies > )
    {
        return true;
    }
    else
    {
        return sizeof( Dependencies ) > 0 && std::same_as< typename Dependencies::context_type, Context >;
    }
}

template
<
    info Entity,
    typename Dependencies,
    typename Context,
    typename Message
>
consteval bool invocable()
{
    using Input = const Message &;
    if constexpr( is_function( Entity ) )
    {
        static constexpr auto parameters = std::define_static_array( parameters_of( Entity ) );
        std::size_t           inputs     = 0;
        bool                  valid      = true;
        std::vector< info >   resolved;
        template for( constexpr auto parameter : parameters )
        {
            using Arg = ParameterType< parameter >;
            if constexpr( std::same_as< Arg, Input > )
            {
                ++inputs;
            }
            else
            {
                constexpr auto type = dealias( remove_cvref( ^^Arg ) );
                if constexpr
                (
                    std::same_as< std::remove_cvref_t< Arg >, Message > ||
                    !availableDependency< Dependencies, Arg, Context >()
                )
                {
                    valid = false;
                }
                else if( std::ranges::contains( resolved, type ) )
                {
                    valid = false;
                }
                else
                {
                    resolved.push_back( type );
                }
            }
        }
        return inputs == 1 && valid;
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
    typename Dependencies,
    typename Arg,
    typename Context,
    typename Message
>
Arg parameterValue
(
    Context       &context,
    const Message &message
)
{
    if constexpr( std::same_as< Arg, const Message & > )
    {
        return message;
    }
    else if constexpr( std::is_void_v< Dependencies > )
    {
        return context;
    }
    else
    {
        return Dependencies::template get< Arg >( context );
    }
}

template
<
    info Entity,
    typename Dependencies,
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
        static constexpr auto parameters = std::define_static_array( parameters_of( Entity ) );
        return [&]< std::size_t... Position >( std::index_sequence< Position... > ) -> decltype( auto )
        {
            // Each dependency getter runs once, in callable parameter order.
            std::tuple< ParameterType< parameters[Position] >... > arguments{
                parameterValue< Dependencies, ParameterType< parameters[Position] > >( context, message )...
            };
            return std::apply
            (
                []( auto &...argument ) -> decltype( auto )
                {
                    return [:Entity:]( argument... );
                },
                arguments
            );
        }( std::make_index_sequence< parameters.size() >{} );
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
