#include <gtest/gtest.h>

#include <array>
#include <expected>
#include <meta>

import cqrs;
import flashcards.application;
import flashcards.application.behaviors;

namespace flashcards
{
namespace
{

TEST( TextValidation, TrimsUnicodeWhitespaceAndPreservesLineBreaks )
{
    EXPECT_EQ( validateText( "\u00a0  вопрос\nи ответ\t\u3000", 2000, true ), "вопрос\nи ответ" );
    EXPECT_EQ( validateText( "\n описание \n", 1000, false ), "\n описание \n" );
    EXPECT_EQ( validateText( "", 1000, false ), "" );
    EXPECT_FALSE( validateText( "\t\u00a0\u2003\u3000", 100, true ) );
}

TEST( TextValidation, UsesCodePointsForAllFieldLimits )
{
    for( const std::size_t limit : { 100, 1000, 2000 } )
    {
        std::string valid;
        for( std::size_t n = 0; n < limit; ++n )
        {
            valid += "🌿";
        }
        EXPECT_TRUE( validateText( valid, limit, limit != 1000 ) );
        EXPECT_FALSE( validateText( valid + "я", limit, limit != 1000 ) );
    }
}

TEST( TextValidation, RejectsInvalidUtf8AndEmbeddedNulls )
{
    for( const auto *broken : { "\x80", "\xC0\xAF", "\xE2\x82", "\xED\xA0\x80", "\xF4\x90\x80\x80" } )
    {
        EXPECT_FALSE( validateText( broken, 100, true ) );
    }
    EXPECT_FALSE( validateText( std::string( "left\0right", 10 ), 100, true ) );
}

TEST( RequestValidation, NormalizesUuidsAndReportsEveryInvalidField )
{
    EXPECT_EQ( normalizeUuid( "ABCD0123-4567-489A-8BCD-123456789ABC" ), "abcd0123-4567-489a-8bcd-123456789abc" );
    EXPECT_FALSE( normalizeUuid( "abcd0123-4567-489a-8bcd-123456789abg" ) );
    EXPECT_FALSE( normalizeUuid( "abcd01234567-489a-8bcd-123456789abc" ) );
    AddReview  review{ 0, "missing", maxSafeInteger + 1, true };
    const auto result = application::validate( review );
    ASSERT_FALSE( result );
    EXPECT_EQ( result.error().code, ErrorCode::invalidInput );
    EXPECT_TRUE( result.error().fields.contains( "card_id" ) );
    EXPECT_TRUE( result.error().fields.contains( "revision" ) );
    EXPECT_TRUE( result.error().fields.contains( "request_id" ) );
    EXPECT_TRUE( validId( maxSafeInteger ) );
    EXPECT_FALSE( validId( -1 ) );

    Study invalidMode{ 1, "new" };
    EXPECT_FALSE( application::validate( invalidMode ) );
}

TEST( Statistics, EmptyAndEachPossibleLastRating )
{
    EXPECT_EQ( cardStatus( std::nullopt ), CardStatus::fresh );
    EXPECT_EQ( cardStatus( true ), CardStatus::remembered );
    EXPECT_EQ( cardStatus( false ), CardStatus::forgotten );

    const auto empty = calculateStatistics( {} );
    EXPECT_EQ( empty.total, 0 );
    EXPECT_EQ( empty.newCount, 0 );
    EXPECT_EQ( empty.rememberedCount, 0 );
    EXPECT_EQ( empty.forgottenCount, 0 );
    EXPECT_EQ( empty.reviewCount, 0 );

    const std::array progress{ CardProgress{ std::nullopt, 0 },
        CardProgress{ true, 5 },
        CardProgress{ false, 2 },
        CardProgress{ true, 1 } };
    const auto       stats = calculateStatistics( progress );
    EXPECT_EQ( stats.total, 4 );
    EXPECT_EQ( stats.newCount, 1 );
    EXPECT_EQ( stats.rememberedCount, 2 );
    EXPECT_EQ( stats.forgottenCount, 1 );
    EXPECT_EQ( stats.reviewCount, 8 );
    EXPECT_EQ( stats.total, stats.newCount + stats.rememberedCount + stats.forgottenCount );
}

} // namespace

namespace test_cqrs
{

struct CounterQuery
{
    using result_type = std::expected< int, bool >;
    int offset;
};
struct Counter
{
    int invoked = 0;
};
struct CheckOffset
{
    using cqrs_policy = cqrs::MandatoryPolicy;
};

[[
    = cqrs::Handler< CounterQuery >{},
    = CheckOffset{}
]]
CounterQuery::result_type count
    (
        Counter            &state,
        const CounterQuery &query
    )
{
    ++state.invoked;
    return query.offset + 1;
}

struct[[= cqrs::Behavior{ 10 }]]
OffsetBehavior
{
    using policy_type = CheckOffset;
    CounterQuery::result_type handle
    (
        CounterQuery &query,
        Counter &,
        auto next,
        CheckOffset
    )
    {
        if( query.offset < 0 )
        {
            return std::unexpected( false );
        }
        query.offset += 10;
        return next();
    }
};

} // namespace test_cqrs
namespace
{

TEST( Mediator, UsesTypedRegistryAndDoesNotInvokeRejectedHandler )
{
    using namespace test_cqrs;
    using Registry = cqrs::Mediator< cqrs::Catalog< CounterQuery >, Counter, ^^test_cqrs >;
    Counter  state;
    Registry mediator( state );
    EXPECT_FALSE( mediator.send( CounterQuery{ -1 } ) );
    EXPECT_EQ( state.invoked, 0 );
    EXPECT_EQ( mediator.send( CounterQuery{ 2 } ), 13 );
    EXPECT_EQ( state.invoked, 1 );
}

} // namespace
} // namespace flashcards
