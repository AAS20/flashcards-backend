module;
#include <expected>
#include <utility>
#include <vector>

export module flashcards.handlers.decks;
import cqrs;
import flashcards.application.requests;

export namespace flashcards::handlers::decks
{

[[
    = cqrs::Handler< Health >{},
    = cqrs::Logged{},
    = cqrs::Measured{},
    = cqrs::Validated{},
    = cqrs::Transactional{}
]]
Result< void > checkHealth
(
    application::Context &context,
    const Health &
)
{
    auto &repository = context.repository;
    repository.checkHealth();
    return {};
}

[[
    = cqrs::Handler< ListDecks >{},
    = cqrs::Logged{},
    = cqrs::Measured{},
    = cqrs::Validated{},
    = cqrs::Transactional{}
]]
Result< std::vector< Deck > > listDecks
(
    application::Context &context,
    const ListDecks &
)
{
    auto &repository = context.repository;
    return repository.listDecks();
}

[[
    = cqrs::Handler< CreateDeck >{},
    = cqrs::Logged{},
    = cqrs::Measured{},
    = cqrs::Validated{},
    = cqrs::Transactional{}
]]
Result< Deck > createDeck
(
    application::Context &context,
    const CreateDeck     &request
)
{
    auto &repository = context.repository;
    return repository.insertDeck( request.name, request.description );
}

[[
    = cqrs::Handler< GetDeck >{},
    = cqrs::Logged{},
    = cqrs::Measured{},
    = cqrs::Validated{},
    = cqrs::Transactional{}
]]
Result< Deck > getDeck
(
    application::Context &context,
    const GetDeck        &request
)
{
    auto &repository = context.repository;
    if( auto deck = repository.findDeck( request.id ) )
    {
        return std::move( *deck );
    }
    return application::deckMissing();
}

[[
    = cqrs::Handler< UpdateDeck >{},
    = cqrs::Logged{},
    = cqrs::Measured{},
    = cqrs::Validated{},
    = cqrs::Transactional{}
]]
Result< Deck > updateDeck
(
    application::Context &context,
    const UpdateDeck     &request
)
{
    auto &repository = context.repository;
    if( auto deck = repository.replaceDeck( request.id, request.name, request.description ) )
    {
        return std::move( *deck );
    }
    return application::deckMissing();
}

[[
    = cqrs::Handler< DeleteDeck >{},
    = cqrs::Logged{},
    = cqrs::Measured{},
    = cqrs::Validated{},
    = cqrs::Transactional{}
]]
Result< void > deleteDeck
(
    application::Context &context,
    const DeleteDeck     &request
)
{
    auto &repository = context.repository;
    if( repository.removeDeck( request.id ) )
    {
        return {};
    }
    return application::deckMissing();
}

} // namespace flashcards::handlers::decks
