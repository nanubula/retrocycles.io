#include "doctest.h"
#include "tConsole.h"

#include "MockConsole.h"

// Tests for tConsole system
// Purpose: Document the status quo behavior and detect regressions

namespace
{
// mock console filter
class MockFilter final : public tConsoleFilter
{
    virtual void DoFilterLine(tString& line) noexcept override
    {
        line += "BAR";
    }
    virtual int DoGetPriority() const noexcept override
    {
        return 5;
    }
};
} // namespace

TEST_SUITE("tConsole")
{
    TEST_CASE("tConsoleFilter basic functionality")
    {
        MockConsole mockConsole;

        GIVEN("a tConsoleFilter")
        {
            tConsoleFilter filter;
            THEN("filter has a priority")
            {
                int priority = filter.GetPriority();
                CHECK(priority == 0); // default is 0
            }
        }

        GIVEN("a MockFilter")
        {
            MockFilter filter;
            THEN("filter has a priority")
            {
                int priority = filter.GetPriority();
                CHECK(priority == 5); // overridden
            }

            THEN("filter is applied")
            {
                con << "FOO\n";
                CHECK(mockConsole.GetLastPrinted() == "FOOBAR\n");
            }
        }
    }

    TEST_CASE("tConsole basic functionality")
    {
        GIVEN("a replacement console")
        {
            MockConsole mockConsole;

            THEN("console can be used for output")
            {
                // Test that we can use the console for output
                con << "Test message\n";
                CHECK(mockConsole.GetLastPrinted() == "Test message\n");
            }

            THEN("Print method works")
            {
                tString testString("Test string\n");
                con.Print(testString);
                CHECK(mockConsole.GetLastPrinted() == "Test string\n");
            }
        }
    }
}

// the engine's recent lines for a bug report
static std::vector< std::string > st_OwnNames()
{
    return std::vector< std::string >( 1, "Me" );
}

TEST_SUITE("tRecentLines")
{
    TEST_CASE("keeps 3000 lines of the last 5 minutes, oldest first")
    {
        tRecentLines ring;
        for ( int i = 0; i < 3005; ++i )
            ring.Add( "line " + std::to_string( i ), false, 1000.0 + i );
        std::vector< tRecentLines::Line > lines = ring.Lines( 1000.0 + 3005 );
        REQUIRE( lines.size() == size_t( tRecentLines::MAX_LINES ) );
        CHECK( lines.front().text == "line 5" );
        CHECK( lines.back().text == "line 3004" );

        // a line 5 minutes and a bit later pushes the old ones out
        ring.Add( "late", false, 1000.0 + 3004 + tRecentLines::MAX_AGE_MS + 1 );
        lines = ring.Lines( 1000.0 + 3004 + tRecentLines::MAX_AGE_MS + 2 );
        REQUIRE( lines.size() == 1 );
        CHECK( lines.front().text == "late" );
    }

    TEST_CASE("the lines are cut at now less 5 minutes, not at the newest line")
    {
        tRecentLines ring;
        ring.Add( "old", false, 1000 );
        CHECK( ring.Lines( 1000 + tRecentLines::MAX_AGE_MS - 1 ).size() == 1 );
        CHECK( ring.Lines( 1000 + tRecentLines::MAX_AGE_MS + 1 ).empty() );
    }

    TEST_CASE("a line is cut at 500 bytes, never inside a UTF-8 letter, its line end removed")
    {
        tRecentLines ring;
        ring.Add( std::string( 499, 'a' ) + "\xc3\xa9" + "tail", false, 1 );
        ring.Add( "end\r\n", false, 2 );
        std::vector< tRecentLines::Line > const lines = ring.Lines( 3 );
        REQUIRE( lines.size() == 2 );
        CHECK( lines[0].text == std::string( 499, 'a' ) );
        CHECK( lines[1].text == "end" );
    }

    TEST_CASE("the values of secrets in a URL's query are removed")
    {
        CHECK( tRecentLines::Scrub( "BROWSER: connecting to wss://nj.example/gs/qp1?ticket=AbC123&v=2 now" ) == "BROWSER: connecting to wss://nj.example/gs/qp1?ticket=[removed]&v=2 now" );
        CHECK( tRecentLines::Scrub( "url?a=1&loginToken=xyz#top" ) == "url?a=1&loginToken=[removed]#top" );
        CHECK( tRecentLines::Scrub( "?code=1&key=2&password=3&session=4&access_token=5" ) == "?code=[removed]&key=[removed]&password=[removed]&session=[removed]&access_token=[removed]" );
        // the fragment, URL-encoded, name=value at the start or after a blank, JSON
        CHECK( tRecentLines::Scrub( "https://x/#token=abc&v=1" ) == "https://x/#token=[removed]&v=1" );
        CHECK( tRecentLines::Scrub( "next=%2Fplay%3Fticket%3DSECRET%26x%3D1" ) == "next=%2Fplay%3Fticket%3D[removed]%26x%3D1" );
        CHECK( tRecentLines::Scrub( "ticket=SECRET joined" ) == "ticket=[removed] joined" );
        CHECK( tRecentLines::Scrub( "login with password=hunter2 failed" ) == "login with password=[removed] failed" );
        CHECK( tRecentLines::Scrub( "{\"ticket\":\"SECRET\",\"room\":\"qp1\",\"loginToken\": \"T\"}" ) == "{\"ticket\":\"[removed]\",\"room\":\"qp1\",\"loginToken\": \"[removed]\"}" );
        // whole names only; key= and code= after a blank are the engine's own words
        CHECK( tRecentLines::Scrub( "?keyboard=1&codec=vp9&author=me&passive=1&signal=2" ) == "?keyboard=1&codec=vp9&author=me&passive=1&signal=2" );
        CHECK( tRecentLines::Scrub( "MENU: leave \"Login\" key=text" ) == "MENU: leave \"Login\" key=text" );
        CHECK( tRecentLines::Scrub( "BROWSER: exit code=3, a=1" ) == "BROWSER: exit code=3, a=1" );
        tRecentLines ring;
        ring.Add( "NATIVE: open udp://host:4534?ticket=SECRET", false, 1 );
        CHECK( ring.Lines( 2 ).front().text == "NATIVE: open udp://host:4534?ticket=[removed]" );
    }

    TEST_CASE("compound secret names; readable names stay")
    {
        CHECK( tRecentLines::Scrub( "?api_key=1&client_secret=2&session_id=3&X-Amz-Signature=4&access_key=5&refresh_token=6" ) ==
               "?api_key=[removed]&client_secret=[removed]&session_id=[removed]&X-Amz-Signature=[removed]&access_key=[removed]&refresh_token=[removed]" );
        CHECK( tRecentLines::Scrub( "?keyboard=1&codec=2&author=3&passive=4&signal=5" ) == "?keyboard=1&codec=2&author=3&passive=4&signal=5" );
        // camelCase parts
        CHECK( tRecentLines::Scrub( "?apiKey=1&sessionId=2&clientSecret=3&authCode=4&otpCode=5" ) ==
               "?apiKey=[removed]&sessionId=[removed]&clientSecret=[removed]&authCode=[removed]&otpCode=[removed]" );
        CHECK( tRecentLines::Scrub( "?Keyboard=1&videoCodec=2&bookAuthor=3&isPassive=4&signalLevel=5" ) == "?Keyboard=1&videoCodec=2&bookAuthor=3&isPassive=4&signalLevel=5" );
        // after a blank only the bare key and code stay; a compound name goes
        CHECK( tRecentLines::Scrub( "MENU: leave \"x\" key=Escape code=3 api_key=SECRET" ) == "MENU: leave \"x\" key=Escape code=3 api_key=[removed]" );
        CHECK( tRecentLines::Scrub( "{\"client_secret\":\"S\",\"keyboard\":\"us\"}" ) == "{\"client_secret\":\"[removed]\",\"keyboard\":\"us\"}" );
        CHECK( tRecentLines::IsSecretName( "loginToken", true ) );
        CHECK_FALSE( tRecentLines::IsSecretName( "key", true ) );
        CHECK( tRecentLines::IsSecretName( "key", false ) );
    }

    TEST_CASE("a 100 KB value is scrubbed in one pass, and a line is cut before it is scrubbed")
    {
        std::string const value( 100 * 1024, 'A' );
        CHECK( tRecentLines::Scrub( "token=" + value ) == "token=[removed]" );
        CHECK( tRecentLines::Scrub( "wss://h/?ticket=" + value + "&v=1" ) == "wss://h/?ticket=[removed]&v=1" );
        CHECK( tRecentLines::Scrub( "{\"ticket\":\"" + value + "\"}" ) == "{\"ticket\":\"[removed]\"}" );
        CHECK( tRecentLines::Scrub( "%3Fticket%3D" + value ).size() == std::string( "%3Fticket%3D[removed]" ).size() );
        // no secret in it: the long line comes back as it was
        std::string const plain( 100 * 1024, 'b' );
        CHECK( tRecentLines::Scrub( plain ) == plain );
        tRecentLines ring;
        ring.AddConsole( tString( ( "Server says: token=" + value + "\n" ).c_str() ), 1 );
        std::vector< tRecentLines::Line > const lines = ring.Lines( 2 );
        REQUIRE( lines.size() == 1 );
        CHECK( lines[0].text == "Server says: token=[removed]" );
    }

    TEST_CASE("a player's chat line keeps none of its words")
    {
        tRecentLines ring;
        ring.SetOwnNames( &st_OwnNames );
        ring.AddConsole( tString( "0xffff00Someone0xffff7f: my secret words\n" ), 1 );
        ring.NoteChat( "0xffff00Someone0xffff7f: my secret words\n" );
        ring.AddConsole( tString( "0xffff00Someone0xffff7f: my secret words\n" ), 3 );
        // a debug build prints it twice
        ring.AddConsole( tString( "0xffff00Someone0xffff7f: my secret words\n" ), 4 );
        ring.AddConsole( tString( "0xff8cff[from Friend] see you there\n" ), 5 );
        ring.AddConsole( tString( "0xff8cff[to Friend] ok\n" ), 6 );
        ring.AddConsole( tString( "Me --> Friend: meet at the gate\n" ), 7 );
        ring.AddConsole( tString( "Someone core dumped Other for 1 point.\n" ), 8 );
        // a name that looks like the copy is no copy: not this computer's player
        ring.AddConsole( tString( "x --> y: z joined the game.\n" ), 8 );
        std::vector< tRecentLines::Line > const lines = ring.Lines( 9 );
        REQUIRE( lines.size() == 8 );
        CHECK( lines[7].text == "x --> y: z joined the game." );
        // with no chat hook before it, a line is the room's text
        CHECK( lines[0].text == "Someone: my secret words" );
        for ( int i = 1; i <= 5; ++i )
            CHECK( lines[i].text == "[chat line]" );
        CHECK( lines[6].text == "Someone core dumped Other for 1 point." );
    }

    TEST_CASE("a chat line the console held back as repeats is still a chat line, and takes no other line's place")
    {
        tRecentLines ring;
        // ten copies: the console holds them back, and the hook said each one
        for ( int i = 0; i < 10; ++i )
            ring.NoteChat( "Spammer: buy gold\n" );
        // the next real chat line comes while they are held
        ring.NoteChat( "Friend: hello\n" );
        ring.AddConsole( tString( "Friend: hello\n" ), 21 );
        // a system line after it
        ring.AddConsole( tString( "Round starts in 3 seconds.\n" ), 22 );
        // the room is quiet for 10 minutes; the held copies come out with their count
        double const late = 22 + 10 * 60 * 1000;
        ring.AddConsole( tString( "Spammer: buy gold 0xffffff(10 times)\n" ), late );
        std::vector< tRecentLines::Line > const lines = ring.Lines( late );
        REQUIRE( lines.size() == 1 );
        CHECK( lines[0].text == "[chat line]" );
    }

    TEST_CASE("the last 50 different chat lines are kept, a repeat moved to the end")
    {
        tRecentLines ring;
        ring.NoteChat( "Bob: buy gold\n" );
        for ( int i = 0; i < 48; ++i )
            ring.NoteChat( "P" + std::to_string( i ) + ": hi\n" );
        ring.NoteChat( "Bob: buy gold\n" );
        for ( int i = 48; i < 97; ++i )
            ring.NoteChat( "P" + std::to_string( i ) + ": hi\n" );
        ring.AddConsole( tString( "Bob: buy gold (5 times)\n" ), 1 );
        ring.AddConsole( tString( "P0: hi\n" ), 2 );
        std::vector< tRecentLines::Line > const lines = ring.Lines( 3 );
        REQUIRE( lines.size() == 2 );
        CHECK( lines[0].text == "[chat line]" );
        CHECK( lines[1].text == "P0: hi" );
    }

    TEST_CASE("off keeps nothing")
    {
        tRecentLines ring( false );
        ring.Add( "a" );
        ring.AddConsole( tString( "b\n" ) );
        CHECK( ring.Lines( 0 ).empty() );
    }
}

// Additional tests that could be added:
// 1. Output formatting with colors, prefixes, timestamps (requires setup)
// 2. Filter chain composition and ordering (requires multiple filters)
// 3. Thread safety testing (requires multi-threaded environment)
