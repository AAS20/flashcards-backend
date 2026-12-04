#include <gtest/gtest.h>

#include <array>
#include <map>
#include <string>
#include <string_view>

import flashcards.domain;
import flashcards.presentation.error_projection;

namespace
{
TEST( HttpErrorProjection, MapsEveryDomainCodeAndNeverLeaksSanitizedDetails )
{
    using namespace flashcards;
    using Row = std::pair< ErrorCode, unsigned >;
    const std::array rows{ Row{ ErrorCode::invalidInput, 400 },
        Row{ ErrorCode::notFound, 404 },
        Row{ ErrorCode::staleRevision, 409 },
        Row{ ErrorCode::requestConflict, 409 },
        Row{ ErrorCode::unavailable, 503 },
        Row{ ErrorCode::internal, 500 } };
    for( const auto &[code, status] : rows )
    {
        auto result =
            http::projectError( Error{ code, "controlled domain message", { { "name", "controlled field" } } } );
        EXPECT_EQ( result.status, status );
        EXPECT_EQ( result.body.code, describeError( code )->name );
        EXPECT_EQ( result.body.fields.has_value(), code == ErrorCode::invalidInput );
        EXPECT_EQ( result.body.message == "controlled domain message", status < 500 );
    }
    auto unknown = http::projectError( Error{ static_cast< ErrorCode >( 255 ), "must not appear", {} } );
    EXPECT_EQ( unknown.status, 500U );
    EXPECT_EQ( unknown.body.code, "internal" );
    EXPECT_NE( unknown.body.message, "must not appear" );
    EXPECT_FALSE( unknown.body.fields );
}
}
