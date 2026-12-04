module;
#include <concepts>
#include <expected>
#include <meta>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

export module validation:rules;
import :text;
import :groups;
import reflection;

namespace validation
{
namespace detail
{
using namespace std::meta;

template< typename T >
concept Text =
    std::same_as< std::remove_cvref_t< T >, std::string > || std::same_as< std::remove_cvref_t< T >, std::string_view >;

template< typename T >
concept Sized = Text< T > || std::ranges::sized_range< T >;

template< typename T >
concept Number = ( std::integral< std::remove_cvref_t< T > > || std::floating_point< std::remove_cvref_t< T > > ) &&
                 !std::same_as< std::remove_cvref_t< T >, bool >;

template< typename T >
inline constexpr auto fields = std::define_static_array( reflection::publicFields< T >() );

template< typename T >
struct IsOptional : std::false_type
{
};
template< typename T >
struct IsOptional< std::optional< T > > : std::true_type
{
};

std::string join
(
    std::string_view parent,
    std::string_view child
)
{
    return parent.empty() ? std::string( child ) : std::string( parent ) + "." + std::string( child );
}

template< typename T >
void scan
(
    T                &object,
    std::string_view path,
    Errors           &errors,
    Options          options
);

template< typename T >
void nested
(
    T                &object,
    std::string_view path,
    Errors           &errors,
    Options          options
)
{
    if constexpr( IsOptional< std::remove_cvref_t< T > >::value )
    {
        if( object )
        {
            nested
            (
                *object,
                path,
                errors,
                options
            );
        }
    }
    else if constexpr( std::ranges::input_range< T > && !Text< T > )
    {
        std::size_t i = 0;
        for( auto &item : object )
        {
            nested
            (
                item,
                std::string( path ) + "[" + std::to_string( i++ ) + "]",
                errors,
                options
            );
            if( options.fail_fast && !errors.empty() )
            {
                break;
            }
        }
    }
    else
    {
        static_assert
        (
            std::is_class_v< std::remove_cvref_t< T > > && !Text< T >,
            "validation: Nested requires an object or sequence of objects"
        );
        scan
        (
            object,
            path,
            errors,
            options
        );
    }
}

template< info Annotation, typename T >
void apply
(
    T                &value,
    std::string_view path,
    Errors           &errors,
    Options          options
)
{
    constexpr auto kind = typeOfRule( Annotation );
    const auto     fail = [&]
    (
        std::string_view code,
        std::string_view message
    )
    {
        errors.push_back( { std::string( path ), std::string( code ), std::string( message ) } );
    };

    if constexpr( kind == ^^Nested )
    {
        nested
        (
            value,
            path,
            errors,
            options
        );
    }
    else if constexpr( kind == ^^NotBlank )
    {
        static_assert( Text< T >, "validation: NotBlank requires text" );
        if constexpr( Text< T > )
        {
            const auto extent = inspect_text( value );
            if( !extent )
            {
                fail( "invalid_text", "Invalid Unicode text" );
            }
            else if( !extent->trimmed_length )
            {
                fail( "not_blank", "Must contain non-whitespace text" );
            }
        }
    }
    else if constexpr( ( kind == ^^NotEmpty ) && IsOptional< std::remove_cvref_t< T > >::value )
    {
        if( !value )
        {
            fail( "not_empty", "Must contain a value" );
        }
    }
    else if constexpr
    (
        kind == ^^NotEmpty  ||
        kind == ^^MinLength ||
        kind == ^^MaxLength
    )
    {
        static_assert( Sized< T >, "validation: length constraints require text or a sized range" );
        if constexpr( Sized< T > )
        {
            std::size_t length;
            if constexpr( Text< T > )
            {
                const auto extent = inspect_text( value );
                if( !extent )
                {
                    fail( "invalid_text", "Invalid Unicode text" );
                    return;
                }
                length = extent->length;
            }
            else
            {
                length = std::ranges::size( value );
            }
            if constexpr( kind == ^^NotEmpty )
            {
                if( length == 0 )
                {
                    fail( "not_empty", "Must not be empty" );
                }
            }
            else if constexpr( kind == ^^MinLength )
            {
                if( length < extract< MinLength >( Annotation ).value )
                {
                    fail( "min_length", "Text or sequence is too short" );
                }
            }
            else
            {
                if( length > extract< MaxLength >( Annotation ).value )
                {
                    fail( "max_length", "Text or sequence is too long" );
                }
            }
        }
    }
    else if constexpr
    (
        kind == ^^Min      ||
        kind == ^^Max      ||
        kind == ^^Range    ||
        kind == ^^Positive ||
        kind == ^^NonNegative
    )
    {
        static_assert( Number< T >, "validation: numeric constraints require a number" );
        if constexpr( Number< T > )
        {
            if constexpr( kind == ^^Min )
            {
                if( !( value >= extract< Min >( Annotation ).value ) )
                {
                    fail( "min", "Value is below the minimum" );
                }
            }
            else if constexpr( kind == ^^Max )
            {
                if( !( value <= extract< Max >( Annotation ).value ) )
                {
                    fail( "max", "Value exceeds the maximum" );
                }
            }
            else if constexpr( kind == ^^Range )
            {
                constexpr auto limits = extract< Range >( Annotation );
                static_assert( limits.minimum <= limits.maximum, "validation: invalid Range" );
                if( !( value >= limits.minimum && value <= limits.maximum ) )
                {
                    fail( "range", "Value is outside the allowed range" );
                }
            }
            else if constexpr( kind == ^^Positive )
            {
                if( !( value > 0 ) )
                {
                    fail( "positive", "Value must be positive" );
                }
            }
            else
            {
                if( !( value >= 0 ) )
                {
                    fail( "non_negative", "Value must be non-negative" );
                }
            }
        }
    }
    else if constexpr( has_template_arguments( kind ) )
    {
        if constexpr( template_of( kind ) == ^^Custom )
        {
            using Validator = [:template_arguments_of( kind ).front():];
            static_assert
            (
                requires {
                    { Validator::apply( value ) } -> std::same_as< std::expected< void, std::string > >;
                },
                "validation: incompatible custom validator"
            );
            if( auto result = Validator::apply( value ); !result )
            {
                fail( "custom", result.error() );
            }
        }
    }
}

template< info Entity, typename T >
void apply_rules
(
    T &value,
    [[maybe_unused]] std::string_view path,
    Errors &errors,
    [[maybe_unused]] Options options
)
{
    template for( constexpr auto annotation : normalizedRules< Entity > )
    {
        if( !options.fail_fast || errors.empty() )
        {
            apply< annotation >( value, path, errors, options );
        }
    }
}

template< info Field >
consteval info pathAnnotation()
{
    const auto matches = reflection::templateAnnotationFamily( Field, ^^PathName );
    if( matches.size() > 1 )
    {
        throw "validation: duplicate PathName annotation";
    }
    return matches.empty() ? info{} : matches.front();
}

template< info Field >
consteval std::string_view pathName()
{
    constexpr auto annotation = pathAnnotation< Field >();
    if constexpr( annotation == info{} )
    {
        return identifier_of( Field );
    }
    else
    {
        using Label                 = [:remove_cv( type_of( annotation ) ):];
        static constexpr auto label = extract< Label >( annotation );
        static_assert
        (
            std::string_view( label.value ).size() == sizeof( label.value ) - 1 && sizeof( label.value ) > 1,
            "validation: invalid PathName"
        );
        return label.value;
    }
}

template< typename T >
void scan
(
    T                &object,
    std::string_view path,
    Errors           &errors,
    Options          options
)
{
    using Object = std::remove_cvref_t< T >;
    template for( constexpr auto field : fields< Object > )
    {
        if( !options.fail_fast || errors.empty() )
        {
            constexpr auto name = pathName< field >();
            apply_rules< field >( object.[:field:], join( path, name ), errors, options );
        }
    }
    apply_rules< ^^Object >( object, path, errors, options );
}

} // namespace detail
} // namespace validation

export namespace validation
{

/// Validates in field declaration and annotation order, then checks object-level rules.
template< typename T >
std::expected< void, Errors > validate
(
    T &object,
    Options options = {}
)
{
    Errors errors;
    detail::scan
    (
        object,
        {},
        errors,
        options
    );
    if( !errors.empty() )
    {
        return std::unexpected( std::move( errors ) );
    }
    return {};
}

template< typename Group, typename T >
std::expected< void, Errors > validateValue
(
    T &value,
    std::string_view path = {},
    Options options = {}
)
{
    Errors                errors;
    static constexpr auto selected = normalizedGroupRules< Group >;
    template for( constexpr auto rule : selected )
    {
        if( !options.fail_fast || errors.empty() )
        {
            detail::apply< rule >( value, path, errors, options );
        }
    }
    if( !errors.empty() )
    {
        return std::unexpected( std::move( errors ) );
    }
    return {};
}

} // namespace validation
