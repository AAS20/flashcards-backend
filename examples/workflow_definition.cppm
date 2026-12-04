module;
#include <tuple>
#include <utility>

export module flashcards.examples.workflow;
import cqrs.workflow;
import flashcards.application.requests;

export namespace flashcards::examples
{
constexpr auto deckDetails()
{
    using namespace cqrs::workflow;
    return sequence
    (
        invoke< GetDeck >
        (
            []( Id id )
            {
                return GetDeck{ id };
            }
        ),
        parallel
        (
            invoke< ListCards >
            (
                []( const Deck &deck )
                {
                    return ListCards{ deck.id };
                }
            ),
            invoke< GetStatistics >
            (
                []( const Deck &deck )
                {
                    return GetStatistics{ deck.id };
                }
            )
        ),
        transform
        (
            []( auto values )
            {
                return std::pair{ std::get< 0 >( values ).size(), std::get< 1 >( values ).total };
            }
        )
    );
}
}
