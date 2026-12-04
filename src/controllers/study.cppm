module;
#include <expected>
#include <string>
#include <utility>
#include <vector>

export module flashcards.controllers.study;
import http.descriptors;
import flashcards.application;
import flashcards.presentation.dto;
import flashcards.controllers.common;

export namespace flashcards::controllers
{

[[
    = http::Route{ http::Method::get, "/api/decks/{id}/study" },
    = http::OperationId{ "listStudyCards" },
    = http::Tag{ "Study" },
    = http::Summary{ "Получить список карточек для тренировки" },
    = http::Success< 200, std::vector< wire::Card > >{},
    = http::FailureSet< wire::Error, 400, 404, 500, 503 >{},
    = http::ResponseDoc< 200 >{ "CardList" }
]]
Result< std::vector< wire::Card > > listStudyCards
(
    [[= http::Path{ "id" }]]
        Id       id,
    [[
            = http::Query{ "mode" },
            =
                http::Description{
                    "all выбирает все карточки, unlearned включает новые и карточки с отрицательной последней оценкой." },
            = http::Choice{ "all" },
            = http::Choice{ "unlearned" }
        ]]
        std::string                    mode,
    [[= http::Inject{}]]
        Application &application
)
{
    return projectResult( application.send( Study{ id, std::move( mode ) } ) );
}

[[
    = http::Route{ http::Method::post, "/api/cards/{id}/reviews" },
    = http::OperationId{ "recordReview" },
    = http::Tag{ "Study" },
    = http::Summary{ "Сохранить самооценку" },
    =
        http::Description{
            "Повтор с теми же ID карточки, редакцией, remembered и UUID возвращает\nсозданную оценку, пока она хранится. При повторной отправке после\nсетевого сбоя сохраняйте те же параметры.\n" },
    = http::Success< 200, wire::Review >{},
    = http::Success< 201, wire::Review >{},
    = http::Failure< 413, void >{},
    = http::FailureSet< wire::Error, 400, 404, 409, 415, 500, 503 >{},
    = http::ResponseAdapter< ReviewStatus >{},
    = http::BodyDoc{ "",
        R"apidoc({"request_id":"7ec11d85-4728-43af-95d3-ec0e5493d3b0","revision":1,"remembered":true})apidoc" },
    = http::ResponseDoc< 200 >{ "", "Ранее сохранённая оценка", "" },
    = http::ResponseDoc< 201 >{ "", "Оценка сохранена", "" },
    = http::ResponseDoc< 409 >{ "", "Устаревшая редакция карточки или UUID занят действием с другими параметрами", "" }
]]
Result< ReviewOutcome > recordReview
(
    [[= http::Path{ "id" }]]
        Id                 id,
    [[= http::Body{}]]
        const wire::ReviewInput &input,
    [[= http::Inject{}]]
        Application           &application
)
{
    return application.send( wire::addReview( id, input ) );
}

[[
    = http::Route{ http::Method::get, "/api/decks/{id}/statistics" },
    = http::OperationId{ "getStatistics" },
    = http::Tag{ "Study" },
    = http::Summary{ "Получить статистику набора" },
    = http::Success< 200, wire::Statistics >{},
    = http::FailureSet< wire::Error, 400, 404, 500, 503 >{},
    = http::ResponseDoc< 200 >{ "",
        "Статистика одного согласованного снимка. Последняя оценка определяется по ID.",
        R"apidoc({"total":3,"new_count":0,"remembered_count":2,"forgotten_count":1,"review_count":3})apidoc" }
]]
Result< wire::Statistics > getStatistics
(
    [[= http::Path{ "id" }]]
    Id id,
    [[= http::Inject{}]]
    Application &application
)
{
    return projectResult( application.send( GetStatistics{ id } ) );
}

} // namespace flashcards::controllers
