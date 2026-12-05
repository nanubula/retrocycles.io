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

// The desktop client's page names of keys with the player's layout (tron/gKeyLayout.h): the number a key bound in
// Settings gets is the number the key's events carry in a game (rSDL3.cpp sr_KeysymOfScancode). The layouts are SDL's
// keymap with "latin_letters" and without "french_numbers" (sr_SDL3Init), set through sr_eventKey.

#include "doctest.h"
#include "config.h"

#if defined( AA_SDL3 ) && !defined( DEDICATED )

#include "rSDL.h"
#include "gKeyLayout.h"
#include "uKeyCodes.h"

#include <set>
#include <string>
#include <utility>

namespace
{
// the keys every layout has the same: SDL's keycodes, ASCII for the few keys that type a control character
Uint32 OtherKey( SDL_Scancode scancode )
{
    switch ( scancode )
    {
    case SDL_SCANCODE_RETURN:    return 13;
    case SDL_SCANCODE_ESCAPE:    return 27;
    case SDL_SCANCODE_BACKSPACE: return 8;
    case SDL_SCANCODE_TAB:       return 9;
    case SDL_SCANCODE_SPACE:     return 32;
    case SDL_SCANCODE_DELETE:    return 127;
    default:                     return SDL_SCANCODE_TO_KEYCODE( scancode );
    }
}

// the US layout's character of the keys between Backquote and Slash, in SDL's scancode order from SDL_SCANCODE_MINUS
// (MINUS EQUALS LEFTBRACKET RIGHTBRACKET BACKSLASH NONUSHASH SEMICOLON APOSTROPHE GRAVE COMMA PERIOD SLASH)
Uint32 Row( SDL_Scancode scancode, char const * chars )
{
    if ( scancode >= SDL_SCANCODE_MINUS && scancode <= SDL_SCANCODE_SLASH )
        return static_cast< unsigned char >( chars[scancode - SDL_SCANCODE_MINUS] );
    return 0;
}

Uint32 UsLayout( SDL_Scancode scancode )
{
    if ( scancode >= SDL_SCANCODE_A && scancode <= SDL_SCANCODE_Z )
        return 'a' + ( scancode - SDL_SCANCODE_A );
    if ( scancode >= SDL_SCANCODE_1 && scancode <= SDL_SCANCODE_9 )
        return '1' + ( scancode - SDL_SCANCODE_1 );
    if ( scancode == SDL_SCANCODE_0 )
        return '0';
    if ( scancode >= SDL_SCANCODE_MINUS && scancode <= SDL_SCANCODE_SLASH )
        return Row( scancode, "-=[]\\\\;'`,./" );
    return OtherKey( scancode );
}

// German QWERTZ: Y and Z change places, umlauts where US has punctuation (the dead ^ and the accent give their own
// character, as SDL's keymap has them)
Uint32 GermanLayout( SDL_Scancode scancode )
{
    if ( scancode == SDL_SCANCODE_Y )
        return 'z';
    if ( scancode == SDL_SCANCODE_Z )
        return 'y';
    if ( scancode >= SDL_SCANCODE_MINUS && scancode <= SDL_SCANCODE_SLASH )
        return Row( scancode, "\xdf\xb4\xfc+##\xf6\xe4^,.-" );
    if ( scancode == SDL_SCANCODE_NONUSBACKSLASH )
        return '<';
    return UsLayout( scancode );
}

// French AZERTY: A and Q, Z and W change places, M where US has ;, the number row's own characters (no
// "french_numbers"), ù and ² where US has ' and `
Uint32 FrenchLayout( SDL_Scancode scancode )
{
    switch ( scancode )
    {
    case SDL_SCANCODE_A: return 'q';
    case SDL_SCANCODE_Q: return 'a';
    case SDL_SCANCODE_Z: return 'w';
    case SDL_SCANCODE_W: return 'z';
    case SDL_SCANCODE_M: return ',';
    case SDL_SCANCODE_NONUSBACKSLASH: return '<';
    default: break;
    }
    if ( scancode >= SDL_SCANCODE_1 && scancode <= SDL_SCANCODE_0 )
        return static_cast< unsigned char >( "&\xe9\"'(-\xe8_\xe7\xe0"[scancode - SDL_SCANCODE_1] );
    if ( scancode >= SDL_SCANCODE_MINUS && scancode <= SDL_SCANCODE_SLASH )
        return Row( scancode, ")=^$**m\xf9\xb2;:!" );
    return UsLayout( scancode );
}

struct Layout
{
    explicit Layout( Uint32 ( *layout )( SDL_Scancode ) )
    {
        sr_eventKey = layout;
    }
    ~Layout()
    {
        sr_eventKey = previous;
    }
    Uint32 ( *previous )( SDL_Scancode ) = sr_eventKey;
};

bool HasPair( std::string const & json, char const * code, int sym )
{
    return json.find( std::string( "[\"" ) + code + "\"," + std::to_string( sym ) + "]" ) != std::string::npos;
}
} // namespace

TEST_CASE( "sr_KeysymOfScancode: the rule of the key events" )
{
    Layout french( &FrenchLayout );
    CHECK( sr_KeysymOfScancode( SDL_SCANCODE_Q ) == 'a' );
    CHECK( sr_KeysymOfScancode( SDL_SCANCODE_2 ) == 233 );
    // a key SDL names by its scancode: SDL 1.2's number of it
    CHECK( sr_KeysymOfScancode( SDL_SCANCODE_F8 ) == 289 );
    CHECK( sr_KeysymOfScancode( SDL_SCANCODE_LEFT ) == 276 );
    CHECK( sr_KeysymOfScancode( SDL_SCANCODE_KP_4 ) == 260 );
    CHECK( sr_KeysymOfScancode( SDL_SCANCODE_RETURN ) == 13 );
}

TEST_CASE( "sr_ScancodeOfLayoutCode: the keys that follow the layout" )
{
    CHECK( sr_ScancodeOfLayoutCode( "KeyA" ) == SDL_SCANCODE_A );
    CHECK( sr_ScancodeOfLayoutCode( "KeyZ" ) == SDL_SCANCODE_Z );
    CHECK( sr_ScancodeOfLayoutCode( "Digit0" ) == SDL_SCANCODE_0 );
    CHECK( sr_ScancodeOfLayoutCode( "Digit1" ) == SDL_SCANCODE_1 );
    CHECK( sr_ScancodeOfLayoutCode( "Quote" ) == SDL_SCANCODE_APOSTROPHE );
    CHECK( sr_ScancodeOfLayoutCode( "Backquote" ) == SDL_SCANCODE_GRAVE );
    CHECK( sr_ScancodeOfLayoutCode( "IntlBackslash" ) == SDL_SCANCODE_NONUSBACKSLASH );
    CHECK( sr_ScancodeOfLayoutCode( "IntlRo" ) == SDL_SCANCODE_INTERNATIONAL1 );
    CHECK( sr_ScancodeOfLayoutCode( "IntlYen" ) == SDL_SCANCODE_INTERNATIONAL3 );
    // the same on every layout
    CHECK( sr_ScancodeOfLayoutCode( "F8" ) == SDL_SCANCODE_UNKNOWN );
    CHECK( sr_ScancodeOfLayoutCode( "ArrowLeft" ) == SDL_SCANCODE_UNKNOWN );
    CHECK( sr_ScancodeOfLayoutCode( "Space" ) == SDL_SCANCODE_UNKNOWN );
    CHECK( sr_ScancodeOfLayoutCode( "Numpad4" ) == SDL_SCANCODE_UNKNOWN );
    CHECK( sr_ScancodeOfLayoutCode( "" ) == SDL_SCANCODE_UNKNOWN );
    CHECK( sr_ScancodeOfLayoutCode( NULL ) == SDL_SCANCODE_UNKNOWN );
    int count = 0;
    while ( sr_LayoutCode( count ) )
        ++count;
    CHECK( count == 26 + 10 + 14 );
}

TEST_CASE( "gKeyLayoutSymFromCode: German QWERTZ" )
{
    Layout german( &GermanLayout );
    CHECK( gKeyLayoutSymFromCode( "KeyY" ) == 'z' );
    CHECK( gKeyLayoutSymFromCode( "KeyZ" ) == 'y' );
    CHECK( gKeyLayoutSymFromCode( "KeyA" ) == 'a' );
    CHECK( gKeyLayoutSymFromCode( "Semicolon" ) == 246 );
    CHECK( gKeyLayoutSymFromCode( "Minus" ) == 223 );
    CHECK( gKeyLayoutSymFromCode( "Digit3" ) == '3' );
    CHECK( gKeyLayoutCodeFromSym( 'z' ) == std::string( "KeyY" ) );
    CHECK( gKeyLayoutCodeFromSym( 'y' ) == std::string( "KeyZ" ) );
    CHECK( gKeyLayoutCodeFromSym( 246 ) == std::string( "Semicolon" ) );
}

TEST_CASE( "gKeyLayoutSymFromCode: French AZERTY" )
{
    Layout french( &FrenchLayout );
    CHECK( gKeyLayoutSymFromCode( "KeyQ" ) == 'a' );
    CHECK( gKeyLayoutSymFromCode( "KeyA" ) == 'q' );
    CHECK( gKeyLayoutSymFromCode( "Semicolon" ) == 'm' );
    CHECK( gKeyLayoutSymFromCode( "Digit4" ) == 39 );
    CHECK( gKeyLayoutSymFromCode( "Digit2" ) == 233 );
    CHECK( gKeyLayoutSymFromCode( "Quote" ) == 249 );
    CHECK( gKeyLayoutSymFromCode( "Backquote" ) == 178 );
    // ' is the 4 key now, not the US layout's Quote
    CHECK( gKeyLayoutCodeFromSym( 39 ) == std::string( "Digit4" ) );
    CHECK( gKeyLayoutCodeFromSym( 'a' ) == std::string( "KeyQ" ) );
    // a number no key of the layout gives
    CHECK( gKeyLayoutCodeFromSym( '1' ) == std::string( "" ) );
}

TEST_CASE( "gKeyLayoutSymFromCode: the keys every layout has the same" )
{
    for ( auto layout : { &UsLayout, &GermanLayout, &FrenchLayout } )
    {
        Layout set( layout );
        CHECK( gKeyLayoutSymFromCode( "F8" ) == 289 );
        CHECK( gKeyLayoutSymFromCode( "F12" ) == 293 );
        CHECK( gKeyLayoutSymFromCode( "ArrowLeft" ) == 276 );
        CHECK( gKeyLayoutSymFromCode( "ArrowUp" ) == 273 );
        CHECK( gKeyLayoutSymFromCode( "Numpad4" ) == 260 );
        CHECK( gKeyLayoutSymFromCode( "Space" ) == 32 );
        CHECK( gKeyLayoutSymFromCode( "Enter" ) == 13 );
        CHECK( gKeyLayoutSymFromCode( "ShiftLeft" ) == 304 );
        CHECK( gKeyLayoutSymFromCode( "NoSuchKey" ) == 0 );
        CHECK( gKeyLayoutSymFromCode( NULL ) == 0 );
        CHECK( gKeyLayoutCodeFromSym( 289 ) == std::string( "F8" ) );
        CHECK( gKeyLayoutCodeFromSym( 276 ) == std::string( "ArrowLeft" ) );
        CHECK( gKeyLayoutCodeFromSym( 0 ) == std::string( "" ) );
    }
}

TEST_CASE( "gKeyLayoutKeysJson: a US layout gives the US table" )
{
    Layout us( &UsLayout );
    std::string const json = gKeyLayoutKeysJson();
    // every name of the US table with its number, but IntlBackslash: no key of a US layout (the US table's < is a guess)
    for ( int sym = 1; sym < SDLK_LAST; ++sym )
    {
        char const * code = su_KeyCodeFromSym( sym );
        if ( !code || !*code || std::string( code ) == "IntlBackslash" )
            continue;
        CAPTURE( code );
        CHECK( HasPair( json, code, sym ) );
        CHECK( gKeyLayoutSymFromCode( code ) == su_KeySymFromCode( code ) );
        CHECK( gKeyLayoutCodeFromSym( sym ) == std::string( code ) );
    }
    CHECK( json.front() == '[' );
    CHECK( json.back() == ']' );
}

TEST_CASE( "gKeyLayoutKeysJson: the layout's names" )
{
    Layout german( &GermanLayout );
    std::string const json = gKeyLayoutKeysJson();
    CHECK( HasPair( json, "KeyY", 'z' ) );
    CHECK( HasPair( json, "KeyZ", 'y' ) );
    CHECK( !HasPair( json, "KeyZ", 'z' ) );
    CHECK( HasPair( json, "Quote", 228 ) );
    CHECK( HasPair( json, "IntlBackslash", '<' ) );
    CHECK( HasPair( json, "F8", 289 ) );
    CHECK( HasPair( json, "ArrowLeft", 276 ) );
    CHECK( HasPair( json, "Backslash", '#' ) );
}

TEST_CASE( "the clip key with the layout" )
{
    Layout german( &GermanLayout );
    uKeyCombo c;
    REQUIRE( su_KeyComboFromText( "Ctrl+Shift+KeyZ", c, &gKeyLayoutSymFromCode ) );
    CHECK( c.sym == 'y' );
    CHECK( c.ctrl );
    CHECK( c.shift );
    REQUIRE( su_KeyComboFromText( "F8", c, &gKeyLayoutSymFromCode ) );
    CHECK( c.sym == 289 );
    // the browser's: the US table
    REQUIRE( su_KeyComboFromText( "Ctrl+Shift+KeyZ", c ) );
    CHECK( c.sym == 'z' );
}

#endif
