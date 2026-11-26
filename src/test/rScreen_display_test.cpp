/*
SPDX-License-Identifier: GPL-2.0-or-later

This file is part of the browser and platform additions to Armagetron Advanced.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

// Fullscreen's display and refresh rate (rScreen.cpp): which display ARMAGETRON_DISPLAY_INDEX gives when displays come
// and go, and when ARMAGETRON_REFRESH_RATE needs a display mode. The SDL calls around them (rSDL3.cpp) need real displays.

#include "doctest.h"
#include "rScreen.h"
#include "tConfiguration.h"

#include <sstream>
#include <string>
#include <vector>

TEST_SUITE("rScreen display")
{
    TEST_CASE("the chosen display while it exists, else the window's display")
    {
        // 0: automatic, the window's display
        CHECK( sr_FullscreenDisplayIndex( 0, 1 ) == -1 );
        CHECK( sr_FullscreenDisplayIndex( 0, 3 ) == -1 );
        CHECK( sr_FullscreenDisplayIndex( 1, 2 ) == 1 );
        CHECK( sr_FullscreenDisplayIndex( 2, 3 ) == 2 );
        // the second display is gone, or never was: the window's display
        CHECK( sr_FullscreenDisplayIndex( 1, 1 ) == -1 );
        CHECK( sr_FullscreenDisplayIndex( 5, 3 ) == -1 );
        // no displays at all, or a broken value
        CHECK( sr_FullscreenDisplayIndex( 1, 0 ) == -1 );
        CHECK( sr_FullscreenDisplayIndex( -4, 3 ) == -1 );
    }

    TEST_CASE("a display mode only for a rate the display does not run at")
    {
        // 0: the display's own rate
        CHECK( !sr_RefreshRateNeedsMode( 0, 60 ) );
        CHECK( !sr_RefreshRateNeedsMode( 0, 144 ) );
        CHECK( !sr_RefreshRateNeedsMode( -1, 60 ) );
        // the rate it runs at, also as 0.4 or the page round it
        CHECK( !sr_RefreshRateNeedsMode( 60, 60 ) );
        CHECK( !sr_RefreshRateNeedsMode( 60, 59.94f ) );
        CHECK( !sr_RefreshRateNeedsMode( 59, 59.94f ) );
        CHECK( !sr_RefreshRateNeedsMode( 144, 143.98f ) );
        // another rate
        CHECK( sr_RefreshRateNeedsMode( 144, 60 ) );
        CHECK( sr_RefreshRateNeedsMode( 60, 144 ) );
        CHECK( sr_RefreshRateNeedsMode( 120, 119 - 0.5f ) );
    }

    TEST_CASE("fullscreen takes a display mode for exclusive fullscreen or for a rate the display does not run at")
    {
        CHECK( sr_FullscreenUsesMode( true, 0, 60 ) );
        CHECK( sr_FullscreenUsesMode( true, 60, 60 ) );
        // NATIVE_FULLSCREEN_EXCLUSIVE 0 (the default): only for the rate
        CHECK( sr_FullscreenUsesMode( false, 144, 60 ) );
        CHECK( !sr_FullscreenUsesMode( false, 60, 59.94f ) );
        CHECK( !sr_FullscreenUsesMode( false, 0, 60 ) );
    }

    TEST_CASE("the rates listed are those of fullscreen's size")
    {
        std::vector< rModeRate > const modes = {
            { 2560, 1440, 165 }, { 2560, 1440, 143.98f }, { 2560, 1440, 59.95f }, { 2560, 1440, 60 },
            { 1920, 1080, 240 }, { 1920, 1080, 60 }, { 1280, 720, 120 }, { 1280, 720, 0 } };
        CHECK( sr_ModeRates( modes, 2560, 1440 ) == std::vector< int >{ 60, 144, 165 } );
        CHECK( sr_ModeRates( modes, 1920, 1080 ) == std::vector< int >{ 60, 240 } );
        // a mode with no rate is left out
        CHECK( sr_ModeRates( modes, 1280, 720 ) == std::vector< int >{ 120 } );
        // a size the display has no mode for, or no size: every rate it has
        CHECK( sr_ModeRates( modes, 800, 600 ) == std::vector< int >{ 60, 120, 144, 165, 240 } );
        CHECK( sr_ModeRates( modes, 0, 0 ) == std::vector< int >{ 60, 120, 144, 165, 240 } );
        CHECK( sr_ModeRates( std::vector< rModeRate >(), 2560, 1440 ).empty() );
    }

    TEST_CASE("0.4's names, saved in user.cfg, start at automatic")
    {
        tConfItemBase::tConfItemMap const & items = tConfItemBase::GetConfItemMap();
        for ( char const * name : { "ARMAGETRON_DISPLAY_INDEX", "ARMAGETRON_LAST_DISPLAY_INDEX", "ARMAGETRON_REFRESH_RATE",
                                    "ARMAGETRON_LAST_REFRESH_RATE" } )
        {
            CAPTURE( name );
            auto const found = items.find( tString( name ) );
            REQUIRE( found != items.end() );
            CHECK( found->second->Save() );
        }
        CHECK( currentScreensetting.displayIndex == 0 );
        CHECK( currentScreensetting.refreshRate == 0 );
    }
}
