export module flashcards.application;
import std;
export import flashcards.application.requests;
import flashcards.application.registry;
import flashcards.application.behaviors;

export namespace flashcards
{

class Application
{
public:
    using Logger = application::Logger;

    explicit Application( Repository &repository, Logger logger = {}, Logger diagnostics = {} )
        : m_repository( repository )
        , m_logger( std::move( logger ) )
        , m_diagnostics( std::move( diagnostics ) )
    {
    }

    template< typename Request >
    typename Request::result_type send( Request request ) const
    {
        try
        {
            application::Context  context{ m_repository, m_logger, m_diagnostics };
            application::Registry mediator( context );
            return mediator.send( std::move( request ) );
        }
        catch( const StorageFailure &error )
        {
            const auto code = std::is_same_v< Request, Health > ? ErrorCode::unavailable : error.kind;
            return std::unexpected( application::storageError( code ) );
        }
        catch( ... )
        {
            return std::unexpected( application::storageError( ErrorCode::internal ) );
        }
    }

private:
    Repository &m_repository;
    Logger      m_logger;
    Logger      m_diagnostics;
};

} // namespace flashcards
