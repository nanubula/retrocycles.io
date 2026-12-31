#include "doctest.h"
#include "gHudSuggest.h"

// Tests for the console line's setting suggestions (src/tron/gHudSuggest.h): the first word and the cursor, the
// matches and their order, the rows shown, the line after Tab, and the keys of gSuggest.

namespace
{
std::vector< std::string > Names()
{
    std::vector< std::string > names;
    names.push_back( "SHOW_FPS" );
    names.push_back( "CYCLE_SPEED" );
    names.push_back( "CYCLE_RUBBER" );
    names.push_back( "CYCLE_RUBBER_TIME" );
    names.push_back( "SP_CYCLE_RUBBER" );
    names.push_back( "CYCLE_BRAKE" );
    names.push_back( "ARENA_AXES" );
    return names;
}

std::vector< std::string > Match( std::string const & word )
{
    return gSuggestMatch( Names(), word );
}
}

TEST_CASE( "gSuggestWordOf: the first word and the cursor's place to it" )
{
    gSuggestWord w = gSuggestWordOf( "", 0 );
    CHECK( w.place == gSuggestWord::None );
    CHECK( w.word.empty() );

    w = gSuggestWordOf( "cyc", 3 );
    CHECK( w.word == "cyc" );
    CHECK( w.begin == 0 );
    CHECK( w.end == 3 );
    CHECK( w.place == gSuggestWord::In );
    CHECK( gSuggestWordOf( "cyc", 1 ).place == gSuggestWord::In );
    CHECK( gSuggestWordOf( "cyc", 0 ).place == gSuggestWord::In );

    // right after the word is in it; after the blank behind it, the value is typed
    CHECK( gSuggestWordOf( "cyc 5", 3 ).place == gSuggestWord::In );
    CHECK( gSuggestWordOf( "cyc 5", 4 ).place == gSuggestWord::Past );
    CHECK( gSuggestWordOf( "cyc ", 4 ).place == gSuggestWord::Past );

    // blanks before the word are skipped, as the console skips them
    w = gSuggestWordOf( "  show", 6 );
    CHECK( w.word == "show" );
    CHECK( w.begin == 2 );
    CHECK( w.place == gSuggestWord::In );
    CHECK( gSuggestWordOf( "  show", 1 ).place == gSuggestWord::None );
    CHECK( gSuggestWordOf( "   ", 3 ).place == gSuggestWord::None );
    CHECK( gSuggestWordOf( "a\tb", 2 ).place == gSuggestWord::Past );
}

TEST_CASE( "gSuggestMatch: the names that start with the word, then those that contain it, each alphabetical" )
{
    std::vector< std::string > m = Match( "rubber" );
    REQUIRE( m.size() == 3 );
    CHECK( m[0] == "CYCLE_RUBBER" );
    CHECK( m[1] == "CYCLE_RUBBER_TIME" );
    CHECK( m[2] == "SP_CYCLE_RUBBER" );

    m = Match( "cycle" );
    REQUIRE( m.size() == 5 );
    CHECK( m[0] == "CYCLE_BRAKE" );
    CHECK( m[1] == "CYCLE_RUBBER" );
    CHECK( m[2] == "CYCLE_RUBBER_TIME" );
    CHECK( m[3] == "CYCLE_SPEED" );
    CHECK( m[4] == "SP_CYCLE_RUBBER" );
    // the starting ones come first even when a containing one sorts before them
    CHECK( Match( "s" )[0] == "SHOW_FPS" );
    CHECK( Match( "s" )[1] == "SP_CYCLE_RUBBER" );
    CHECK( Match( "s" )[2] == "ARENA_AXES" );

    CHECK( Match( "" ).empty() );
    CHECK( Match( "nothing" ).empty() );
    CHECK( Match( "Show_Fps" ).size() == 1 );

    CHECK( gSuggestFind( "CYCLE_RUBBER", "rub" ) == 6 );
    CHECK( gSuggestFind( "CYCLE_RUBBER", "x" ) == std::string::npos );
    CHECK( gSuggestFind( "CYCLE_RUBBER", "" ) == std::string::npos );
}

TEST_CASE( "gSuggestHidden: passwords and secrets are never suggested" )
{
    CHECK( gSuggestHidden( "PASSWORD" ) );
    CHECK( gSuggestHidden( "admin_pass" ) );
    CHECK( gSuggestHidden( "PLATFORM_SERVER_KEY" ) );
    CHECK( !gSuggestHidden( "PASSWORD_STORAGE" ) );
    CHECK( !gSuggestHidden( "CYCLE_SPEED" ) );
}

TEST_CASE( "gSuggestComplete: the first word replaced, one blank, the rest kept" )
{
    int cursor = -1;
    CHECK( gSuggestComplete( "rub", gSuggestWordOf( "rub", 3 ), "CYCLE_RUBBER", cursor, 1024 ) == "CYCLE_RUBBER " );
    CHECK( cursor == 13 );
    CHECK( gSuggestComplete( "ru 5", gSuggestWordOf( "ru 5", 1 ), "CYCLE_RUBBER", cursor, 1024 ) == "CYCLE_RUBBER 5" );
    CHECK( cursor == 13 );
    CHECK( gSuggestComplete( "  ru   5", gSuggestWordOf( "  ru   5", 4 ), "CYCLE_RUBBER", cursor, 1024 ) == "  CYCLE_RUBBER 5" );
    CHECK( cursor == 15 );
    // the classic line holds maxLength - 1 characters
    CHECK( gSuggestComplete( "ru", gSuggestWordOf( "ru", 2 ), "CYCLE_RUBBER", cursor, 8 ) == "CYCLE_R" );
    CHECK( cursor == 7 );
}

TEST_CASE( "gSuggestStep and gSuggestRowsOf: the selection wraps, the rows follow it" )
{
    CHECK( gSuggestStep( 0, 3, 1 ) == 1 );
    CHECK( gSuggestStep( 2, 3, 1 ) == 0 );
    CHECK( gSuggestStep( 0, 3, -1 ) == 2 );
    CHECK( gSuggestStep( 0, 0, 1 ) == 0 );

    gSuggestRows r = gSuggestRowsOf( 5, 0, 8 );
    CHECK( r.first == 0 );
    CHECK( r.shown == 5 );
    CHECK( r.more == 0 );
    r = gSuggestRowsOf( 8, 7, 8 );
    CHECK( r.shown == 8 );
    CHECK( r.more == 0 );
    // more than fit: 7 names and a row that says how many more
    r = gSuggestRowsOf( 20, 0, 8 );
    CHECK( r.first == 0 );
    CHECK( r.shown == 7 );
    CHECK( r.more == 13 );
    r = gSuggestRowsOf( 20, 6, 8 );
    CHECK( r.first == 0 );
    r = gSuggestRowsOf( 20, 7, 8 );
    CHECK( r.first == 1 );
    r = gSuggestRowsOf( 20, 19, 8 );
    CHECK( r.first == 13 );
}

TEST_CASE( "gSuggest: what shows as the line changes" )
{
    int asked = 0;
    gSuggest s( [&asked]( std::string const & word ) { ++asked; return Match( word ); } );
    CHECK( s.Showing() == gSuggest::Nothing );
    CHECK( !s.Update( "", 0 ) );
    CHECK( s.Showing() == gSuggest::Nothing );

    CHECK( s.Update( "rub", 3 ) );
    CHECK( s.Showing() == gSuggest::List );
    CHECK( s.Word() == "RUB" );
    CHECK( s.Matches().size() == 3 );
    CHECK( s.Selected() == 0 );
    CHECK( asked == 1 );
    // the matches are made only when the word changes: not for the same line, not for the cursor alone
    int const version = s.Version();
    CHECK( !s.Update( "rub", 3 ) );
    CHECK( !s.Update( "rub", 2 ) );
    CHECK( s.Version() == version );
    CHECK( asked == 1 );

    // the value typed: one row for the setting the word names, none when it names none
    s.Update( "cycle_rubber 5", 14 );
    CHECK( s.Showing() == gSuggest::One );
    CHECK( s.Exact() == "CYCLE_RUBBER" );
    s.Update( "cycle_rub 5", 11 );
    CHECK( s.Showing() == gSuggest::Nothing );
    s.Update( "nothing", 7 );
    CHECK( s.Showing() == gSuggest::Nothing );
    s.Update( "", 0 );
    CHECK( s.Showing() == gSuggest::Nothing );
}

TEST_CASE( "gSuggest: Tab completes, Tab again goes on, Shift+Tab goes back, typing ends it" )
{
    gSuggest s( Match );
    std::string line = "rub";
    int cursor = 3;
    s.Update( line, cursor );

    // Tab: the first name and one blank
    CHECK( s.Press( gSuggest::Next, false, line, cursor, 1024 ) );
    CHECK( line == "CYCLE_RUBBER " );
    CHECK( cursor == 13 );
    CHECK( s.Selected() == 0 );
    // the list stays while the line is as completed
    CHECK( !s.Update( line, cursor ) );
    CHECK( s.Showing() == gSuggest::List );

    CHECK( s.Press( gSuggest::Next, false, line, cursor, 1024 ) );
    CHECK( line == "CYCLE_RUBBER_TIME " );
    CHECK( s.Selected() == 1 );
    CHECK( s.Press( gSuggest::Next, false, line, cursor, 1024 ) );
    CHECK( line == "SP_CYCLE_RUBBER " );
    CHECK( s.Press( gSuggest::Next, false, line, cursor, 1024 ) );
    CHECK( line == "CYCLE_RUBBER " );
    CHECK( s.Press( gSuggest::Back, false, line, cursor, 1024 ) );
    CHECK( line == "SP_CYCLE_RUBBER " );
    CHECK( s.Selected() == 2 );

    // a value typed: the cycle ends, the one setting shows
    line += "1";
    ++cursor;
    s.Update( line, cursor );
    CHECK( s.Showing() == gSuggest::One );
    CHECK( s.Exact() == "SP_CYCLE_RUBBER" );
    // Tab is then the classic line's
    CHECK( !s.Press( gSuggest::Next, false, line, cursor, 1024 ) );
    CHECK( line == "SP_CYCLE_RUBBER 1" );
}

TEST_CASE( "gSuggest: Shift+Tab first takes the last name; one match completes to its value" )
{
    gSuggest s( Match );
    std::string line = "rub";
    int cursor = 3;
    CHECK( s.Press( gSuggest::Back, false, line, cursor, 1024 ) );
    CHECK( line == "SP_CYCLE_RUBBER " );
    CHECK( s.Selected() == 2 );

    gSuggest one( Match );
    line = "show";
    cursor = 4;
    CHECK( one.Press( gSuggest::Next, false, line, cursor, 1024 ) );
    CHECK( line == "SHOW_FPS " );
    CHECK( one.Showing() == gSuggest::One );
    CHECK( one.Exact() == "SHOW_FPS" );
    CHECK( !one.Press( gSuggest::Next, false, line, cursor, 1024 ) );
    CHECK( line == "SHOW_FPS " );
}

TEST_CASE( "gSuggest: Up and Down move the selection, but not on an empty line or while the history is browsed" )
{
    gSuggest s( Match );
    std::string line = "";
    int cursor = 0;
    // an empty line shows nothing: Up is the history's
    CHECK( !s.Press( gSuggest::Up, false, line, cursor, 1024 ) );
    CHECK( !s.Press( gSuggest::Down, false, line, cursor, 1024 ) );

    line = "cycle";
    cursor = 5;
    CHECK( s.Press( gSuggest::Down, false, line, cursor, 1024 ) );
    CHECK( s.Selected() == 1 );
    CHECK( line == "cycle" );
    CHECK( s.Press( gSuggest::Up, false, line, cursor, 1024 ) );
    CHECK( s.Press( gSuggest::Up, false, line, cursor, 1024 ) );
    CHECK( s.Selected() == 4 );
    CHECK( line == "cycle" );
    // a line from the history: Up and Down stay the history's
    CHECK( !s.Press( gSuggest::Up, true, line, cursor, 1024 ) );
    CHECK( s.Selected() == 4 );

    // Tab takes the selected name; Down while cycling completes the next one
    CHECK( s.Press( gSuggest::Next, false, line, cursor, 1024 ) );
    CHECK( line == "SP_CYCLE_RUBBER " );
    CHECK( s.Press( gSuggest::Down, false, line, cursor, 1024 ) );
    CHECK( line == "CYCLE_BRAKE " );
    CHECK( s.Selected() == 0 );

    // a new word starts at the first name again
    line = "rub";
    cursor = 3;
    s.Update( line, cursor );
    CHECK( s.Selected() == 0 );
}

namespace
{
// the players' names as the chat line gets them (gHudChat.cpp: ePlayer.h se_ChatCommandName, blanks as _)
std::vector< std::string > Players( std::string const & word )
{
    std::vector< std::string > names;
    names.push_back( "alice_cooper" );
    names.push_back( "Alfred" );
    names.push_back( "Nanu" );
    names.push_back( "Bob" );
    return gSuggestMatch( names, word );
}
}

TEST_CASE( "gSuggestNameWordOf: the word after /msg or /w is the player's name" )
{
    gSuggestWord w = gSuggestNameWordOf( "/msg al", 7 );
    CHECK( w.word == "al" );
    CHECK( w.begin == 5 );
    CHECK( w.end == 7 );
    CHECK( w.place == gSuggestWord::In );

    // any case, blanks around, /w as /msg
    w = gSuggestNameWordOf( "  /MSG   nanu hi", 11 );
    CHECK( w.word == "nanu" );
    CHECK( w.begin == 9 );
    CHECK( w.place == gSuggestWord::In );
    CHECK( gSuggestNameWordOf( "  /MSG   nanu hi", 15 ).place == gSuggestWord::Past );
    CHECK( gSuggestNameWordOf( "/w b", 4 ).word == "b" );

    // right after the blank: an empty word there
    w = gSuggestNameWordOf( "/msg ", 5 );
    CHECK( w.word.empty() );
    CHECK( w.begin == 5 );
    CHECK( w.place == gSuggestWord::In );

    // the cursor in the command, no blank yet, other lines: nothing
    CHECK( gSuggestNameWordOf( "/msg al", 2 ).place == gSuggestWord::None );
    CHECK( gSuggestNameWordOf( "/msg", 4 ).place == gSuggestWord::None );
    CHECK( gSuggestNameWordOf( "/msgal", 6 ).place == gSuggestWord::None );
    CHECK( gSuggestNameWordOf( "hello al", 8 ).place == gSuggestWord::None );
    CHECK( gSuggestNameWordOf( "/r al", 5 ).place == gSuggestWord::None );
    // the other commands that take a name (eShownNamesSlots); of two names the one at the cursor
    CHECK( gSuggestNameWordOf( "/invite al", 10 ).word == "al" );
    CHECK( gSuggestNameWordOf( "/vote kick al", 13 ).word == "al" );
    CHECK( gSuggestNameWordOf( "/vote ki", 8 ).place == gSuggestWord::None );
    CHECK( gSuggestNameWordOf( "/sub al bo", 7 ).word == "al" );
    CHECK( gSuggestNameWordOf( "/sub al bo", 10 ).word == "bo" );
    CHECK( gSuggestNameWordOf( "/sub al ", 8 ).begin == 8 );
    CHECK( gSuggestNameWordOf( "", 0 ).place == gSuggestWord::None );
}

TEST_CASE( "gSuggest on the chat line: the players' names after /msg, case ignored, Tab completes, Up and Down select" )
{
    gSuggest s( Players, &gSuggestNameWordOf, false );
    std::string line = "/msg ";
    int cursor = 5;
    // nothing typed yet: nothing shows, and Tab is the line's
    s.Update( line, cursor );
    CHECK( s.Showing() == gSuggest::Nothing );
    CHECK( !s.Press( gSuggest::Next, false, line, cursor, 1024 ) );

    line = "/msg AL";
    cursor = 7;
    s.Update( line, cursor );
    REQUIRE( s.Showing() == gSuggest::List );
    REQUIRE( s.Matches().size() == 2 );
    CHECK( s.Matches()[0] == "Alfred" );
    CHECK( s.Matches()[1] == "alice_cooper" );

    // Down, then Tab: the selected name as the server's /msg reads it, one blank after it
    CHECK( s.Press( gSuggest::Down, false, line, cursor, 1024 ) );
    CHECK( s.Selected() == 1 );
    CHECK( s.Press( gSuggest::Next, false, line, cursor, 1024 ) );
    CHECK( line == "/msg alice_cooper " );
    CHECK( cursor == 18 );
    CHECK( s.Press( gSuggest::Up, false, line, cursor, 1024 ) );
    CHECK( line == "/msg Alfred " );

    // the text typed after the name: no list, no one-name panel (players have no value)
    line = "/msg Alfred hi";
    cursor = 14;
    s.Update( line, cursor );
    CHECK( s.Showing() == gSuggest::Nothing );

    // a name in the middle of the word, and /w; the rest of the line is kept
    line = "/w coo hello";
    cursor = 6;
    s.Update( line, cursor );
    REQUIRE( s.Showing() == gSuggest::List );
    CHECK( s.Matches().size() == 1 );
    CHECK( s.Press( gSuggest::Next, false, line, cursor, 1024 ) );
    CHECK( line == "/w alice_cooper hello" );
    CHECK( s.Showing() == gSuggest::Nothing );

    // a chat line that is no /msg shows nothing
    line = "al";
    cursor = 2;
    s.Update( line, cursor );
    CHECK( s.Showing() == gSuggest::Nothing );
}
