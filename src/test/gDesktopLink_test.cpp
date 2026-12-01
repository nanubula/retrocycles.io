#include "doctest.h"

#include "gDesktopLink.h"

#include <string>

// The desktop client's retrocycles:// links (gDesktopLink.h): input from any program, so only the known routes pass
namespace
{
std::string Route( char const * text )
{
    char out[400]; // as the game's (gDesktopLinkWin32.cpp)
    return gDesktopLinkRoute( text, out, sizeof( out ) ) ? std::string( out ) : std::string( "-" );
}
}

TEST_CASE( "gDesktopLinkRoute: the known routes, as links and as paths" )
{
    CHECK( Route( "retrocycles://clip/5D1YILCqz1V9ADEel0Zf9_FY7Bp2vx41" ) == "/clip/5D1YILCqz1V9ADEel0Zf9_FY7Bp2vx41" );
    CHECK( Route( "RetroCycles://clip/abcdefgh/" ) == "/clip/abcdefgh" );
    CHECK( Route( "retrocycles:clip/abcdefgh" ) == "/clip/abcdefgh" );
    CHECK( Route( "retrocycles:/clip/abcdefgh" ) == "/clip/abcdefgh" );
    CHECK( Route( ( "retrocycles://replay/" + std::string( 32, 'a' ) ).c_str() ) == "/replay/" + std::string( 32, 'a' ) );
    CHECK( Route( "retrocycles://pickup/1854" ) == "/pickup/1854" );
    CHECK( Route( "retrocycles://tournaments" ) == "/tournaments" );
    CHECK( Route( "retrocycles://tournaments/ladle-182" ) == "/tournaments/ladle-182" );
    CHECK( Route( "retrocycles://tournaments/team/AbC_9" ) == "/tournaments/team/AbC_9" );
    CHECK( Route( "retrocycles://tournaments/teams/gold" ) == "/tournaments/teams/gold" );
    // as the page reads it (desktopLinksModel.ts DESKTOP_ROUTE): a slug named team
    CHECK( Route( "retrocycles://tournaments/team" ) == "/tournaments/team" );
    CHECK( Route( "/clip/abcdefgh" ) == "/clip/abcdefgh" );
}

TEST_CASE( "gDesktopLinkRoute: anything else is refused" )
{
    char const * const bad[] = {
        "", "retrocycles://", "retrocycles://clip/", "retrocycles://clip/short", "retrocycles://clip/abcdefgh?x=1",
        "retrocycles://clip/abcdefgh#top", "retrocycles://clip/abc defgh", "retrocycles://clip/abcdefgh/more",
        "retrocycles://clip//abcdefgh", "retrocycles://clip/abc%2e%2e/x", "retrocycles://clip/../../etc/passwd",
        "retrocycles://replay/short", "retrocycles://pickup/", "retrocycles://pickup/12x", "retrocycles://pickup/-1",
        "retrocycles://pickup/1234567890123456789", "retrocycles://pickup/12/34", "retrocycles://settings",
        "retrocycles://tournaments/a/b/c", "retrocycles://tournaments//x", "retrocycles:///clip/abcdefgh",
        "https://retrocycles.io/clip/abcdefgh", "javascript:alert(1)", "retrocyclesx://clip/abcdefgh",
        "clip/abcdefgh", "retrocycles://clip/abcdefgh\nnext", "retrocycles://clip/abcd\xc3\xa9" "fgh",
    };
    for ( char const * text : bad )
        CHECK_MESSAGE( Route( text ) == "-", text );
    // too long for any route
    CHECK( Route( ( "retrocycles://clip/" + std::string( 200, 'a' ) ).c_str() ) == "-" );
    CHECK( Route( ( "retrocycles://clip/" + std::string( 65, 'a' ) ).c_str() ) == "-" );
    // too small an output
    char out[8];
    CHECK( gDesktopLinkRoute( "retrocycles://clip/abcdefgh", out, sizeof( out ) ) == 0 );
    CHECK( out[0] == 0 );
}

TEST_CASE( "gDesktopLinkRoute: the invites, join and connect" )
{
    // a room of the platform, with the sender's invite code or without
    CHECK( Route( "retrocycles://join/us-qp1" ) == "/join/us-qp1" );
    CHECK( Route( "retrocycles://join/us-qp1/ikx9gibfiq" ) == "/join/us-qp1/ikx9gibfiq" );
    CHECK( Route( "retrocycles://join/DQ4X9E/" ) == "/join/DQ4X9E" );
    CHECK( Route( "retrocycles://join/lhr.ps_1/a-b_c" ) == "/join/lhr.ps_1/a-b_c" );
    CHECK( Route( ( "retrocycles://join/" + std::string( 64, 'a' ) ).c_str() ) == "/join/" + std::string( 64, 'a' ) );
    CHECK( Route( ( "retrocycles://join/a/" + std::string( 32, 'z' ) ).c_str() ) == "/join/a/" + std::string( 32, 'z' ) );
    // the game checks the path again (--open, the message window)
    CHECK( Route( "/join/us-qp1/ikx9gibfiq" ) == "/join/us-qp1/ikx9gibfiq" );
    // Direct Connect: a name, an IPv4 address, an IPv6 address in brackets, always with the port
    CHECK( Route( "retrocycles://connect/play.example.com:4534" ) == "/connect/play.example.com:4534" );
    CHECK( Route( "retrocycles://connect/Arma-1.Example.org:65535/code1" ) == "/connect/Arma-1.Example.org:65535/code1" );
    CHECK( Route( "retrocycles://connect/1.2.3.4:4534" ) == "/connect/1.2.3.4:4534" );
    CHECK( Route( "retrocycles://connect/255.255.255.0:1" ) == "/connect/255.255.255.0:1" );
    CHECK( Route( "retrocycles://connect/[::1]:4534" ) == "/connect/[::1]:4534" );
    CHECK( Route( "retrocycles://connect/[2001:db8::7:1]:4534" ) == "/connect/[2001:db8::7:1]:4534" );
    CHECK( Route( "retrocycles://connect/[2001:db8:0:0:0:0:0:1]:4534" ) == "/connect/[2001:db8:0:0:0:0:0:1]:4534" );
    CHECK( Route( "retrocycles://connect/[::ffff:1.2.3.4]:4534" ) == "/connect/[::ffff:1.2.3.4]:4534" );
    CHECK( Route( "retrocycles://connect/[fe80::]:4534/x" ) == "/connect/[fe80::]:4534/x" );
    std::string const longName = std::string( 63, 'a' ) + "." + std::string( 63, 'b' ) + "." + std::string( 63, 'c' ) + "." + std::string( 61, 'd' );
    CHECK( Route( ( "retrocycles://connect/" + longName + ":4534/" + std::string( 32, 'q' ) ).c_str() ) == "/connect/" + longName + ":4534/" + std::string( 32, 'q' ) );

    char const * const bad[] = {
        // join: no id, another character, a code of other characters, too long, more parts
        "retrocycles://join", "retrocycles://join/", "retrocycles://join//x", "retrocycles://join/-qp1", "retrocycles://join/.qp1",
        "retrocycles://join/_qp1", "retrocycles://join/us qp1", "retrocycles://join/us%20qp1", "retrocycles://join/us-qp1?l=x",
        "retrocycles://join/us-qp1#x", "retrocycles://join/us:qp1", "retrocycles://join/us-qp1/Code", "retrocycles://join/us-qp1/a.b",
        "retrocycles://join/us-qp1/a/b", "retrocycles://join/us-qp1//", "retrocycles://join/../x", "retrocycles://join/a/&c=x",
        "retrocycles://join/a&c=x", "retrocycles://join/a=b",
        // connect: no port, a bad port, a bad host, a URL, a path, a user, a zone
        "retrocycles://connect/", "retrocycles://connect/1.2.3.4", "retrocycles://connect/1.2.3.4:", "retrocycles://connect/1.2.3.4:0",
        "retrocycles://connect/1.2.3.4:04534", "retrocycles://connect/1.2.3.4:65536", "retrocycles://connect/1.2.3.4:123456",
        "retrocycles://connect/1.2.3.4:45x4", "retrocycles://connect/:4534", "retrocycles://connect/localhost:4534",
        "retrocycles://connect/1.2.3:4534", "retrocycles://connect/1.2.3.256:4534", "retrocycles://connect/01.2.3.4:4534",
        "retrocycles://connect/1.2.3.4.5:4534", "retrocycles://connect/2130706433:4534", "retrocycles://connect/a.b.c.4:4534",
        "retrocycles://connect/-a.example.com:4534", "retrocycles://connect/a-.example.com:4534", "retrocycles://connect/a..example.com:4534",
        "retrocycles://connect/example.com.:4534", "retrocycles://connect/.example.com:4534", "retrocycles://connect/exa_mple.com:4534",
        "retrocycles://connect/user@example.com:4534", "retrocycles://connect/example.com:4534/path/more", "retrocycles://connect/wss://example.com",
        "retrocycles://connect/example.com:4534/Code", "retrocycles://connect/::1:4534", "retrocycles://connect/[::1]", "retrocycles://connect/[::1]4534",
        "retrocycles://connect/[]:4534", "retrocycles://connect/[:::1]:4534", "retrocycles://connect/[1::2::3]:4534", "retrocycles://connect/[12345::1]:4534",
        "retrocycles://connect/[1:2:3:4:5:6:7:8:9]:4534", "retrocycles://connect/[1:2:3:4:5:6:7]:4534", "retrocycles://connect/[fe80::1%eth0]:4534",
        "retrocycles://connect/[::g]:4534", "retrocycles://connect/[1:]:4534", "retrocycles://connect/[::1.2.3]:4534", "retrocycles://connect/[[::1]]:4534",
        "retrocycles://connect/example.com:4534?x", "retrocycles://connect/exam ple.com:4534", "retrocycles://joinx/a", "retrocycles://connectx/1.2.3.4:4534",
    };
    for ( char const * text : bad )
        CHECK_MESSAGE( Route( text ) == "-", text );
    CHECK( Route( ( "retrocycles://join/" + std::string( 65, 'a' ) ).c_str() ) == "-" );
    CHECK( Route( ( "retrocycles://join/a/" + std::string( 33, 'z' ) ).c_str() ) == "-" );
    CHECK( Route( ( "retrocycles://connect/" + std::string( 64, 'a' ) + ".com:4534" ).c_str() ) == "-" );
    CHECK( Route( ( "retrocycles://connect/" + longName + "e:4534" ).c_str() ) == "-" );
}
