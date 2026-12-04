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

// Typed text and the game's input prefetch (gArmagetron.cpp filter, uInputQueue.cpp su_StoreSDLEvent): during a game
// the client's event filter keeps the events that SDL queues between the game's polls (Linux pumps in the middle of a
// frame, su_FetchAndStoreSDLInput) in its own queue. A key that types, with the system's text input on, must still come
// with its text (rSDL3.cpp sr_PollEvent): the key once, not the key and then its text again. SDL's dummy video driver;
// SDL_PushEvent runs the filter as SDL's pump does.

#include "doctest.h"
#include "config.h"

#if defined( AA_SDL3 ) && !defined( DEDICATED )

#include "rSDL.h"
#include "uInputQueue.h"

#include <string>

// SDL3's own names again (as in rSDL3.cpp)
typedef sr_Event GameEvent;
#undef SDL_Event
#undef SDL_PollEvent
#undef SDL_Init
#undef SDL_CreateWindow
#undef SDL_InitSubSystem

namespace
{
// the client's filter while a game runs (gArmagetron.cpp, su_prefetchInput): an event SDL queues outside the game's own
// poll goes to the game's queue
int filterSaw = 0;
int Prefetch( void *, GameEvent * event )
{
    if ( event->type == SDL_EVENT_KEY_DOWN || event->type == SDL_EVENT_KEY_UP )
        ++filterSaw;
    return su_StoreSDLEvent( *event );
}

struct Video
{
    bool up = false;
    Video()
    {
        SDL_SetHint( SDL_HINT_VIDEO_DRIVER, "dummy" );
        up = SDL_InitSubSystem( SDL_INIT_VIDEO );
        if ( up )
            sr_window = SDL_CreateWindow( "prefetch test", 64, 64, 0 );
        up = up && sr_window;
        filterSaw = 0;
        if ( up )
            sr_SetEventFilter( &Prefetch, NULL );
    }
    ~Video()
    {
        sr_SetEventFilter( NULL, NULL );
        Typed();
        sr_TextInput( false );
        sr_TextInputForPage( false );
        if ( sr_window )
            SDL_DestroyWindow( sr_window );
        sr_window = NULL;
        SDL_QuitSubSystem( SDL_INIT_VIDEO );
    }

    // what the game gets (su_GetSDLInput): the characters of its key presses; a key with none as '_'
    static std::string Typed()
    {
        std::string typed;
        // (su_GetSDLInput is false for an event it filters out, too)
        for ( int i = 0; i < 64; ++i )
        {
            GameEvent e;
            if ( !su_GetSDLInput( e ) )
                continue;
            if ( e.type == SDL_EVENT_KEY_DOWN )
            {
                Uint16 const c = sr_KeysymUnicode( e.key.keysym );
                typed += c ? static_cast< char >( c ) : '_';
            }
        }
        return typed;
    }
};

// a key and its text as SDL's X11 and Wayland code queue them, outside the game's poll (as a pump in the middle of a frame)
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
    SDL_PushEvent( &e );
}

void Text( char const * utf8 )
{
    SDL_Event e;
    SDL_zero( e );
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.timestamp = SDL_GetTicksNS();
    e.text.windowID = SDL_GetWindowID( sr_window );
    e.text.text = utf8;
    SDL_PushEvent( &e );
}

void Type( SDL_Scancode scancode, char const * text )
{
    Key( scancode, true );
    Text( text );
    Key( scancode, false );
}
}

TEST_SUITE( "rSDL3 typed text and the input prefetch" )
{
    TEST_CASE( "a text line gets each typed character once" )
    {
        Video video;
        REQUIRE( video.up );
        Video::Typed();
        sr_TextInput( true );
        Type( SDL_SCANCODE_H, "h" );
        Type( SDL_SCANCODE_I, "i" );
        CHECK( Video::Typed() == "hi" );
        // the game's filter still sees every key (Shift+Esc), as the game polls it
        CHECK( filterSaw == 4 );
    }

    TEST_CASE( "a dead key and its letter: one accented letter" )
    {
        Video video;
        REQUIRE( video.up );
        Video::Typed();
        sr_TextInput( true );
        Key( SDL_SCANCODE_LEFTBRACKET, true );
        Key( SDL_SCANCODE_LEFTBRACKET, false );
        Type( SDL_SCANCODE_E, "\xc3\xaa" );
        CHECK( Video::Typed() == "\xea" );
    }

    TEST_CASE( "while the keys are the page's: each character once" )
    {
        Video video;
        REQUIRE( video.up );
        Video::Typed();
        sr_TextInputForPage( true );
        Type( SDL_SCANCODE_A, "a" );
        Type( SDL_SCANCODE_B, "b" );
        CHECK( Video::Typed() == "ab" );
    }

    TEST_CASE( "in play the prefetch keeps the keys as before" )
    {
        Video video;
        REQUIRE( video.up );
        Video::Typed();
        Key( SDL_SCANCODE_E, true );
        Key( SDL_SCANCODE_E, false );
        // in the game's queue, not SDL's
        CHECK( SDL_PeepEvents( NULL, 0, SDL_PEEKEVENT, SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_UP ) == 0 );
        CHECK( filterSaw == 2 );
        CHECK( Video::Typed() == "e" );
    }
}

#endif
