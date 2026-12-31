#include "doctest.h"
#include <cmath>
#include "gWallEnd.h"

TEST_SUITE( "gWallEnd" )
{
    // a turn at the same x as another cycle's corner, from a Fortress round
    static float const x = 245.013321f;

    TEST_CASE( "a corner on the path's line" )
    {
        CHECK( gPathMeetsPoint( eCoord( x, 258.964203f ), eCoord( 0, 1 ), eCoord( x, 259.114899f ) ) );
        CHECK( gPathMeetsPoint( eCoord( x, 300 ), eCoord( 0, -1 ), eCoord( x, 259.114899f ) ) );
        CHECK( gPathMeetsPoint( eCoord( 10, x ), eCoord( 1, 0 ), eCoord( 99.7f, x ) ) );
        CHECK( gPathMeetsPoint( eCoord( 10, x ), eCoord( -1, 0 ), eCoord( 3.3f, x ) ) );
    }

    TEST_CASE( "a turn that starts on a wall" )
    {
        // the wall's line and the turn's place
        eCoord const beg( 261.372833f, 80 ), end( 261.372833f, 124.996597f );
        CHECK( gStandsOnWall( beg, end, eCoord( 261.372833f, 123.320168f ) ) );
        CHECK( !gStandsOnWall( beg, end, eCoord( 261.386f, 123.320168f ) ) );
        CHECK( !gStandsOnWall( beg, beg, eCoord( 10, 20 ) ) );      // no length: no line
    }

    TEST_CASE( "the next number beside it is no tie" )
    {
        float const beside = std::nextafter( x, 1000.0f );
        CHECK( !gPathMeetsPoint( eCoord( beside, 258.964203f ), eCoord( 0, 1 ), eCoord( x, 259.114899f ) ) );
        CHECK( !gPathMeetsPoint( eCoord( x, 258.964203f ), eCoord( 0, 1 ), eCoord( beside, 259.114899f ) ) );
        CHECK( !gPathMeetsPoint( eCoord( x - .0133f, 258.964203f ), eCoord( 0, 1 ), eCoord( x, 259.114899f ) ) );
    }
}
