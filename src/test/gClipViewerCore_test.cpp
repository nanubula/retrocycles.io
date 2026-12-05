#include "doctest.h"
#include "gClipViewerCore.h"

// The clip viewer's rules (gClipViewerCore.h): its window over the game's, when CLIPS shows, the countdown before the
// player's next cycle, and the messages between the two processes.
TEST_SUITE( "gClipViewerCore" )
{
    TEST_CASE( "the window leaves 5% of the game free on each side" )
    {
        gClipRect const game = { 100, 50, 2560, 1440 };
        gClipRect const r = gClipViewerPlace( game );
        CHECK( r.w == 2304 );
        CHECK( r.h == 1296 );
        CHECK( r.x == 100 + 128 );
        CHECK( r.y == 50 + 72 );
    }

    TEST_CASE( "a small game window gets at least 640 x 400, and never more than it has" )
    {
        gClipRect const small = { 0, 0, 700, 420 };
        gClipRect const r = gClipViewerPlace( small );
        CHECK( r.w == 640 );
        CHECK( r.h == 400 );
        CHECK( r.x == 30 );
        CHECK( r.y == 10 );
        gClipRect const tiny = { 10, 10, 320, 200 };
        gClipRect const t = gClipViewerPlace( tiny );
        CHECK( t.w == 320 );
        CHECK( t.h == 200 );
        CHECK( t.x == 10 );
        CHECK( t.y == 10 );
    }

    TEST_CASE( "CLIPS shows when the player has no live cycle in play" )
    {
        gClipFacts f;
        CHECK_FALSE( gClipViewerLaneOffered( f ) ); // no game
        f.inGame = true;
        f.inPlay = true;
        CHECK( gClipViewerLaneOffered( f ) );       // dead or watching
        f.cycleAlive = true;
        CHECK_FALSE( gClipViewerLaneOffered( f ) ); // riding, or in the countdown before the start
        f.inPlay = false;
        CHECK( gClipViewerLaneOffered( f ) );       // between rounds (the winner's cycle still stands)
        f.exclusive = true;
        CHECK_FALSE( gClipViewerLaneOffered( f ) ); // a display mode of its own
    }

    TEST_CASE( "it closes when the round leaves play, not before" )
    {
        gClipRoundWatch w;
        w.Start( true );                   // opened while the round plays (the player dead)
        CHECK_FALSE( w.Step( true, true ) );
        CHECK_FALSE( w.Step( true, true ) ); // a respawn or a join in the round: still the same round
        CHECK( w.Step( false, true ) );      // the round ended
        CHECK_FALSE( w.Step( false, true ) ); // once
    }

    TEST_CASE( "opened between rounds: the next round's end closes it" )
    {
        gClipRoundWatch w;
        w.Start( false );
        CHECK_FALSE( w.Step( false, true ) );
        CHECK_FALSE( w.Step( true, true ) );  // the next round starts
        CHECK( w.Step( false, true ) );       // and ends
    }

    TEST_CASE( "auto close off: never closes by itself" )
    {
        gClipRoundWatch w;
        w.Start( true );
        CHECK_FALSE( w.Step( false, false ) );
        CHECK_FALSE( w.Step( true, false ) );
        CHECK_FALSE( w.Step( false, false ) );
    }

    TEST_CASE( "each side takes only its own messages" )
    {
        CHECK( gClipMessageFromViewer( gClipMessage_Hello ) );
        CHECK( gClipMessageFromViewer( gClipMessage_Failed ) );
        CHECK_FALSE( gClipMessageFromViewer( gClipMessage_Show ) );
        CHECK_FALSE( gClipMessageFromViewer( 0 ) );
        CHECK( gClipMessageFromGame( gClipMessage_Show ) );
        CHECK( gClipMessageFromGame( gClipMessage_Options ) );
        CHECK_FALSE( gClipMessageFromGame( gClipMessage_Ready ) );
        CHECK_FALSE( gClipMessageFromGame( 20 ) );
    }

    TEST_CASE( "the host argument is a plain decimal number" )
    {
        CHECK( gClipViewerParseHost( "1312342" ) == 1312342ULL );
        CHECK( gClipViewerParseHost( "" ) == 0 );
        CHECK( gClipViewerParseHost( "-5" ) == 0 );
        CHECK( gClipViewerParseHost( "12a" ) == 0 );
        CHECK( gClipViewerParseHost( "0x10" ) == 0 );
        CHECK( gClipViewerParseHost( "123456789012345678901" ) == 0 );
    }
}
