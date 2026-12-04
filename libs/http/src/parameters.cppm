module;
#include <algorithm>
#include <cstddef>
#include <meta>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

export module http.descriptors:parameters;
import :path;
import :annotations;

namespace http::detail
{

using namespace std::meta;

struct Parameter
{
    info   type;
    Source source = Source::unknown;
    Text   name{ "" };
    bool   optional     = false;
    bool   hasDefault   = false;
    info   defaultValue = ^^void;
};

consteval auto canonicalType( info declaration )
{
    return dealias( remove_cvref( type_of( declaration ) ) );
}

consteval bool headerName( std::string_view value )
{
    if( value.empty() )
    {
        return false;
    }
    for( char ch : value )
    {
        if
        (
            !isAlpha( ch ) &&
            !isDigit( ch ) &&
            ch != '-'      &&
            ch != '_'
        )
        {
            return false;
        }
    }
    return true;
}

constexpr bool sameName
(
    Source           source,
    std::string_view left,
    std::string_view right
)
{
    if( source != Source::header )
    {
        return left == right;
    }
    if( left.size() != right.size() )
    {
        return false;
    }
    const auto lower = []( char ch )
    {
        return ch >= 'A' && ch <= 'Z' ? ch + 'a' - 'A' : ch;
    };
    for( std::size_t position = 0; position < left.size(); ++position )
    {
        if( lower( left[position] ) != lower( right[position] ) )
        {
            return false;
        }
    }
    return true;
}

consteval Parameter parameter( info declaration )
{
    Parameter  result{ dealias( type_of( declaration ) ) };
    const auto bare     = canonicalType( declaration );
    const auto selected = [&]( Source source, Text name = Text{ "" } ) consteval
    {
        if( result.source != Source::unknown )
        {
            throw "http: multiple parameter sources";
        }
        result.source = source;
        result.name   = name;
    };
    for( auto annotation : annotations_of( declaration ) )
    {
        const auto type = canonicalType( annotation );
        if( type == ^^Path )
        {
            selected( Source::path, extract< Path >( annotation ).name );
        }
        else if( type == ^^Query )
        {
            selected( Source::query, extract< Query >( annotation ).name );
        }
        else if( type == ^^Header )
        {
            selected( Source::header, extract< Header >( annotation ).name );
        }
        else if( type == ^^Cookie )
        {
            selected( Source::cookie, extract< Cookie >( annotation ).name );
        }
        else if( type == ^^Body )
        {
            selected( Source::body );
        }
        else if( type == ^^Inject )
        {
            selected( Source::inject );
        }
        else if( has_template_arguments( type ) && template_of( type ) == ^^Default )
        {
            if( result.hasDefault )
            {
                throw "http: duplicate parameter default";
            }
            result.hasDefault   = true;
            result.defaultValue = template_arguments_of( type ).front();
        }
    }

    if( result.source == Source::unknown )
    {
        throw "http: missing explicit parameter source";
    }
    result.optional      = has_template_arguments( bare ) && template_of( bare ) == ^^std::optional;
    const auto valueType = result.optional ? dealias( template_arguments_of( bare ).front() ) : bare;
    if
    (
        result.hasDefault &&
        ( result.source == Source::inject || result.source == Source::path ||
                                 result.source == Source::body || canonicalType( result.defaultValue ) != valueType )
    )
    {
        throw "http: invalid parameter default";
    }
    if( result.source == Source::inject )
    {
        if( !is_lvalue_reference_type( result.type ) || is_volatile_type( remove_reference( result.type ) ) )
        {
            throw "http: injection requires a nonvolatile lvalue reference";
        }
    }
    else if
    (
        is_rvalue_reference_type( result.type ) ||
        ( is_lvalue_reference_type( result.type ) && !is_const_type( remove_reference( result.type ) ) )
    )
    {
        throw "http: transport parameter cannot be a mutable or rvalue reference";
    }
    if( result.source == Source::path && result.optional )
    {
        throw "http: path parameter cannot be optional";
    }
    if( result.source == Source::header ? !headerName( result.name.view() )
                                        : ( result.source != Source::body && result.source != Source::inject &&
                                              !isIdentifier( result.name.view() ) ) )
    {
        throw "http: invalid parameter wire name";
    }
    if
    (
        result.source != Source::body   &&
        result.source != Source::inject &&
        !( is_integral_type( valueType ) || valueType == dealias( ^^std::string ) )
    )
    {
        throw "http: unsupported scalar parameter type";
    }
    return result;
}

consteval auto parameters
(
    info      function,
    Route     route,
    PathShape shape
)
{
    std::vector< Parameter > result;
    for( auto declaration : parameters_of( function ) )
    {
        auto slot = parameter( declaration );
        for( const auto &prior : result )
        {
            if
            (
                slot.source == prior.source &&
                ( slot.source != Source::inject ? sameName( slot.source, prior.name.view(), slot.name.view() )
                                                : remove_cvref( slot.type ) == remove_cvref( prior.type ) )
            )
            {
                throw "http: duplicate parameter binding";
            }
        }
        if( slot.source == Source::body && ( route.method == Method::get || route.method == Method::remove ) )
        {
            throw "http: body not allowed for this method";
        }
        bool found = false;
        for( std::size_t index = 0; index < shape.count; ++index )
        {
            if
            (
                shape.segments[index].kind == SegmentKind::placeholder &&
                shape.spelling( route.path.view(), index ) == slot.name.view()
            )
            {
                found = true;
            }
        }
        if( slot.source == Source::path && !found )
        {
            throw "http: unbound path parameter";
        }
        result.push_back( slot );
    }
    for( std::size_t index = 0; index < shape.count; ++index )
    {
        if( shape.segments[index].kind != SegmentKind::placeholder )
        {
            continue;
        }
        const auto name = shape.spelling( route.path.view(), index );
        if( !std::ranges::any_of
        (
            result,
            [&]( const auto &slot ) consteval
                {
                    return slot.source == Source::path && slot.name.view() == name;
                }
        ) )
        {
            throw "http: missing binding for route placeholder";
        }
    }
    return result;
}

} // namespace http::detail
