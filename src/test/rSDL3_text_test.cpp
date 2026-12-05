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

// The system's typed text in the client's key events (rSDL3.cpp sr_PollEvent): a dead key types nothing, the letter after
// it the accented letter, for a text line and while the keys are the page's (sr_TextInputForPage). SDL's dummy video
// driver; the events are queued as SDL's Windows and X11 code queue them for a dead key: the key, then the text it typed.

#include "doctest.h"
#include "config.h"

#if defined( AA_SDL3 ) && !defined( DEDICATED )

#include "rSDL.h"

#include <string>
#include <vector>

// SDL3's own names again (as in rSDL3.cpp)
typedef sr_Event GameEvent;
#undef SDL_Event
#undef SDL_PollEvent
#undef SDL_Init
#undef SDL_CreateWindow
#undef SDL_InitSubSystem

namespace
{
struct Video
{
    bool up = false;
    Video()
    {
        SDL_SetHint( SDL_HINT_VIDEO_DRIVER, "dummy" );
        up = SDL_InitSubSystem( SDL_INIT_VIDEO );
        if ( up )
            sr_window = SDL_CreateWindow( "text test", 64, 64, 0 );
        up = up && sr_window;
    }
    ~Video()
    {
        sr_TextInput( false );
        sr_TextInputForPage( false );
        if ( sr_window )
            SDL_DestroyWindow( sr_window );
        sr_window = NULL;
        SDL_QuitSubSystem( SDL_INIT_VIDEO );
    }
};

void Key( SDL_Scancode scancode, bool down )
{
    SDL_Event e;
    SDL_zero( e );
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.timestamp = SDL_GetTicksNS();
    e.key.windowID = SDL_GetWindowID( sr_window );
    e.key.scancode = scancode;
    e.key.key = SDL_GetKeyFromScancode( scancode, SDL_KMOD_NONE, true );
    e.key.down = down;
    REQUIRE( SDL_PushEvent( &e ) );
}

void Text( char const * utf8 )
{
    SDL_Event e;
    SDL_zero( e );
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.timestamp = SDL_GetTicksNS();
    e.text.windowID = SDL_GetWindowID( sr_window );
    e.text.text = utf8;
    REQUIRE( SDL_PushEvent( &e ) );
}

// what the client gets: a key press as "k<character>" (k0 for none), text as "t<UTF-8>"
std::vector< std::string > Poll()
{
    std::vector< std::string > got;
    GameEvent e;
    while ( sr_PollEvent( &e ) )
    {
        if ( e.type == SDL_EVENT_KEY_DOWN )
        {
            Uint16 const c = sr_KeysymUnicode( e.key.keysym );
            got.push_back( c ? "k" + std::string( 1, static_cast< char >( c ) ) : "k0" );
        }
        else if ( e.type == SDL_EVENT_TEXT_INPUT )
            got.push_back( std::string( "t" ) + sr_TextOf( e ) );
    }
    return got;
}

// the French layout's number row on Windows as SDL 3.4.18's keymap has it (measured with the desktop client's SDL3.dll,
// French layout, keys posted to its window): the key's own character, and at SDL_KMOD_MODE the AltGr one (` and ~ dead)
Uint32 FrenchLayout( SDL_Scancode scancode, SDL_Keymod mod )
{
    static char const * const plain = "&\xe9\"'(-\xe8_\xe7\xe0";
    static char const * const altGr = "\0~#{[|`\\^@";
    if ( scancode < SDL_SCANCODE_1 || scancode > SDL_SCANCODE_0 )
        return SDL_GetKeyFromScancode( scancode, mod, false );
    int const i = scancode - SDL_SCANCODE_1;
    if ( ( mod & SDL_KMOD_MODE ) && !( mod & SDL_KMOD_SHIFT ) )
        return static_cast< unsigned char >( altGr[i] );
    if ( mod & SDL_KMOD_SHIFT )
        return i == 9 ? '0' : '1' + i;
    return static_cast< unsigned char >( plain[i] );
}

struct French
{
    French()
    {
        sr_layoutKey = &FrenchLayout;
        sr_altGrIsRightAlt = true;
    }
    ~French()
    {
        sr_layoutKey = previous;
        sr_altGrIsRightAlt = previousAltGr;
    }
    Uint32 ( *previous )( SDL_Scancode, SDL_Keymod ) = sr_layoutKey;
    bool previousAltGr = sr_altGrIsRightAlt;
};

// a key as SDL's Windows code queues it with AltGr held: Right Alt (and Left Ctrl from the raw keyboard), the key's own
// keycode (the French number row: " for the 3), then the text the system typed, if text input is on
void AltGrKey( SDL_Scancode scancode, SDL_Keymod mod, char const * text )
{
    SDL_Event e;
    SDL_zero( e );
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.timestamp = SDL_GetTicksNS();
    e.key.windowID = SDL_GetWindowID( sr_window );
    e.key.scancode = scancode;
    e.key.key = FrenchLayout( scancode, SDL_KMOD_NONE );
    e.key.mod = mod;
    e.key.down = true;
    REQUIRE( SDL_PushEvent( &e ) );
    if ( text )
        Text( text );
    e.type = SDL_EVENT_KEY_UP;
    e.key.down = false;
    REQUIRE( SDL_PushEvent( &e ) );
}

// a dead key ([ here), then e: the system types ê with the e
void DeadKeyThenE()
{
    Key( SDL_SCANCODE_LEFTBRACKET, true );
    Key( SDL_SCANCODE_LEFTBRACKET, false );
    Key( SDL_SCANCODE_E, true );
    Text( "\xc3\xaa" );
    Key( SDL_SCANCODE_E, false );
}
}

TEST_SUITE( "rSDL3 typed text" )
{
    TEST_CASE( "a text line takes the accented letter, not the dead key's own character" )
    {
        Video video;
        REQUIRE( video.up );
        Poll();
        sr_TextInput( true );
        CHECK( sr_TextInputNow() );
        DeadKeyThenE();
        std::vector< std::string > const want = { "k0", std::string( "k" ) + "\xea" };
        CHECK( Poll() == want );
    }

    TEST_CASE( "while the keys are the page's, the same: the window's keys go on as what they typed" )
    {
        Video video;
        REQUIRE( video.up );
        Poll();
        sr_TextInputForPage( true );
        CHECK( sr_TextInputNow() );
        CHECK_FALSE( sr_TextInputOn() );
        DeadKeyThenE();
        Key( SDL_SCANCODE_A, true );
        Text( "a" );
        Key( SDL_SCANCODE_A, false );
        // text outside Latin-1 with no key (an input method)
        Text( "\xe4\xbd\xa0" );
        std::vector< std::string > const want = { "k0", std::string( "k" ) + "\xea", "ka", "t\xe4\xbd\xa0" };
        CHECK( Poll() == want );
    }

    TEST_CASE( "the line's text input stays as the line wants it when the page's goes" )
    {
        Video video;
        REQUIRE( video.up );
        sr_TextInput( true );
        sr_TextInputForPage( true );
        sr_TextInputForPage( false );
        CHECK( sr_TextInputNow() );
        sr_TextInput( false );
        CHECK_FALSE( sr_TextInputNow() );
    }

    TEST_CASE( "AltGr on Windows (Right Alt, never SDL_KMOD_MODE): the key has the layout's AltGr character" )
    {
        Video video;
        REQUIRE( video.up );
        French french;
        Poll();
        CHECK_FALSE( sr_TextInputNow() );
        // AltGr+3, AltGr+4, AltGr+0, AltGr+8, AltGr+6 as SDL's window messages give them (Left Ctrl dropped)
        AltGrKey( SDL_SCANCODE_3, SDL_KMOD_RALT, NULL );
        AltGrKey( SDL_SCANCODE_4, SDL_KMOD_RALT, NULL );
        AltGrKey( SDL_SCANCODE_0, SDL_KMOD_RALT, NULL );
        AltGrKey( SDL_SCANCODE_8, SDL_KMOD_RALT, NULL );
        AltGrKey( SDL_SCANCODE_6, SDL_KMOD_RALT, NULL );
        // and as the raw keyboard gives it: Left Ctrl too
        AltGrKey( SDL_SCANCODE_3, static_cast< SDL_Keymod >( SDL_KMOD_LCTRL | SDL_KMOD_RALT ), NULL );
        // AltGr+1 types nothing on this layout; the 3 alone its own character
        AltGrKey( SDL_SCANCODE_1, SDL_KMOD_RALT, NULL );
        AltGrKey( SDL_SCANCODE_3, SDL_KMOD_NONE, NULL );
        std::vector< std::string > const want = { "k#", "k{", "k@", "k\\", "k|", "k#", "k0", "k\"" };
        CHECK( Poll() == want );
    }

    TEST_CASE( "AltGr with the system's text input: the typed character once, a dead AltGr key nothing" )
    {
        Video video;
        REQUIRE( video.up );
        French french;
        Poll();
        sr_TextInputForPage( true );
        AltGrKey( SDL_SCANCODE_3, SDL_KMOD_RALT, "#" );
        AltGrKey( SDL_SCANCODE_4, SDL_KMOD_RALT, "{" );
        // AltGr+7 is the dead `: no text, then e types è
        AltGrKey( SDL_SCANCODE_7, SDL_KMOD_RALT, NULL );
        Key( SDL_SCANCODE_E, true );
        Text( "\xc3\xa8" );
        Key( SDL_SCANCODE_E, false );
        std::vector< std::string > const want = { "k#", "k{", "k0", std::string( "k" ) + "\xe8" };
        CHECK( Poll() == want );
    }

    TEST_CASE( "off Windows Right Alt is no AltGr here: the key keeps its character" )
    {
        Video video;
        REQUIRE( video.up );
        French french;
        sr_altGrIsRightAlt = false;
        Poll();
        AltGrKey( SDL_SCANCODE_3, SDL_KMOD_RALT, NULL );
        std::vector< std::string > const want = { "k\"" };
        CHECK( Poll() == want );
    }

    TEST_CASE( "without the system's text input a key has its layout's character (play)" )
    {
        Video video;
        REQUIRE( video.up );
        Poll();
        CHECK_FALSE( sr_TextInputNow() );
        Key( SDL_SCANCODE_E, true );
        Key( SDL_SCANCODE_E, false );
        std::vector< std::string > const want = { "ke" };
        CHECK( Poll() == want );
    }
}

#endif
