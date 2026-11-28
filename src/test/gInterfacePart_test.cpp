#include "doctest.h"
#include "gInterfacePart.h"

#include <sstream>

// Tests for the desktop client's chat, score table and HUD choices (src/tron/gInterfacePart.h): the page's own over the
// game (1) is gone, so a 1 loads as MODERN (2) and is saved as 2; classic (0) and MODERN stay as they are.

TEST_SUITE("gInterfacePart")
{
    TEST_CASE("1 (the page's part) is MODERN; 0 and 2 stay")
    {
        CHECK( gInterfacePartChoice( 1 ) == 2 );
        CHECK( gInterfacePartChoice( 0 ) == 0 );
        CHECK( gInterfacePartChoice( 2 ) == 2 );
    }

    TEST_CASE("a settings file's 1 loads as 2 and is written back as 2")
    {
        int value = 0;
        gInterfacePartConf conf( "TEST_INTERFACE_PART", value );
        tCurrentAccessLevel level( tAccessLevel_Owner, true );
        bool const printChange = tConfItemBase::printChange;
        tConfItemBase::printChange = false;

        std::stringstream page( "TEST_INTERFACE_PART 1" );
        tConfItemBase::LoadLine( page );
        CHECK( value == 2 );
        std::ostringstream written;
        conf.WriteVal( written );
        CHECK( written.str() == "2" );

        std::stringstream classic( "TEST_INTERFACE_PART 0" );
        tConfItemBase::LoadLine( classic );
        CHECK( value == 0 );

        tConfItemBase::printChange = printChange;
    }
}
