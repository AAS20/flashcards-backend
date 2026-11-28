module;
#include <set>
#include <string>

export module flashcards.presentation.http;
import flashcards.application;

export namespace flashcards
{
void registerApi
(
    Application             &application,
    std::set< std::string > origins
);
}
