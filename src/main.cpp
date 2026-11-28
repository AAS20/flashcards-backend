#include <drogon/drogon.h>

#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>

import flashcards.presentation.http;
import flashcards.application;
import flashcards.contracts;
import flashcards.infrastructure.sqlite;

namespace
{

std::string env
(
    const char *name,
    std::string_view fallback = {}
)
{
    if( const char *value = std::getenv( name ) )
    {
        return value;
    }
    return std::string( fallback );
}

unsigned short listenPort()
{
    auto           value = env( "FLASHCARDS_PORT", "8080" );
    unsigned short port{};
    auto [end, error] = std::from_chars( value.data(), value.data() + value.size(), port );
    if
    (
        error != std::errc{}               ||
        end != value.data() + value.size() ||
        port == 0
    )
    {
        throw std::invalid_argument( "Invalid FLASHCARDS_PORT" );
    }
    return port;
}

std::set< std::string > corsOrigins()
{
    auto configured =
        env( "FLASHCARDS_CORS_ORIGINS",
            "http://localhost:5173,http://127.0.0.1:5173,http://localhost:4173,http://127.0.0.1:4173" );
    std::set< std::string > origins;
    std::string_view        remaining = configured;
    while( !remaining.empty() )
    {
        auto comma  = remaining.find( ',' );
        auto origin = remaining.substr( 0, comma );
        auto first  = origin.find_first_not_of( " \t" );
        if( first != std::string_view::npos )
        {
            origin         = origin.substr( first, origin.find_last_not_of( " \t" ) - first + 1 );
            auto separator = origin.find( "://" );
            if
            (
                ( !origin.starts_with( "http://" ) && !origin.starts_with( "https://" ) ) ||
                origin.size() <= separator + 3                                            ||
                origin.find_first_of( "/?#@* \t\r\n", separator + 3 ) != std::string_view::npos
            )
            {
                throw std::invalid_argument( "Invalid FLASHCARDS_CORS_ORIGINS" );
            }
            origins.emplace( origin );
        }
        if( comma == std::string_view::npos )
        {
            break;
        }
        remaining.remove_prefix( comma + 1 );
    }
    return origins;
}

std::filesystem::path migrationPath( const char *executable )
{
    auto explicitPath = env( "FLASHCARDS_MIGRATIONS" );
    if( !explicitPath.empty() )
    {
        return explicitPath;
    }
    std::error_code error;
    auto            binary = std::filesystem::canonical( "/proc/self/exe", error );
    if( error )
    {
        binary = std::filesystem::absolute( executable );
    }
    auto installed = binary.parent_path().parent_path() / FLASHCARDS_RELATIVE_MIGRATIONS;
    if( std::filesystem::is_directory( installed ) )
    {
        return installed;
    }
    if( std::filesystem::is_directory( FLASHCARDS_INSTALL_MIGRATIONS ) )
    {
        return FLASHCARDS_INSTALL_MIGRATIONS;
    }
    return FLASHCARDS_SOURCE_MIGRATIONS;
}

} // namespace

int main
(
    int  argc,
    char **argv
)
{
    flashcards::enableContractDiagnostics();
    if( argc != 1 )
    {
        std::cerr << "Configure flashcards-server with FLASHCARDS_* environment variables.\n";
        return EXIT_FAILURE;
    }
    try
    {
        auto host    = env( "FLASHCARDS_HOST", "127.0.0.1" );
        auto port    = listenPort();
        auto origins = corsOrigins();
        auto cert    = env( "FLASHCARDS_TLS_CERT" );
        auto key     = env( "FLASHCARDS_TLS_KEY" );
        if( cert.empty() != key.empty() )
        {
            throw std::invalid_argument( "Set both FLASHCARDS_TLS_CERT and FLASHCARDS_TLS_KEY" );
        }

        flashcards::SqliteStore store( env( "FLASHCARDS_DB", "flashcards.db" ), migrationPath( argv[0] ) );
        flashcards::Application application
        (
            store,
            {},
            []( std::string_view operation )
            {
                LOG_TRACE << operation;
            }
        );
        flashcards::registerApi( application, std::move( origins ) );

        constexpr std::size_t maxBody = 64 * 1024;
        auto                 &http    = drogon::app();
        http.setClientMaxBodySize( maxBody )
            .setClientMaxMemoryBodySize( maxBody )
            .setFileTypes( {} )
            .setImplicitPageEnable( false )
            .setThreadNum( 2 )
            .enableServerHeader( false );
        http.addListener
        (
            host,
            port,
            !cert.empty(),
            cert,
            key
        );
        std::clog << "Flashcards listening on " << ( cert.empty() ? "http://" : "https://" ) << host << ':' << port
                  << '\n';
        http.run();
    }
    catch( const std::exception &error )
    {
        std::cerr << "Flashcards startup failed: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
