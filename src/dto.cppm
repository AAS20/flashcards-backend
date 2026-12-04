module;
#include <json/json.h>

#include <expected>
#include <map>
#include <meta>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

export module flashcards.presentation.dto;
import reflection;
import http.descriptors;
import mapping;
import flashcards.application.requests;
import serialization;
import validation;

export namespace flashcards::wire
{

struct Timestamp
{
};
struct HealthStatus
{
};

struct[[
    = json::Deserializable{},
    = ::http::SchemaName{ "DeckInput" }
]]
DeckInput
{
    [[
        = json::Required{},
        = validation::Use< rules::DeckNameRules >{}
    ]]
    std::string name;
    [[
        = json::Default{ json::FixedString{ "" } },
        = validation::Use< rules::DeckDescriptionRules >{}
    ]]
    std::string             description;
};

struct[[
    = json::Deserializable{},
    = ::http::SchemaName{ "CardInput" }
]]
CardInput
{
    [[
        = json::Required{},
        = validation::Use< rules::CardTextRules >{}
    ]]
    std::string question;
    [[
        = json::Required{},
        = validation::Use< rules::CardTextRules >{}
    ]]
    std::string answer;
};

struct[[
    = json::Deserializable{},
    = ::http::SchemaName{ "ReviewInput" }
]]
ReviewInput
{
    [[
        = json::Required{},
        = validation::Use< rules::UuidRules >{},
        = json::Name( "request_id" )
    ]]
    std::string                            requestId;
    [[
        = json::Required{},
        = validation::Use< rules::IdentifierRules >{}
    ]]
    Id revision;
    [[= json::Required{}]]
    bool                                                remembered;
};

struct[[
    = json::Serializable{},
    = json::ExplicitFields{},
    = mapping::Mappable{},
    = mapping::ExplicitFields{},
    = ::http::SchemaName{ "Deck" }
]]
Deck
{
    [[
        = json::Field{},
        = mapping::Field{},
        = validation::Use< rules::IdentifierRules >{}
    ]]
    Id        id;
    [[
        = json::Field{},
        = mapping::Field{},
        = validation::Use< rules::DeckNameRules >{}
    ]]
    std::string name;
    [[
        = json::Field{},
        = mapping::Field{},
        = validation::Use< rules::DeckDescriptionRules >{}
    ]]
    std::string                              description;
    [[
        = json::Field{},
        = mapping::Field{},
        = Timestamp{},
        = json::Name( "created_at" )
    ]]
    std::string createdAt;
    [[
        = json::Field{},
        = mapping::Field{},
        = Timestamp{},
        = json::Name( "updated_at" )
    ]]
    std::string updatedAt;
};

struct[[
    = json::Serializable{},
    = json::ExplicitFields{},
    = mapping::Mappable{},
    = mapping::ExplicitFields{},
    = ::http::SchemaName{ "Card" }
]]
Card
{
    [[
        = json::Field{},
        = mapping::Field{},
        = validation::Use< rules::IdentifierRules >{}
    ]]
    Id        id;
    [[
        = json::Field{},
        = mapping::Field{},
        = validation::Use< rules::IdentifierRules >{},
        = json::Name( "deck_id" )
    ]]
    Id                                                                                              deckId;
    [[
        = json::Field{},
        = mapping::Field{},
        = validation::Use< rules::CardTextRules >{}
    ]]
    std::string question;
    [[
        = json::Field{},
        = mapping::Field{},
        = validation::Use< rules::CardTextRules >{}
    ]]
    std::string answer;
    [[
        = json::Field{},
        = mapping::Field{},
        = validation::Use< rules::IdentifierRules >{}
    ]]
    Id        revision;
    [[
        = json::Field{},
        = mapping::Field{},
        = Timestamp{},
        = json::Name( "created_at" )
    ]]
    std::string createdAt;
    [[
        = json::Field{},
        = mapping::Field{},
        = Timestamp{},
        = json::Name( "updated_at" )
    ]]
    std::string updatedAt;
};

struct[[
    = json::Serializable{},
    = json::ExplicitFields{},
    = mapping::Mappable{},
    = mapping::ExplicitFields{},
    = ::http::SchemaName{ "Review" }
]]
Review
{
    [[
        = json::Field{},
        = mapping::Field{},
        = validation::Use< rules::IdentifierRules >{}
    ]]
    Id         id;
    [[
        = json::Field{},
        = mapping::Field{},
        = validation::Use< rules::IdentifierRules >{},
        = json::Name( "card_id" )
    ]]
    Id                                                                                               cardId;
    [[
        = json::Field{},
        = mapping::Field{},
        = validation::Use< rules::UuidRules >{},
        = json::Name( "request_id" )
    ]]
    std::string                                                                                      requestId;
    [[
        = json::Field{},
        = mapping::Field{}
    ]]
    bool                                                      remembered;
    [[
        = json::Field{},
        = mapping::Field{},
        = Timestamp{},
        = json::Name( "reviewed_at" )
    ]]
    std::string reviewedAt;
};

struct[[
    = json::Serializable{},
    = json::ExplicitFields{},
    = mapping::Mappable{},
    = mapping::ExplicitFields{},
    = ::http::SchemaName{ "Statistics" }
]]
Statistics
{
    [[
        = json::Field{},
        = mapping::Field{},
        = validation::NonNegative{}
    ]]
    Id                              total;
    [[
        = json::Field{},
        = mapping::Field{},
        = validation::NonNegative{},
        = json::Name( "new_count" )
    ]]
    Id newCount;
    [[
        = json::Field{},
        = mapping::Field{},
        = validation::NonNegative{},
        = json::Name( "remembered_count" )
    ]]
    Id rememberedCount;
    [[
        = json::Field{},
        = mapping::Field{},
        = validation::NonNegative{},
        = json::Name( "forgotten_count" )
    ]]
    Id  forgottenCount;
    [[
        = json::Field{},
        = mapping::Field{},
        = validation::NonNegative{},
        = json::Name( "review_count" )
    ]]
    Id     reviewCount;
};

struct[[
    = json::Serializable{},
    = json::ExplicitFields{},
    = ::http::SchemaName{ "Health" }
]]
Health
{
    [[
        = json::Field{},
        = HealthStatus{}
    ]]
    std::string_view status = "ok";
};

struct[[
    = json::Serializable{},
    = json::ExplicitFields{},
    = ::http::SchemaName{ "Error" }
]]
Error
{
    [[= json::Field{}]]
    std::string                                                                   code;
    [[= json::Field{}]]
    std::string                                                                   message;
    [[
        = json::Field{},
        = json::OmitIfNull{}
    ]]
    std::optional< std::map< std::string, std::string > > fields;
};

/// Converts application validation and format annotations to applicable JSON Schema constraints.
/// Text normalization and whitespace rules are enforced by the domain and need no schema duplicate.
struct SchemaHints
{
    json::Direction direction;

    template< std::meta::info Field >
    void operator()( Json::Value &schema ) const
    {
        using namespace std::meta;
        static constexpr auto labels = std::define_static_array( annotations_of( Field ) );
        template for( constexpr auto annotation : labels )
        {
            constexpr auto type = remove_cv( type_of( annotation ) );
            if constexpr( type == ^^Timestamp )
            {
                schema["format"] = "date-time";
            }
            else if constexpr( type == ^^HealthStatus )
            {
                schema["const"] = "ok";
            }
        }
        template for( constexpr auto annotation : validation::normalizedRules< Field > )
        {
            applyRule< annotation >( schema );
        }
    }

    template< std::meta::info Annotation >
    void applyRule( Json::Value &schema ) const
    {
        using namespace std::meta;
        constexpr auto type = dealias( remove_cv( type_of( Annotation ) ) );
        if constexpr( type == ^^validation::NonNegative )
        {
            schema["minimum"] = 0;
        }
        else if constexpr( has_template_arguments( type ) )
        {
            if constexpr( template_of( type ) == ^^validation::Custom )
            {
                using Rule = [:template_arguments_of( type ).front():];
                if constexpr( requires {
                                  Rule::maxLength;
                                  Rule::required;
                              } )
                {
                    if( direction == json::Direction::input && Rule::required )
                    {
                        schema["x-normalizedMaxLength"] = Json::UInt64( Rule::maxLength );
                        schema["description"]           = "Длина проверяется после удаления внешних пробелов";
                    }
                    else
                    {
                        schema["maxLength"] = Json::UInt64( Rule::maxLength );
                    }
                    if constexpr( Rule::required )
                    {
                        schema["minLength"] = 1;
                    }
                }
                else if constexpr( requires {
                                       Rule::minimum;
                                       Rule::maximum;
                                   } )
                {
                    schema["minimum"] = Json::Int64( Rule::minimum );
                    schema["maximum"] = Json::Int64( Rule::maximum );
                }
                else if constexpr( type == ^^validation::Custom< rules::Uuid > )
                {
                    schema["format"]  = "uuid";
                    schema["pattern"] = "^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$";
                }
            }
        }
    }
};

} // namespace flashcards::wire

export namespace flashcards::wire
{

/// Opt-in adapter for the underlying scalar; raw HTTP DTOs remain unchanged.
template< typename Strong >
struct ValidatedScalarCodec
{
    using Value = typename Strong::underlying_type;

    static json::Result< Json::Value > serialize( const Strong &value )
    {
        return json::serialize( value.get() );
    }

    static json::Result< Strong > deserialize( const Json::Value &input )
    {
        auto decoded = json::deserialize< Value >( input );
        if( !decoded )
        {
            return std::unexpected( std::move( decoded.error() ) );
        }
        auto checked = Strong::create( std::move( *decoded ) );
        if( checked )
        {
            return std::move( *checked );
        }
        json::Error issues;
        for( auto &issue : checked.error() )
        {
            issues.push_back( { json::Code::custom, std::move( issue.path ), {}, {}, std::move( issue.message ) } );
        }
        return std::unexpected( std::move( issues ) );
    }

    static Json::Value schema( json::Direction direction )
    {
        auto underlying = direction == json::Direction::input ? json::schema_of< Value, json::Direction::input >()
                                                              : json::schema_of< Value, json::Direction::output >();
        if( !underlying )
        {
            throw std::logic_error( "Strong value scalar schema is unavailable" );
        }
        const SchemaHints hints{ direction };
        template for( constexpr auto annotation : validation::normalizedGroupRules< typename Strong::rule_group > )
        {
            hints.template applyRule< annotation >( *underlying );
        }
        return std::move( *underlying );
    }
};

inline Deck project( const flashcards::Deck &value )
{
    return mapping::project< Deck >( value );
}
inline Card project( const flashcards::Card &value )
{
    return mapping::project< Card >( value );
}
inline Review project( const flashcards::Review &value )
{
    return mapping::project< Review >( value );
}
inline Statistics project( const flashcards::Statistics &value )
{
    return mapping::project< Statistics >( value );
}

template< typename T >
auto project( const std::vector< T > &values )
{
    using Output = decltype( project( std::declval< const T & >() ) );
    return mapping::project< std::vector< Output > >( values );
}

inline CreateDeck createDeck( const DeckInput &input )
{
    return mapping::project< CreateDeck >( input );
}

// Route identifiers are authoritative; projection explicitly ignores these members.
inline UpdateDeck updateDeck
(
    Id              id,
    const DeckInput &input
)
{
    auto request = mapping::project< UpdateDeck >( input );
    request.id   = id;
    return request;
}
inline CreateCard createCard
(
    Id              deckId,
    const CardInput &input
)
{
    auto request   = mapping::project< CreateCard >( input );
    request.deckId = deckId;
    return request;
}
inline UpdateCard updateCard
(
    Id              id,
    const CardInput &input
)
{
    auto request = mapping::project< UpdateCard >( input );
    request.id   = id;
    return request;
}
inline AddReview addReview
(
    Id                cardId,
    const ReviewInput &input
)
{
    auto request   = mapping::project< AddReview >( input );
    request.cardId = cardId;
    return request;
}

} // namespace flashcards::wire
