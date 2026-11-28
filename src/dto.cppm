module;
#include <json/json.h>

#include <map>
#include <meta>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

export module flashcards.presentation.dto;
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

struct[[= json::Deserializable{}]]
DeckInput
{
    [[
        = json::Required{},
        = validation::Custom< rules::DeckName >{}
    ]]
    std::string name;
    [[
        = json::Default{ json::FixedString{ "" } },
        = validation::Custom< rules::DeckDescription >{}
    ]]
    std::string             description;
};

struct[[= json::Deserializable{}]]
CardInput
{
    [[
        = json::Required{},
        = validation::Custom< rules::CardText >{}
    ]]
    std::string question;
    [[
        = json::Required{},
        = validation::Custom< rules::CardText >{}
    ]]
    std::string answer;
};

struct[[= json::Deserializable{}]]
ReviewInput
{
    [[
        = json::Required{},
        = validation::Custom< rules::Uuid >{},
        = json::Name( "request_id" )
    ]]
    std::string requestId;
    [[
        = json::Required{},
        = validation::Custom< rules::Identifier >{}
    ]]
    Id                                  revision;
    [[= json::Required{}]]
    bool remembered;
};

struct[[
    = json::Serializable{},
    = json::ExplicitFields{}
]]
Deck
{
    [[
        = json::Field{},
        = validation::Custom< rules::Identifier >{}
    ]]
    Id                    id;
    [[
        = json::Field{},
        = validation::Custom< rules::DeckName >{}
    ]]
    std::string_view        name;
    [[
        = json::Field{},
        = validation::Custom< rules::DeckDescription >{}
    ]]
    std::string_view description;
    [[
        = json::Field{},
        = Timestamp{},
        = json::Name( "created_at" )
    ]]
    std::string_view      createdAt;
    [[
        = json::Field{},
        = Timestamp{},
        = json::Name( "updated_at" )
    ]]
    std::string_view      updatedAt;
};

struct[[
    = json::Serializable{},
    = json::ExplicitFields{}
]]
Card
{
    [[
        = json::Field{},
        = validation::Custom< rules::Identifier >{}
    ]]
    Id                            id;
    [[
        = json::Field{},
        = validation::Custom< rules::Identifier >{},
        = json::Name( "deck_id" )
    ]]
    Id deckId;
    [[
        = json::Field{},
        = validation::Custom< rules::CardText >{}
    ]]
    std::string_view                question;
    [[
        = json::Field{},
        = validation::Custom< rules::CardText >{}
    ]]
    std::string_view                answer;
    [[
        = json::Field{},
        = validation::Custom< rules::Identifier >{}
    ]]
    Id                            revision;
    [[
        = json::Field{},
        = Timestamp{},
        = json::Name( "created_at" )
    ]]
    std::string_view              createdAt;
    [[
        = json::Field{},
        = Timestamp{},
        = json::Name( "updated_at" )
    ]]
    std::string_view              updatedAt;
};

struct[[
    = json::Serializable{},
    = json::ExplicitFields{}
]]
Review
{
    [[
        = json::Field{},
        = validation::Custom< rules::Identifier >{}
    ]]
    Id                            id;
    [[
        = json::Field{},
        = validation::Custom< rules::Identifier >{},
        = json::Name( "card_id" )
    ]]
    Id cardId;
    [[
        = json::Field{},
        = validation::Custom< rules::Uuid >{},
        = json::Name( "request_id" )
    ]]
    std::string_view                                             requestId;
    [[= json::Field{}]]
    bool                                                                         remembered;
    [[
        = json::Field{},
        = Timestamp{},
        = json::Name( "reviewed_at" )
    ]]
    std::string_view             reviewedAt;
};

struct[[
    = json::Serializable{},
    = json::ExplicitFields{}
]]
Statistics
{
    [[
        = json::Field{},
        = validation::NonNegative{}
    ]]
    Id                                     total;
    [[
        = json::Field{},
        = validation::NonNegative{},
        = json::Name( "new_count" )
    ]]
    Id        newCount;
    [[
        = json::Field{},
        = validation::NonNegative{},
        = json::Name( "remembered_count" )
    ]]
    Id rememberedCount;
    [[
        = json::Field{},
        = validation::NonNegative{},
        = json::Name( "forgotten_count" )
    ]]
    Id  forgottenCount;
    [[
        = json::Field{},
        = validation::NonNegative{},
        = json::Name( "review_count" )
    ]]
    Id     reviewCount;
};

struct[[
    = json::Serializable{},
    = json::ExplicitFields{}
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
    = json::ExplicitFields{}
]]
Error
{
    [[= json::Field{}]]
    std::string_view                                                              code;
    [[= json::Field{}]]
    std::string_view                                                              message;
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
            else if constexpr( type == ^^validation::NonNegative )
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
                        schema["format"] = "uuid";
                        schema["pattern"] =
                            "^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$";
                    }
                }
            }
        }
    }
};

} // namespace flashcards::wire

namespace flashcards::wire::detail
{

template< typename Source, std::meta::info Member >
consteval auto correspondingMember()
{
    using namespace std::meta;
    for( const auto candidate : nonstatic_data_members_of( ^^Source, access_context::unprivileged() ) )
    {
        if( identifier_of( candidate ) == identifier_of( Member ) )
        {
            return candidate;
        }
    }
    throw "Flashcards wire field does not exist in application result";
}

template< typename Target, typename Source >
Target view( const Source &data )
{
    using namespace std::meta;
    Target                output{};
    static constexpr auto members =
        std::define_static_array( nonstatic_data_members_of( ^^Target, access_context::unprivileged() ) );
    template for( constexpr auto member : members )
    {
        constexpr auto from = correspondingMember< Source, member >();
        output.[:member:]   = data.[:from:];
    }
    return output;
}

} // namespace flashcards::wire::detail

export namespace flashcards::wire
{

/// Output projections borrow string storage from the application result during serialization.
inline Deck project( const flashcards::Deck &value )
{
    return detail::view< Deck >( value );
}
inline Card project( const flashcards::Card &value )
{
    return detail::view< Card >( value );
}
inline Review project( const flashcards::Review &value )
{
    return detail::view< Review >( value );
}
inline Statistics project( const flashcards::Statistics &value )
{
    return detail::view< Statistics >( value );
}

template< typename T >
auto project( const std::vector< T > &values )
{
    std::vector< decltype( project( std::declval< const T & >() ) ) > result;
    result.reserve( values.size() );
    for( const auto &value : values )
    {
        result.push_back( project( value ) );
    }
    return result;
}

} // namespace flashcards::wire
