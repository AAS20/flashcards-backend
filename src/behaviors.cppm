module;
#include <chrono>
#include <expected>
#include <map>
#include <meta>
#include <string>
#include <type_traits>
#include <utility>

export module flashcards.application.behaviors;
import validation;
import cqrs;
import flashcards.application.requests;

export namespace flashcards::application
{

template< typename Request >
Result< void > validate( Request &input )
{
    auto result = validation::validate( input );
    if( result )
    {
        return {};
    }
    std::map< std::string, std::string > fields;
    for( auto &error : result.error() )
    {
        fields.try_emplace( std::move( error.path ), std::move( error.message ) );
    }
    return std::unexpected( Error{ ErrorCode::invalidInput, "Некорректные данные", std::move( fields ) } );
}

} // namespace flashcards::application

export namespace flashcards::behaviors
{

struct[[= cqrs::Behavior{ 10 }]]
Logging
{
    using policy_type = cqrs::Logged;

    template< typename Request >
    auto handle
    (
        Request &,
        application::Context &context,
        auto next,
        cqrs::Logged
    )
    {
        constexpr auto name = std::meta::identifier_of( ^^Request );
        if( context.logger )
        {
            context.logger( name );
        }
        if( context.diagnostics )
        {
            context.diagnostics( std::string( name ) + " started" );
        }
        auto result = next();
        if( context.diagnostics )
        {
            context.diagnostics( std::string( name ) + ( result ? " succeeded" : " rejected" ) );
        }
        return result;
    }
};

struct[[= cqrs::Behavior{ 20 }]]
Measurement
{
    using policy_type = cqrs::Measured;

    template< typename Request >
    auto handle
    (
        Request &,
        application::Context &context,
        auto next,
        cqrs::Measured
    )
    {
        const auto start  = std::chrono::steady_clock::now();
        auto       result = next();
        if( context.diagnostics )
        {
            const auto elapsed =
                std::chrono::duration_cast< std::chrono::microseconds >( std::chrono::steady_clock::now() - start );
            context.diagnostics
            (
                std::string( std::meta::identifier_of( ^^Request ) ) + " " + std::to_string( elapsed.count() ) + " us"
            );
        }
        return result;
    }
};

struct[[= cqrs::Behavior{ 30 }]]
Validation
{
    using policy_type = cqrs::Validated;

    template< typename Request >
    typename Request::result_type handle
    (
        Request &request,
        application::Context &,
        auto next,
        cqrs::Validated
    )
    {
        if( auto result = application::validate( request ); !result )
        {
            return std::unexpected( std::move( result.error() ) );
        }
        return next();
    }
};

struct[[= cqrs::Behavior{ 40 }]]
Transaction
{
    using policy_type = cqrs::Transactional;

    template< typename Request >
    typename Request::result_type handle
    (
        Request &,
        application::Context &context,
        auto next,
        cqrs::Transactional
    )
    {
        if( context.transactionActive )
        {
            return std::unexpected( application::storageError( ErrorCode::internal ) );
        }
        struct Reset
        {
            bool &active;
            ~Reset()
            {
                active = false;
            }
        };
        context.transactionActive = true;
        const Reset reset{ context.transactionActive };

        // Read transactions preserve snapshot consistency. Writes acquire the SQLite
        // write lock before reading revisions and UUIDs; the repository owns rollback.
        try
        {
            auto transaction = context.repository.begin( Request::writes );
            auto result      = next();
            if( result )
            {
                transaction->commit();
            }
            return result;
        }
        catch( const StorageFailure &failure )
        {
            const auto code = std::is_same_v< Request, Health > ? ErrorCode::unavailable : failure.kind;
            return std::unexpected( application::storageError( code ) );
        }
    }
};

} // namespace flashcards::behaviors
