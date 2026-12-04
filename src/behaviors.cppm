module;
#include <chrono>
#include <expected>
#include <map>
#include <meta>
#include <optional>
#include <string_view>
#include <string>
#include <type_traits>
#include <utility>

export module flashcards.application.behaviors;
import flashcards.application.error_conversion;
import validation;
import cqrs;
import flashcards.application.requests;

export namespace flashcards::application
{

inline Error invalidFields( validation::Errors issues )
{
    std::map< std::string, std::string > fields;
    for( auto &issue : issues )
    {
        fields.try_emplace( std::move( issue.path ), std::move( issue.message ) );
    }
    return Error{ ErrorCode::invalidInput, "Некорректные данные", std::move( fields ) };
}

template< typename Request >
Result< void > validate( Request &input )
{
    auto result = validation::validate( input );
    if( !result )
    {
        return std::unexpected( invalidFields( std::move( result.error() ) ) );
    }
    return {};
}

template
<
    typename Prepared,
    typename First,
    typename Second
>
Result< Prepared > prepareText
(
    std::optional< Id > id,
    std::string_view    idPath,
    std::string         &first,
    std::string_view    firstPath,
    std::string         &second,
    std::string_view    secondPath
)
{
    validation::Errors issues;
    const auto         collect = [&]( auto &result )
    {
        if( !result )
        {
            for( auto &issue : result.error() )
            {
                issues.push_back( std::move( issue ) );
            }
        }
    };
    if( id )
    {
        auto check = validation::validateValue< rules::IdentifierRules >( *id, idPath );
        collect( check );
    }
    auto left = First::create( std::move( first ), firstPath );
    collect( left );
    auto right = Second::create( std::move( second ), secondPath );
    collect( right );
    if( !issues.empty() )
    {
        return std::unexpected( invalidFields( std::move( issues ) ) );
    }
    return Prepared{ std::move( *left ), std::move( *right ) };
}

template< typename Request >
Result< PreparedDeck > prepareDeck( Request &input )
{
    std::optional< Id > id;
    if constexpr( std::is_same_v< Request, UpdateDeck > )
    {
        id = input.id;
    }
    return prepareText< PreparedDeck, DeckNameValue, DeckDescriptionValue >
    (
        id,
        "id",
        input.name,
        "name",
        input.description,
        "description"
    );
}

template< typename Request >
Result< PreparedCard > prepareCard( Request &input )
{
    auto prepare = [&]
    (
        Id               id,
        std::string_view idPath
    )
    {
        return prepareText< PreparedCard, CardQuestionValue, CardAnswerValue >
        (
            id,
            idPath,
            input.question,
            "question",
            input.answer,
            "answer"
        );
    };
    if constexpr( std::is_same_v< Request, CreateCard > )
    {
        return prepare( input.deckId, "deck_id" );
    }
    else
    {
        return prepare( input.id, "id" );
    }
}

} // namespace flashcards::application

namespace flashcards::behaviors::detail
{

/// Logging belongs to the policy but is not part of its business result.
template< typename Emit >
void bestEffortTrace( Emit &&emit ) noexcept
{
    try
    {
        std::forward< Emit >( emit )();
    }
    catch( ... )
    {
        // A sink or formatting failure must not mask or repeat a committed request.
    }
}

}

export namespace flashcards::behaviors
{

struct[[= cqrs::BehaviorFor< cqrs::Logged >{ 10 }]]
Logging
{
    using policy_type = cqrs::Logged;

    template< typename Request >
    auto handle
    (
        Request &,
        application::Context &context,
        auto next,
        cqrs::Logged
    )
    {
        constexpr auto name = std::meta::identifier_of( ^^Request );
        if( context.logger )
        {
            detail::bestEffortTrace
            (
                [&]
                {
                    context.logger( name );
                }
            );
        }
        if( context.diagnostics )
        {
            detail::bestEffortTrace
            (
                [&]
                {
                    context.diagnostics( std::string( name ) + " started" );
                }
            );
        }
        auto result = next();
        if( context.diagnostics )
        {
            detail::bestEffortTrace
            (
                [&]
                {
                    context.diagnostics( std::string( name ) + ( result ? " succeeded" : " rejected" ) );
                }
            );
        }
        return result;
    }
};

struct[[= cqrs::BehaviorFor< cqrs::Measured >{ 20 }]]
Measurement
{
    using policy_type = cqrs::Measured;

    template< typename Request >
    auto handle
    (
        Request &,
        application::Context &context,
        auto next,
        cqrs::Measured
    )
    {
        const auto start  = std::chrono::steady_clock::now();
        auto       result = next();
        if( context.diagnostics )
        {
            const auto elapsed =
                std::chrono::duration_cast< std::chrono::microseconds >( std::chrono::steady_clock::now() - start );
            detail::bestEffortTrace
            (
                [&]
                {
                    context.diagnostics
                    (
                        std::string( std::meta::identifier_of( ^^Request ) ) + " " + std::to_string( elapsed.count() ) +
                        " us"
                    );
                }
            );
        }
        return result;
    }
};

struct[[= cqrs::BehaviorFor< cqrs::Validated >{ 30 }]]
Validation
{
    using policy_type = cqrs::Validated;

    template< typename Value, typename Next >
    static auto runPrepared( Result< Value > prepared, application::Preparation< Value > &slot, Next &&next )
        -> decltype( next() )
    {
        if( !prepared )
        {
            return std::unexpected( std::move( prepared.error() ) );
        }
        struct Restore
        {
            application::Preparation< Value > &slot;
            const Value                       *previous;
            ~Restore()
            {
                slot.value = previous;
            }
        };
        const Restore restore{ slot, std::exchange( slot.value, &*prepared ) };
        return next();
    }

    template< typename Request >
    typename Request::result_type handle
    (
        Request              &request,
        application::Context &context,
        auto                 next,
        cqrs::               Validated
    )
    {
        if constexpr( std::is_same_v< Request, CreateDeck > || std::is_same_v< Request, UpdateDeck > )
        {
            return runPrepared
            (
                application::prepareDeck( request ),
                context.deckPreparation,
                next
            );
        }
        else if constexpr( std::is_same_v< Request, CreateCard > || std::is_same_v< Request, UpdateCard > )
        {
            return runPrepared
            (
                application::prepareCard( request ),
                context.cardPreparation,
                next
            );
        }
        else
        {
            if( auto result = application::validate( request ); !result )
            {
                return std::unexpected( std::move( result.error() ) );
            }
            return next();
        }
    }
};

struct[[= cqrs::BehaviorFor< cqrs::Transactional >{ 40 }]]
Transaction
{
    using policy_type = cqrs::Transactional;

    template< typename Request >
    typename Request::result_type handle
    (
        Request &,
        application::Context &context,
        auto next,
        cqrs::Transactional
    )
    {
        if( context.transactionActive )
        {
            return std::unexpected( application::storageError( ErrorCode::internal ) );
        }
        struct Reset
        {
            bool &active;
            ~Reset()
            {
                active = false;
            }
        };
        context.transactionActive = true;
        const Reset reset{ context.transactionActive };

        // Read transactions preserve snapshot consistency. Writes acquire the SQLite
        // write lock before reading revisions and UUIDs; the repository owns rollback.
        try
        {
            auto transaction = context.repository.begin( cqrs::RequestTraits< Request >::writes );
            auto result      = next();
            if( result )
            {
                transaction->commit();
            }
            return result;
        }
        catch( const StorageFailure &failure )
        {
            return std::unexpected( application::storageFailureError( failure, std::is_same_v< Request, Health > ) );
        }
    }
};

} // namespace flashcards::behaviors
