module;
#include <expected>
#include <utility>

export module flashcards.controllers.common;
import flashcards.application;
import flashcards.presentation.dto;

export namespace flashcards::controllers
{

template< typename T >
auto projectResult( Result< T > result ) -> Result< decltype( wire::project( *result ) ) >
{
    if( !result )
    {
        return std::unexpected( std::move( result.error() ) );
    }
    return wire::project( *result );
}

inline Result< wire::Health > healthResult( Result< void > result )
{
    if( !result )
    {
        return std::unexpected( std::move( result.error() ) );
    }
    return wire::Health{};
}

struct ReviewStatus
{
    static unsigned status( const ReviewOutcome &result )
    {
        return result.inserted ? 201 : 200;
    }

    static wire::Review payload( const ReviewOutcome &result )
    {
        return wire::project( result.review );
    }
};

} // namespace flashcards::controllers
