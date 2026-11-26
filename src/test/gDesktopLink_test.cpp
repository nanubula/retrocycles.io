#include "doctest.h"

#include "gDesktopLink.h"

#include <string>

// The desktop client's retrocycles:// links (gDesktopLink.h): input from any program, so only the known routes pass
namespace
{
std::string Route( char const * text )
{
    char out[256];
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
        "retrocycles://pickup/1234567890123456789", "retrocycles://pickup/12/34", "retrocycles://settings", "retrocycles://connect/1.2.3.4:4534",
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
