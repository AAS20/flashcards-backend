module;
#include <expected>
#include <string>
#include <utility>
#include <vector>

export module flashcards.controllers.cards;
import http.descriptors;
import flashcards.application;
import flashcards.presentation.dto;
import flashcards.controllers.common;

export namespace flashcards::controllers
{

[[
    = http::Route{ http::Method::get, "/api/decks/{id}/cards" },
    = http::OperationId{ "listCards" },
    = http::Tag{ "Cards" },
    = http::Summary{ "Получить карточки набора" },
    = http::Success< 200, std::vector< wire::Card > >{},
    = http::FailureSet< wire::Error, 400, 404, 500, 503 >{},
    = http::ResponseDoc< 200 >{ "CardList" }
]]
Result< std::vector< wire::Card > > listCards
(
    [[= http::Path{ "id" }]]
    Id id,
    [[= http::Inject{}]]
    Application &application
)
{
    return projectResult( application.send( ListCards{ id } ) );
}

[[
    = http::Route{ http::Method::post, "/api/decks/{id}/cards" },
    = http::OperationId{ "createCard" },
    = http::Tag{ "Cards" },
    = http::Summary{ "Добавить карточку в набор" },
    = http::Success< 201, wire::Card >{},
    = http::Failure< 413, void >{},
    = http::FailureSet< wire::Error, 400, 404, 415, 500, 503 >{},
    = http::BodyDoc{ "CardInput" },
    = http::ResponseDoc< 201 >{ "", "Карточка создана с редакцией 1", "" }
]]
Result< wire::Card > createCard
(
    [[= http::Path{ "id" }]]
        Id               id,
    [[= http::Body{}]]
        const wire::CardInput &input,
    [[= http::Inject{}]]
        Application         &application
)
{
    return projectResult( application.send( wire::createCard( id, input ) ) );
}

[[
    = http::Route{ http::Method::get, "/api/cards/{id}" },
    = http::OperationId{ "getCard" },
    = http::Tag{ "Cards" },
    = http::Summary{ "Получить карточку" },
    = http::Success< 200, wire::Card >{},
    = http::FailureSet< wire::Error, 400, 404, 500, 503 >{},
    = http::ResponseDoc< 200 >{ "Card" }
]]
Result< wire::Card > getCard
(
    [[= http::Path{ "id" }]]
    Id id,
    [[= http::Inject{}]]
    Application &application
)
{
    return projectResult( application.send( GetCard{ id } ) );
}

[[
    = http::Route{ http::Method::put, "/api/cards/{id}" },
    = http::OperationId{ "updateCard" },
    = http::Tag{ "Cards" },
    = http::Summary{ "Заменить вопрос и ответ" },
    =
        http::Description{
            "Изменение нормализованного текста увеличивает редакцию и удаляет оценки в одной транзакции." },
    = http::Success< 200, wire::Card >{},
    = http::Failure< 413, void >{},
    = http::FailureSet< wire::Error, 400, 404, 415, 500, 503 >{},
    = http::BodyDoc{ "CardInput" },
    = http::ResponseDoc< 200 >{ "Card" }
]]
Result< wire::Card > updateCard
(
    [[= http::Path{ "id" }]]
        Id               id,
    [[= http::Body{}]]
        const wire::CardInput &input,
    [[= http::Inject{}]]
        Application         &application
)
{
    return projectResult( application.send( wire::updateCard( id, input ) ) );
}

[[
    = http::Route{ http::Method::remove, "/api/cards/{id}" },
    = http::OperationId{ "deleteCard" },
    = http::Tag{ "Cards" },
    = http::Summary{ "Удалить карточку с её оценками" },
    = http::Success< 204 >{},
    = http::FailureSet< wire::Error, 400, 404, 500, 503 >{},
    = http::ResponseDoc< 204 >{ "Deleted" }
]]
Result< void > deleteCard
(
    [[= http::Path{ "id" }]]
    Id id,
    [[= http::Inject{}]]
    Application &application
)
{
    return application.send( DeleteCard{ id } );
}

} // namespace flashcards::controllers
