module;
#include <expected>
#include <utility>
#include <vector>

export module flashcards.handlers.study;
import cqrs;
import flashcards.application.requests;

export namespace flashcards::handlers::study
{

[[= cqrs::Handler<>{}]]
Result< std::vector< Card > > study
(
    Repository  &repository,
    const Study &request
)
{
    if( !repository.deckExists( request.deckId ) )
    {
        return application::deckMissing();
    }
    return repository.listCards( request.deckId, request.mode == "unlearned" );
}

[[= cqrs::Handler<>{}]]
Result< ReviewOutcome > addReview
(
    Repository      &repository,
    const AddReview &request
)
{
    const auto card = repository.findCard( request.cardId );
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

[[= cqrs::Handler<>{}]]
Result< Statistics > getStatistics
(
    Repository          &repository,
    const GetStatistics &request
)
{
    if( !repository.deckExists( request.deckId ) )
    {
        return application::deckMissing();
    }
    return repository.statistics( request.deckId );
}

} // namespace flashcards::handlers::study
