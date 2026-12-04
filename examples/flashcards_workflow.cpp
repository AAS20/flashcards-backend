#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <tuple>

import cqrs.workflow;
import flashcards.application;
import flashcards.examples.workflow;
import flashcards.infrastructure.sqlite;

namespace fs = std::filesystem;
namespace wf = cqrs::workflow;
namespace f  = flashcards;

namespace
{
struct Temporary
{
    fs::path directory;
    Temporary()
    {
        auto opaque = ( fs::temp_directory_path() / "flashcards-workflow-XXXXXX" ).string();
        if( !mkdtemp( opaque.data() ) )
        {
            throw std::runtime_error( "Cannot create isolated directory" );
        }
        directory = opaque;
    }
    ~Temporary()
    {
        std::error_code issue;
        fs::remove_all( directory, issue );
    }
};
}

int main
(
    int  argc,
    char **argv
)
{
    if( argc != 2 )
    {
        return EXIT_FAILURE;
    }
    Temporary      temp;
    f::SqliteStore storage( temp.directory / "fixture.db", argv[1] );
    f::Application application( storage );
    auto           created = application.send( f::CreateDeck{ "Signals", "" } );
    if( !created || !application.send( f::CreateCard{ created->id, "Nyquist?", "2f" } ) )
    {
        return EXIT_FAILURE;
    }
    auto graph  = f::examples::deckDetails();
    auto result = wf::run< f::Error >( application, graph, created->id );
    if
    (
        !result            ||
        result->first != 1 ||
        result->second != 1
    )
    {
        return EXIT_FAILURE;
    }
    auto missing = wf::run< f::Error >( application, graph, static_cast< f::Id >( 600 ) );
    if( missing || missing.error().code != f::ErrorCode::notFound )
    {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
