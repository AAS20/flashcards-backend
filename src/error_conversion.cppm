export module flashcards.application.error_conversion;
import errors;
import flashcards.application.requests;

namespace flashcards::application
{
struct StorageBoundary
{
};
struct HealthStorageBoundary
{
};
}

template<>
struct errors::Converter< flashcards::StorageFailure, flashcards::Error, flashcards::application::StorageBoundary >
{
    static flashcards::Error apply( const flashcards::StorageFailure &failure )
    {
        return flashcards::application::storageError( failure.kind );
    }
};

template<>
struct errors::
    Converter< flashcards::StorageFailure, flashcards::Error, flashcards::application::HealthStorageBoundary >
{
    static flashcards::Error apply( const flashcards::StorageFailure & )
    {
        return flashcards::application::storageError( flashcards::ErrorCode::unavailable );
    }
};

export namespace flashcards::application
{
[[nodiscard]]
Error storageFailureError
(
    const StorageFailure &failure,
    bool                 health
)
{
    if( health )
    {
        return errors::convert< Error, HealthStorageBoundary >( failure );
    }
    return errors::convert< Error, StorageBoundary >( failure );
}
}
