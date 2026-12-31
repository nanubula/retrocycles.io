#include "doctest.h"
#include "gHudChatSort.h"

// Tests for the chat lines' sorter and layout (src/tron/gHudChatSort.h), the C++ copy of the page's chat overlay at
// rest (web/page/src/chat/sort.ts sortChat, sortConsole, appendEntry; components/ChatOverlay.tsx Line, restAll; the
// browser's wrapping of styles/chat.css .chat-line): which lines come, their spans and colours, which show, the rows.

namespace
{
gChatLine Chat( std::string const & line, std::string const & name, bool local = false )
{
    gChatLine out;
    gChatSortChat( line, name, local, 0, out );
    return out;
}

gChatLine Console( std::string const & line, double at = 0 )
{
    gChatLine out;
    REQUIRE_MESSAGE( gChatSortConsole( line, at, out ), line );
    return out;
}

bool Kept( std::string const & line )
{
    gChatLine out;
    return gChatSortConsole( line, 0, out );
}

std::string Plain( std::vector< gFeedRun > const & runs )
{
    std::string text;
    for ( size_t i = 0; i < runs.size(); ++i )
        text += runs[i].text;
    return text;
}

//! the spans as one text, each span in brackets
std::string Shown( std::vector< gChatSpan > const & spans )
{
    std::string text;
    for ( size_t i = 0; i < spans.size(); ++i )
        text += "[" + spans[i].text + "]";
    return text;
}

//! every character 10 wide, the margin 4
std::vector< gChatRow > Wrap( std::vector< gChatSpan > const & spans, float width )
{
    return gChatWrap( spans, width, []( size_t, unsigned char ) { return 10.f; }, 4 );
}

gChatSpan Span( std::string const & text, bool margin = false )
{
    gChatSpan const span = { text, 0, gChatStyle_Words, 0, margin };
    return span;
}

std::string RowText( gChatRow const & row )
{
    std::string text;
    for ( size_t i = 0; i < row.pieces.size(); ++i )
        text += row.pieces[i].text;
    return text;
}
}

TEST_SUITE("gHudChatSort")
{
    TEST_CASE("chat lines: public, team, another team, spectators, whispers, the name's colours")
    {
        gChatLine const say = Chat( "0xff0000Gdb0xffff7f: hello 0x00ff00there", "Gdb" );
        CHECK( say.kind == gChat_Say );
        REQUIRE( say.nameRuns.size() == 1 );
        CHECK( say.nameRuns[0].text == "Gdb" );
        CHECK( say.nameRuns[0].colour == 0xff0000 );
        // the message's first run has the channel's colour: the code before ": " coloured the colon
        REQUIRE( say.message.size() == 2 );
        CHECK( say.message[0].text == "hello " );
        CHECK( say.message[0].colour == -1 );
        CHECK( say.message[1].colour == 0x00ff00 );

        gChatLine const team = Chat( "Gdb --> Teammates: go left", "Gdb" );
        CHECK( team.kind == gChat_Team );
        CHECK( team.to == "team" );
        CHECK( Plain( team.message ) == "go left" );

        CHECK( Chat( "Gdb --> Spectators: hi", "Gdb" ).to == "spectators" );

        gChatLine const other = Chat( "Gdb (Team gold) --> Team blue: truce?", "Gdb" );
        CHECK( other.kind == gChat_Team );
        CHECK( other.to == "Team blue" );
        CHECK( Plain( other.message ) == "truce?" );

        gChatLine const whisper = Chat( "Gdb --> Vexa: psst", "Gdb", true );
        CHECK( whisper.kind == gChat_Whisper );
        CHECK( whisper.to == "Vexa" );
        CHECK( whisper.local );
        CHECK( Plain( whisper.message ) == "psst" );

        // a name keeps its own colour in team chat and in a whisper, from or to; the words keep the channel's
        {
            gChatLine const t = Chat( "0xff0000Gdb0xffff7f --> 0x00ffffTeammates0xffff7f: go left", "Gdb" );
            std::vector< gChatSpan > const spans = gChatSpans( t );
            REQUIRE( spans.size() == 5 );
            CHECK( spans[0].text == "TEAM" );
            CHECK( spans[0].style == gChatStyle_Tag );
            CHECK( spans[0].colour == gChatTeam );
            CHECK( spans[2].text == "Gdb" );
            // lifted to be readable on the strip, as a name in public chat
            CHECK( spans[2].colour == gFeedReadable( 0xff0000 ) );
            CHECK( spans[4].text == "go left" );
            CHECK( spans[4].colour == gChatTeam );

            gChatLine const from = Chat( "0xff0000Gdb0xffff7f --> 0x00ff00Vexa0xffff7f: psst", "Gdb" );
            std::vector< gChatSpan > const got = gChatSpans( from );
            REQUIRE( got.size() == 5 );
            CHECK( got[0].text == "[from " );
            CHECK( got[1].text == "Gdb" );
            CHECK( got[1].colour == gFeedReadable( 0xff0000 ) );
            CHECK( got[2].text == "]" );
            CHECK( got[4].text == "psst" );
            CHECK( got[4].colour == gChatWhisper );

            gChatLine const to = Chat( "0xff0000Gdb0xffff7f --> 0x00ff00Vexa0xffff7f: psst", "Gdb", true );
            std::vector< gChatSpan > const sent = gChatSpans( to );
            REQUIRE( sent.size() == 5 );
            CHECK( sent[0].text == "[to " );
            CHECK( sent[1].text == "Vexa" );
            CHECK( sent[1].colour == 0x00ff00 );
            CHECK( sent[4].colour == gChatWhisper );
        }

        // a line without its sender's name at the front, and one without ": "
        CHECK( Plain( Chat( "server says hi", "" ).message ) == "server says hi" );
        gChatLine const odd = Chat( "Gdb:spaced", "Gdb" );
        CHECK( odd.kind == gChat_Say );
        CHECK( Plain( odd.message ) == "spaced" );
    }

    TEST_CASE("a name with many color codes: the whole name, no second colon; a /me line as it came")
    {
        // the line a sty+ct server sends for "42NakedAnts", a code before each part
        std::string const line = "0xff00004" "0x00ff002" "0xffff00Naked" "0x00ffffAnts" "0xffff7f: XD";
        gChatLine const say = Chat( line, "42NakedAnts" );
        CHECK( say.kind == gChat_Say );
        CHECK( Plain( say.nameRuns ) == "42NakedAnts" );
        CHECK( say.nameRuns.size() == 4 );
        CHECK( Plain( say.message ) == "XD" );
        CHECK( Shown( gChatSpans( say ) ) == "[4][2][Naked][Ants][: ][XD]" );

        // what the name cut at 16 bytes did: "42: NakedAnts: XD"
        gChatLine const cut = Chat( line, "42" );
        CHECK( Plain( cut.nameRuns ) + ": " + Plain( cut.message ) == "42: NakedAnts: XD" );

        // /me (ePlayer.cpp se_ChatMe): no "name: " before it
        std::string const me = "0xffffff* " "0xff00004" "0x00ff002" "0xffff00Naked" "0x00ffffAnts" "0xffff7f are corner eaters" "0xffffff *";
        gChatLine const action = Chat( me, "42NakedAnts" );
        CHECK( action.kind == gChat_Say );
        CHECK( action.me );
        CHECK( Plain( action.nameRuns ) == "42NakedAnts" );
        CHECK( Plain( action.message ) == "* 42NakedAnts are corner eaters *" );
        std::vector< gChatSpan > const spans = gChatSpans( action );
        std::string shown;
        for ( size_t i = 0; i < spans.size(); ++i )
            shown += spans[i].text;
        CHECK( shown == "* 42NakedAnts are corner eaters *" );

        // a line that only starts with a star stays a line of its sender
        CHECK_FALSE( Chat( "* 42NakedAntsXD", "42NakedAnts" ).me );
    }

    TEST_CASE("console lines: events, presences, the game's bookkeeping left out, the rest the server's")
    {
        gChatLine const kill = Console( "Foe core dumped Pal for 1 point." );
        CHECK( kill.kind == gChat_Event );
        CHECK( kill.event.points == 1 );

        gChatLine const joined = Console( "0x00ff00Vexa0xffffff entered the game." );
        CHECK( joined.kind == gChat_Presence );
        REQUIRE( joined.event.parts.size() == 2 );
        CHECK( joined.event.parts[0].name );
        CHECK( joined.event.parts[0].text == "Vexa" );
        CHECK( joined.event.parts[0].runs[0].colour == 0x00ff00 );
        CHECK( joined.event.parts[1].text == " joined" );

        CHECK( Console( "Vexa entered as spectator." ).event.parts[1].text == " joined to watch" );
        CHECK( Console( "Spectator Vexa left." ).event.parts[0].text == "Vexa" );
        CHECK( Console( "Vexa left the game." ).event.parts[1].text == " left" );
        gChatLine const renamed = Console( "Vexa renamed to Vexo." );
        REQUIRE( renamed.event.parts.size() == 3 );
        CHECK( renamed.event.parts[2].text == "Vexo" );
        CHECK_FALSE( Kept( "Vexa will be renamed to Vexo." ) );

        CHECK_FALSE( Kept( "CYCLE_SPEED changed from 20 to 30." ) );
        CHECK_FALSE( Kept( "unknown command FOO" ) );
        CHECK_FALSE( Kept( "Creating grid..." ) );
        CHECK( Console( "Vexa 0xff7f7fleft Team blue." ).kind == gChat_Presence );
        CHECK( Console( "Vexa left Team blue." ).event.parts[1].text == " left " );
        CHECK( Console( "Vexa wants to play for Team blue on the next respawn." ).event.parts[3].text == " from the next round" );
        CHECK( Console( "Vexa 0x7fff7fplays for Team blue." ).event.parts[2].text == "Team blue" );
        CHECK( Console( "Vexa switches from Team red to Team blue." ).event.parts[4].text == "Team blue" );
        CHECK( Console( "Vexa still wants to play for Team blue, but isn't currently allowed to." ).kind == gChat_Presence );
        CHECK_FALSE( Kept( "Excel plays for AI team." ) );
        CHECK_FALSE( Kept( "Excel left AI team." ) );
        CHECK_FALSE( Kept( "Sent:     1234 bytes in 56 packets" ) );
        CHECK_FALSE( Kept( "   " ) );

        gChatLine const server = Console( "  0xff8800Welcome0xRESETT to the room  " );
        CHECK( server.kind == gChat_Server );
        REQUIRE( server.message.size() == 2 );
        CHECK( server.message[0].text == "Welcome" );
        CHECK( server.message[0].colour == 0xff8800 );
        CHECK( server.message[1].text == " to the room" );
    }

    TEST_CASE("a direct message the official room prints to a desktop player is a whisper, hidden with the players' chat")
    {
        gChatLine const from = Console( "0xff8cff[from Nanu @ Fortress US] I core dumped him\n" );
        CHECK( from.kind == gChat_Whisper );
        CHECK_FALSE( from.local );
        CHECK( from.name == "Nanu" );
        CHECK( Plain( from.nameRuns ) == "Nanu @ Fortress US" );
        CHECK( Plain( from.message ) == "I core dumped him" );
        CHECK( gChatIsPlayerChat( from.kind ) );
        std::vector< gChatSpan > const got = gChatSpans( from );
        REQUIRE( got.size() == 5 );
        CHECK( got[0].text == "[from " );
        CHECK( got[1].text == "Nanu @ Fortress US" );
        CHECK( got[1].colour == gChatWhisper );
        CHECK( got[4].text == "I core dumped him" );

        // the player's own message on its way
        gChatLine const to = Console( "0xff8cff[to Nanu] yes" );
        CHECK( to.kind == gChat_Whisper );
        CHECK( to.local );
        CHECK( to.to == "Nanu" );
        CHECK( Plain( to.message ) == "yes" );

        // at rest with CHAT_ONLY_WHEN_TYPING the whisper is left out, the room's unread note stays
        std::vector< gChatLine > list;
        gChatAppend( list, from, 40 );
        gChatAppend( list, Console( "You have 2 unread messages; /r answers the last (Nanu)." ), 40 );
        std::vector< size_t > const rest = gChatAtRest( list, 1, 12, 8, true, 0, false );
        REQUIRE( rest.size() == 1 );
        CHECK( list[rest[0]].kind == gChat_Server );

        // the same words without the whisper's colour, or not in the room's form: as before
        gChatLine out;
        CHECK_FALSE( gChatSortDirect( "[from Nanu] hi", 0, out ) );
        CHECK_FALSE( gChatSortDirect( "0xff8cffSent to Nanu.", 0, out ) );
        CHECK( Console( "[from Nanu] hi" ).kind == gChat_Server );
    }

    TEST_CASE("a sty+ct room's console copy of the player's own /msg is a sent whisper, in the whisper's pink")
    {
        std::vector< std::string > const mine( 1, "Gdb" );
        gChatLine echo;
        REQUIRE( gChatSortEcho( "0xff0000Gdb0xffff7f --> 0x00ff00Nanu0xffff7f: psst\n", mine, 3, echo ) );
        CHECK( echo.kind == gChat_Whisper );
        CHECK( echo.local );
        CHECK( echo.to == "Nanu" );
        CHECK( echo.at == 3 );
        CHECK( Plain( echo.message ) == "psst" );
        std::vector< gChatSpan > const spans = gChatSpans( echo );
        CHECK( Shown( spans ) == "[[to ][Nanu][]][ ][psst]" );
        REQUIRE( spans.size() == 5 );
        CHECK( spans[0].colour == gChatWhisper );
        CHECK( spans[4].colour == gChatWhisper );

        gChatLine out;
        // someone else's /msg (an admin reads it), team chat, another player's line, no local player: no echo
        CHECK_FALSE( gChatSortEcho( "Nanu --> Bob: psst", mine, 0, out ) );
        CHECK_FALSE( gChatSortEcho( "Gdb --> Teammates: go", mine, 0, out ) );
        CHECK_FALSE( gChatSortEcho( "Gdb: hi --> there: x", mine, 0, out ) );
        CHECK_FALSE( gChatSortEcho( "Gdb --> Nanu: psst", std::vector< std::string >(), 0, out ) );
        // the second local player's
        std::vector< std::string > two;
        two.push_back( "Gdb" );
        two.push_back( "Zed" );
        REQUIRE( gChatSortEcho( "Zed --> Gdb: hi", two, 0, out ) );
        CHECK( out.to == "Gdb" );
    }

    TEST_CASE("a line longer than the patterns read is a plain server line")
    {
        // the presence pattern takes a line at the limit
        std::string const name( gFeedSortMaxText - 20, 'n' );
        CHECK( Console( name + " entered the game." ).kind == gChat_Presence );
        // past it: shown whole, as the server sent it, and no pattern runs on it (it was a stack overflow at a few thousand)
        std::string const longName( 20000, 'n' );
        gChatLine const line = Console( "0xff8800" + longName + " entered the game." );
        CHECK( line.kind == gChat_Server );
        REQUIRE( line.message.size() == 1 );
        CHECK( line.message[0].colour == 0xff8800 );
        CHECK( line.message[0].text == longName + " entered the game." );
        // noise past the limit is no longer known as noise: it shows
        CHECK( Kept( "CYCLE_SPEED changed from 20 to " + std::string( gFeedSortMaxText, '3' ) + "." ) );
    }

    TEST_CASE("a kill takes its victim's loss; the newest lines of the last seconds show, the events apart")
    {
        std::vector< gChatLine > list;
        gChatAppend( list, Console( "Foe core dumped Pal for 2 points.", 10 ), 40 );
        gChatAppend( list, Console( "Pal lost 1 point since it caused a general protection fault.", 10.5 ), 40 );
        REQUIRE( list.size() == 1 );
        CHECK( list[0].event.hasVictimPoints );
        CHECK( list[0].event.victimPoints == -1 );

        gChatAppend( list, Chat( "Gdb: one", "Gdb" ), 40 );
        list.back().at = 11;
        gChatAppend( list, Console( "Vexa entered the game.", 12 ), 40 );
        CHECK( list[1].id > list[0].id );

        std::vector< size_t > all = gChatAtRest( list, 15, 12, 8, true );
        REQUIRE( all.size() == 3 );
        CHECK( all[0] == 0 );
        CHECK( all[2] == 2 );
        std::vector< size_t > quiet = gChatAtRest( list, 15, 12, 8, false );
        REQUIRE( quiet.size() == 2 );
        CHECK( quiet[0] == 1 );
        // at most `count`, the newest; gone after `life`
        CHECK( gChatAtRest( list, 15, 12, 1, true ).at( 0 ) == 2 );
        CHECK( gChatAtRest( list, 23.5, 12, 8, true ).size() == 1 );
        CHECK( gChatAtRest( list, 30, 12, 8, true ).empty() );

        // a team line stays longer than the others round it
        {
            std::vector< gChatLine > mixed;
            gChatAppend( mixed, Chat( "Gdb --> Teammates: left", "Gdb" ), 40 );
            mixed.back().at = 10;
            gChatAppend( mixed, Chat( "Gdb: hi", "Gdb" ), 40 );
            mixed.back().at = 11;
            CHECK( gChatAtRest( mixed, 25, 12, 8, true ).empty() );
            std::vector< size_t > const team = gChatAtRest( mixed, 25, 12, 8, true, 20 );
            REQUIRE( team.size() == 1 );
            CHECK( team[0] == 0 );
            CHECK( gChatAtRest( mixed, 31, 12, 8, true, 20 ).empty() );
        }

        // CHAT_ONLY_WHEN_TYPING: the players' chat goes, the other lines stay
        {
            std::vector< gChatLine > mixed;
            gChatAppend( mixed, Chat( "Gdb: hi", "Gdb" ), 40 );
            mixed.back().at = 10;
            gChatAppend( mixed, Console( "Vexa entered the game.", 10.5 ), 40 );
            gChatAppend( mixed, Chat( "Gdb --> Teammates: left", "Gdb" ), 40 );
            mixed.back().at = 11;
            gChatAppend( mixed, Console( "Vote kick Gdb: 2 for, 1 against.", 11.5 ), 40 );
            REQUIRE( mixed.size() == 4 );
            CHECK( gChatAtRest( mixed, 12, 12, 8, true ).size() == 4 );
            std::vector< size_t > const others = gChatAtRest( mixed, 12, 12, 8, true, 0, false );
            REQUIRE( others.size() == 2 );
            CHECK( others[0] == 1 );
            CHECK( others[1] == 3 );
            CHECK( mixed[3].kind == gChat_Server );
            CHECK( gChatIsPlayerChat( gChat_Say ) );
            CHECK( gChatIsPlayerChat( gChat_Team ) );
            CHECK( gChatIsPlayerChat( gChat_Whisper ) );
            CHECK_FALSE( gChatIsPlayerChat( gChat_Server ) );
            CHECK_FALSE( gChatIsPlayerChat( gChat_Event ) );
            CHECK_FALSE( gChatIsPlayerChat( gChat_Presence ) );
        }

        // the list keeps `keep` lines
        for ( int i = 0; i < 50; ++i )
            gChatAppend( list, Chat( "Gdb: more", "Gdb" ), 40 );
        CHECK( list.size() == 40 );
    }

    TEST_CASE("the scroll keys page through the kept lines as the classic console does: taller paged back, 10 lines a key")
    {
        std::vector< gChatLine > list;
        for ( int i = 0; i < 40; ++i )
            gChatAppend( list, Chat( "Gdb: line " + std::to_string( i ), "Gdb" ), 60 );
        // an event among them: left out while the game feed shows the events
        gChatAppend( list, Console( "Nanu entered the game.", 1 ), 60 );
        list.back().kind = gChat_Event;
        CHECK( gChatPageable( list, true ).size() == 41 );
        std::vector< size_t > const pageable = gChatPageable( list, false );
        REQUIRE( pageable.size() == 40 );

        gChatPaging paging;
        CHECK( gChatHeld( paging, list, pageable, 20 ).empty() );
        // 8 lines at rest: PageUp moves the oldest one 10 back and shows the lines from it down to the newest, more at
        // once (the classic console's top line 10 back)
        gChatPage( paging, list, pageable, 8, 10, -1 );
        std::vector< size_t > held = gChatHeld( paging, list, pageable, 20 );
        REQUIRE( held.size() == 18 );
        CHECK( held.front() == 22 );
        CHECK( held.back() == 39 );
        // again: 20 at most, the newest ones below them off
        gChatPage( paging, list, pageable, 8, 10, -1 );
        held = gChatHeld( paging, list, pageable, 20 );
        REQUIRE( held.size() == 20 );
        CHECK( held.front() == 12 );
        CHECK( held.back() == 31 );
        // fewer that fit: fewer shown, from the same oldest line
        CHECK( gChatHeld( paging, list, pageable, 5 ).back() == 16 );
        // then the top: the oldest line stays
        gChatPage( paging, list, pageable, 8, 10, -1 );
        gChatPage( paging, list, pageable, 8, 10, -1 );
        CHECK( gChatHeld( paging, list, pageable, 20 ).front() == 0 );
        // PageDown goes back the same way, and shorter near the newest line
        gChatPage( paging, list, pageable, 8, 10, 1 );
        CHECK( gChatHeld( paging, list, pageable, 20 ).front() == 10 );
        gChatPage( paging, list, pageable, 8, 10, 1 );
        gChatPage( paging, list, pageable, 8, 10, 1 );
        held = gChatHeld( paging, list, pageable, 20 );
        CHECK( held.size() == 10 );
        CHECK( held.front() == 30 );
        // End: the newest as they come
        gChatPage( paging, list, pageable, 8, 10, 0 );
        CHECK( gChatHeld( paging, list, pageable, 20 ).empty() );
        CHECK( paging.putAway == 0 );

        // the normal size again (the 8 at rest after 18), then PageDown past the newest line puts every kept line away,
        // as the classic console's PageDown past its newest line clears it; the event too
        gChatPage( paging, list, pageable, 8, 10, -1 );
        gChatPage( paging, list, pageable, 8, 10, 1 );
        held = gChatHeld( paging, list, pageable, 20 );
        CHECK( held.size() == 8 );
        CHECK( held.front() == 32 );
        gChatPage( paging, list, pageable, 8, 10, 1 );
        CHECK( gChatHeld( paging, list, pageable, 20 ).empty() );
        CHECK( paging.putAway == list[40].id );
        // PageUp then brings the newest 10 back
        gChatPage( paging, list, pageable, 0, 10, -1 );
        held = gChatHeld( paging, list, pageable, 20 );
        CHECK( held.size() == 10 );
        CHECK( held.front() == 30 );
        // the oldest line held gone (the kept lines moved on): from the first one after it
        std::vector< gChatLine > moved( list.begin() + 31, list.end() );
        CHECK( gChatHeld( paging, moved, gChatPageable( moved, false ), 20 ).size() == 9 );
        // at rest PageDown puts the lines away too, a few on screen or more
        gChatPaging rest;
        gChatPage( rest, list, pageable, 2, 10, 1 );
        CHECK( rest.from == 0 );
        CHECK( rest.putAway == list[40].id );
        gChatPaging full;
        gChatPage( full, list, pageable, 8, 10, 1 );
        CHECK( full.from == 0 );
        CHECK( full.putAway == list[40].id );
        // a kill that took its victim's points has a newer id than the lines after it: it goes away too
        std::vector< gChatLine > folded = list;
        folded[3].id = list[40].id + 5;
        gChatPaging fold;
        gChatPage( fold, folded, pageable, 8, 10, 1 );
        CHECK( fold.putAway == list[40].id + 5 );

        // every line once: no key sequence shows a line twice, nor leaves one out between the oldest and newest held
        gChatPaging walk;
        int const keys[] = { -1, -1, 1, -1, -1, -1, -1, -1, 1, 1, 1, 1, -1, 1, 1 };
        for ( int key : keys )
        {
            gChatPage( walk, list, pageable, 7, 10, key );
            held = gChatHeld( walk, list, pageable, 17 );
            for ( size_t i = 1; i < held.size(); ++i )
                CHECK( held[i] == held[i - 1] + 1 );
        }

        // no lines: nothing to page
        gChatPaging none;
        gChatPage( none, list, std::vector< size_t >(), 0, 10, -1 );
        CHECK( none.from == 0 );
    }

    TEST_CASE("the spans: labels, names, channel colours, readable names, points with a true minus")
    {
        std::vector< gChatSpan > const say = gChatSpans( Chat( "0x000000Dark0xffff7f: hi 0x00ff00green", "Dark" ) );
        CHECK( Shown( say ) == "[Dark][: ][hi ][green]" );
        // a near-black name is lifted toward the ink; the words keep the chat's yellow, a coded run its colour
        CHECK( say[0].colour == gFeedReadable( 0 ) );
        CHECK( say[0].colour != 0 );
        CHECK( say[0].style == gChatStyle_Name );
        CHECK( say[1].colour == gChatSay );
        CHECK( say[2].colour == gChatSay );
        CHECK( say[3].colour == 0x00ff00 );

        // a name without codes is white
        CHECK( gChatSpans( Chat( "Gdb: hi", "Gdb" ) )[0].colour == gChatInk );

        std::vector< gChatSpan > const team = gChatSpans( Chat( "0xff0000Gdb0xffff7f --> Teammates: go", "Gdb" ) );
        CHECK( Shown( team ) == "[TEAM][ ][Gdb][: ][go]" );
        for ( size_t i = 0; i < team.size(); ++i )
            CHECK( team[i].colour == ( i == 2 ? gFeedReadable( 0xff0000 ) : gChatTeam ) );
        CHECK( team[0].style == gChatStyle_Tag );
        CHECK( team[1].margin );

        CHECK( Shown( gChatSpans( Chat( "Gdb --> Vexa: psst", "Gdb", true ) ) ) == "[[to ][Vexa][]][ ][psst]" );
        CHECK( Shown( gChatSpans( Chat( "Vexa --> Gdb: psst", "Vexa", false ) ) ) == "[[from ][Vexa][]][ ][psst]" );

        std::vector< gChatLine > list;
        gChatAppend( list, Console( "Foe core dumped Pal for 2 points.", 10 ), 40 );
        gChatAppend( list, Console( "Pal lost 1 point since it caused a general protection fault.", 10.5 ), 40 );
        std::vector< gChatSpan > const kill = gChatSpans( list[0] );
        CHECK( Shown( kill ) == "[Foe][ +2][ core dumped ][Pal][ \x7f" "1]" );
        CHECK( kill[1].style == gChatStyle_Points );
        CHECK( kill[1].margin );
        CHECK( kill[4].style == gChatStyle_Loss );
        CHECK( kill[4].colour == gChatInkRest );
        CHECK( kill[2].style == gChatStyle_EventWords );
        CHECK( kill[0].style == gChatStyle_EventName );
        CHECK( kill[0].spacing == doctest::Approx( .02 ) );

        std::vector< gChatSpan > const rim = gChatSpans( Console( "Pal lost 1 point for trying to escape from the game grid." ) );
        CHECK( Shown( rim ) == "[Pal][ hit the rim][ \x7f" "1]" );

        std::vector< gChatSpan > const joined = gChatSpans( Console( "Vexa entered the game." ) );
        CHECK( joined[1].colour == gChatInkRest );
        CHECK( gChatSize( gChat_Presence ) == 17 );
        CHECK( gChatSize( gChat_Event ) == 19 );
        CHECK( gChatSize( gChat_Say ) == 20 );

        // UTF-8 becomes Latin-1, what Latin-1 has not "?"
        CHECK( gChatSpans( Console( "caf\xc3\xa9 \xe4\xb8\x80" ) )[0].text == "caf\xe9 ?" );
    }

    TEST_CASE("wrapping: at the last blank that fits, a long word anywhere, blanks folded, margins")
    {
        std::vector< gChatSpan > spans;
        spans.push_back( Span( "aaa bbb" ) );
        spans.push_back( Span( " ccc" ) );
        std::vector< gChatRow > rows = Wrap( spans, 75 );
        REQUIRE( rows.size() == 2 );
        CHECK( RowText( rows[0] ) == "aaa bbb" );
        CHECK( rows[0].width == doctest::Approx( 70 ) );
        CHECK( RowText( rows[1] ) == "ccc" );
        CHECK( rows[1].pieces[0].span == 1 );
        CHECK( rows[1].pieces[0].x == doctest::Approx( 0 ) );

        // all on one row: the pieces keep their spans and places
        rows = Wrap( spans, 200 );
        REQUIRE( rows.size() == 1 );
        REQUIRE( rows[0].pieces.size() == 2 );
        CHECK( rows[0].pieces[1].text == " ccc" );
        CHECK( rows[0].pieces[1].x == doctest::Approx( 70 ) );
        CHECK( rows[0].width == doctest::Approx( 110 ) );

        // a word longer than the row: anywhere
        std::vector< gChatSpan > word( 1, Span( "ab abcdefghij" ) );
        rows = Wrap( word, 40 );
        REQUIRE( rows.size() == 4 );
        CHECK( RowText( rows[0] ) == "ab" );
        CHECK( RowText( rows[1] ) == "abcd" );
        CHECK( RowText( rows[2] ) == "efgh" );
        CHECK( RowText( rows[3] ) == "ij" );

        // runs of blanks fold to one, none at the start
        std::vector< gChatSpan > blanks( 1, Span( "  a   b  " ) );
        rows = Wrap( blanks, 200 );
        REQUIRE( rows.size() == 1 );
        CHECK( RowText( rows[0] ) == "a b" );
        CHECK( rows[0].width == doctest::Approx( 30 ) );

        // the points' margin is part of the width, before its span
        std::vector< gChatSpan > points;
        points.push_back( Span( "Gdb" ) );
        points.push_back( Span( " +3", true ) );
        rows = Wrap( points, 200 );
        REQUIRE( rows[0].pieces.size() == 2 );
        CHECK( rows[0].pieces[1].x == doctest::Approx( 34 ) );
        CHECK( rows[0].width == doctest::Approx( 64 ) );

        CHECK( Wrap( std::vector< gChatSpan >(), 100 ).empty() );
    }

    TEST_CASE("the line being typed: the game's while it draws it, else the classic line stands in")
    {
        // its first frames: shown, drawn or not
        CHECK( gChatLineShown( 10, -1, 10 ) );
        CHECK( gChatLineShown( 10, -1, 10.4 ) );
        // never drawn after them: the classic line
        CHECK_FALSE( gChatLineShown( 10, -1, 10.6 ) );
        // drawn lately: the game's
        CHECK( gChatLineShown( 10, 12, 12.3 ) );
        // the drawing stopped: the classic line, until the game draws it again
        CHECK_FALSE( gChatLineShown( 10, 12, 12.6 ) );
        CHECK( gChatLineShown( 10, 13, 13 ) );
        // a drawing from before the line opened (another line) does not count
        CHECK_FALSE( gChatLineShown( 10, 9.9, 10.6 ) );
        // a clock that went back counts as the first frames
        CHECK( gChatLineShown( 10, -1, 5 ) );
    }

    TEST_CASE("the bug report's CHAT line: once per change of state, at most every half second, the last state too")
    {
        gChatDrawNote note;
        CHECK( note.Note( "noLines", 0, false, 10 ) == "skipped reason=noLines typing=0" );
        // the same state: nothing, also with another count of lines
        CHECK( note.Note( "noLines", 0, false, 11 ) == "" );
        CHECK( note.Note( NULL, 3, false, 12 ) == "drawn lines=3 typing=0" );
        CHECK( note.Note( NULL, 5, false, 13 ) == "" );
        // typing is part of the state
        CHECK( note.Note( NULL, 5, true, 14 ) == "drawn lines=5 typing=1" );
        // a change within half a second waits; the state it ends in is written once the time is up
        CHECK( note.Note( "pageInput", 0, true, 14.1 ) == "" );
        CHECK( note.Note( "menu", 0, true, 14.3 ) == "" );
        CHECK( note.Note( "menu", 0, true, 14.6 ) == "skipped reason=menu typing=1" );
        CHECK( note.Note( "menu", 0, true, 20 ) == "" );
        // a clock that went back does not hold it
        CHECK( note.Note( "scores", 0, false, 5 ) == "skipped reason=scores typing=0" );
    }
}

TEST_CASE( "gChatShown: other names for the speaker, the one spoken to and an event's players; the words stay" )
{
    auto const nick = []( std::string const & name, std::string & out )
    {
        // two who use each other's nicknames
        out = name == "wolf" ? "falconer13" : name == "falconer" ? "wolf" : "";
        return !out.empty();
    };
    gChatLine line;
    gChatSortChat( "0xff0000wolf0xffff7f: hi falconer", "wolf", false, 0, line );
    gChatLine shown = gChatShown( line, nick );
    CHECK( shown.name == "wolf" ); // what /r and the sorters read stays
    REQUIRE( shown.nameRuns.size() == 1 );
    CHECK( shown.nameRuns[0].text == "falconer13" );
    CHECK( shown.nameRuns[0].colour == 0xff0000 );
    REQUIRE( !shown.message.empty() );
    CHECK( shown.message[0].text == line.message[0].text );

    gChatSortChat( "0xff0000wolf0xffff7f --> 0x00ff00falconer0xffff7f: psst", "wolf", true, 0, line );
    REQUIRE( line.kind == gChat_Whisper );
    shown = gChatShown( line, nick );
    REQUIRE( shown.toRuns.size() == 1 );
    CHECK( shown.toRuns[0].text == "wolf" );
    CHECK( shown.to == "wolf" );

    line = gChatLine();
    gChatSortChat( "* 0xff0000wolf0xffff7f waves at falconer *", "wolf", false, 0, line );
    REQUIRE( line.me );
    shown = gChatShown( line, nick );
    std::string text;
    for ( size_t i = 0; i < shown.message.size(); ++i )
        text += shown.message[i].text;
    CHECK( text == "* falconer13 waves at falconer *" );

    gFeedEvent event;
    REQUIRE( gFeedSort( "0xff0000wolf0xRESETT core dumped 0x00ff00falconer0xffffff for 3 points.", 0, event ) );
    shown = gChatShown( gChatOfEvent( event ), nick );
    std::vector< std::string > names;
    for ( size_t i = 0; i < shown.event.parts.size(); ++i )
        if ( shown.event.parts[i].name )
            names.push_back( shown.event.parts[i].runs[0].text );
    REQUIRE( names.size() == 2 );
    CHECK( names[0] == "falconer13" );
    CHECK( names[1] == "wolf" );
}
