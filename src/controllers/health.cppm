module;
#include <expected>
#include <string>
#include <utility>
#include <vector>

export module flashcards.controllers.health;
import http.descriptors;
import flashcards.application;
import flashcards.presentation.dto;
import flashcards.controllers.common;

export namespace flashcards::controllers
{

[[
    = http::Route{ http::Method::get, "/health" },
    = http::OperationId{ "health" },
    = http::Tag{ "Server" },
    = http::Summary{ "Проверить готовность сервера и БД" },
    = http::Success< 200, wire::Health >{},
    = http::FailureSet< wire::Error, 500, 503 >{},
    = http::ResponseDoc< 200 >{ "", "Сервер и БД доступны", R"apidoc({"status":"ok"})apidoc" }
]]
Result< wire::Health > health( [[= http::Inject{}]]
    Application &application )
{
    return healthResult( application.send( Health{} ) );
}

} // namespace flashcards::controllers
