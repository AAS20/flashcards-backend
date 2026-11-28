module;
#include <expected>
#include <utility>
#include <vector>

export module flashcards.handlers.cards;
import cqrs;
import flashcards.application.requests;

export namespace flashcards::handlers::cards
{

[[
    = cqrs::Handler< ListCards >{},
    = cqrs::Logged{},
    = cqrs::Measured{},
    = cqrs::Validated{},
    = cqrs::Transactional{}
]]
Result< std::vector< Card > > listCards
(
    application::Context &context,
    const ListCards      &request
)
{
    auto &repository = context.repository;
    if( !repository.findDeck( request.deckId ) )
    {
        return application::deckMissing();
    }
    return repository.listCards( request.deckId, false );
}

[[
    = cqrs::Handler< CreateCard >{},
    = cqrs::Logged{},
    = cqrs::Measured{},
    = cqrs::Validated{},
    = cqrs::Transactional{}
]]
Result< Card > createCard
(
    application::Context &context,
    const CreateCard     &request
)
{
    auto &repository = context.repository;
    if( !repository.findDeck( request.deckId ) )
    {
        return application::deckMissing();
    }
    return repository.insertCard
    (
        request.deckId,
        request.question,
        request.answer
    );
}

[[
    = cqrs::Handler< GetCard >{},
    = cqrs::Logged{},
    = cqrs::Measured{},
    = cqrs::Validated{},
    = cqrs::Transactional{}
]]
Result< Card > getCard
(
    application::Context &context,
    const GetCard        &request
)
{
    auto &repository = context.repository;
    if( auto card = repository.findCard( request.id ) )
    {
        return std::move( *card );
    }
    return application::cardMissing();
}

[[
    = cqrs::Handler< UpdateCard >{},
    = cqrs::Logged{},
    = cqrs::Measured{},
    = cqrs::Validated{},
    = cqrs::Transactional{}
]]
Result< Card > updateCard
(
    application::Context &context,
    const UpdateCard     &request
)
{
    auto &repository = context.repository;
    auto  existing   = repository.findCard( request.id );
    if( !existing )
    {
        return application::cardMissing();
    }
    if( existing->question == request.question && existing->answer == request.answer )
    {
        return std::move( *existing );
    }
    if( existing->revision == maxSafeInteger )
    {
        return std::unexpected( application::storageError( ErrorCode::internal ) );
    }

    auto updated = repository.reviseCard( request.id, request.question, request.answer );
    repository.removeReviews( request.id );
    return updated;
}

[[
    = cqrs::Handler< DeleteCard >{},
    = cqrs::Logged{},
    = cqrs::Measured{},
    = cqrs::Validated{},
    = cqrs::Transactional{}
]]
Result< void > deleteCard
(
    application::Context &context,
    const DeleteCard     &request
)
{
    auto &repository = context.repository;
    if( repository.removeCard( request.id ) )
    {
        return {};
    }
    return application::cardMissing();
}

} // namespace flashcards::handlers::cards
