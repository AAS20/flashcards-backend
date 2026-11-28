module;
#include <drogon/HttpResponse.h>

export module flashcards_probe.handler;

export namespace probe
{

struct Read
{
    int status;
};

template< typename Request >
struct Handler
{
};

namespace handlers
{

drogon::HttpResponsePtr read[[= Handler< Read >{}]]( const Read &query ) pre( query.status == 200 )
{
    auto response = drogon::HttpResponse::newHttpResponse();
    response->setStatusCode( static_cast< drogon::HttpStatusCode >( query.status ) );
    return response;
}

} // namespace handlers

} // namespace probe
