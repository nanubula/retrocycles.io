// The parts of client integrity that go public: the fixed check, the image view, the formats and the client's refusals.

#include "doctest.h"

#include "gIntegrityImage.h"
#include "gIntegrityProtocol.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <vector>

namespace
{
std::vector< uint8_t > const & FakeImage()
{
    static std::vector< uint8_t > const image = []
    {
        std::vector< uint8_t > bytes( 200000 );
        for ( size_t i = 0; i < bytes.size(); ++i )
            bytes[ i ] = uint8_t( i * 31 + ( i >> 8 ) );
        return bytes;
    }();
    return image;
}
int32_t const sg_slots[ gINTEGRITY_SLOTS ] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, -16 };

// a view of these bytes, as a server reads it from a file
void LoadView( std::vector< uint8_t > const & bytes, gIntegrityImageView & view )
{
    std::vector< uint8_t > file( 13 + 5 );
    memcpy( file.data(), "RCIMAGE1", 8 );
    file[ 8 ] = 5;
    for ( int i = 0; i < 4; ++i )
        file[ 9 + i ] = uint8_t( bytes.size() >> ( 8 * i ) );
    memcpy( file.data() + 13, "other", 5 );
    file.insert( file.end(), bytes.begin(), bytes.end() );
    std::string error;
    REQUIRE_MESSAGE( view.LoadImageFile( file.data(), file.size(), "", error ), error );
}
gIntegrityImageView const & View()
{
    static gIntegrityImageView * const view = []
    {
        gIntegrityImageView * const fresh = new gIntegrityImageView;
        LoadView( FakeImage(), *fresh );
        return fresh;
    }();
    return *view;
}

gIntegrityRange Range( uint32_t offset, uint32_t length )
{
    gIntegrityRange range;
    range.offset = offset;
    range.length = length;
    return range;
}

gIntegrityParameters Parameters()
{
    gIntegrityParameters parameters;
    parameters.ranges = { Range( 100, 5000 ) };
    parameters.slots = { 3, 15 };
    return parameters;
}

gIntegrityCheckResult Run( gIntegrityChallenge const & challenge, gIntegrityImageView const & view = View() )
{
    gIntegrityCheckResult result;
    gIntegrityRunCheck( challenge, view, sg_slots, result );
    return result;
}

bool AllZero( uint8_t const * bytes )
{
    for ( size_t i = 0; i < gINTEGRITY_HASH; ++i )
        if ( bytes[ i ] )
            return false;
    return true;
}

uint8_t const sg_seedA[ 32 ] = { 1, 2, 3 };
uint8_t const sg_seedB[ 32 ] = { 9, 9, 9 };

gIntegrityHello Hello()
{
    gIntegrityHello hello;
    hello.serverId = "test-room";
    hello.nonce[ 0 ] = 11;
    hello.session[ 0 ] = 22;
    hello.flags = gINTEGRITY_HELLO_WANTS_INSTALL;
    hello.expiresAt = 1000000;
    hello.addresses = { "203.0.113.7:4534" };
    hello.signature = gIntegritySign( sg_seedA, gIntegrityHelloMessage( hello ) );
    return hello;
}

gIntegrityChallenge Challenge( uint8_t const * seed = sg_seedA )
{
    gIntegrityChallenge challenge;
    challenge.serverId = "test-room";
    challenge.session[ 0 ] = 22;
    challenge.nonce[ 0 ] = 33;
    challenge.expiresAt = 1000000;
    challenge.parameters = Parameters();
    challenge.signature = gIntegritySign( seed, gIntegrityChallengeMessage( challenge ) );
    return challenge;
}
std::vector< gIntegrityKey > Keys()
{
    return std::vector< gIntegrityKey >( 1, gIntegrityPublicKey( sg_seedA ) );
}
}

TEST_SUITE( "gIntegrityCheck" )
{
    TEST_CASE( "the same challenge gives the same result; another nonce, session, room or range another hash" )
    {
        gIntegrityCheckResult const one = Run( Challenge() ), two = Run( Challenge() );
        REQUIRE_FALSE( one.fault );
        CHECK( memcmp( one.hash, two.hash, gINTEGRITY_HASH ) == 0 );
        CHECK_FALSE( AllZero( one.hash ) );

        gIntegrityChallenge other = Challenge();
        other.nonce[ 1 ] = 1;
        CHECK( memcmp( one.hash, Run( other ).hash, gINTEGRITY_HASH ) != 0 );
        other = Challenge();
        other.session[ 1 ] = 1;
        CHECK( memcmp( one.hash, Run( other ).hash, gINTEGRITY_HASH ) != 0 );
        other = Challenge();
        other.serverId = "another-room";
        CHECK( memcmp( one.hash, Run( other ).hash, gINTEGRITY_HASH ) != 0 );
        other = Challenge();
        other.parameters.ranges[ 0 ].offset += 1;
        CHECK( memcmp( one.hash, Run( other ).hash, gINTEGRITY_HASH ) != 0 );
    }
    TEST_CASE( "the same bytes as one range or as two ranges are not the same answer" )
    {
        gIntegrityChallenge whole = Challenge(), parts = Challenge();
        whole.parameters.ranges = { Range( 100, 200 ) };
        parts.parameters.ranges = { Range( 100, 100 ), Range( 200, 100 ) };
        CHECK( memcmp( Run( whole ).hash, Run( parts ).hash, gINTEGRITY_HASH ) != 0 );
    }
    TEST_CASE( "one changed byte in a range changes the hash; outside the ranges it does not" )
    {
        std::vector< uint8_t > changed = FakeImage();
        changed[ 2000 ] ^= 1;
        gIntegrityImageView view;
        LoadView( changed, view );
        gIntegrityCheckResult const honest = Run( Challenge() );
        CHECK( memcmp( honest.hash, Run( Challenge(), view ).hash, gINTEGRITY_HASH ) != 0 );
        gIntegrityChallenge elsewhere = Challenge();
        elsewhere.parameters.ranges = { Range( 3000, 500 ) };
        CHECK( memcmp( Run( elsewhere ).hash, Run( elsewhere, view ).hash, gINTEGRITY_HASH ) == 0 );
    }
    TEST_CASE( "the values come in the order the parameters ask for, and are not in the hash" )
    {
        gIntegrityCheckResult const result = Run( Challenge() );
        CHECK( result.values == std::vector< int32_t >{ 4, -16 } );
        gIntegrityChallenge other = Challenge();
        other.parameters.slots = { 15, 3, 3 };
        gIntegrityCheckResult const swapped = Run( other );
        CHECK( swapped.values == std::vector< int32_t >{ -16, 4, 4 } );
        CHECK( memcmp( result.hash, swapped.hash, gINTEGRITY_HASH ) == 0 );
    }
    TEST_CASE( "a range outside the image is a fault: no hash, no values" )
    {
        uint32_t const size = uint32_t( FakeImage().size() );
        for ( gIntegrityRange const & range : { Range( size, 1 ), Range( size - 3, 4 ), Range( 10, size ), Range( 0xfffffff0u, 2 ) } )
        {
            gIntegrityChallenge challenge = Challenge();
            challenge.parameters.ranges = { Range( 0, 16 ), range };
            gIntegrityCheckResult const result = Run( challenge );
            CHECK( result.fault );
            CHECK( AllZero( result.hash ) );
            CHECK( result.values.empty() );
        }
        // the last byte is inside
        gIntegrityChallenge last = Challenge();
        last.parameters.ranges = { Range( size - 1, 1 ) };
        CHECK_FALSE( Run( last ).fault );
    }
    TEST_CASE( "an empty view, as a client whose view did not load: a fault" )
    {
        gIntegrityImageView empty;
        CHECK( Run( Challenge(), empty ).fault );
    }
    TEST_CASE( "the check does no work for parameters over the limits, whoever built them" )
    {
        gIntegrityChallenge large = Challenge();
        large.parameters.ranges.assign( gINTEGRITY_MAX_RANGES + 1, Range( 0, 16 ) );
        CHECK( Run( large ).fault );
    }
}

TEST_SUITE( "gIntegrityParameters" )
{
    TEST_CASE( "the parameters survive the wire, and they have one form" )
    {
        std::vector< uint8_t > bytes = gIntegrityEncodeParameters( Parameters() );
        CHECK( gIntegrityHex( bytes.data(), bytes.size() ) == "016400000088130000" "02030f" );
        gIntegrityParameters back;
        REQUIRE( gIntegrityDecodeParameters( bytes.data(), bytes.size(), back ) );
        CHECK( gIntegrityEncodeParameters( back ) == bytes );
        for ( size_t cut = 0; cut < bytes.size(); ++cut )
            CHECK_FALSE( gIntegrityDecodeParameters( bytes.data(), cut, back ) );
        bytes.push_back( 0 );
        CHECK_FALSE( gIntegrityDecodeParameters( bytes.data(), bytes.size(), back ) );
    }
    TEST_CASE( "refused at the parser: too many ranges or values, too many bytes, an unknown value" )
    {
        auto const decodes = []( gIntegrityParameters const & parameters )
        {
            std::vector< uint8_t > const bytes = gIntegrityEncodeParameters( parameters );
            gIntegrityParameters back;
            return gIntegrityDecodeParameters( bytes.data(), bytes.size(), back );
        };
        gIntegrityParameters p = Parameters();
        CHECK( decodes( p ) );

        p.ranges.assign( gINTEGRITY_MAX_RANGES, Range( 0, 16 ) );
        CHECK( decodes( p ) );
        p.ranges.assign( gINTEGRITY_MAX_RANGES + 1, Range( 0, 16 ) );
        CHECK_FALSE( decodes( p ) );
        p.ranges.clear();
        CHECK_FALSE( decodes( p ) );

        p.ranges = { Range( 0, gINTEGRITY_MAX_HASH_BYTES ) };
        CHECK( decodes( p ) );
        p.ranges = { Range( 0, gINTEGRITY_MAX_HASH_BYTES + 1 ) };
        CHECK_FALSE( decodes( p ) );
        // the sum counts: each one alone is inside
        p.ranges = { Range( 0, gINTEGRITY_MAX_HASH_BYTES ), Range( 0, 1 ) };
        CHECK_FALSE( decodes( p ) );
        // the sum does not wrap
        p.ranges.assign( gINTEGRITY_MAX_RANGES, Range( 0, 0x20000000u ) );
        CHECK_FALSE( decodes( p ) );

        p.ranges = { Range( 0, 0 ) };
        CHECK_FALSE( decodes( p ) );
        p.ranges = { Range( 0xffffffffu, 2 ) };
        CHECK_FALSE( decodes( p ) );

        p = Parameters();
        p.slots.clear();
        CHECK( decodes( p ) );
        p.slots.assign( gINTEGRITY_SLOTS, 0 );
        CHECK( decodes( p ) );
        p.slots.assign( gINTEGRITY_SLOTS + 1, 0 );
        CHECK_FALSE( decodes( p ) );
        p.slots = { uint8_t( gINTEGRITY_SLOTS ) };
        CHECK_FALSE( decodes( p ) );
    }
    TEST_CASE( "a challenge whose parameters are over a limit does not decode" )
    {
        gIntegrityChallenge large = Challenge();
        large.parameters.ranges.assign( gINTEGRITY_MAX_RANGES + 1, Range( 0, 16 ) );
        std::vector< uint8_t > const bytes = gIntegrityEncode( large );
        gIntegrityChallenge back;
        CHECK_FALSE( gIntegrityDecode( bytes.data(), bytes.size(), back ) );
    }
}

TEST_SUITE( "gIntegrityProtocol" )
{
    TEST_CASE( "each format survives the wire, and a cut or a longer message is refused" )
    {
        gIntegrityHello hello = Hello();
        hello.flags = gINTEGRITY_HELLO_WANTS_INSTALL;
        std::vector< uint8_t > bytes = gIntegrityEncode( hello );
        gIntegrityHello backHello;
        REQUIRE( gIntegrityDecode( bytes.data(), bytes.size(), backHello ) );
        CHECK( backHello.serverId == "test-room" );
        CHECK( backHello.flags == 1 );
        CHECK( backHello.nonce == hello.nonce );
        CHECK( backHello.expiresAt == hello.expiresAt );
        CHECK( backHello.addresses == hello.addresses );
        CHECK( backHello.signature == hello.signature );
        for ( size_t cut = 0; cut < bytes.size(); ++cut )
            CHECK_FALSE( gIntegrityDecode( bytes.data(), cut, backHello ) );
        CHECK_FALSE( gIntegrityDecode( bytes.data(), bytes.size() - 1, backHello ) );
        bytes.push_back( 0 );
        CHECK_FALSE( gIntegrityDecode( bytes.data(), bytes.size(), backHello ) );

        gIntegrityAnswer answer;
        answer.releaseId = "desktop.7";
        answer.os = "windows-x64";
        answer.connection = "203.0.113.7:4534";
        answer.installId = "abc";
        answer.signature[ 5 ] = 1;
        bytes = gIntegrityEncode( answer );
        gIntegrityAnswer backAnswer;
        REQUIRE( gIntegrityDecode( bytes.data(), bytes.size(), backAnswer ) );
        CHECK( backAnswer.releaseId == "desktop.7" );
        CHECK( backAnswer.installId == "abc" );
        CHECK( backAnswer.connection == "203.0.113.7:4534" );
        CHECK( backAnswer.signature == answer.signature );

        gIntegrityChallenge const challenge = Challenge();
        bytes = gIntegrityEncode( challenge );
        gIntegrityChallenge backChallenge;
        REQUIRE( gIntegrityDecode( bytes.data(), bytes.size(), backChallenge ) );
        CHECK( gIntegrityEncodeParameters( backChallenge.parameters ) == gIntegrityEncodeParameters( challenge.parameters ) );
        CHECK( backChallenge.expiresAt == challenge.expiresAt );
        CHECK( gIntegrityChallengeMessage( backChallenge ) == gIntegrityChallengeMessage( challenge ) );
        for ( size_t cut = 0; cut < bytes.size(); ++cut )
            CHECK_FALSE( gIntegrityDecode( bytes.data(), cut, backChallenge ) );

        gIntegrityResult result;
        result.nonce[ 3 ] = 9;
        result.check.hash[ 31 ] = 77;
        result.check.values = { 123, -5 };
        bytes = gIntegrityEncode( result );
        gIntegrityResult backResult;
        REQUIRE( gIntegrityDecode( bytes.data(), bytes.size(), backResult ) );
        CHECK( backResult.check.hash[ 31 ] == 77 );
        CHECK( backResult.check.values == result.check.values );
        CHECK( backResult.nonce == result.nonce );
        for ( size_t cut = 0; cut < bytes.size(); ++cut )
            CHECK_FALSE( gIntegrityDecode( bytes.data(), cut, backResult ) );
        result.check.values.assign( gINTEGRITY_SLOTS + 1, 0 );
        bytes = gIntegrityEncode( result );
        CHECK_FALSE( gIntegrityDecode( bytes.data(), bytes.size(), backResult ) );
    }
    TEST_CASE( "a message too long for a packet is refused before it is read" )
    {
        std::vector< uint8_t > const huge( gINTEGRITY_MAX_MESSAGE + 1, 1 );
        gIntegrityHello hello;
        gIntegrityAnswer answer;
        gIntegrityChallenge challenge;
        gIntegrityResult result;
        CHECK_FALSE( gIntegrityDecode( huge.data(), huge.size(), hello ) );
        CHECK_FALSE( gIntegrityDecode( huge.data(), huge.size(), answer ) );
        CHECK_FALSE( gIntegrityDecode( huge.data(), huge.size(), challenge ) );
        CHECK_FALSE( gIntegrityDecode( huge.data(), huge.size(), result ) );
    }
    TEST_CASE( "a hello that the platform signed for this address passes" )
    {
        CHECK( gIntegrityCheckHello( Hello(), Keys(), "203.0.113.7:4534", 999000 ) == gIntegrityRefusedNone );
        // the room's own part is outside the signature: a new nonce and session for each connection, with no request to the platform
        gIntegrityHello hello = Hello();
        hello.nonce[ 7 ] = 99;
        hello.session[ 7 ] = 98;
        CHECK( gIntegrityCheckHello( hello, Keys(), "203.0.113.7:4534", 999000 ) == gIntegrityRefusedNone );
        // any of its addresses, and any key this build trusts
        hello.addresses = { "198.51.100.9:4534", "203.0.113.7:4534" };
        hello.signature = gIntegritySign( sg_seedB, gIntegrityHelloMessage( hello ) );
        std::vector< gIntegrityKey > keys = Keys();
        keys.push_back( gIntegrityPublicKey( sg_seedB ) );
        CHECK( gIntegrityCheckHello( hello, keys, "203.0.113.7:4534", 999000 ) == gIntegrityRefusedNone );
        CHECK( gIntegrityCheckHello( hello, keys, "198.51.100.9:4534", 999000 ) == gIntegrityRefusedNone );
    }
    TEST_CASE( "refused: a hello with no signature" )
    {
        gIntegrityHello hello = Hello();
        hello.signature = gIntegritySignature{};
        CHECK( gIntegrityCheckHello( hello, Keys(), "203.0.113.7:4534", 999000 ) == gIntegrityRefusedBadSignature );
        // a hello with only nonce, session and room, as in the first version of this format: it does not decode
        gIntegrityHello back;
        std::vector< uint8_t > bytes( 1, 1 );
        bytes.resize( 1 + 1 + 32 + 16, 0 );
        bytes.push_back( 1 );
        bytes.push_back( 'r' );
        CHECK_FALSE( gIntegrityDecode( bytes.data(), bytes.size(), back ) );
    }
    TEST_CASE( "refused: a build with no key trusts no hello" )
    {
        CHECK( gIntegrityCheckHello( Hello(), std::vector< gIntegrityKey >(), "203.0.113.7:4534", 999000 ) == gIntegrityRefusedNoKeys );
    }
    TEST_CASE( "refused: a hello signed by another key" )
    {
        gIntegrityHello hello = Hello();
        hello.signature = gIntegritySign( sg_seedB, gIntegrityHelloMessage( hello ) );
        CHECK( gIntegrityCheckHello( hello, Keys(), "203.0.113.7:4534", 999000 ) == gIntegrityRefusedBadSignature );
    }
    TEST_CASE( "refused: a hello with a field changed after the signature" )
    {
        gIntegrityHello changed = Hello();
        changed.addresses[ 0 ] = "192.0.2.66:4534";
        CHECK( gIntegrityCheckHello( changed, Keys(), "192.0.2.66:4534", 999000 ) == gIntegrityRefusedBadSignature );
        changed = Hello();
        changed.addresses.push_back( "192.0.2.66:4534" );
        CHECK( gIntegrityCheckHello( changed, Keys(), "192.0.2.66:4534", 999000 ) == gIntegrityRefusedBadSignature );
        changed = Hello();
        changed.expiresAt += 1;
        CHECK( gIntegrityCheckHello( changed, Keys(), "203.0.113.7:4534", 999000 ) == gIntegrityRefusedBadSignature );
        changed = Hello();
        changed.flags = 0;
        CHECK( gIntegrityCheckHello( changed, Keys(), "203.0.113.7:4534", 999000 ) == gIntegrityRefusedBadSignature );
    }
    TEST_CASE( "refused: a real room's hello at another address (a forwarding server)" )
    {
        CHECK( gIntegrityCheckHello( Hello(), Keys(), "192.0.2.66:4534", 999000 ) == gIntegrityRefusedWrongAddress );
        // the same host at another port is another room
        CHECK( gIntegrityCheckHello( Hello(), Keys(), "203.0.113.7:4535", 999000 ) == gIntegrityRefusedWrongAddress );
        // a client with no address at all
        CHECK( gIntegrityCheckHello( Hello(), Keys(), "", 999000 ) == gIntegrityRefusedWrongAddress );
    }
    TEST_CASE( "refused: a hello signed for another room" )
    {
        gIntegrityHello other = Hello();
        other.serverId = "another-room";
        other.signature = Hello().signature;
        CHECK( gIntegrityCheckHello( other, Keys(), "203.0.113.7:4534", 999000 ) == gIntegrityRefusedBadSignature );
    }
    TEST_CASE( "a hello: the same slack as a challenge, 9 minutes past its expiry" )
    {
        CHECK( gIntegrityCheckHello( Hello(), Keys(), "203.0.113.7:4534", 1000000 + 540 ) == gIntegrityRefusedNone );
        CHECK( gIntegrityCheckHello( Hello(), Keys(), "203.0.113.7:4534", 1000000 + 541 ) == gIntegrityRefusedExpired );
    }
    TEST_CASE( "refused: an expired hello, with the slack for a player's clock" )
    {
        CHECK( gIntegrityCheckHello( Hello(), Keys(), "203.0.113.7:4534", 1000000 + gINTEGRITY_CLOCK_SLACK ) == gIntegrityRefusedNone );
        CHECK( gIntegrityCheckHello( Hello(), Keys(), "203.0.113.7:4534", 1000000 + gINTEGRITY_CLOCK_SLACK + 1 ) == gIntegrityRefusedExpired );
        // a clock that is slow finds nothing wrong
        CHECK( gIntegrityCheckHello( Hello(), Keys(), "203.0.113.7:4534", 0 ) == gIntegrityRefusedNone );
    }
    TEST_CASE( "refused: a hello with no address or too many does not decode" )
    {
        gIntegrityHello hello = Hello();
        hello.addresses.clear();
        std::vector< uint8_t > bytes = gIntegrityEncode( hello );
        gIntegrityHello back;
        CHECK_FALSE( gIntegrityDecode( bytes.data(), bytes.size(), back ) );
        CHECK( gIntegrityCheckHello( hello, Keys(), "", 999000 ) == gIntegrityRefusedMalformed );
        hello.addresses.assign( gINTEGRITY_MAX_ADDRESSES + 1, "a" );
        bytes = gIntegrityEncode( hello );
        CHECK_FALSE( gIntegrityDecode( bytes.data(), bytes.size(), back ) );
        CHECK( gIntegrityCheckHello( hello, Keys(), "a", 999000 ) == gIntegrityRefusedMalformed );
        hello.addresses.assign( gINTEGRITY_MAX_ADDRESSES, "a" );
        bytes = gIntegrityEncode( hello );
        CHECK( gIntegrityDecode( bytes.data(), bytes.size(), back ) );
        hello.addresses.assign( 1, std::string( gINTEGRITY_MAX_ADDRESS + 1, 'a' ) );
        bytes = gIntegrityEncode( hello );
        CHECK_FALSE( gIntegrityDecode( bytes.data(), bytes.size(), back ) );
    }
    TEST_CASE( "a good challenge passes once" )
    {
        gIntegrityReplayGuard replay;
        CHECK( gIntegrityCheckChallenge( Challenge(), Hello(), Keys(), 999000, replay ) == gIntegrityRefusedNone );
    }
    TEST_CASE( "a challenge signed now, with a clock fast by 10 minutes: just inside and just outside" )
    {
        // the platform signs at this moment, for 60 seconds
        int64_t const signedAt = 1000000 - 60;
        gIntegrityReplayGuard inside, outside;
        CHECK( gIntegrityCheckChallenge( Challenge(), Hello(), Keys(), signedAt + 10 * 60, inside ) == gIntegrityRefusedNone );
        CHECK( gIntegrityCheckChallenge( Challenge(), Hello(), Keys(), signedAt + 10 * 60 + 1, outside ) == gIntegrityRefusedExpired );
    }
    TEST_CASE( "a captured challenge stays refused for the whole window, also after a reconnect" )
    {
        gIntegrityReplayGuard replay;
        // first run, then a new connection with the same session: the guard stays
        CHECK( gIntegrityCheckChallenge( Challenge(), Hello(), Keys(), 999000, replay ) == gIntegrityRefusedNone );
        gIntegrityHello reconnect = Hello();
        reconnect.nonce[ 3 ] = 77;
        CHECK( gIntegrityCheckChallenge( Challenge(), reconnect, Keys(), 999000, replay ) == gIntegrityRefusedReplay );
        // at the last second of the window
        CHECK( gIntegrityCheckChallenge( Challenge(), Hello(), Keys(), 1000000 + 540, replay ) == gIntegrityRefusedReplay );
        // a slow clock has no end to its window
        CHECK( gIntegrityCheckChallenge( Challenge(), Hello(), Keys(), 0, replay ) == gIntegrityRefusedReplay );
    }
    TEST_CASE( "a captured challenge stays refused after the replay memory is full" )
    {
        auto const numbered = []( uint32_t number, uint64_t expiresAt )
        {
            gIntegrityChallenge challenge;
            challenge.serverId = "test-room";
            challenge.session[ 0 ] = 22;
            memcpy( challenge.nonce.data(), &number, sizeof( number ) );
            challenge.expiresAt = expiresAt;
            challenge.parameters = Parameters();
            challenge.signature = gIntegritySign( sg_seedA, gIntegrityChallengeMessage( challenge ) );
            return challenge;
        };
        gIntegrityReplayGuard replay;
        // far more challenges than a room can get signed in 10 minutes for one client at a normal rate: one per second, 3000 of them
        uint64_t const start = 1000000;
        for ( uint32_t i = 0; i < 3000; ++i )
            REQUIRE( gIntegrityCheckChallenge( numbered( i, start + i ), Hello(), Keys(), int64_t( start ), replay ) == gIntegrityRefusedNone );
        // the first challenge, long out of the memory, inside its window by a slow clock
        CHECK( gIntegrityCheckChallenge( numbered( 0, start ), Hello(), Keys(), int64_t( start ), replay ) == gIntegrityRefusedReplay );
        CHECK( gIntegrityCheckChallenge( numbered( 1000, start + 1000 ), Hello(), Keys(), int64_t( start ), replay ) == gIntegrityRefusedReplay );
        // the newest ones are still in the memory by name
        CHECK( gIntegrityCheckChallenge( numbered( 2999, start + 2999 ), Hello(), Keys(), int64_t( start ), replay ) == gIntegrityRefusedReplay );
        // and a new challenge with a later expiry passes
        CHECK( gIntegrityCheckChallenge( numbered( 3000, start + 3000 ), Hello(), Keys(), int64_t( start ), replay ) == gIntegrityRefusedNone );
    }
    TEST_CASE( "refused: replay" )
    {
        gIntegrityReplayGuard replay;
        CHECK( gIntegrityCheckChallenge( Challenge(), Hello(), Keys(), 999000, replay ) == gIntegrityRefusedNone );
        CHECK( gIntegrityCheckChallenge( Challenge(), Hello(), Keys(), 999000, replay ) == gIntegrityRefusedReplay );
    }
    TEST_CASE( "refused: an unsigned or changed challenge, a wrong key, no keys" )
    {
        gIntegrityReplayGuard replay;
        gIntegrityChallenge unsignedOne = Challenge();
        unsignedOne.signature = gIntegritySignature{};
        CHECK( gIntegrityCheckChallenge( unsignedOne, Hello(), Keys(), 999000, replay ) == gIntegrityRefusedBadSignature );

        gIntegrityChallenge changed = Challenge();
        changed.parameters.slots.push_back( 0 );
        CHECK( gIntegrityCheckChallenge( changed, Hello(), Keys(), 999000, replay ) == gIntegrityRefusedBadSignature );

        CHECK( gIntegrityCheckChallenge( Challenge( sg_seedB ), Hello(), Keys(), 999000, replay ) == gIntegrityRefusedBadSignature );

        CHECK( gIntegrityCheckChallenge( Challenge(), Hello(), std::vector< gIntegrityKey >(), 999000, replay ) == gIntegrityRefusedNoKeys );
        // refusals leave no mark: the good one still runs
        CHECK( gIntegrityCheckChallenge( Challenge(), Hello(), Keys(), 999000, replay ) == gIntegrityRefusedNone );
    }
    TEST_CASE( "a second key in the list works, for key rotation" )
    {
        gIntegrityReplayGuard replay;
        std::vector< gIntegrityKey > keys = Keys();
        keys.push_back( gIntegrityPublicKey( sg_seedB ) );
        CHECK( gIntegrityCheckChallenge( Challenge( sg_seedB ), Hello(), keys, 999000, replay ) == gIntegrityRefusedNone );
    }
    TEST_CASE( "refused: wrong server and wrong session" )
    {
        gIntegrityReplayGuard replay;
        gIntegrityHello otherServer = Hello();
        otherServer.serverId = "another-room";
        CHECK( gIntegrityCheckChallenge( Challenge(), otherServer, Keys(), 999000, replay ) == gIntegrityRefusedWrongServer );
        gIntegrityHello otherSession = Hello();
        otherSession.session[ 1 ] = 1;
        CHECK( gIntegrityCheckChallenge( Challenge(), otherSession, Keys(), 999000, replay ) == gIntegrityRefusedWrongSession );
    }
    TEST_CASE( "refused: expired, after the clock slack" )
    {
        gIntegrityReplayGuard replay;
        CHECK( gIntegrityCheckChallenge( Challenge(), Hello(), Keys(), 1000000 + gINTEGRITY_CLOCK_SLACK + 1, replay ) == gIntegrityRefusedExpired );
        CHECK( gIntegrityCheckChallenge( Challenge(), Hello(), Keys(), 1000000 + gINTEGRITY_CLOCK_SLACK, replay ) == gIntegrityRefusedNone );
    }
    TEST_CASE( "refused: parameters over a limit, whoever signed them" )
    {
        gIntegrityReplayGuard replay;
        gIntegrityChallenge large = Challenge();
        large.parameters.ranges.assign( gINTEGRITY_MAX_RANGES + 1, Range( 0, 16 ) );
        large.signature = gIntegritySign( sg_seedA, gIntegrityChallengeMessage( large ) );
        CHECK( gIntegrityCheckChallenge( large, Hello(), Keys(), 999000, replay ) == gIntegrityRefusedOversized );
    }
    TEST_CASE( "bytes signed for one purpose do not fit another" )
    {
        gIntegrityNonce nonce{};
        gIntegritySession session{};
        std::vector< uint8_t > const release = gIntegrityReleaseMessage( nonce, session, "r", "o", "s", "c" );
        std::vector< uint8_t > const install = gIntegrityInstallMessage( nonce, session, "r", "o", "s", "c", "" );
        CHECK( release != install );
        CHECK( gIntegrityReleaseMessage( nonce, session, "ro", "", "s", "c" ) != release );
        // the connection is in both: a signature for one address does not fit another
        CHECK( gIntegrityReleaseMessage( nonce, session, "r", "o", "s", "d" ) != release );
        CHECK( gIntegrityInstallMessage( nonce, session, "r", "o", "s", "d", "" ) != install );
        CHECK( gIntegrityReleaseMessage( nonce, session, "r", "o", "s", "cd" ) != gIntegrityReleaseMessage( nonce, session, "r", "o", "sc", "d" ) );
        gIntegrityKey const key = gIntegrityPublicKey( sg_seedA );
        CHECK( gIntegrityVerify( key, gIntegritySign( sg_seedA, release ), release ) );
        CHECK_FALSE( gIntegrityVerify( key, gIntegritySign( sg_seedA, release ), install ) );
    }
    TEST_CASE( "base64url has one form for each byte string" )
    {
        std::vector< uint8_t > out;
        uint8_t const bytes[] = { 0xfb, 0xff, 0x01, 0x80 };
        std::string const text = gIntegrityBase64Url( bytes, 4 );
        CHECK( text == "-_8BgA" );
        REQUIRE( gIntegrityFromBase64Url( text, out ) );
        CHECK( out == std::vector< uint8_t >( bytes, bytes + 4 ) );
        CHECK_FALSE( gIntegrityFromBase64Url( "-_8BgB", out ) );
        CHECK_FALSE( gIntegrityFromBase64Url( "a", out ) );
        CHECK_FALSE( gIntegrityFromBase64Url( "a+b=", out ) );
    }
    TEST_CASE( "the test vectors in platform-contract/test-vectors/integrity.json" )
    {
        // the same values are in the platform's tests: the C# and the C++ build the same bytes, and sign alike
        uint8_t seed[ 32 ];
        for ( int i = 0; i < 32; ++i )
            seed[ i ] = uint8_t( i + 1 );
        gIntegrityChallenge challenge;
        challenge.serverId = "room-1";
        for ( int i = 0; i < 16; ++i )
        {
            challenge.session[ i ] = uint8_t( 0x10 + i );
            challenge.nonce[ i ] = uint8_t( 0x20 + i );
        }
        challenge.expiresAt = 1800000000;
        challenge.parameters.ranges = { Range( 16, 300 ) };
        challenge.parameters.slots = { 1, 2 };
        std::vector< uint8_t > const message = gIntegrityChallengeMessage( challenge );
        gIntegrityKey const key = gIntegrityPublicKey( seed );
        gIntegritySignature const signature = gIntegritySign( seed, message );
        CHECK( gIntegrityBase64Url( key.data(), 32 ) == "ebVWLo_mVPlAeLES6KmLp5AfhTrmlb7X4OORC60ElmQ" );
        CHECK( gIntegrityHex( message.data(), message.size() ) == "72632d696e746567726974792d6368616c6c656e67652d76310006726f6f6d2d31101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f00d2496b000000000c0001100000002c010000020102" );
        CHECK( gIntegrityBase64Url( signature.data(), 64 ) == "AJJVFVxV4DvCqK84OHKPo_Yutgjo0iz8uMYhDZllz9XXN61l-UymzSnAU4CthTGY3zO_SfNCnCcA5Eh28_RqBg" );

        std::vector< uint8_t > const nonce( 16, 0x42 );
        std::vector< uint8_t > const reg = gIntegrityRegisterMessage( nonce, "desktop.7", "windows-x64", key );
        gIntegrityHello hello;
        hello.flags = gINTEGRITY_HELLO_WANTS_INSTALL;
        hello.serverId = "room-1";
        hello.expiresAt = 1800000000;
        hello.addresses = { "203.0.113.7:4534", "198.51.100.9:4534" };
        std::vector< uint8_t > const helloBytes = gIntegrityHelloMessage( hello );
        gIntegritySignature const helloSignature = gIntegritySign( seed, helloBytes );
        CHECK( gIntegrityHex( helloBytes.data(), helloBytes.size() ) == "72632d696e746567726974792d68656c6c6f2d7631000106726f6f6d2d3100d2496b0000000002103230332e302e3131332e373a34353334113139382e35312e3130302e393a34353334" );
        CHECK( gIntegrityBase64Url( helloSignature.data(), 64 ) == "YQ356Un0FkF1pmYk7tAG3ernLzfwonCucG196b1UZaQFvJuKtgJTPWIvwsbIDPoXqztBLC8pBZ_9NQOC_tHHDA" );

        gIntegrityNonce helloNonce{};
        gIntegritySession helloSession{};
        for ( int i = 0; i < 32; ++i )
            helloNonce[ i ] = uint8_t( 0x30 + i );
        for ( int i = 0; i < 16; ++i )
            helloSession[ i ] = uint8_t( 0x10 + i );
        std::vector< uint8_t > const releaseBytes = gIntegrityReleaseMessage( helloNonce, helloSession, "desktop.7", "windows-x64", "room-1", "203.0.113.7:4534" );
        CHECK( gIntegrityHex( releaseBytes.data(), releaseBytes.size() ) == "72632d696e746567726974792d72656c656173652d763100303132333435363738393a3b3c3d3e3f404142434445464748494a4b4c4d4e4f101112131415161718191a1b1c1d1e1f096465736b746f702e370b77696e646f77732d78363406726f6f6d2d31103230332e302e3131332e373a34353334" );
        gIntegritySignature const releaseSignature = gIntegritySign( seed, releaseBytes );
        CHECK( gIntegrityBase64Url( releaseSignature.data(), 64 ) == "YLo_z3uCelsc3OFWGkQ6q_ARm6AzVvXF2u5tMdVkMIsuo5AyPxqhZqx3DJhyoOrGvcRfxLdiaYqQ4YxP_i6mAw" );
        std::vector< uint8_t > const installBytes = gIntegrityInstallMessage( helloNonce, helloSession, "desktop.7", "windows-x64", "room-1", "203.0.113.7:4534", "abc" );
        CHECK( gIntegrityHex( installBytes.data(), installBytes.size() ) == "72632d696e746567726974792d696e7374616c6c2d763100303132333435363738393a3b3c3d3e3f404142434445464748494a4b4c4d4e4f101112131415161718191a1b1c1d1e1f096465736b746f702e370b77696e646f77732d78363406726f6f6d2d31103230332e302e3131332e373a3435333403616263" );
        gIntegritySignature const installSignature = gIntegritySign( seed, installBytes );
        CHECK( gIntegrityBase64Url( installSignature.data(), 64 ) == "ZtyUBL7A1u4Y2yWNUP6KbvBD_cV1Nlm1CVum3Y_RbrixmE25N3029TgRkJ5FxPZznxfq8K5JOmElMTm94v7hBg" );

        CHECK( gIntegrityHex( reg.data(), reg.size() ) == "72632d696e746567726974792d72656769737465722d763100100042424242424242424242424242424242096465736b746f702e370b77696e646f77732d78363479b5562e8fe654f94078b112e8a98ba7901f853ae695bed7e0e3910bad049664" );
    }
}

TEST_SUITE( "gIntegrityImage" )
{
#ifdef __linux__
    TEST_CASE( "the running program and its file give the same view" )
    {
        std::ifstream in( "/proc/self/exe", std::ios::binary );
        REQUIRE( in.good() );
        std::vector< uint8_t > const file( ( std::istreambuf_iterator< char >( in ) ), std::istreambuf_iterator< char >() );
        gIntegrityImageView live, fromFile;
        std::string error;
        REQUIRE_MESSAGE( live.LoadSelf( error ), error );
        REQUIRE_MESSAGE( fromFile.LoadExecutable( file.data(), file.size(), error ), error );
        CHECK( live.Size() == fromFile.Size() );
        CHECK( live.Size() > 100000 );
        CHECK( live.HashHex() == fromFile.HashHex() );
        CHECK( fromFile.Os() == "linux-x64" );

        // through the image file as well, as a server reads it
        std::vector< uint8_t > const imageFile = fromFile.ToImageFile();
        gIntegrityImageView stored;
        REQUIRE_MESSAGE( stored.LoadImageFile( imageFile.data(), imageFile.size(), "linux-x64", error ), error );
        CHECK( stored.HashHex() == live.HashHex() );
        gIntegrityImageView wrong;
        CHECK_FALSE( wrong.LoadImageFile( imageFile.data(), imageFile.size(), "windows-x64", error ) );
        CHECK_FALSE( wrong.LoadImageFile( imageFile.data(), imageFile.size() - 1, "", error ) );
    }
#endif
    TEST_CASE( "reads outside the view fail" )
    {
        std::vector< uint8_t > file( 13 + 5 + 100, 7 );
        memcpy( file.data(), "RCIMAGE1", 8 );
        file[ 8 ] = 5;
        file[ 9 ] = 100;
        file[ 10 ] = file[ 11 ] = file[ 12 ] = 0;
        memcpy( file.data() + 13, "other", 5 );
        gIntegrityImageView view;
        std::string error;
        REQUIRE_MESSAGE( view.LoadImageFile( file.data(), file.size(), "", error ), error );
        uint8_t out[ 8 ];
        CHECK( view.Read( 92, out, 8 ) );
        CHECK_FALSE( view.Read( 93, out, 8 ) );
        CHECK_FALSE( view.Read( 0xffffffffu, out, 2 ) );
    }
    TEST_CASE( "a pointer on the relocation list reads the same at any base (PE)" )
    {
        // a small PE file: one code section with one pointer in it, base 0x140000000
        std::vector< uint8_t > pe( 0x800, 0 );
        auto const put16 = [ &pe ]( size_t at, uint32_t v ) { pe[ at ] = uint8_t( v ); pe[ at + 1 ] = uint8_t( v >> 8 ); };
        auto const put32 = [ &pe ]( size_t at, uint32_t v ) { for ( int i = 0; i < 4; ++i ) pe[ at + i ] = uint8_t( v >> ( 8 * i ) ); };
        pe[ 0 ] = 'M';
        pe[ 1 ] = 'Z';
        put32( 0x3c, 0x80 );
        put32( 0x80, 0x00004550 );
        put16( 0x84, 0x8664 );
        put16( 0x86, 2 );
        put16( 0x94, 240 );
        size_t const optional = 0x98;
        put16( optional, 0x20b );
        put32( optional + 24, 0x40000000 );
        put32( optional + 28, 0x1 ); // the base is 0x140000000
        put32( optional + 108, 16 );
        put32( optional + 112 + 40, 0x2000 );
        put32( optional + 112 + 44, 12 );
        size_t const table = optional + 240;
        memcpy( pe.data() + table, ".text", 5 );
        put32( table + 8, 0x100 );
        put32( table + 12, 0x1000 );
        put32( table + 16, 0x200 );
        put32( table + 20, 0x400 );
        put32( table + 36, 0x60000020 );
        memcpy( pe.data() + table + 40, ".reloc", 6 );
        put32( table + 48, 12 );
        put32( table + 52, 0x2000 );
        put32( table + 56, 0x200 );
        put32( table + 60, 0x600 );
        put32( table + 76, 0x42000040 );
        put32( 0x600, 0x1000 );
        put32( 0x604, 12 );
        put16( 0x608, 0xa010 );
        put32( 0x410, 0x40000123 );
        put32( 0x414, 1 );
        gIntegrityImageView view;
        std::string error;
        REQUIRE_MESSAGE( view.LoadExecutable( pe.data(), pe.size(), error ), error );
        CHECK( view.Size() == 0x100 );
        CHECK( view.Os() == "windows-x64" );
        uint8_t out[ 8 ];
        REQUIRE( view.Read( 0x10, out, 8 ) );
        CHECK( out[ 0 ] == 0x23 );
        CHECK( out[ 1 ] == 0x01 );
        for ( int i = 2; i < 8; ++i )
            CHECK( out[ i ] == 0 );
    }
    TEST_CASE( "a damaged executable is refused, and does not crash" )
    {
        gIntegrityImageView view;
        std::string error;
        std::vector< uint8_t > junk( 4096, 0xff );
        CHECK_FALSE( view.LoadExecutable( junk.data(), junk.size(), error ) );
        CHECK_FALSE( view.LoadExecutable( nullptr, 0, error ) );
        junk[ 0 ] = 0x7f;
        junk[ 1 ] = 'E';
        junk[ 2 ] = 'L';
        junk[ 3 ] = 'F';
        CHECK_FALSE( view.LoadExecutable( junk.data(), junk.size(), error ) );
        junk[ 0 ] = 'M';
        junk[ 1 ] = 'Z';
        CHECK_FALSE( view.LoadExecutable( junk.data(), junk.size(), error ) );
    }
}

namespace
{
// a wasm module as the browser build makes one: a data section with .rodata and .data segments, and the rc_integrity section the build appends
void Leb( std::vector< uint8_t > & out, uint32_t value )
{
    do
    {
        uint8_t const byte = value & 0x7f;
        value >>= 7;
        out.push_back( uint8_t( byte | ( value ? 0x80 : 0 ) ) );
    } while ( value );
}
// a signed LEB, as an i32.const holds it
void SignedLeb( std::vector< uint8_t > & out, int32_t value )
{
    for ( ;; )
    {
        uint8_t const byte = value & 0x7f;
        value >>= 7;
        bool const last = ( value == 0 && !( byte & 0x40 ) ) || ( value == -1 && ( byte & 0x40 ) );
        out.push_back( uint8_t( byte | ( last ? 0 : 0x80 ) ) );
        if ( last )
            return;
    }
}
void Section( std::vector< uint8_t > & module, uint8_t id, std::vector< uint8_t > const & payload )
{
    module.push_back( id );
    Leb( module, uint32_t( payload.size() ) );
    module.insert( module.end(), payload.begin(), payload.end() );
}
std::vector< uint8_t > FakeWasm( uint32_t rodataStart, uint32_t rodataEnd, bool withSection = true )
{
    std::vector< uint8_t > module = { 0, 'a', 's', 'm', 1, 0, 0, 0 };
    Section( module, 1, { 1, 0x60, 0, 0 } ); // a type section, as a stand-in for the code
    std::vector< uint8_t > data;
    Leb( data, 2 );
    // .rodata from rodataStart, 300 bytes, then .data; the zeros between them the optimiser dropped
    data.push_back( 0 );
    data.push_back( 0x41 );
    SignedLeb( data, int32_t( rodataStart ) );
    data.push_back( 0x0b );
    Leb( data, 300 );
    for ( int i = 0; i < 300; ++i )
        data.push_back( uint8_t( 7 + i * 13 ) );
    data.push_back( 0 );
    data.push_back( 0x41 );
    SignedLeb( data, int32_t( rodataEnd ) );
    data.push_back( 0x0b );
    Leb( data, 4 );
    for ( int i = 0; i < 4; ++i )
        data.push_back( 0xee );
    Section( module, 11, data );
    if ( withSection )
    {
        std::vector< uint8_t > custom;
        char const name[] = "rc_integrity";
        Leb( custom, 12 );
        custom.insert( custom.end(), name, name + 12 );
        custom.push_back( 1 );
        for ( int i = 0; i < 4; ++i )
            custom.push_back( uint8_t( rodataStart >> ( 8 * i ) ) );
        for ( int i = 0; i < 4; ++i )
            custom.push_back( uint8_t( rodataEnd >> ( 8 * i ) ) );
        Section( module, 0, custom );
    }
    return module;
}
}

TEST_SUITE( "gIntegrityBrowser" )
{
    TEST_CASE( "the check in steps gives the same answer as in one go, at any step size" )
    {
        gIntegrityChallenge challenge = Challenge();
        challenge.parameters.ranges = { Range( 100, 5000 ), Range( 7, 1 ), Range( 150000, 40000 ), Range( 0, 4096 ) };
        gIntegrityCheckResult const whole = Run( challenge );
        REQUIRE_FALSE( whole.fault );
        for ( uint32_t step : { 1u, 7u, 4095u, 4096u, 4097u, 50000u, 131072u } )
        {
            gIntegrityCheckRun run;
            run.Start( challenge, View(), sg_slots );
            int steps = 0;
            while ( !run.Step( step ) )
                ++steps;
            CHECK( run.Done() );
            CHECK( memcmp( run.Result().hash, whole.hash, gINTEGRITY_HASH ) == 0 );
            CHECK( run.Result().values == whole.values );
            CHECK( run.Result().fault == whole.fault );
            CHECK( steps >= int( ( 5000 + 1 + 40000 + 4096 ) / step ) - 1 );
        }
        // a fault in steps is the same fault
        challenge.parameters.ranges.push_back( Range( uint32_t( FakeImage().size() ) - 10, 20 ) );
        gIntegrityCheckRun run;
        run.Start( challenge, View(), sg_slots );
        while ( !run.Step( 1000 ) )
        {
        }
        CHECK( run.Result().fault );
        CHECK( AllZero( run.Result().hash ) );
        CHECK( run.Result().values.empty() );
    }

    TEST_CASE( "a wasm module: the view is the file, then .rodata from its data segments" )
    {
        std::vector< uint8_t > const module = FakeWasm( 1024, 1024 + 512 );
        gIntegrityImageView view;
        std::string error;
        REQUIRE_MESSAGE( view.LoadExecutable( module.data(), module.size(), error ), error );
        CHECK( view.Os() == "wasm" );
        REQUIRE( view.Size() == module.size() + 512 );
        std::vector< uint8_t > bytes( view.Size() );
        REQUIRE( view.Read( 0, bytes.data(), view.Size() ) );
        CHECK( std::equal( module.begin(), module.end(), bytes.begin() ) );
        for ( int i = 0; i < 300; ++i )
            CHECK( bytes[ module.size() + i ] == uint8_t( 7 + i * 13 ) );
        // the gap the optimiser dropped is zero in memory; .data is past the end and outside the view
        for ( size_t i = module.size() + 300; i < bytes.size(); ++i )
            CHECK( bytes[ i ] == 0 );

        // the image file of the release keeps it, and its hash names it
        std::vector< uint8_t > const file = view.ToImageFile();
        gIntegrityImageView again;
        REQUIRE( again.LoadImageFile( file.data(), file.size(), "wasm", error ) );
        CHECK( again.HashHex() == view.HashHex() );
        CHECK_FALSE( again.LoadImageFile( file.data(), file.size(), "linux-x64", error ) );

        // one byte of .rodata changed in the file changes the view's hash; so does one byte of code
        std::vector< uint8_t > changed = module;
        changed[ module.size() - 40 ] ^= 1; // in .rodata: past it come the .data segment (10 bytes) and rc_integrity (24)
        gIntegrityImageView other;
        REQUIRE( other.LoadExecutable( changed.data(), changed.size(), error ) );
        CHECK( other.HashHex() != view.HashHex() );
    }

    TEST_CASE( "a wasm module that the check cannot read is refused, and does not crash" )
    {
        gIntegrityImageView view;
        std::string error;
        std::vector< uint8_t > const none = FakeWasm( 1024, 1536, false );
        CHECK_FALSE( view.LoadExecutable( none.data(), none.size(), error ) );
        CHECK( error == "no rc_integrity section" );
        std::vector< uint8_t > const backwards = FakeWasm( 2048, 1024 );
        CHECK_FALSE( view.LoadExecutable( backwards.data(), backwards.size(), error ) );
        // every cut of a good module
        std::vector< uint8_t > const good = FakeWasm( 1024, 1536 );
        for ( size_t cut = 0; cut < good.size(); ++cut )
            CHECK_FALSE( view.LoadExecutable( good.data(), cut, error ) );
        // a section size that points past the end
        std::vector< uint8_t > damaged = good;
        damaged[ 9 ] = 0x7f;
        CHECK_FALSE( view.LoadExecutable( damaged.data(), damaged.size(), error ) );
        // a passive data segment (a threads build): the room cannot know where it goes
        std::vector< uint8_t > passive = { 0, 'a', 's', 'm', 1, 0, 0, 0 };
        Section( passive, 11, { 1, 1, 2, 9, 9 } );
        CHECK_FALSE( view.LoadExecutable( passive.data(), passive.size(), error ) );
    }

    TEST_CASE( "a browser answer and a result with a page report survive the wire; the desktop's bytes do not change" )
    {
        gIntegrityAnswer answer;
        answer.status = gIntegrityAnswerBrowser;
        answer.releaseId = "web.7";
        answer.os = "wasm";
        answer.connection = "wss://nj.example/signal/room";
        answer.signature[ 1 ] = 4;
        answer.hasTicket = true;
        answer.ticket.key[ 0 ] = 9;
        answer.ticket.expiresAt = 1800003600;
        answer.ticket.account = "user-1";
        answer.ticket.signature[ 63 ] = 8;
        std::vector< uint8_t > bytes = gIntegrityEncode( answer );
        gIntegrityAnswer back;
        REQUIRE( gIntegrityDecode( bytes.data(), bytes.size(), back ) );
        CHECK( back.hasTicket );
        CHECK( back.ticket.key == answer.ticket.key );
        CHECK( back.ticket.expiresAt == answer.ticket.expiresAt );
        CHECK( back.ticket.account == "user-1" );
        CHECK( back.ticket.signature == answer.ticket.signature );
        CHECK( back.connection == answer.connection );
        for ( size_t cut = 0; cut < bytes.size(); ++cut )
            CHECK_FALSE( gIntegrityDecode( bytes.data(), cut, back ) );
        bytes.push_back( 0 );
        CHECK_FALSE( gIntegrityDecode( bytes.data(), bytes.size(), back ) );

        answer.hasTicket = false;
        bytes = gIntegrityEncode( answer );
        REQUIRE( gIntegrityDecode( bytes.data(), bytes.size(), back ) );
        CHECK_FALSE( back.hasTicket );
        bytes.back() = 2; // the ticket byte is 0 or 1
        CHECK_FALSE( gIntegrityDecode( bytes.data(), bytes.size(), back ) );

        // a desktop answer has no browser part, and a browser part after it does not decode
        gIntegrityAnswer desktop;
        desktop.releaseId = "desktop.7";
        desktop.os = "windows-x64";
        bytes = gIntegrityEncode( desktop );
        REQUIRE( gIntegrityDecode( bytes.data(), bytes.size(), back ) );
        CHECK_FALSE( back.hasTicket );
        bytes.push_back( 0 );
        CHECK_FALSE( gIntegrityDecode( bytes.data(), bytes.size(), back ) );

        gIntegrityResult result;
        result.check.values = { 1, 2 };
        std::vector< uint8_t > const plain = gIntegrityEncode( result );
        result.page = { 1, 5, 0, 0, 0, 3, 0, 40, 0 };
        bytes = gIntegrityEncode( result );
        CHECK( bytes.size() == plain.size() + 10 );
        CHECK( std::equal( plain.begin(), plain.end(), bytes.begin() ) );
        gIntegrityResult backResult;
        REQUIRE( gIntegrityDecode( bytes.data(), bytes.size(), backResult ) );
        CHECK( backResult.page == result.page );
        for ( size_t cut = plain.size() + 1; cut < bytes.size(); ++cut )
            CHECK_FALSE( gIntegrityDecode( bytes.data(), cut, backResult ) );
        REQUIRE( gIntegrityDecode( plain.data(), plain.size(), backResult ) );
        CHECK( backResult.page.empty() );
        // a page part of length 0 or over the limit does not decode; a longer report is cut to the limit when it is written
        std::vector< uint8_t > zero = plain;
        zero.push_back( 0 );
        CHECK_FALSE( gIntegrityDecode( zero.data(), zero.size(), backResult ) );
        result.page.assign( gINTEGRITY_MAX_PAGE + 5, 1 );
        bytes = gIntegrityEncode( result );
        REQUIRE( gIntegrityDecode( bytes.data(), bytes.size(), backResult ) );
        CHECK( backResult.page.size() == gINTEGRITY_MAX_PAGE );
        bytes = plain;
        bytes.push_back( uint8_t( gINTEGRITY_MAX_PAGE + 1 ) );
        bytes.insert( bytes.end(), gINTEGRITY_MAX_PAGE + 1, 1 );
        CHECK_FALSE( gIntegrityDecode( bytes.data(), bytes.size(), backResult ) );
    }

    TEST_CASE( "the browser ticket's bytes, as in platform-contract/test-vectors/integrity.json" )
    {
        uint8_t seed[ 32 ];
        for ( int i = 0; i < 32; ++i )
            seed[ i ] = uint8_t( i + 1 );
        uint8_t sessionSeed[ 32 ];
        for ( int i = 0; i < 32; ++i )
            sessionSeed[ i ] = uint8_t( 0x50 + i );
        gIntegrityBrowserTicket ticket;
        ticket.key = gIntegrityPublicKey( sessionSeed );
        ticket.expiresAt = 1800003600;
        ticket.account = "user-1";
        std::vector< uint8_t > const message = gIntegrityBrowserTicketMessage( "room-1", "web.7", ticket );
        gIntegritySignature const signature = gIntegritySign( seed, message );
        CHECK( gIntegrityBase64Url( ticket.key.data(), 32 ) == "P3cI1fXMK8YztZ0rOi7ZLnR5IgxvCK3iCL682FgKuTs" );
        CHECK( gIntegrityHex( message.data(), message.size() ) == "72632d696e746567726974792d62726f777365722d76310006726f6f6d2d31057765622e373f7708d5f5cc2bc633b59d2b3a2ed92e7479220c6f08ade208bebcd8580ab93b10e0496b0000000006757365722d31" );
        CHECK( gIntegrityBase64Url( signature.data(), 64 ) == "GH9hvUuV_Xu4ZxMQTzVKsaB288jMuBlK4rBLTfaS6AzXGySkMHXN2UuG-9Owy9ImvdiTOLX4OzF5PwHB2Z1qDw" );
        CHECK( gIntegrityVerify( gIntegrityPublicKey( seed ), signature, message ) );
    }
}

TEST_SUITE( "gIntegrityKnownAnswer" )
{
    // one known answer of the fixed function: the native build and the wasm build must both give it
    TEST_CASE( "the fixed function's answer for a fixed view and fixed parameters" )
    {
        gIntegrityChallenge challenge = Challenge();
        challenge.parameters.ranges = { Range( 100, 5000 ), Range( 7, 1 ), Range( 150000, 40000 ), Range( 199990, 10 ) };
        challenge.parameters.slots = { 15, 0, 3 };
        gIntegrityCheckResult const result = Run( challenge );
        REQUIRE_FALSE( result.fault );
        CHECK( gIntegrityHex( result.hash, gINTEGRITY_HASH ) == "035fed71f9d0bd6e2b4d2b76b326a185e9ed01f9b9d7fa29012d3dabccfd29fd" );
        CHECK( result.values == std::vector< int32_t >{ -16, 1, 4 } );
        gIntegrityCheckRun run;
        run.Start( challenge, View(), sg_slots );
        while ( !run.Step( 128 * 1024 ) )
        {
        }
        CHECK( gIntegrityHex( run.Result().hash, gINTEGRITY_HASH ) == "035fed71f9d0bd6e2b4d2b76b326a185e9ed01f9b9d7fa29012d3dabccfd29fd" );
    }
}

TEST_SUITE( "gIntegrityShuffle" )
{
    uint8_t const seedA[ 32 ] = { 0xa1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
    uint8_t const seedB[ 32 ] = { 0xb2, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };

    TEST_CASE( "no seed: the identity, and the answer of a build from source" )
    {
        gIntegrityMix const mix = gIntegrityMixFromSeed( nullptr, 0 );
        CHECK_FALSE( mix.keyed );
        CHECK_FALSE( mix.placeAfter );
        for ( size_t i = 0; i < gINTEGRITY_SLOTS; ++i )
        {
            CHECK( mix.order[ i ] == i );
            CHECK( mix.mask[ i ] == 0 );
        }
        gIntegrityMix fromText;
        REQUIRE( gIntegrityMixFromSeedText( "", fromText ) );
        CHECK_FALSE( fromText.keyed );
        gIntegrityChallenge challenge = Challenge();
        gIntegrityCheckResult plain, identity;
        gIntegrityRunCheck( challenge, View(), sg_slots, plain );
        gIntegrityRunCheck( challenge, View(), sg_slots, identity, mix );
        CHECK( memcmp( plain.hash, identity.hash, gINTEGRITY_HASH ) == 0 );
        CHECK( plain.values == identity.values );
    }
    TEST_CASE( "a seed: a key, an order that is a permutation, masks; the same seed always gives the same" )
    {
        gIntegrityMix const a = gIntegrityMixFromSeed( seedA, 32 ), again = gIntegrityMixFromSeed( seedA, 32 ), b = gIntegrityMixFromSeed( seedB, 32 );
        CHECK( a.keyed );
        CHECK( memcmp( a.key, again.key, 32 ) == 0 );
        CHECK( memcmp( a.order, again.order, gINTEGRITY_SLOTS ) == 0 );
        CHECK( memcmp( a.mask, again.mask, sizeof( a.mask ) ) == 0 );
        CHECK( memcmp( a.key, b.key, 32 ) != 0 );
        bool seen[ gINTEGRITY_SLOTS ] = {};
        for ( uint8_t const value : a.order )
        {
            REQUIRE( value < gINTEGRITY_SLOTS );
            CHECK_FALSE( seen[ value ] );
            seen[ value ] = true;
        }
        for ( uint8_t value = 0; value < gINTEGRITY_SLOTS; ++value )
            CHECK( a.order[ gIntegritySlotIndex( a, value ) ] == value );
        // the hex text of the release list gives the same mix
        gIntegrityMix fromText;
        REQUIRE( gIntegrityMixFromSeedText( gIntegrityHex( seedA, 32 ), fromText ) );
        CHECK( memcmp( fromText.key, a.key, 32 ) == 0 );
        CHECK( memcmp( fromText.order, a.order, gINTEGRITY_SLOTS ) == 0 );
        CHECK_FALSE( gIntegrityMixFromSeedText( "ABCDEF", fromText ) );
        CHECK_FALSE( gIntegrityMixFromSeedText( std::string( 64, 'g' ), fromText ) );
        CHECK_FALSE( gIntegrityMixFromSeedText( "0011", fromText ) ); // under 16 bytes
    }
    TEST_CASE( "two seeds answer the same challenge in two ways, and each answer gives the list's values back" )
    {
        gIntegrityMix const a = gIntegrityMixFromSeed( seedA, 32 ), b = gIntegrityMixFromSeed( seedB, 32 );
        gIntegrityChallenge challenge = Challenge();
        challenge.parameters.slots = { 0, 3, 7, 15 };
        gIntegrityCheckResult ra, rb, plain;
        gIntegrityRunCheck( challenge, View(), sg_slots, ra, a );
        gIntegrityRunCheck( challenge, View(), sg_slots, rb, b );
        gIntegrityRunCheck( challenge, View(), sg_slots, plain );
        CHECK( memcmp( ra.hash, rb.hash, gINTEGRITY_HASH ) != 0 );
        CHECK( memcmp( ra.hash, plain.hash, gINTEGRITY_HASH ) != 0 );
        for ( size_t k = 0; k < challenge.parameters.slots.size(); ++k )
        {
            uint8_t const index = challenge.parameters.slots[ k ];
            CHECK( int32_t( uint32_t( ra.values[ k ] ) ^ a.mask[ index ] ) == sg_slots[ a.order[ index ] ] );
            CHECK( int32_t( uint32_t( rb.values[ k ] ) ^ b.mask[ index ] ) == sg_slots[ b.order[ index ] ] );
        }
        // in steps, the same answer
        gIntegrityCheckRun run;
        run.Start( challenge, View(), sg_slots, a );
        while ( !run.Step( 999 ) )
        {
        }
        CHECK( memcmp( run.Result().hash, ra.hash, gINTEGRITY_HASH ) == 0 );
        CHECK( run.Result().values == ra.values );
    }
    TEST_CASE( "this build's mix is the one of its own seed" )
    {
        gIntegrityMix fromText;
        REQUIRE( gIntegrityMixFromSeedText( gIntegrityBuildSeedText(), fromText ) );
        gIntegrityMix const & build = gIntegrityBuildMix();
        CHECK( build.keyed == fromText.keyed );
        CHECK( build.keyed == !gIntegrityBuildSeedText().empty() );
        CHECK( memcmp( build.key, fromText.key, 32 ) == 0 );
        CHECK( memcmp( build.order, fromText.order, gINTEGRITY_SLOTS ) == 0 );
        CHECK( memcmp( build.mask, fromText.mask, sizeof( build.mask ) ) == 0 );
        MESSAGE( "this build's shuffle seed: " << ( gIntegrityBuildSeedText().empty() ? std::string( "none" ) : gIntegrityBuildSeedText() ) );
    }
    TEST_CASE( "a known answer with a seed: other implementations must give it" )
    {
        gIntegrityMix const a = gIntegrityMixFromSeed( seedA, 32 );
        gIntegrityChallenge challenge = Challenge();
        challenge.parameters.ranges = { Range( 100, 5000 ), Range( 7, 1 ), Range( 150000, 40000 ), Range( 199990, 10 ) };
        challenge.parameters.slots = { 15, 0, 3 };
        gIntegrityCheckResult result;
        gIntegrityRunCheck( challenge, View(), sg_slots, result, a );
        REQUIRE_FALSE( result.fault );
        CHECK( gIntegrityHex( a.order, gINTEGRITY_SLOTS ) == "060f09020007050c0b0e080d0104030a" );
        CHECK( gIntegrityHex( result.hash, gINTEGRITY_HASH ) == "02b1373ec73e1c33923b89c0e44acda27708cc8d6deb758a13d115c39691c997" );
    }
}

TEST_SUITE( "gIntegrityInput" )
{
    TEST_CASE( "the hold bins" )
    {
        CHECK( gIntegrityHoldBin( 0 ) == 0 );
        CHECK( gIntegrityHoldBin( 14.9 ) == 0 );
        CHECK( gIntegrityHoldBin( 15 ) == 1 );
        CHECK( gIntegrityHoldBin( 119 ) == 4 );
        CHECK( gIntegrityHoldBin( 399 ) == 6 );
        CHECK( gIntegrityHoldBin( 400 ) == 7 );
        CHECK( gIntegrityHoldBin( 1e9 ) == 7 );
    }
    TEST_CASE( "an input report: the bytes and back, strict, and a signature that fits one room, one session and one number" )
    {
        gIntegrityInputReport report;
        report.seq = 7;
        report.seconds = 30;
        report.system = 1;
        report.presses[ gIntegrityInputHardware ] = 40;
        report.presses[ gIntegrityInputInjected ] = 2;
        report.holds[ 3 ] = 300;
        report.holds[ 7 ] = 65535;
        uint8_t const seed[ 32 ] = { 9 };
        gIntegritySession session{};
        session[ 0 ] = 1;
        report.signature = gIntegritySign( seed, gIntegrityInputMessage( "room-1", session, report ) );
        std::vector< uint8_t > const bytes = gIntegrityEncode( report );
        gIntegrityInputReport back;
        REQUIRE( gIntegrityDecode( bytes.data(), bytes.size(), back ) );
        CHECK( back.seq == 7 );
        CHECK( back.seconds == 30 );
        CHECK( back.presses[ gIntegrityInputInjected ] == 2 );
        CHECK( back.holds[ 7 ] == 65535 );
        gIntegrityKey const key = gIntegrityPublicKey( seed );
        CHECK( gIntegrityVerify( key, back.signature, gIntegrityInputMessage( "room-1", session, back ) ) );
        CHECK_FALSE( gIntegrityVerify( key, back.signature, gIntegrityInputMessage( "room-2", session, back ) ) );
        gIntegritySession other = session;
        other[ 1 ] = 1;
        CHECK_FALSE( gIntegrityVerify( key, back.signature, gIntegrityInputMessage( "room-1", other, back ) ) );
        back.seq = 8;
        CHECK_FALSE( gIntegrityVerify( key, back.signature, gIntegrityInputMessage( "room-1", session, back ) ) );

        std::vector< uint8_t > longer = bytes;
        longer.push_back( 0 );
        CHECK_FALSE( gIntegrityDecode( longer.data(), longer.size(), back ) );
        CHECK_FALSE( gIntegrityDecode( bytes.data(), bytes.size() - 1, back ) );
        std::vector< uint8_t > badSystem = bytes;
        badSystem[ 1 + 4 + 2 ] = 7;
        CHECK_FALSE( gIntegrityDecode( badSystem.data(), badSystem.size(), back ) );
    }
}
