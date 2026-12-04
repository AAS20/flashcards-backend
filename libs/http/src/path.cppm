module;
#include <array>
#include <cstddef>
#include <string>
#include <string_view>

export module http.descriptors:path;

export namespace http
{

struct Text
{
    static constexpr std::size_t capacity = 1024;
    char                         bytes[capacity]{};
    std::size_t                  length{};

    consteval Text( std::string_view value )
        : length( value.size() )
    {
        if( value.size() >= capacity )
        {
            throw "http: annotation text exceeds capacity";
        }
        for( std::size_t i = 0; i < value.size(); ++i )
        {
            bytes[i] = value[i];
        }
    }

    template< std::size_t Size >
    consteval Text( const char ( &value )[Size] )
        : Text( std::string_view( value, Size - 1 ) )
    {
    }

    constexpr auto view() const &
    {
        return length < capacity ? std::string_view( bytes, length ) : std::string_view{};
    }

    std::string_view view() const && = delete;
};

enum class SegmentKind
{
    literal,
    placeholder
};

struct Segment
{
    SegmentKind kind{};
    std::size_t offset{};
    std::size_t length{};
};

struct PathShape
{
    static constexpr std::size_t       maxSegments     = 16;
    static constexpr std::size_t       maxPlaceholders = 4;
    std::array< Segment, maxSegments > segments{};
    std::size_t                        count{};
    std::size_t                        placeholders{};
    bool                               trailingSlash{};

    constexpr std::string_view spelling
    (
        std::string_view path,
        std::size_t      index
    ) const
    {
        return path.substr( segments[index].offset, segments[index].length );
    }
};

constexpr bool isAlpha( char ch )
{
    return ( ch >= 'A' && ch <= 'Z' ) || ( ch >= 'a' && ch <= 'z' );
}

constexpr bool isDigit( char ch )
{
    return ch >= '0' && ch <= '9';
}

constexpr bool isIdentifier( std::string_view value )
{
    if( value.empty() || !( isAlpha( value.front() ) || value.front() == '_' ) )
    {
        return false;
    }
    for( char ch : value )
    {
        if
        (
            !isAlpha( ch ) &&
            !isDigit( ch ) &&
            ch != '_'
        )
        {
            return false;
        }
    }
    return true;
}

consteval PathShape parsePath( std::string_view path )
{
    if( !path.starts_with( '/' ) || path.size() > 255 )
    {
        throw "http: invalid absolute route path";
    }
    PathShape result;
    result.trailingSlash = path.size() > 1 && path.ends_with( '/' );
    std::size_t start    = 1;
    while( start < path.size() )
    {
        auto end = path.find( '/', start );
        if( end == std::string_view::npos )
        {
            end = path.size();
        }
        if( end == start || result.count == PathShape::maxSegments )
        {
            throw "http: empty or excessive route segments";
        }
        const auto token = path.substr( start, end - start );
        Segment    segment{ SegmentKind::literal, start, token.size() };
        if( token.starts_with( '{' ) && token.ends_with( '}' ) )
        {
            const auto name = token.substr( 1, token.size() - 2 );
            if( !isIdentifier( name ) )
            {
                throw "http: invalid placeholder identifier";
            }
            if( result.placeholders == PathShape::maxPlaceholders )
            {
                throw "http: excessive route placeholders";
            }
            for( std::size_t index = 0; index < result.count; ++index )
            {
                if( result.segments[index].kind == SegmentKind::placeholder && result.spelling( path, index ) == name )
                {
                    throw "http: repeated placeholder name";
                }
            }
            segment = { SegmentKind::placeholder, start + 1, name.size() };
            ++result.placeholders;
        }
        else
        {
            if( token == "." || token == ".." )
            {
                throw "http: invalid literal route segment";
            }
            for( char ch : token )
            {
                if
                (
                    !isAlpha( ch ) &&
                    !isDigit( ch ) &&
                    ch != '.'      &&
                    ch != '_'      &&
                    ch != '~'      &&
                    ch != '-'
                )
                {
                    throw "http: invalid literal route segment";
                }
            }
        }
        result.segments[result.count++] = segment;
        start                           = end + 1;
    }
    return result;
}

constexpr bool routesOverlap
(
    std::string_view left,
    PathShape        leftShape,
    std::string_view right,
    PathShape        rightShape
)
{
    if( leftShape.count != rightShape.count || leftShape.trailingSlash != rightShape.trailingSlash )
    {
        return false;
    }
    for( std::size_t index = 0; index < leftShape.count; ++index )
    {
        if
        (
            leftShape.segments[index].kind == SegmentKind::literal  &&
            rightShape.segments[index].kind == SegmentKind::literal &&
            leftShape.spelling( left, index ) != rightShape.spelling( right, index )
        )
        {
            return false;
        }
    }
    return true;
}

/// Translation for the transport adapter only. Named paths remain canonical.
inline std::string positionalPattern
(
    std::string_view path,
    PathShape        shape
)
{
    std::string result;
    std::size_t index = 0;
    for( std::size_t segment = 0; segment < shape.count; ++segment )
    {
        result += '/';
        if( shape.segments[segment].kind == SegmentKind::placeholder )
        {
            result += '{';
            result += std::to_string( ++index );
            result += '}';
        }
        else
        {
            result += shape.spelling( path, segment );
        }
    }
    if( result.empty() || shape.trailingSlash )
    {
        result += '/';
    }
    return result;
}

} // namespace http
