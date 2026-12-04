module;
#include <json/json.h>

#include <charconv>
#include <expected>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

export module openapi;
import serialization;

export namespace openapi
{

enum class IssueCode
{
    invalidSchema,
    duplicateSchema,
    unresolvedReference
};

struct Issue
{
    IssueCode   code;
    std::string detail;
};

namespace detail
{
template
<
    typename Type,
    json::Direction Direction,
    typename Hints
>
inline constexpr unsigned char schemaKey = 0;
}

class Catalog
{
public:
    explicit Catalog( Json::Value &schemas )
        : m_schemas( schemas )
    {
    }

    template
    <
        typename Type,
        json::Direction Direction,
        typename Hints
    >
    std::expected< void, Issue > use
    (
        std::string name,
        const Hints &hints
    )
    {
        const auto *const key      = &detail::schemaKey< Type, Direction, Hints >;
        const auto        existing = m_keys.find( name );
        if( existing != m_keys.end() )
        {
            if( existing->second == key )
            {
                return {};
            }
            return std::unexpected( Issue{ IssueCode::duplicateSchema, std::move( name ) } );
        }
        auto schema = json::schema_of< Type, Direction, Hints >( hints );
        if( !schema || !schema->isObject() )
        {
            return std::unexpected( Issue{ IssueCode::invalidSchema, std::move( name ) } );
        }
        m_schemas[name] = std::move( *schema );
        m_keys.emplace( std::move( name ), key );
        return {};
    }

private:
    Json::Value                                                &m_schemas;
    std::map< std::string, const unsigned char *, std::less<> > m_keys;
};

inline Json::Value reference( std::string address )
{
    Json::Value result( Json::objectValue );
    result["$ref"] = std::move( address );
    return result;
}

inline bool resolves
(
    const Json::Value &document,
    std::string_view  reference
)
{
    if( !reference.starts_with( "#/" ) )
    {
        return false;
    }
    const Json::Value *cursor = &document;
    reference.remove_prefix( 2 );
    for( ;; )
    {
        const auto  stop = reference.find( '/' );
        const auto  raw  = reference.substr( 0, stop );
        std::string token;
        for( std::size_t index = 0; index < raw.size(); ++index )
        {
            if( raw[index] != '~' )
            {
                token += raw[index];
                continue;
            }
            ++index;
            if( index == raw.size() || ( raw[index] != '0' && raw[index] != '1' ) )
            {
                return false;
            }
            token += raw[index] == '0' ? '~' : '/';
        }
        if( cursor->isObject() && cursor->isMember( token ) )
        {
            cursor = &( *cursor )[token];
        }
        else if( cursor->isArray() )
        {
            Json::ArrayIndex elem{};
            const auto [end, error] = std::from_chars( token.data(), token.data() + token.size(), elem );
            if
            (
                error != std::errc{}               ||
                end != token.data() + token.size() ||
                elem >= cursor->size()
            )
            {
                return false;
            }
            cursor = &( *cursor )[elem];
        }
        else
        {
            return false;
        }
        if( stop == std::string_view::npos )
        {
            return true;
        }
        reference.remove_prefix( stop + 1 );
    }
}

inline std::expected< void, Issue > validateReferences( const Json::Value &document )
{
    auto scan = [&]( auto &&self, const Json::Value &node ) -> std::expected< void, Issue >
    {
        if( node.isObject() && node.isMember( "$ref" ) )
        {
            if( !node["$ref"].isString() || !resolves( document, node["$ref"].asString() ) )
            {
                return std::unexpected
                (
                    Issue{ IssueCode::unresolvedReference,
                        node["$ref"].isString() ? node["$ref"].asString() : "<not a string>" }
                );
            }
        }
        if( node.isObject() || node.isArray() )
        {
            for( const auto &child : node )
            {
                if( auto result = self( self, child ); !result )
                {
                    return result;
                }
            }
        }
        return {};
    };
    return scan( scan, document );
}

} // namespace openapi
