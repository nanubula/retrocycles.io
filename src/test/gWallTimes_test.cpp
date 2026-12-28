#include "doctest.h"
#include "gWallTimes.h"

namespace
{
// the time at a point, from the wall's ends and the marks
float TimeAt( gWallTimes const & w, float pos, float endPos, float endTime )
{
    float p0 = 0, t0 = 0, p1 = endPos, t1 = endTime;
    w.Narrow( pos, p0, t0, p1, t1 );
    return t0 + ( t1 - t0 ) * ( pos - p0 ) / ( p1 - p0 );
}
}

TEST_SUITE( "gWallTimes" )
{
    // a cycle that speeds up from 20 with 15 a second, 60 frames a second, for 1.5 s
    static float Pos( float t ) { return 20 * t + 7.5f * t * t; }

    TEST_CASE( "a cycle that speeds up" )
    {
        gWallTimes w, none;
        for ( int i = 1; i <= 90; ++i )
            w.Add( Pos( i / 60.f ), i / 60.f, 20 + 15 * i / 60.f );

        // a point it passed 0.1 s before the end
        float const end = 1.5f, t = 1.4f;
        CHECK( TimeAt( none, Pos( t ), Pos( end ), end ) < t - .015f );
        CHECK( TimeAt( w, Pos( t ), Pos( end ), end ) == doctest::Approx( t ).epsilon( .0005 ) );
    }

    TEST_CASE( "a steady speed needs one mark" )
    {
        gWallTimes w;
        for ( int i = 1; i <= 90; ++i )
            w.Add( i * .5f, i / 60.f, 30 );
        CHECK( w.Count() == 1 );
        CHECK( TimeAt( w, 30, 45, 1.5f ) == doctest::Approx( 1.f ) );
    }

    TEST_CASE( "a cycle that is put back" )
    {
        gWallTimes w;
        w.Add( 10, 1, 20 );
        w.Add( 20, 1.5f, 25 );
        w.Add( 30, 1.9f, 30 );
        // an update puts it back to 18: the later marks go
        w.Add( 18, 1.45f, 24 );
        CHECK( w.Count() == 2 );
        CHECK( TimeAt( w, 18, 25, 1.8f ) == doctest::Approx( 1.45f ) );
    }

    TEST_CASE( "marks beyond the wall's end do not count" )
    {
        gWallTimes w;
        w.Add( 10, 1, 20 );
        w.Add( 30, 1.9f, 30 );
        CHECK( TimeAt( w, 15, 20, 1.5f ) == doctest::Approx( 1.25f ) );
    }

    TEST_CASE( "the oldest marks go" )
    {
        gWallTimes w;
        for ( int i = 1; i <= 500; ++i )
            w.Add( i, i * .02f, i );
        CHECK( w.Count() == gWallTimes::MAX_MARKS );
        CHECK( TimeAt( w, 499.5f, 500, 10 ) == doctest::Approx( 9.99f ) );
    }
}
