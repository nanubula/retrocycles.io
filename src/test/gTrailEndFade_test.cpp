#include "doctest.h"
#include "gTrailEndFade.h"

// Tests for the arithmetic of TRAIL_END_FADE (src/tron/gTrailEndFade.h; from Tom11w's fork,
// https://gitlab.com/Tom11w/armagetronad, GPL-2.0): where the band starts and ends, which
// stretches touch it, and where a stretch of wall is split at the band's end.

TEST_CASE( "TrailEndFade: the band starts at the tail cut and is speed * lag * scale long" )
{
    gTrailEndFadeBand band;
    REQUIRE( gTrailEndFadeBandOf( 500, 300, 20, .1f, 1, band ) );
    CHECK( band.begin == doctest::Approx( 200 ) );
    CHECK( band.end == doctest::Approx( 202 ) );

    REQUIRE( gTrailEndFadeBandOf( 500, 300, 20, .1f, 3, band ) );
    CHECK( band.begin == doctest::Approx( 200 ) );
    CHECK( band.end == doctest::Approx( 206 ) );

    // early in a round the cut is behind the start of the trail
    REQUIRE( gTrailEndFadeBandOf( 100, 300, 20, .2f, 1, band ) );
    CHECK( band.begin == doctest::Approx( -200 ) );
    CHECK( band.end == doctest::Approx( -196 ) );
}

TEST_CASE( "TrailEndFade: no band with endless walls, no lag, no speed or a scale of 0" )
{
    gTrailEndFadeBand band;
    CHECK_FALSE( gTrailEndFadeBandOf( 500, 0, 20, .1f, 1, band ) );
    CHECK_FALSE( gTrailEndFadeBandOf( 500, -1, 20, .1f, 1, band ) );
    CHECK_FALSE( gTrailEndFadeBandOf( 500, 300, 20, 0, 1, band ) );
    CHECK_FALSE( gTrailEndFadeBandOf( 500, 300, 0, .1f, 1, band ) );
    CHECK_FALSE( gTrailEndFadeBandOf( 500, 300, 20, .1f, 0, band ) );
    CHECK_FALSE( gTrailEndFadeBandOf( 500, 300, 20, -.1f, 1, band ) );
}

TEST_CASE( "TrailEndFade: which stretches touch the band" )
{
    gTrailEndFadeBand band;
    band.begin = 200;
    band.end = 210;
    CHECK( gTrailEndFadeTouches( band, 190, 205 ) );
    CHECK( gTrailEndFadeTouches( band, 202, 208 ) );
    CHECK( gTrailEndFadeTouches( band, 205, 300 ) );
    CHECK( gTrailEndFadeTouches( band, 100, 300 ) );
    // gone already, or ahead of the band
    CHECK_FALSE( gTrailEndFadeTouches( band, 150, 200 ) );
    CHECK_FALSE( gTrailEndFadeTouches( band, 210, 300 ) );
}

TEST_CASE( "TrailEndFade: a stretch is split where the band ends" )
{
    gTrailEndFadeBand band;
    band.begin = 200;
    band.end = 210;
    // all in the band
    CHECK( gTrailEndFadeSplit( band, 200, 210 ) == doctest::Approx( 1 ) );
    CHECK( gTrailEndFadeSplit( band, 202, 205 ) == doctest::Approx( 1 ) );
    // none of it
    CHECK( gTrailEndFadeSplit( band, 210, 230 ) == doctest::Approx( 0 ) );
    CHECK( gTrailEndFadeSplit( band, 250, 260 ) == doctest::Approx( 0 ) );
    // from the cut over the band's end: the fraction from the older end
    CHECK( gTrailEndFadeSplit( band, 200, 240 ) == doctest::Approx( .25 ) );
    CHECK( gTrailEndFadeSplit( band, 205, 215 ) == doctest::Approx( .5 ) );
    // a stretch of no length
    CHECK( gTrailEndFadeSplit( band, 205, 205 ) == doctest::Approx( 0 ) );
}
