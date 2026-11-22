#include "doctest.h"
#include "gHudChatLine.h"
#include "gHudChatSort.h"

// Tests for the chat line as the game draws it (src/tron/gHudChatLine.h), the C++ copy of the page's open chat line
// (web/page/src/components/ChatOverlay.tsx lineKey and channelOf, styles/chat.css .chat-key and the input's scroll):
// the key, its colour, the key cut to its room, the caret's stops and the field's scroll.

namespace
{
//! every character 10 wide, "i" 4
float Advance( unsigned char c )
{
    return c == 'i' ? 4.f : 10.f;
}
}

TEST_CASE( "gLineKeyOf: the key of what is typed, as the page's lineKey" )
{
    CHECK( gLineKeyOf( "", false ).kind == gLineKey_Say );
    CHECK( gLineKeyOf( "hello there", false ).kind == gLineKey_Say );
    // a slash alone, or a blank after it, is no command
    CHECK( gLineKeyOf( "/", false ).kind == gLineKey_Say );
    CHECK( gLineKeyOf( "/ team", false ).kind == gLineKey_Say );
    CHECK( gLineKeyOf( " /team", false ).kind == gLineKey_Say );

    CHECK( gLineKeyOf( "/team ", false ).kind == gLineKey_Team );
    CHECK( gLineKeyOf( "/t go left", false ).kind == gLineKey_Team );
    CHECK( gLineKeyOf( "/TEAM go", false ).kind == gLineKey_Team );
    CHECK( gLineKeyOf( "/teams", false ).kind == gLineKey_Command );

    CHECK( gLineKeyOf( "/msg", false ).kind == gLineKey_Whisper );
    CHECK( gLineKeyOf( "/w   ", false ).kind == gLineKey_Whisper );
    gLineKey const to = gLineKeyOf( "/msg Big_Bad_Wolf hi there", false );
    CHECK( to.kind == gLineKey_To );
    CHECK( to.to == "Big Bad Wolf" );
    CHECK( gLineKeyOf( "/w\tvexa", false ).to == "vexa" );
    // the no-break space is a blank to JavaScript's \s
    CHECK( gLineKeyOf( "/msg\xa0vexa", false ).to == "vexa" );

    CHECK( gLineKeyOf( "/r ok", false ).kind == gLineKey_Reply );
    CHECK( gLineKeyOf( "/mute x", false ).kind == gLineKey_Mute );
    CHECK( gLineKeyOf( "/unmute x", false ).kind == gLineKey_Unmute );
    CHECK( gLineKeyOf( "/me waves", false ).kind == gLineKey_Command );
    CHECK( gLineKeyOf( "/players", false ).kind == gLineKey_Command );

    // the classic console line runs every line as a setting, a slash too
    CHECK( gLineKeyOf( "CYCLE_SPEED 30", true ).kind == gLineKey_Setting );
    CHECK( gLineKeyOf( "/team hi", true ).kind == gLineKey_Setting );
}

TEST_CASE( "gLineColour: the channel's colour, as chat.css colours the well" )
{
    CHECK( gLineColour( gLineKey_Say ) == gChatSay );
    CHECK( gLineColour( gLineKey_Team ) == gChatTeam );
    CHECK( gLineColour( gLineKey_To ) == gChatWhisper );
    CHECK( gLineColour( gLineKey_Whisper ) == gChatWhisper );
    CHECK( gLineColour( gLineKey_Reply ) == gChatWhisper );
    CHECK( gLineColour( gLineKey_Command ) == gChatInk );
    CHECK( gLineColour( gLineKey_Mute ) == gChatInk );
    CHECK( gLineColour( gLineKey_Setting ) == gChatInk );
}

TEST_CASE( "gLineFit: the key cut to its room with the dots" )
{
    CHECK( gLineFit( "SAY", 30, &Advance ) == "SAY" );
    CHECK( gLineFit( "SAY", 29, &Advance ) == "..." );
    // 60 wide: the dots take 30, three letters fit before them
    CHECK( gLineFit( "TO SOMEBODY", 60, &Advance ) == "TO ..." );
    CHECK( gLineFit( "TO SOMEBODY", 110, &Advance ) == "TO SOMEBODY" );
}

TEST_CASE( "gLineStops: where the caret stands" )
{
    std::vector< float > const stops = gLineStops( "hi!", &Advance );
    REQUIRE( stops.size() == 4 );
    CHECK( stops[0] == 0 );
    CHECK( stops[1] == 10 );
    CHECK( stops[2] == 14 );
    CHECK( stops[3] == 24 );
    CHECK( gLineStops( "", &Advance ).size() == 1 );
}

TEST_CASE( "gLineScroll: the field scrolls as little as shows the caret" )
{
    // short text: no scroll
    CHECK( gLineScroll( 0, 50, 1, 50, 100 ) == 0 );
    // typing past the right end: the caret stands at the field's right end
    CHECK( gLineScroll( 0, 150, 1, 150, 100 ) == doctest::Approx( 51 ) );
    // the caret back inside what shows: no change
    CHECK( gLineScroll( 51, 80, 1, 150, 100 ) == doctest::Approx( 51 ) );
    // the caret left of what shows: it stands at the field's left end
    CHECK( gLineScroll( 51, 20, 1, 150, 100 ) == doctest::Approx( 20 ) );
    // Home: back to the start
    CHECK( gLineScroll( 51, 0, 1, 150, 100 ) == 0 );
    // the text cut shorter: the field never shows space past its end
    CHECK( gLineScroll( 51, 100, 1, 120, 100 ) == doctest::Approx( 21 ) );
    CHECK( gLineScroll( 51, 40, 1, 60, 100 ) == 0 );
    // the end, then Home, then End again
    float s = gLineScroll( 0, 300, 1, 300, 100 );
    CHECK( s == doctest::Approx( 201 ) );
    s = gLineScroll( s, 0, 1, 300, 100 );
    CHECK( s == 0 );
    s = gLineScroll( s, 300, 1, 300, 100 );
    CHECK( s == doctest::Approx( 201 ) );
}

TEST_CASE( "gLineShown: characters the fonts lack show as ?, the no-break space as a blank" )
{
    CHECK( gLineShown( "gg wp" ) == "gg wp" );
    CHECK( gLineShown( "caf\xe9 \xa1si!" ) == "caf\xe9 \xa1si!" );
    CHECK( gLineShown( "a\x7f" "b\x80" "c\xa0" ) == "a?b?c " );
}
