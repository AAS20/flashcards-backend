module;
#include <map>
#include <meta>
#include <vector>
#include <optional>
#include <string>

export module flashcards.presentation.error_projection;
import flashcards.domain;
import flashcards.presentation.dto;
import http.descriptors;

export namespace flashcards::http
{

using PublicErrorMap = ::http::ErrorMap<
    ErrorCode,
    ::http::ErrorBinding{ ErrorCode::invalidInput, 400, "", true },
    ::http::ErrorBinding{ ErrorCode::notFound, 404 },
    ::http::ErrorBinding{ ErrorCode::staleRevision, 409 },
    ::http::ErrorBinding{ ErrorCode::requestConflict, 409 },
    ::http::ErrorBinding{ ErrorCode::unavailable, 503, "База данных временно недоступна" },
    ::http::ErrorBinding{ ErrorCode::internal, 500, "Внутренняя ошибка сервера" }
>;

struct ErrorProjection
{
    unsigned    status;
    wire::Error body;
};

inline ErrorProjection projectError( const Error &error )
{
    const auto *const row        = PublicErrorMap::find( error.code );
    const auto        descriptor = describeError( error.code );
    if( !row || !descriptor )
    {
        return { 500, wire::Error{ "internal", "Внутренняя ошибка сервера", {} } };
    }
    const auto fixed = row->fixedMessage.view();
    return { row->status,
        wire::Error{ std::string( descriptor->name ),
            fixed.empty() ? error.message : std::string( fixed ),
            row->includeFields && !error.fields.empty() ? std::optional( error.fields ) : std::nullopt } };
}

} // namespace flashcards::http
