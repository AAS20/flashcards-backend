module;
#include <algorithm>
#include <cstddef>
#include <meta>
#include <optional>
#include <vector>

export module validation:groups;
import :text;
import reflection;

export namespace validation
{
template< auto... Rules >
struct RuleSet
{
};

template< typename Group >
struct Use
{
};

/// Opt a concrete provider type into annotation-based rule expansion.
struct RuleSource
{
};
}

namespace validation::detail
{
using namespace std::meta;

consteval info typeOfRule( info value )
{
    return reflection::unqualifiedType( type_of( value ) );
}

consteval bool isRule( info type )
{
    if
    (
        type == ^^NotBlank    ||
        type == ^^NotEmpty    ||
        type == ^^MinLength   ||
        type == ^^MaxLength   ||
        type == ^^Min         ||
        type == ^^Max         ||
        type == ^^Range       ||
        type == ^^Positive    ||
        type == ^^NonNegative ||
        type == ^^Nested
    )
    {
        return true;
    }
    return has_template_arguments( type ) && template_of( type ) == ^^Custom;
}

struct RuleExpansion
{
    std::vector< info > active;
    std::vector< info > output;
};

consteval void expandGroup
(
    info          group,
    RuleExpansion &state
);

consteval void appendRule
(
    info          value,
    RuleExpansion &state,
    bool          exact
)
{
    const auto type = typeOfRule( value );
    if( has_template_arguments( type ) && template_of( type ) == ^^Use )
    {
        expandGroup( dealias( template_arguments_of( type ).front() ), state );
    }
    else if( isRule( type ) )
    {
        if( std::ranges::contains( state.output, type, typeOfRule ) )
        {
            throw "validation: duplicate rule";
        }
        state.output.push_back( value );
    }
    else if( exact && type != ^^RuleSource )
    {
        throw "validation: unsupported rule in group";
    }
}

consteval void expandGroup
(
    info          group,
    RuleExpansion &state
)
{
    if( std::ranges::contains( state.active, group ) )
    {
        throw "validation: cyclic rule groups";
    }
    if( state.active.size() >= 32 )
    {
        throw "validation: rule group expansion limit exceeded";
    }
    state.active.push_back( group );
    if( has_template_arguments( group ) && template_of( group ) == ^^RuleSet )
    {
        for( auto value : template_arguments_of( group ) )
        {
            appendRule
            (
                value,
                state,
                true
            );
        }
    }
    else if( is_class_type( group ) && reflection::annotationsOf< RuleSource >( group ).size() == 1 )
    {
        for( auto value : reflection::annotations( group ) )
        {
            appendRule
            (
                value,
                state,
                true
            );
        }
    }
    else
    {
        throw "validation: invalid rule group";
    }
    state.active.pop_back();
}

consteval void checkBounds( const std::vector< info > &rules )
{
    std::optional< long double > minimum;
    std::optional< long double > maximum;
    std::optional< std::size_t > minLength;
    std::optional< std::size_t > maxLength;
    bool                         range          = false;
    bool                         explicitBounds = false;
    bool                         nonnegative    = false;
    for( auto value : rules )
    {
        const auto type = typeOfRule( value );
        if( type == ^^Min )
        {
            minimum        = extract< Min >( value ).value;
            explicitBounds = true;
        }
        else if( type == ^^Max )
        {
            maximum        = extract< Max >( value ).value;
            explicitBounds = true;
        }
        else if( type == ^^Range )
        {
            const auto checked = extract< Range >( value );
            if( !( checked.minimum <= checked.maximum ) )
            {
                throw "validation: invalid Range";
            }
            range = true;
        }
        else if( type == ^^MinLength )
        {
            minLength = extract< MinLength >( value ).value;
        }
        else if( type == ^^MaxLength )
        {
            maxLength = extract< MaxLength >( value ).value;
        }
        else if( type == ^^Positive || type == ^^NonNegative )
        {
            nonnegative = true;
        }
    }
    if
    (
        ( range && ( explicitBounds || nonnegative ) )      ||
        ( minimum && *minimum != *minimum )                 ||
        ( maximum && *maximum != *maximum )                 ||
        ( minimum && maximum && !( *minimum <= *maximum ) ) ||
        ( minLength && maxLength && *minLength > *maxLength )
    )
    {
        throw "validation: conflicting bounds";
    }
}

template< info Entity >
consteval auto fromEntity()
{
    RuleExpansion state;
    for( auto value : reflection::annotations( Entity ) )
    {
        appendRule
        (
            value,
            state,
            false
        );
    }
    checkBounds( state.output );
    return state.output;
}

template< typename Group >
consteval auto fromGroup()
{
    RuleExpansion state;
    expandGroup( dealias( ^^Group ), state );
    checkBounds( state.output );
    return state.output;
}
}

export namespace validation
{
/// The same ordered normalized rule sequence drives runtime validation and schema hints.
template< std::meta::info Entity >
inline constexpr auto normalizedRules = std::define_static_array( detail::fromEntity< Entity >() );
template< typename Group >
inline constexpr auto normalizedGroupRules = std::define_static_array( detail::fromGroup< Group >() );
}
