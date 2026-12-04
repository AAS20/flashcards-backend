module;
#include <expected>
#include <string>
#include <utility>
#include <vector>

export module flashcards.controllers.decks;
import http.descriptors;
import flashcards.application;
import flashcards.presentation.dto;
import flashcards.controllers.common;

export namespace flashcards::controllers
{

[[
    = http::Route{ http::Method::get, "/api/decks" },
    = http::OperationId{ "listDecks" },
    = http::Tag{ "Decks" },
    = http::Summary{ "Получить список наборов" },
    = http::Success< 200, std::vector< wire::Deck > >{},
    = http::FailureSet< wire::Error, 500, 503 >{},
    = http::ResponseDoc< 200 >{ "", "Наборы по возрастанию ID", R"apidoc([])apidoc" }
]]
Result< std::vector< wire::Deck > > listDecks( [[= http::Inject{}]]
    Application &application )
{
    return projectResult( application.send( ListDecks{} ) );
}

[[
    = http::Route{ http::Method::post, "/api/decks" },
    = http::OperationId{ "createDeck" },
    = http::Tag{ "Decks" },
    = http::Summary{ "Создать набор" },
    = http::Success< 201, wire::Deck >{},
    = http::Failure< 413, void >{},
    = http::FailureSet< wire::Error, 400, 415, 500, 503 >{},
    = http::BodyDoc{ "DeckInput" },
    = http::ResponseDoc< 201 >{ "DeckCreated" }
]]
Result< wire::Deck > createDeck
(
    [[= http::Body{}]]
    const wire::DeckInput &input,
    [[= http::Inject{}]]
    Application &application
)
{
    return projectResult( application.send( wire::createDeck( input ) ) );
}

[[
    = http::Route{ http::Method::get, "/api/decks/{id}" },
    = http::OperationId{ "getDeck" },
    = http::Tag{ "Decks" },
    = http::Summary{ "Получить набор" },
    = http::Success< 200, wire::Deck >{},
    = http::FailureSet< wire::Error, 400, 404, 500, 503 >{},
    = http::ResponseDoc< 200 >{ "Deck" }
]]
Result< wire::Deck > getDeck
(
    [[= http::Path{ "id" }]]
    Id id,
    [[= http::Inject{}]]
    Application &application
)
{
    return projectResult( application.send( GetDeck{ id } ) );
}

[[
    = http::Route{ http::Method::put, "/api/decks/{id}" },
    = http::OperationId{ "updateDeck" },
    = http::Tag{ "Decks" },
    = http::Summary{ "Заменить название и описание набора" },
    = http::Success< 200, wire::Deck >{},
    = http::Failure< 413, void >{},
    = http::FailureSet< wire::Error, 400, 404, 415, 500, 503 >{},
    = http::BodyDoc{ "DeckInput" },
    = http::ResponseDoc< 200 >{ "Deck" }
]]
Result< wire::Deck > updateDeck
(
    [[= http::Path{ "id" }]]
        Id               id,
    [[= http::Body{}]]
        const wire::DeckInput &input,
    [[= http::Inject{}]]
        Application         &application
)
{
    return projectResult( application.send( wire::updateDeck( id, input ) ) );
}

[[
    = http::Route{ http::Method::remove, "/api/decks/{id}" },
    = http::OperationId{ "deleteDeck" },
    = http::Tag{ "Decks" },
    = http::Summary{ "Удалить набор с карточками и оценками" },
    = http::Success< 204 >{},
    = http::FailureSet< wire::Error, 400, 404, 500, 503 >{},
    = http::ResponseDoc< 204 >{ "Deleted" }
]]
Result< void > deleteDeck
(
    [[= http::Path{ "id" }]]
    Id id,
    [[= http::Inject{}]]
    Application &application
)
{
    return application.send( DeleteDeck{ id } );
}

} // namespace flashcards::controllers
