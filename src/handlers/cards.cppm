module;
#include <expected>
#include <utility>
#include <vector>

export module flashcards.handlers.cards;
import cqrs;
import flashcards.application.requests;

export namespace flashcards::handlers::cards
{

[[= cqrs::Handler<>{}]]
Result< std::vector< Card > > listCards
(
    Repository      &repository,
    const ListCards &request
)
{
    if( !repository.deckExists( request.deckId ) )
    {
        return application::deckMissing();
    }
    return repository.listCards( request.deckId, false );
}

[[= cqrs::Handler<>{}]]
Result< Card > createCard
(
    Repository                         &repository,
    const CreateCard                   &request,
    const application::CardPreparation &preparation
)
{
    if( !preparation.value )
    {
        return std::unexpected( application::storageError( ErrorCode::internal ) );
    }
    if( !repository.deckExists( request.deckId ) )
    {
        return application::deckMissing();
    }
    return repository.insertCard
    (
        request.deckId,
        preparation.value->question.get(),
        preparation.value->answer.get()
    );
}

[[= cqrs::Handler<>{}]]
Result< Card > getCard
(
    Repository    &repository,
    const GetCard &request
)
{
    if( auto card = repository.findCard( request.id ) )
    {
        return std::move( *card );
    }
    return application::cardMissing();
}

[[= cqrs::Handler<>{}]]
Result< Card > updateCard
(
    Repository                         &repository,
    const UpdateCard                   &request,
    const application::CardPreparation &preparation
)
{
    if( !preparation.value )
    {
        return std::unexpected( application::storageError( ErrorCode::internal ) );
    }
    auto existing = repository.findCard( request.id );
    if( !existing )
    {
        return application::cardMissing();
    }
    if( existing->question == preparation.value->question.get() && existing->answer == preparation.value->answer.get() )
    {
        return std::move( *existing );
    }
    if( existing->revision == maxSafeInteger )
    {
        return std::unexpected( application::storageError( ErrorCode::internal ) );
    }

    auto updated =
        repository.reviseCard
        (
            request.id,
            preparation.value->question.get(),
            preparation.value->answer.get()
        );
    repository.removeReviews( request.id );
    return updated;
}

[[= cqrs::Handler<>{}]]
Result< void > deleteCard
(
    Repository       &repository,
    const DeleteCard &request
)
{
    if( repository.removeCard( request.id ) )
    {
        return {};
    }
    return application::cardMissing();
}

} // namespace flashcards::handlers::cards
