module;
#include <array>
#include <concepts>
#include <cstddef>
#include <expected>
#include <limits>
#include <meta>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

export module mapping;
export import :metadata;
export import :shape;
import reflection;
import errors;

namespace mapping::detail
{

struct Location
{
    const Location              *parent = nullptr;
    std::string_view             field{};
    std::optional< std::size_t > index{};

    std::string text() const
    {
        auto result = parent ? parent->text() : std::string{};
        if( !field.empty() )
        {
            if( !result.empty() )
            {
                result += '.';
            }
            result += field;
        }
        if( index )
        {
            result += '[';
            result += std::to_string( *index );
            result += ']';
        }
        return result;
    }
};

enum class Container
{
    scalar,
    optional,
    vector,
    array
};

template< typename T >
struct Shape
{
    static constexpr auto kind = Container::scalar;
    using Element              = T;
};

template< typename T >
struct Shape< std::optional< T > >
{
    static constexpr auto kind = Container::optional;
    using Element              = T;
};

template< typename T, typename Allocator >
struct Shape< std::vector< T, Allocator > >
{
    static constexpr auto kind = Container::vector;
    using Element              = T;
};

template< typename T, std::size_t Size >
struct Shape< std::array< T, Size > >
{
    static constexpr auto kind   = Container::array;
    static constexpr auto extent = Size;
    using Element                = T;
};

template< typename T, typename S >
consteval bool widening()
{
    if constexpr
    (
        !std::is_integral_v< T > ||
        !std::is_integral_v< S > ||
        std::same_as< T, bool >  ||
        std::same_as< S, bool >
    )
    {
        return false;
    }
    else
    {
        return ( std::numeric_limits< S >::is_signed == std::numeric_limits< T >::is_signed ) &&
               std::numeric_limits< T >::digits >= std::numeric_limits< S >::digits;
    }
}

template< typename T, Mode Projection >
consteval bool safeStorage()
{
    if constexpr( Shape< T >::kind != Container::scalar )
    {
        return safeStorage< typename Shape< T >::Element, Projection >();
    }
    else
    {
        return !std::is_pointer_v< T > && !std::is_member_pointer_v< T > &&
               ( Projection == Mode::borrowed || !std::same_as< T, std::string_view > );
    }
}

enum class Action
{
    invalid,
    copy,
    ownString,
    borrowString,
    optional,
    vector,
    array,
    object
};

template
<
    typename T,
    typename S,
    Mode ModeValue
>
consteval Action classify()
{
    constexpr auto target = Shape< T >::kind;
    constexpr auto source = Shape< S >::kind;
    if constexpr( target == Container::optional )
    {
        return Action::optional;
    }
    else if constexpr( source == Container::optional )
    {
        return Action::invalid;
    }
    else if constexpr( target == Container::vector && source == Container::vector )
    {
        return Action::vector;
    }
    else if constexpr( target == Container::array && source == Container::array )
    {
        if constexpr( Shape< T >::extent == Shape< S >::extent )
        {
            return Action::array;
        }
        return Action::invalid;
    }
    else if constexpr
    (
        ( std::same_as< T, std::string > || std::same_as< T, std::string_view > ) &&
        (std::same_as< S, std::string > || std::same_as< S, std::string_view >)
    )
    {
        if constexpr( std::same_as< T, std::string > )
        {
            return Action::ownString;
        }
        return ModeValue == Mode::borrowed ? Action::borrowString : Action::invalid;
    }
    else if constexpr
    (
        ( std::same_as< T, S > && (std::is_arithmetic_v< T > || std::is_enum_v< T >)) ||
        widening< T, S >()
    )
    {
        return Action::copy;
    }
    else if constexpr
    (
        std::is_class_v< T > &&
        std::is_class_v< S > &&
        reflection::hasAnnotation< Mappable >( ^^T )
    )
    {
        return Action::object;
    }
    return Action::invalid;
}

template
<
    typename T,
    typename S,
    Mode ModeValue,
    typename LimitsType,
    std::size_t Depth
>
struct ObjectPlan;

template
<
    typename T,
    typename S,
    Mode ModeValue,
    typename LimitsType,
    std::size_t Depth
>
struct ValuePlan
{
    static constexpr auto action = classify< T, S, ModeValue >();
    using SourceElement          = std::conditional_t
    <
        Shape< S >::kind == Container::optional || action == Action::vector || action == Action::array,
        typename Shape< S >::Element,
        S
    >;
    using Child = ValuePlan< typename Shape< T >::Element, SourceElement, ModeValue, LimitsType, Depth + 1 >;

    static constexpr bool fallible = []
    {
        if constexpr( Depth > LimitsType::depth )
        {
            static_assert( Depth <= LimitsType::depth, "mapping: recursive or over-depth projection" );
            return true;
        }
        else if constexpr( action == Action::object )
        {
            return ObjectPlan< T, S, ModeValue, LimitsType, Depth >::fallible;
        }
        else if constexpr
        (
            action == Action::optional ||
            action == Action::vector   ||
            action == Action::array
        )
        {
            return Child::fallible;
        }
        else
        {
            static_assert( action != Action::invalid, "mapping: incompatible field types or unsafe borrowing" );
            return false;
        }
    }();

    static std::optional< T > eval
    (
        const S                    &source,
        const Location             &where,
        errors::Collector< Issue > &issues
    )
    {
        if constexpr
        (
            action == Action::copy      ||
            action == Action::ownString ||
            action == Action::borrowString
        )
        {
            return std::optional< T >( std::in_place, static_cast< T >( source ) );
        }
        else if constexpr( action == Action::optional )
        {
            if constexpr( Shape< S >::kind == Container::optional )
            {
                if( !source )
                {
                    return std::optional< T >( std::in_place );
                }
                if( auto value = Child::eval( *source, where, issues ) )
                {
                    return std::optional< T >( std::in_place, std::move( *value ) );
                }
            }
            else if( auto value = Child::eval( source, where, issues ) )
            {
                return std::optional< T >( std::in_place, std::move( *value ) );
            }
        }
        else if constexpr( action == Action::object )
        {
            return ObjectPlan< T, S, ModeValue, LimitsType, Depth >::eval( source, where, issues );
        }
        else if constexpr( action == Action::vector || action == Action::array )
        {
            T    result{};
            bool valid = true;
            if constexpr( action == Action::vector )
            {
                result.reserve( source.size() );
            }
            std::size_t index = 0;
            for( const auto &element : source )
            {
                if( auto value = Child::eval( element, Location{ &where, {}, index }, issues ) )
                {
                    if constexpr( action == Action::vector )
                    {
                        result.push_back( std::move( *value ) );
                    }
                    else
                    {
                        result[index] = std::move( *value );
                    }
                }
                else
                {
                    valid = false;
                }
                ++index;
            }
            if( valid )
            {
                return result;
            }
        }
        return std::nullopt;
    }
};

template
<
    typename T,
    typename S,
    info Member,
    Mode ModeValue,
    typename LimitsType,
    std::size_t Depth
>
struct FieldPlan
{
    static constexpr auto metadata = parseField( Member, reflection::hasAnnotation< ExplicitFields >( ^^T ) );
    static constexpr auto raw      = type_of( Member );
    using Target                   = [:reflection::unqualifiedType( raw ):];
    static constexpr bool selected = metadata.selected && !metadata.ignored;

    static consteval info findPath()
    {
        if constexpr( selected )
        {
            return sourcePath
            (
                ^^S,
                Member,
                metadata,
                LimitsType::depth
            );
        }
        return {};
    }
    static constexpr auto path = findPath();

private:
    template< typename Input >
    static constexpr bool useFallback = metadata.fallback != info{} && Shape< Input >::kind == Container::optional &&
                                        Shape< Target >::kind != Container::optional && metadata.converter == info{};

    using Collector = errors::Collector< Issue >;

    static Target defaultValue()
    {
        return extract< Target >( metadata.fallback );
    }

    template< typename Input >
    static consteval bool inputFallible()
    {
        if constexpr( metadata.converter != info{} )
        {
            using Adapter = [:metadata.converter:];
            if constexpr( requires( const Input &value ) { Adapter::apply( value ); } )
            {
                using Result = decltype( Adapter::apply( std::declval< const Input & >() ) );
                static_assert
                (
                    std::same_as< Result, Target > || std::same_as< Result, std::expected< Target, Code > >,
                    "mapping: invalid converter result"
                );
                using Function = Result ( * )( const Input & );
                static_assert
                (
                    requires { static_cast< Function >( &Adapter::apply ); },
                    "mapping: converter must accept the exact const source reference"
                );
                return !std::same_as< Result, Target >;
            }
            else
            {
                static_assert
                (
                    requires( const Input &value ) { Adapter::apply( value ); },
                    "mapping: invalid converter input"
                );
                return true;
            }
        }
        else
        {
            using Actual = std::conditional_t< useFallback< Input >, typename Shape< Input >::Element, Input >;
            return ValuePlan< Target, Actual, ModeValue, LimitsType, Depth + 1 >::fallible;
        }
    }

    template< typename Input >
    static std::optional< Target > fromValue
    (
        const Input    &value,
        const Location &where,
        Collector      &issues
    )
    {
        if constexpr( metadata.converter != info{} )
        {
            using Adapter = [:metadata.converter:];
            if constexpr( inputFallible< Input >() )
            {
                auto result = Adapter::apply( value );
                if( !result )
                {
                    issues.add( Issue{ result.error(), where.text() } );
                    return std::nullopt;
                }
                return std::move( *result );
            }
            else
            {
                return Adapter::apply( value );
            }
        }
        else if constexpr( useFallback< Input > )
        {
            if( !value )
            {
                return defaultValue();
            }
            return ValuePlan< Target, typename Shape< Input >::Element, ModeValue, LimitsType, Depth + 1 >::eval
            (
                *value,
                where,
                issues
            );
        }
        else
        {
            return ValuePlan< Target, Input, ModeValue, LimitsType, Depth + 1 >::eval( value, where, issues );
        }
    }

public:
    static constexpr bool fallible = []
    {
        if constexpr( !selected )
        {
            return false;
        }
        else
        {
            static_assert
            (
                !is_const_type( raw ) && !is_reference_type( raw ) && !is_bit_field( Member ),
                "mapping: target member must be an assignable value"
            );
            static_assert
            (
                safeStorage< Target, ModeValue >(),
                "mapping: owning projection cannot contain a pointer or borrowed view"
            );
            static_assert
            (
                metadata.fallback == info{} || metadata.converter == info{},
                "mapping: converter and default conflict"
            );
            if constexpr( metadata.fallback != info{} )
            {
                static_assert
                (
                    reflection::unqualifiedType( type_of( metadata.fallback ) ) == dealias( ^^Target ),
                    "mapping: default must have exact target type"
                );
            }
            if constexpr( path == info{} )
            {
                static_assert( metadata.fallback != info{}, "mapping: missing source field" );
                return false;
            }
            else
            {
                using Steps = [:path:];
                using Input = std::remove_cvref_t< decltype( read( std::declval< const S & >(), Steps{} ) ) >;
                static_assert
                (
                    !metadata.nested ||
                        ( std::is_class_v< Input > && reflection::hasAnnotation< Mappable >( ^^Target ) ),
                    "mapping: Flatten expects a nested mappable target and a source object"
                );
                return inputFallible< Input >();
            }
        }
    }();

    static bool eval
    (
        T              &output,
        const S        &source,
        const Location &parent,
        Collector      &issues
    )
    {
        if constexpr( !selected )
        {
            return true;
        }
        else if constexpr( path == info{} )
        {
            output.[:Member:] = defaultValue();
            return true;
        }
        else
        {
            using Steps                = [:path:];
            static constexpr auto name = identifier_of( Member );
            if( auto value = fromValue( read( source, Steps{} ), Location{ &parent, name }, issues ) )
            {
                output.[:Member:] = std::move( *value );
                return true;
            }
            return false;
        }
    }
};

template
<
    typename T,
    typename S,
    Mode ModeValue,
    typename LimitsType,
    std::size_t Depth
>
struct ObjectPlan
{
    static_assert
    (
        std::is_aggregate_v< T > && std::default_initializable< T >,
        "mapping: target must be a public value aggregate"
    );
    static_assert
    (
        bases_of( ^^T, access_context::unchecked() ).empty(),
        "mapping: target inheritance is not supported"
    );
    static constexpr auto fields = std::define_static_array( reflection::publicFields< T >() );

    static constexpr bool fallible = []
    {
        bool result = false;
        template for( constexpr auto member : fields )
        {
            result |= FieldPlan< T, S, member, ModeValue, LimitsType, Depth >::fallible;
        }
        return result;
    }();

    static std::optional< T > eval
    (
        const S                    &source,
        const Location             &where,
        errors::Collector< Issue > &issues
    )
    {
        T    output{};
        bool valid = true;
        template for( constexpr auto member : fields )
        {
            valid &= FieldPlan< T, S, member, ModeValue, LimitsType, Depth >::eval( output, source, where, issues );
        }
        if( valid )
        {
            return output;
        }
        return std::nullopt;
    }
};

} // namespace mapping::detail

export namespace mapping
{

using Issues = errors::Collected< Issue >;

template
<
    typename Target,
    typename Source,
    Mode Projection = Mode::owned,
    typename Config = Limits<>
>
struct Plan
{
    using Evaluation = detail::ValuePlan< Target, std::remove_cvref_t< Source >, Projection, Config, 0 >;
    static constexpr bool infallible = !Evaluation::fallible;

private:
    static consteval bool validate()
    {
        (void)infallible;
        return true;
    }
    static_assert( validate() );
};

template
<
    typename Target,
    typename Config = Limits<>,
    typename Source
>
std::expected< Target, Issues > map( const Source &source )
{
    using Projection = Plan< Target, Source, Mode::owned, Config >;
    errors::Collector< Issue > issues( Config::issues );
    if( auto value = Projection::Evaluation::eval( source, {}, issues ) )
    {
        return std::move( *value );
    }
    return std::unexpected( std::move( issues ).take() );
}

template
<
    typename Target,
    typename Config = Limits<>,
    typename Source
>
Target project( const Source &source )
{
    using Projection = Plan< Target, Source, Mode::owned, Config >;
    static_assert( Projection::infallible, "mapping: project requires an infallible plan" );
    errors::Collector< Issue > issues( Config::issues );
    return *Projection::Evaluation::eval( source, {}, issues );
}

template
<
    typename Target,
    typename Config = Limits<>,
    typename Source
>
Target borrow( Source &source )
{
    using Projection = Plan< Target, Source, Mode::borrowed, Config >;
    static_assert( Projection::infallible, "mapping: borrow requires an infallible plan" );
    errors::Collector< Issue > issues( Config::issues );
    return *Projection::Evaluation::eval( source, {}, issues );
}

template
<
    typename Target,
    typename Config = Limits<>,
    typename Source
>
    requires( !std::is_lvalue_reference_v< Source > )
Target borrow( Source && ) = delete;

} // namespace mapping
