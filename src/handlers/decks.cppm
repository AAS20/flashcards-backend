module;
#include <expected>
#include <utility>
#include <vector>

export module flashcards.handlers.decks;
import cqrs;
import flashcards.application.requests;

export namespace flashcards::handlers::decks
{

[[= cqrs::Handler<>{}]]
Result< void > checkHealth
(
    Repository &repository,
    const Health &
)
{
    repository.checkHealth();
    return {};
}

[[= cqrs::Handler<>{}]]
Result< std::vector< Deck > > listDecks
(
    Repository &repository,
    const ListDecks &
)
{
    return repository.listDecks();
}

[[= cqrs::Handler<>{}]]
Result< Deck > createDeck
(
    Repository &repository,
    const CreateDeck &,
    const application::DeckPreparation &preparation
)
{
    if( !preparation.value )
    {
        return std::unexpected( application::storageError( ErrorCode::internal ) );
    }
    return repository.insertDeck( preparation.value->name.get(), preparation.value->description.get() );
}

[[= cqrs::Handler<>{}]]
Result< Deck > getDeck
(
    Repository    &repository,
    const GetDeck &request
)
{
    if( auto deck = repository.findDeck( request.id ) )
    {
        return std::move( *deck );
    }
    return application::deckMissing();
}

[[= cqrs::Handler<>{}]]
Result< Deck > updateDeck
(
    Repository                         &repository,
    const UpdateDeck                   &request,
    const application::DeckPreparation &preparation
)
{
    if( !preparation.value )
    {
        return std::unexpected( application::storageError( ErrorCode::internal ) );
    }
    if( auto deck =
            repository.replaceDeck( request.id, preparation.value->name.get(), preparation.value->description.get() ) )
    {
        return std::move( *deck );
    }
    return application::deckMissing();
}

[[= cqrs::Handler<>{}]]
Result< void > deleteDeck
(
    Repository       &repository,
    const DeleteDeck &request
)
{
    if( repository.removeDeck( request.id ) )
    {
        return {};
    }
    return application::deckMissing();
}

} // namespace flashcards::handlers::decks
