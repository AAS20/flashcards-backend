#include <cstdlib>
#include <iostream>
#include <string_view>

import cqrs.workflow;
import flashcards.examples.workflow;

int main
(
    int  argc,
    char **argv
)
{
    const std::string_view command = argc > 1 ? argv[1] : "";
    if( argc == 2 && command == "list" )
    {
        std::cout << "deck-details\n";
        return EXIT_SUCCESS;
    }
    if
    (
        argc == 4          &&
        command == "graph" &&
        std::string_view( argv[2] ) == "deck-details"
    )
    {
        const auto             diagram = cqrs::workflow::describe( flashcards::examples::deckDetails() );
        const std::string_view format  = argv[3];
        if( format == "dot" )
        {
            std::cout << cqrs::workflow::toDot( diagram );
            return EXIT_SUCCESS;
        }
        if( format == "mermaid" )
        {
            std::cout << cqrs::workflow::toMermaid( diagram );
            return EXIT_SUCCESS;
        }
    }
    std::cerr << "Use list or graph deck-details dot|mermaid.\n";
    return EXIT_FAILURE;
}
