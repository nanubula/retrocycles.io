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
