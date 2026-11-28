#include <drogon/HttpResponse.h>

import flashcards_probe.registry;

int main()
{
    return probe::send( probe::Read{ 200 } )->statusCode() == drogon::k200OK ? 0 : 1;
}
