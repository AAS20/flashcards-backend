#include <gtest/gtest.h>

#include <array>
#include <expected>
#include <meta>

import cqrs;
import injection;
import flashcards.application;
import flashcards.application.behaviors;
import flashcards.application.registry;
import flashcards.application.discovery;

namespace injection_fixture
{
struct Meter
{
    int count = 0;
};
struct Limit
{
    int maximum = 20;
};
struct Context
{
    Meter       meter;
    Limit       limit;
    std::string sequence;
};

struct GetMeter
{
    static Meter &get( Context &context )
    {
        context.sequence += 'm';
        return context.meter;
    }
};

struct GetLimit
{
    static const Limit &get( Context &context )
    {
        context.sequence += 'l';
        return context.limit;
    }
};

struct[[= cqrs::Command{}]]
Add
{
    using result_type = std::expected< Meter *, bool >;
    int amount;
};

[[= cqrs::Handler<>{}]]
Add::result_type add
(
    const Limit &limit,
    const Add   &request,
    Meter       &meter
)
{
    if( meter.count + request.amount > limit.maximum )
    {
        return std::unexpected( false );
    }
    meter.count += request.amount;
    return &meter;
}

using Resolver = injection::Resolver
<
    Context,
    injection::Bindings< injection::Accessor< Meter, GetMeter >, injection::Accessor< const Limit, GetLimit > >
>;
using Registry = cqrs::AutoMediator
<
    cqrs::Configuration< Context, cqrs::Discovery< ^^injection_fixture >, cqrs::PolicySettings<>, Resolver >
>;
}

namespace flashcards
{
namespace
{

template< typename Request, std::meta::info Handler >
consteval bool sameProductionPlan()
{
    using Registry      = application::Registry;
    constexpr auto plan = Registry::policyPlan< Request >();
    return Registry::handlerFor< Request >() == Handler && plan.size() == 4 &&
           plan[0].implementation == ( ^^behaviors::Logging ) &&
           plan[1].implementation == ( ^^behaviors::Measurement ) &&
           plan[2].implementation == ( ^^behaviors::Validation ) &&
           plan[3].implementation == ( ^^behaviors::Transaction ) &&
           ( static_cast< void >( std::meta::extract< cqrs::Logged >( plan[0].value ) ),
               static_cast< void >( std::meta::extract< cqrs::Measured >( plan[1].value ) ),
               static_cast< void >( std::meta::extract< cqrs::Validated >( plan[2].value ) ),
               static_cast< void >( std::meta::extract< cqrs::Transactional >( plan[3].value ) ),
               true );
}

static_assert( application::Registry::requestCount == 14 );
static_assert( sameProductionPlan< Health, ^^handlers::decks::checkHealth >() );
static_assert( sameProductionPlan< ListDecks, ^^handlers::decks::listDecks >() );
static_assert( sameProductionPlan< CreateDeck, ^^handlers::decks::createDeck >() );
static_assert( sameProductionPlan< GetDeck, ^^handlers::decks::getDeck >() );
static_assert( sameProductionPlan< UpdateDeck, ^^handlers::decks::updateDeck >() );
static_assert( sameProductionPlan< DeleteDeck, ^^handlers::decks::deleteDeck >() );
static_assert( sameProductionPlan< ListCards, ^^handlers::cards::listCards >() );
static_assert( sameProductionPlan< CreateCard, ^^handlers::cards::createCard >() );
static_assert( sameProductionPlan< GetCard, ^^handlers::cards::getCard >() );
static_assert( sameProductionPlan< UpdateCard, ^^handlers::cards::updateCard >() );
static_assert( sameProductionPlan< DeleteCard, ^^handlers::cards::deleteCard >() );
static_assert( sameProductionPlan< Study, ^^handlers::study::study >() );
static_assert( sameProductionPlan< AddReview, ^^handlers::study::addReview >() );
static_assert( sameProductionPlan< GetStatistics, ^^handlers::study::getStatistics >() );

TEST( Mediator, ResolvesExplicitReferencesOnceInParameterOrder )
{
    injection_fixture::Context  context;
    injection_fixture::Registry mediator( context );
    const auto                  result = mediator.send( injection_fixture::Add{ 7 } );
    ASSERT_TRUE( result );
    EXPECT_EQ( *result, &context.meter );
    EXPECT_EQ( context.meter.count, 7 );
    EXPECT_EQ( context.sequence, "lm" );
    EXPECT_FALSE( mediator.send( injection_fixture::Add{ 20 } ) );
    EXPECT_EQ( context.meter.count, 7 );
    EXPECT_EQ( context.sequence, "lmlm" );
}

TEST( ErrorMetadata, PreservesSixStableIdentitiesAndRejectsUnknownValues )
{
    using Row = std::pair< ErrorCode, std::string_view >;
    const std::array expected{ Row{ ErrorCode::invalidInput, "invalid_input" },
        Row{ ErrorCode::notFound, "not_found" },
        Row{ ErrorCode::staleRevision, "stale_revision" },
        Row{ ErrorCode::requestConflict, "request_conflict" },
        Row{ ErrorCode::unavailable, "unavailable" },
        Row{ ErrorCode::internal, "internal" } };
    for( const auto &[code, name] : expected )
    {
        const auto metadata = describeError( code );
        ASSERT_TRUE( metadata.has_value() );
        EXPECT_EQ( metadata->domain, "flashcards" );
        EXPECT_EQ( metadata->name, name );
        EXPECT_EQ( metadata->value, code );
    }
    EXPECT_FALSE( describeError( static_cast< ErrorCode >( 255 ) ).has_value() );
}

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
