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

// The page's key combinations read by the game (uKeyCodes.h su_KeyComboFromText): the clip key the desktop client
// takes for the page while a game has the keys (gBrowserDesktop.cpp gDesktopClipKey). And a saved bind to an action the
// game no longer has.

#include "doctest.h"
#include "uKeyCodes.h"
#include "uInput.h"
#include "tConfiguration.h"
#include "MockConsole.h"
#include "rSDL.h"

#include <sstream>
#include <string>

TEST_CASE( "su_KeyComboFromText" )
{
    uKeyCombo c;
    SUBCASE( "a key alone" )
    {
        REQUIRE( su_KeyComboFromText( "F8", c ) );
        CHECK( c.sym == 289 );
        CHECK( !c.ctrl );
        CHECK( !c.alt );
        CHECK( !c.shift );
    }
    SUBCASE( "with modifiers" )
    {
        REQUIRE( su_KeyComboFromText( "Alt+F10", c ) );
        CHECK( c.sym == 291 );
        CHECK( c.alt );
        CHECK( !c.ctrl );
        REQUIRE( su_KeyComboFromText( "Ctrl+Shift+KeyV", c ) );
        CHECK( c.sym == 'v' );
        CHECK( c.ctrl );
        CHECK( c.shift );
        CHECK( !c.alt );
        REQUIRE( su_KeyComboFromText( "Numpad4", c ) );
        CHECK( c.sym == 260 );
    }
    SUBCASE( "none: the key goes on to the game" )
    {
        CHECK( !su_KeyComboFromText( "", c ) );
        CHECK( c.sym == 0 );
        CHECK( !su_KeyComboFromText( nullptr, c ) );
        CHECK( !su_KeyComboFromText( "Ctrl+", c ) );
        CHECK( !su_KeyComboFromText( "+F8", c ) );
        CHECK( !su_KeyComboFromText( "Ctrl+Ctrl+F8", c ) );
        CHECK( !su_KeyComboFromText( "Meta+F8", c ) );
        CHECK( !su_KeyComboFromText( "NoSuchKey", c ) );
        // a bad text after a good one leaves nothing
        REQUIRE( su_KeyComboFromText( "F8", c ) );
        CHECK( !su_KeyComboFromText( "Alt+", c ) );
        CHECK( c.sym == 0 );
    }
}

TEST_CASE( "a saved bind to an action the game no longer has is dropped, with no word on the console" )
{
    // the desktop client's PAGE_SHEET (Insert) is gone; a user.cfg can still have its line
    int const sym = su_KeySymFromCode( "Insert" );
    REQUIRE( sym > 0 );
    keymap[ sym ] = NULL;
    bool const printErrors = tConfItemBase::printErrors;
    tConfItemBase::printErrors = true;
    {
        MockConsole console;
        tCurrentAccessLevel level( tAccessLevel_Owner, true );
        std::stringstream in( "KEYBOARD " + std::to_string( sym ) + " PLAYER_BIND PAGE_SHEET 0\n" );
        tConfItemBase::LoadAll( in );
        CHECK( std::string( console.GetLastPrinted() ) == "" );
    }
    tConfItemBase::printErrors = printErrors;
    CHECK( !keymap[ sym ] );
}

#if !defined( DEDICATED ) && SDL_VERSION_ATLEAST( 2, 0, 0 )
TEST_CASE( "the context menu key has the number default.cfg and the page bind" )
{
    CHECK( su_KeySymFromCode( "ContextMenu" ) == 319 );
    CHECK( sr_KeysymFromScancode( SDL_SCANCODE_APPLICATION ) == 319 );
    CHECK( sr_KeysymFromScancode( SDL_SCANCODE_MENU ) == 319 );
}

TEST_CASE( "a context menu key bound in an older client keeps its action" )
{
    MockConsole con;
    tCurrentAccessLevel level( tAccessLevel_Owner, true );
    auto const load = []( char const * text )
    {
        std::istringstream in( text );
        tConfItemBase::LoadLine( in );
    };
    // as a user.cfg has them: the highest number first
    load( "KEYBOARD 319 PLAYER_BIND TOGGLE_FULLSCREEN 0\n" );
    load( "KEYBOARD 314 PLAYER_BIND SCORE 0\n" );
    CHECK( !keymap[314] );
    REQUIRE( keymap[319] );
    CHECK( keymap[319]->act == uAction::Find( "SCORE" ) );
    keymap[319] = NULL;
}
#endif
