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
#include "MockConsole.h"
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

    TEST_CASE("the stock window size is not the player's choice")
    {
        // 640x480, mode 5: the default since 0.2.8, also in an imported 0.2.8 config
        CHECK( sr_WindowSizeIsStock( rScreenSize( ArmageTron_640_480 ) ) );
        // another mode, or a size of the player's own (a drag saves one)
        CHECK_FALSE( sr_WindowSizeIsStock( rScreenSize( ArmageTron_800_600 ) ) );
        CHECK_FALSE( sr_WindowSizeIsStock( rScreenSize( 1600, 900 ) ) );
        CHECK_FALSE( sr_WindowSizeIsStock( rScreenSize( 640, 480 ) ) );
    }

    TEST_CASE("a new window: 16:9 in 80 % of the usable area")
    {
        int w = 0, h = 0;
        // 2560x1440 with a taskbar of 48: the height decides
        sr_DefaultWindowSize( 2560, 1392, w, h );
        CHECK( w == 1978 );
        CHECK( h == 1112 );
        sr_DefaultWindowSize( 1920, 1040, w, h );
        CHECK( w == 1478 );
        CHECK( h == 832 );
        // a 4:3 display: the width decides
        sr_DefaultWindowSize( 1600, 1170, w, h );
        CHECK( w == 1280 );
        CHECK( h == 720 );
        // a small screen: not smaller than 640x360
        sr_DefaultWindowSize( 800, 560, w, h );
        CHECK( w == 640 );
        CHECK( h == 360 );
        // smaller still: the frame and the title bar stay on it
        sr_DefaultWindowSize( 600, 400, w, h );
        CHECK( w == 568 );
        CHECK( h == 320 );
        // always even, always inside the area
        for ( int areaW = 300; areaW <= 4000; areaW += 37 )
            for ( int areaH = 300; areaH <= 2400; areaH += 41 )
            {
                sr_DefaultWindowSize( areaW, areaH, w, h );
                CAPTURE( areaW );
                CAPTURE( areaH );
                CHECK( w % 2 == 0 );
                CHECK( h % 2 == 0 );
                CHECK( w <= areaW - 32 );
                CHECK( h <= areaH - 80 );
            }
    }

    TEST_CASE("a chosen window size stays unless the area is too small for it")
    {
        int w = 1600, h = 900;
        CHECK_FALSE( sr_FitWindowSize( 1920, 1040, w, h ) );
        CHECK( w == 1600 );
        CHECK( h == 900 );
        w = 3000;
        h = 2000;
        CHECK( sr_FitWindowSize( 2560, 1392, w, h ) );
        CHECK( w == 2528 );
        CHECK( h == 1312 );
    }

    TEST_CASE("a window's place keeps it and its title bar on the display")
    {
        int x = 640, y = 400;
        // a 1990x1120 window at an old place of a 640x480 one: back inside the area
        CHECK( sr_FitWindowPlace( 0, 0, 2560, 1400, 1990, 1120, x, y ) );
        CHECK( x == 2560 - 16 - 1990 );
        CHECK( y == 1400 - 16 - 1120 );
        // a place that fits stays
        x = 100;
        y = 100;
        CHECK_FALSE( sr_FitWindowPlace( 0, 0, 2560, 1400, 1600, 900, x, y ) );
        CHECK( x == 100 );
        CHECK( y == 100 );
        // the title bar never above the area, on a display to the right of the first
        x = 2700;
        y = 0;
        CHECK( sr_FitWindowPlace( 2560, 0, 1920, 1040, 800, 600, x, y ) );
        CHECK( x == 2700 );
        CHECK( y == 64 );
        // a window as large as the area may be: at its top left
        x = 500;
        y = 500;
        sr_FitWindowPlace( 0, 0, 1000, 700, 2000, 2000, x, y );
        CHECK( x == 16 );
        CHECK( y == 64 );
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

// The desktop client's move to VSYNC off (rScreen.cpp sr_VSyncMoveToOff, run once after st_LoadConfig): the old stock 1
// (the driver's choice, which held a 180 Hz player at 180 fps) becomes 2; a player's own 0 (wait) stays.
TEST_SUITE("rScreen vsync")
{
    TEST_CASE("a saved driver's choice becomes off, in the current, last and chosen settings")
    {
        rVSync current = ArmageTron_VSync_Default, last = ArmageTron_VSync_Default, chosen = ArmageTron_VSync_Default;
        bool done = false;
        CHECK( sr_VSyncMoveToOff( current, last, chosen, done ) );
        CHECK( done );
        CHECK( current == ArmageTron_VSync_Off );
        CHECK( last == ArmageTron_VSync_Off );
        CHECK( chosen == ArmageTron_VSync_Off );
    }

    TEST_CASE("wait, off and motion blur stay")
    {
        rVSync current = ArmageTron_VSync_On, last = ArmageTron_VSync_On, chosen = ArmageTron_VSync_On;
        bool done = false;
        CHECK_FALSE( sr_VSyncMoveToOff( current, last, chosen, done ) );
        CHECK( done );
        CHECK( current == ArmageTron_VSync_On );
        CHECK( last == ArmageTron_VSync_On );
        CHECK( chosen == ArmageTron_VSync_On );

        current = ArmageTron_VSync_MotionBlur;
        last = chosen = ArmageTron_VSync_Off;
        done = false;
        CHECK_FALSE( sr_VSyncMoveToOff( current, last, chosen, done ) );
        CHECK( current == ArmageTron_VSync_MotionBlur );
        CHECK( last == ArmageTron_VSync_Off );
    }

    TEST_CASE("a player's own wait stays next to a driver's choice elsewhere")
    {
        // on a fallback after a failed start: the current setting is the last that worked, the choice is kept apart
        rVSync current = ArmageTron_VSync_Default, last = ArmageTron_VSync_Default, chosen = ArmageTron_VSync_On;
        bool done = false;
        CHECK( sr_VSyncMoveToOff( current, last, chosen, done ) );
        CHECK( current == ArmageTron_VSync_Off );
        CHECK( last == ArmageTron_VSync_Off );
        CHECK( chosen == ArmageTron_VSync_On );
    }

    TEST_CASE("only once: a driver's choice picked after the move stays")
    {
        rVSync current = ArmageTron_VSync_Default, last = ArmageTron_VSync_Default, chosen = ArmageTron_VSync_Default;
        bool done = false;
        sr_VSyncMoveToOff( current, last, chosen, done );
        current = last = chosen = ArmageTron_VSync_Default;
        CHECK_FALSE( sr_VSyncMoveToOff( current, last, chosen, done ) );
        CHECK( current == ArmageTron_VSync_Default );
        CHECK( last == ArmageTron_VSync_Default );
        CHECK( chosen == ArmageTron_VSync_Default );
    }

    TEST_CASE("new screen settings: vsync off in the desktop client, the driver's choice elsewhere")
    {
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
        rVSync const stock = ArmageTron_VSync_Off;
#else
        rVSync const stock = ArmageTron_VSync_Default;
#endif
        CHECK( rScreenSettings( ArmageTron_640_480 ).vSync == stock );
        CHECK( rScreenSettings( ArmageTron_Desktop, true ).vSync == stock );
    }

    TEST_CASE("VSYNC read while no window is open changes only the current setting")
    {
        // the config loads before the window: the last and chosen copies are their own lines in user.cfg
        rVSync const savedCurrent = currentScreensetting.vSync, savedLast = lastSuccess.vSync;
        lastSuccess.vSync = ArmageTron_VSync_Default;
        {
            MockConsole console;
            tCurrentAccessLevel level( tAccessLevel_Owner, true );
            std::stringstream line( "ARMAGETRON_VSYNC 0\n" );
            tConfItemBase::LoadLine( line );
        }
        CHECK( currentScreensetting.vSync == ArmageTron_VSync_On );
        CHECK( lastSuccess.vSync == ArmageTron_VSync_Default );
        currentScreensetting.vSync = savedCurrent;
        lastSuccess.vSync = savedLast;
    }
}
