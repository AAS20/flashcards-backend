module;
#include <meta>

export module flashcards.application.registry;
import cqrs;
import flashcards.application.requests;
import flashcards.application.behaviors;
import flashcards.application.discovery;

export namespace flashcards::application
{

using Requests = cqrs::Catalog
<
    Health,
    ListDecks,
    CreateDeck,
    GetDeck,
    UpdateDeck,
    DeleteDeck,
    ListCards,
    CreateCard,
    GetCard,
    UpdateCard,
    DeleteCard,
    Study,
    AddReview,
    GetStatistics
>;
using Registry = cqrs::Mediator< Requests, Context, ^^flashcards::handlers, ^^flashcards::behaviors >;
static_assert( sizeof( Registry ) > 0 );

} // namespace flashcards::application
