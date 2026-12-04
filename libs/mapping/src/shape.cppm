module;
#include <cstddef>
#include <meta>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

export module mapping:shape;
import :metadata;
import reflection;

namespace mapping::detail
{

using namespace std::meta;

template< info... Steps >
struct Path
{
};

consteval bool identifier( std::string_view name )
{
    const auto alpha = []( char ch )
    {
        return ( ch >= 'a' && ch <= 'z' ) || ( ch >= 'A' && ch <= 'Z' ) || ch == '_';
    };
    if( name.empty() || !alpha( name.front() ) )
    {
        return false;
    }
    for( char ch : name )
    {
        if( !alpha( ch ) && !( ch >= '0' && ch <= '9' ) )
        {
            return false;
        }
    }
    return true;
}

consteval info inspectPath
(
    info             source,
    std::string_view path,
    std::size_t      limit
)
{
    std::vector< info > steps;
    while( true )
    {
        if( steps.size() >= limit )
        {
            throw "mapping: source path exceeds configured depth";
        }
        const auto dot  = path.find( '.' );
        const auto name = path.substr( 0, dot );
        if( !identifier( name ) )
        {
            throw "mapping: invalid path component";
        }
        if( !is_class_type( source ) || !is_complete_type( source ) )
        {
            throw "mapping: source path crosses a non-object field";
        }
        info match{};
        for( auto field : nonstatic_data_members_of( source, access_context::unprivileged() ) )
        {
            if( !has_identifier( field ) || identifier_of( field ) != name )
            {
                continue;
            }
            if( match != info{} )
            {
                throw "mapping: ambiguous source field";
            }
            match = field;
        }
        if( match == info{} )
        {
            return {};
        }
        if( is_bit_field( match ) || is_reference_type( type_of( match ) ) )
        {
            throw "mapping: source field must be an ordinary value member";
        }
        steps.push_back( reflect_constant( match ) );
        if( dot == std::string_view::npos )
        {
            break;
        }
        source = reflection::unqualifiedType( type_of( match ) );
        path.remove_prefix( dot + 1 );
    }
    return substitute( ^^Path, steps );
}

template
<
    typename Object,
    info Head,
    info... Tail
>
decltype( auto ) read
(
    const Object &object,
    Path< Head, Tail... >
)
{
    if constexpr( sizeof...( Tail ) == 0 )
    {
        return ( object.[:Head:] );
    }
    else
    {
        return read( object.[:Head:], Path< Tail... >{} );
    }
}

struct FieldMetadata
{
    bool selected;
    bool ignored;
    bool required;
    bool nested;
    info sourceName;
    info fallback;
    info converter;
};

consteval auto parseField
(
    info field,
    bool explicitSelection
)
{
    FieldMetadata metadata{ !explicitSelection, false, false, false, {}, {}, {} };
    bool          enabled = false;
    for( auto a : reflection::annotations( field ) )
    {
        const auto type = reflection::unqualifiedType( type_of( a ) );
        if( type == ^^Field )
        {
            if( enabled )
            {
                throw "mapping: duplicate field marker";
            }
            metadata.selected = enabled = true;
        }
        else if( type == ^^Ignore )
        {
            if( metadata.ignored )
            {
                throw "mapping: duplicate ignore marker";
            }
            metadata.ignored = true;
        }
        else if( type == ^^Required )
        {
            if( metadata.required )
            {
                throw "mapping: duplicate required marker";
            }
            metadata.required = true;
        }
        else if( type == ^^From || type == ^^Flatten )
        {
            if( metadata.sourceName != info{} )
            {
                throw "mapping: conflicting source paths";
            }
            metadata.sourceName = a;
            metadata.nested     = type == ^^Flatten;
        }
        else if( has_template_arguments( type ) )
        {
            const auto family = template_of( type );
            if( family == ^^Default )
            {
                if( metadata.fallback != info{} )
                {
                    throw "mapping: duplicate default";
                }
                metadata.fallback = template_arguments_of( type ).front();
            }
            if( family == ^^Converter )
            {
                if( metadata.converter != info{} )
                {
                    throw "mapping: duplicate converter";
                }
                metadata.converter = template_arguments_of( type ).front();
            }
        }
    }
    const bool customization = metadata.sourceName != info{} || metadata.fallback != info{} ||
                               metadata.converter != info{} || metadata.required;
    if
    (
        ( metadata.ignored && ( enabled || customization ) ) ||
        ( !metadata.selected && customization )              ||
        ( metadata.required && metadata.fallback != info{} ) ||
        ( metadata.nested && metadata.converter != info{} )
    )
    {
        throw "mapping: conflicting field metadata";
    }
    return metadata;
}

consteval info sourcePath
(
    info          source,
    info          member,
    FieldMetadata metadata,
    std::size_t   limit
)
{
    if( metadata.sourceName == info{} )
    {
        return inspectPath
        (
            source,
            identifier_of( member ),
            limit
        );
    }
    if( metadata.nested )
    {
        const auto marker = extract< Flatten >( metadata.sourceName );
        return inspectPath
        (
            source,
            marker.group.view(),
            limit
        );
    }
    const auto marker = extract< From >( metadata.sourceName );
    return inspectPath
    (
        source,
        marker.path.view(),
        limit
    );
}

} // namespace mapping::detail
