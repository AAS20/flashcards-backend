#include <gtest/gtest.h>
#include <json/json.h>

#include <expected>
#include <meta>
#include <limits>
#include <string>
#include <utility>
#include <vector>

import flashcards.application.requests;
import flashcards.presentation.dto;
import serialization;

namespace
{
TEST( StrongValues, PreserveUnicodeIdWhitespaceAndMoveInvariant )
{
    using namespace flashcards;
    auto name = application::DeckNameValue::create( "  Fox 🦊  " );
    ASSERT_TRUE( name );
    auto moved = std::move( *name );
    EXPECT_EQ( name->get(), "Fox 🦊" );
    EXPECT_EQ( moved.copyValue(), "Fox 🦊" );
    EXPECT_FALSE( application::DeckNameValue::create( " " ) );
    EXPECT_FALSE( application::DeckNameValue::create( std::string( 101, 'x' ) ) );
    EXPECT_FALSE( application::DeckNameValue::create( std::string( "x\0y", 3 ) ) );
    EXPECT_FALSE( application::DeckNameValue::create( std::string( "\xFF", 1 ) ) );
    EXPECT_TRUE( application::DeckDescriptionValue::create( "" ) );
    auto description = application::DeckDescriptionValue::create( "  a \n b  " );
    ASSERT_TRUE( description );
    EXPECT_EQ( description->get(), "  a \n b  " );
    EXPECT_TRUE( application::PositiveId::create( 1 ) );
    EXPECT_TRUE( application::PositiveId::create( maxSafeInteger ) );
    EXPECT_FALSE( application::PositiveId::create( 0 ) );
    EXPECT_FALSE( application::PositiveId::create( maxSafeInteger + 1 ) );
    auto uuid = application::ReviewRequestIdValue::create( "7BA7B810-9DAD-11D1-80B4-00C04FD430C8" );
    ASSERT_TRUE( uuid );
    EXPECT_EQ( uuid->get(), "7ba7b810-9dad-11d1-80b4-00c04fd430c8" );
}

TEST( StrongValues, CodecUsesUnderlyingScalarAndSharedSchemaHints )
{
    using namespace flashcards;
    using Codec        = wire::ValidatedScalarCodec< application::DeckNameValue >;
    const auto decoded = Codec::deserialize( Json::Value( "  Fox  " ) );
    ASSERT_TRUE( decoded );
    auto encoded = Codec::serialize( *decoded );
    ASSERT_TRUE( encoded );
    EXPECT_EQ( encoded->asString(), "Fox" );
    EXPECT_FALSE( Codec::deserialize( Json::Value( "   " ) ) );
    EXPECT_FALSE( Codec::deserialize( Json::Value( 7 ) ) );
    const auto input = Codec::schema( json::Direction::input );
    EXPECT_EQ( input["type"].asString(), "string" );
    EXPECT_EQ( input["minLength"].asUInt(), 1U );
    EXPECT_EQ( input["x-normalizedMaxLength"].asUInt(), 100U );
    EXPECT_FALSE( input.isMember( "maxLength" ) );
}
}
