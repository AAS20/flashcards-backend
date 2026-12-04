module;
#include <meta>

export module flashcards.application.registry;
import cqrs;
import injection;
import flashcards.application.requests;
import flashcards.application.behaviors;
import flashcards.application.discovery;

export namespace flashcards::application
{

using Options = cqrs::PolicySettings<
    cqrs::DefaultPolicies< cqrs::Logged{}, cqrs::Measured{}, cqrs::Validated{}, cqrs::Transactional{} >,
    cqrs::RequiredPolicies< cqrs::Validated, cqrs::Transactional >,
    cqrs::AllowedOptOut< cqrs::Logged, cqrs::Measured >
>;
struct RepositoryAccessor
{
    static Repository &get( Context &context )
    {
        return context.repository;
    }
};

struct DeckPreparationAccessor
{
    static const DeckPreparation &get( Context &context )
    {
        return context.deckPreparation;
    }
};

struct CardPreparationAccessor
{
    static const CardPreparation &get( Context &context )
    {
        return context.cardPreparation;
    }
};

using Dependencies = injection::Resolver
<
    Context,
    injection::Bindings<
        injection::Accessor< Repository, RepositoryAccessor >,
        injection::Accessor< const DeckPreparation, DeckPreparationAccessor >,
        injection::Accessor< const CardPreparation, CardPreparationAccessor >,
        injection::Self< Context >
    >
>;
using Registry =
    cqrs::AutoMediator< cqrs::Configuration< Context, cqrs::Discovery< ^^flashcards >, Options, Dependencies > >;
static_assert( sizeof( Registry ) > 0 );

} // namespace flashcards::application
