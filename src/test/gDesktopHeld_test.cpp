#include "doctest.h"
#include "gDesktopHeld.h"

#include <string>

// What the desktop client holds for its closed page: bounded by count and bytes, the oldest first out, and only what
// the page took leaves.
TEST_SUITE( "gDesktopHeld" )
{
    TEST_CASE( "the oldest go first when the count is full" )
    {
        gDesktopHeld held( 3, 1000 );
        for ( int i = 1; i <= 5; ++i )
            CHECK( held.Add( "r" + std::to_string( i ), "x" ) );
        REQUIRE( held.Items().size() == 3 );
        CHECK( held.Items().front().id == "r3" );
        CHECK( held.Items().back().id == "r5" );
        CHECK( held.Dropped() == 2 );
        CHECK( held.Bytes() == 3 );
    }

    TEST_CASE( "the oldest go first when the bytes are full" )
    {
        gDesktopHeld held( 10, 100 );
        CHECK( held.Add( "a", std::string( 40, 'a' ) ) );
        CHECK( held.Add( "b", std::string( 40, 'b' ) ) );
        CHECK( held.Add( "c", std::string( 40, 'c' ) ) );
        REQUIRE( held.Items().size() == 2 );
        CHECK( held.Items().front().id == "b" );
        CHECK( held.Bytes() == 80 );
        // one item alone over the bytes is not kept, and the rest stay
        CHECK_FALSE( held.Add( "d", std::string( 101, 'd' ) ) );
        CHECK( held.Items().size() == 2 );
        CHECK( held.Bytes() == 80 );
        // one that fills the whole space pushes out all the others
        CHECK( held.Add( "e", std::string( 100, 'e' ) ) );
        REQUIRE( held.Items().size() == 1 );
        CHECK( held.Items().front().id == "e" );
        CHECK( held.Bytes() == 100 );
    }

    TEST_CASE( "only the items the page took go" )
    {
        gDesktopHeld held( 10, 1000 );
        held.Add( "r1", "11" );
        held.Add( "m1", "222" );
        held.Add( "r2", "3333" );
        held.Take( { "m1", "nothing" } );
        REQUIRE( held.Items().size() == 2 );
        CHECK( held.Items()[0].id == "r1" );
        CHECK( held.Items()[1].id == "r2" );
        CHECK( held.Bytes() == 6 );
        // taken twice: nothing more goes
        held.Take( { "m1" } );
        CHECK( held.Items().size() == 2 );
        held.Take( { "r1", "r2" } );
        CHECK( held.Items().empty() );
        CHECK( held.Bytes() == 0 );
        CHECK( held.Dropped() == 0 );
    }

    TEST_CASE( "the same id again takes the place of the first" )
    {
        gDesktopHeld held( 10, 1000 );
        held.Add( "r1", "old" );
        held.Add( "r2", "x" );
        held.Add( "r1", "newer" );
        REQUIRE( held.Items().size() == 2 );
        CHECK( held.Items()[0].id == "r2" );
        CHECK( held.Items()[1].json == "newer" );
        CHECK( held.Bytes() == 6 );
    }

    TEST_CASE( "a new page gets everything again" )
    {
        gDesktopHeld held( 10, 1000 );
        held.Add( "r1", "x" );
        held.Add( "r2", "y" );
        for ( auto & item : held.Items() )
            item.sent = true;
        held.Unsent();
        CHECK_FALSE( held.Items()[0].sent );
        CHECK_FALSE( held.Items()[1].sent );
    }
}
