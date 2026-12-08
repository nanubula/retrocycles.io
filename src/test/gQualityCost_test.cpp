#include "doctest.h"
#include "gQualityCost.h"

#include <string>

// Auto quality's cost rule for uncapped frames (gQualityCost.h): no step whose frame time is more than 1.5 times Low's.
namespace
{
// two windows in play at one step: a measure. The first window only waits.
int Measure( gQualityCost & cost, int step, double ms )
{
    int const first = cost.Window( step, ms, true );
    CHECK( first == step );
    return cost.Window( step, ms, true );
}
}

TEST_SUITE( "gQualityCost" )
{
    TEST_CASE( "the player's report: bloom takes 2700 fps to 900, so Auto walks down to Low and stays" )
    {
        gQualityCost cost;
        double const ultra = 1000.0 / 900, high = 1000.0 / 950, medium = 1000.0 / 1000, low = 1000.0 / 2700;
        CHECK( Measure( cost, 3, ultra ) == 0 ); // Low not known: one step down to measure it
        CHECK( cost.Measuring() );
        CHECK( Measure( cost, 0, low ) == 2 );   // Ultra too costly: the cap is High, try it
        CHECK_FALSE( cost.Measuring() );
        CHECK( cost.Cap() == 2 );
        CHECK( Measure( cost, 2, high ) == 0 );  // looks costly: Low again to be sure
        CHECK( Measure( cost, 0, low ) == 1 );
        CHECK( Measure( cost, 1, medium ) == 0 );
        CHECK( Measure( cost, 0, low ) == 0 );   // Medium capped too: Low stays
        CHECK( cost.Cap() == 0 );
        CHECK( Measure( cost, 0, low ) == 0 );
    }

    TEST_CASE( "a step that costs little is kept" )
    {
        gQualityCost cost;
        CHECK( Measure( cost, 3, 0.50 ) == 0 );
        CHECK( Measure( cost, 0, 0.40 ) == 3 ); // 0.50 <= 0.60
        CHECK( Measure( cost, 3, 0.52 ) == 3 );
        CHECK( cost.Cap() == 3 );
    }

    TEST_CASE( "nothing is measured outside play: a slow start of the game decides nothing" )
    {
        gQualityCost cost;
        for ( int i = 0; i < 6; ++i )
            CHECK( cost.Window( 3, 5.0, false ) == 3 ); // loading, menus
        CHECK( cost.Low() == 0 );
        CHECK( Measure( cost, 3, 1.11 ) == 0 );
        CHECK( Measure( cost, 0, 0.37 ) == 2 );
    }

    TEST_CASE( "windows that do not agree are no measure" )
    {
        gQualityCost cost;
        CHECK( cost.Window( 3, 2.0, true ) == 3 );
        CHECK( cost.Window( 3, 1.4, true ) == 3 ); // 1.43 apart: still settling
        CHECK( cost.Window( 3, 1.12, true ) == 3 );
        CHECK( cost.Window( 3, 1.10, true ) == 0 ); // these two agree: a measure, then Low
    }

    TEST_CASE( "a window outside play breaks a half measure" )
    {
        gQualityCost cost;
        CHECK( cost.Window( 3, 1.0, true ) == 3 );
        CHECK( cost.Window( 3, 1.0, false ) == 3 );
        CHECK( cost.Window( 3, 1.0, true ) == 3 );
        CHECK( cost.Window( 3, 1.0, true ) == 0 );
    }

    TEST_CASE( "a trip to Low ends with the round" )
    {
        gQualityCost cost;
        CHECK( Measure( cost, 3, 1.0 ) == 0 );
        CHECK( cost.Measuring() );
        CHECK( cost.Window( 0, 0.5, false ) == 3 ); // the round ended before Low was measured: back
        CHECK_FALSE( cost.Measuring() );
        CHECK( cost.Low() == 0 );
        CHECK( cost.Cap() == 3 );
    }

    TEST_CASE( "a step passes only against a recent Low" )
    {
        gQualityCost cost;
        CHECK( Measure( cost, 0, 1.0 ) == 0 );
        CHECK( Measure( cost, 1, 1.2 ) == 1 ); // Low 2 windows old: passes
        for ( int i = 0; i < 6; ++i )
            CHECK( Measure( cost, 1, 1.2 ) == 1 ); // passed: Low's age does not matter for it
        CHECK( Measure( cost, 2, 1.3 ) == 0 ); // High not judged yet, Low 16 windows old: measure Low first
        CHECK( std::string( cost.Why() ).find( "before judging" ) != std::string::npos );
        CHECK( cost.Measuring() );
        CHECK( Measure( cost, 0, 1.0 ) == 2 ); // then High passes
        CHECK( Measure( cost, 2, 1.3 ) == 2 );
    }

    TEST_CASE( "a climb soon after Low was measured needs no trip" )
    {
        gQualityCost cost;
        CHECK( Measure( cost, 0, 1.0 ) == 0 );
        for ( int i = 0; i < 4; ++i )
            CHECK( Measure( cost, 0, 1.0 ) == 0 ); // the budget's 8 fast windows at Low
        CHECK( Measure( cost, 1, 1.2 ) == 1 );
        CHECK( Measure( cost, 2, 1.3 ) == 2 );
    }

    TEST_CASE( "one heavy moment is not the step's cost: Low measured right after decides" )
    {
        gQualityCost cost;
        CHECK( Measure( cost, 0, 1.0 ) == 0 );
        CHECK( Measure( cost, 2, 1.3 ) == 2 );
        CHECK( Measure( cost, 2, 1.6 ) == 0 ); // the spectator view after a death: looks costly
        CHECK( std::string( cost.Why() ).find( "sure" ) != std::string::npos );
        CHECK( Measure( cost, 0, 1.2 ) == 2 ); // Low is heavier too: 1.6 <= 1.8, High stays
        CHECK( cost.Cap() == 3 );
    }

    TEST_CASE( "a step near the limit makes one trip to be sure per round, not one every few seconds" )
    {
        gQualityCost cost;
        CHECK( Measure( cost, 0, 1.0 ) == 0 );
        CHECK( Measure( cost, 2, 1.45 ) == 2 );
        CHECK( Measure( cost, 2, 1.55 ) == 0 ); // looks costly: to be sure
        CHECK( Measure( cost, 0, 1.05 ) == 2 ); // 1.55 <= 1.575: kept
        for ( int i = 0; i < 5; ++i )
            CHECK( Measure( cost, 2, 1.55 ) == 2 ); // kept in this round: no more trips
        CHECK( cost.Window( 2, 1.55, false ) == 2 ); // the round ends
        CHECK( Measure( cost, 2, 1.6 ) == 0 );       // a new round: over 1.5 x the last Low (1.05): one trip again
        CHECK( Measure( cost, 0, 1.0 ) == 1 );       // and now Low says it costs too much
        CHECK( cost.Cap() == 1 );
    }

    TEST_CASE( "a slowdown of the whole machine is not a step's cost" )
    {
        gQualityCost cost;
        CHECK( Measure( cost, 2, 7.46 ) == 0 );
        CHECK( Measure( cost, 0, 7.44 ) == 2 );
        for ( int i = 0; i < 4; ++i )
            CHECK( Measure( cost, 2, 7.5 ) == 2 );
        CHECK( Measure( cost, 2, 31.5 ) == 0 ); // slow: measure Low again
        CHECK( Measure( cost, 0, 30.0 ) == 2 ); // Low is slow too: High stays
        CHECK( cost.Cap() == 3 );
    }

    TEST_CASE( "a step up past the limit comes back, and the cap holds" )
    {
        gQualityCost cost;
        CHECK( Measure( cost, 0, 1.0 ) == 0 );
        CHECK( Measure( cost, 1, 1.4 ) == 1 ); // 40% slower: allowed
        CHECK( Measure( cost, 2, 1.6 ) == 0 ); // 60% slower: Low again to be sure
        CHECK( Measure( cost, 0, 1.0 ) == 1 ); // confirmed: back to Medium, capped there
        CHECK( cost.Cap() == 1 );
        CHECK( Measure( cost, 3, 1.1 ) == 1 ); // above the cap, whatever it measures
    }

    TEST_CASE( "exactly 1.5 times Low passes; a little more does not" )
    {
        gQualityCost cost;
        CHECK( Measure( cost, 0, 2.0 ) == 0 );
        CHECK( Measure( cost, 1, 3.0 ) == 1 );
        CHECK( Measure( cost, 1, 3.01 ) == 0 );
        CHECK( Measure( cost, 0, 2.0 ) == 0 );
        CHECK( cost.Cap() == 0 );
    }

    TEST_CASE( "bad input changes nothing" )
    {
        gQualityCost cost;
        CHECK( cost.Window( 2, 0, true ) == 2 );
        CHECK( cost.Window( 2, -1, true ) == 2 );
        CHECK( cost.Window( 7, 1, true ) == 7 );
        CHECK( cost.Window( -1, 1, true ) == -1 );
        CHECK( cost.Cap() == 3 );
        CHECK( std::string( cost.Why() ).empty() );
        CHECK_FALSE( cost.Measuring() );
    }
}
