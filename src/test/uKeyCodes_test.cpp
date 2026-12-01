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
// takes for the page while a game has the keys (gBrowserDesktop.cpp gDesktopClipKey).

#include "doctest.h"
#include "uKeyCodes.h"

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
