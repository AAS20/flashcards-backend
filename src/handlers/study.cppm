module;
#include <expected>
#include <utility>
#include <vector>

export module flashcards.handlers.study;
import cqrs;
import flashcards.application.requests;

export namespace flashcards::handlers::study
{

[[
    = cqrs::Handler< Study >{},
    = cqrs::Logged{},
    = cqrs::Measured{},
    = cqrs::Validated{},
    = cqrs::Transactional{}
]]
Result< std::vector< Card > > study
(
    application::Context &context,
    const Study          &request
)
{
    auto &repository = context.repository;
    if( !repository.findDeck( request.deckId ) )
    {
        return application::deckMissing();
    }
    return repository.listCards( request.deckId, request.mode == "unlearned" );
}

[[
    = cqrs::Handler< AddReview >{},
    = cqrs::Logged{},
    = cqrs::Measured{},
    = cqrs::Validated{},
    = cqrs::Transactional{}
]]
Result< ReviewOutcome > addReview
(
    application::Context &context,
    const AddReview      &request
)
{
    auto      &repository = context.repository;
    const auto card       = repository.findCard( request.cardId );
    if( !card )
    {
        return application::cardMissing();
    }
    if( card->revision != request.revision )
    {
        return std::unexpected( Error{ ErrorCode::staleRevision, "Карточка изменилась. Начните тренировку заново" } );
    }
    if( auto review = repository.findReview( request.requestId ) )
    {
        if( review->cardId != request.cardId || review->remembered != request.remembered )
        {
            return std::unexpected( Error{ ErrorCode::requestConflict, "UUID уже использован для другой оценки" } );
        }
        // Reviews exist only for the current revision. Revision changes clear them in the same transaction.
        return ReviewOutcome{ std::move( *review ), false };
    }
    return ReviewOutcome{ repository.insertReview( request.cardId, request.requestId, request.remembered ), true };
}

[[
    = cqrs::Handler< GetStatistics >{},
    = cqrs::Logged{},
    = cqrs::Measured{},
    = cqrs::Validated{},
    = cqrs::Transactional{}
]]
Result< Statistics > getStatistics
(
    application::Context &context,
    const GetStatistics  &request
)
{
    auto &repository = context.repository;
    if( !repository.findDeck( request.deckId ) )
    {
        return application::deckMissing();
    }
    return calculateStatistics( repository.listProgress( request.deckId ) );
}

} // namespace flashcards::handlers::study
