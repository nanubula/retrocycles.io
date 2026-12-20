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

// SDL3 behind the SDL2 shaped client (--enable-sdl3): the functions
// render/sdl3/sdl3compat.h maps SDL2 calls to, and the event translation.

#include "config.h"

#if !defined(DEDICATED) && defined(AA_SDL3)

#include "rSDL.h"
#include "rKeyOrigin.h"
#include "rScreen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <string>
#include <string.h>
#include <vector>

#ifdef __APPLE__
#include <dlfcn.h>
#include <string>
#include <unistd.h>
#endif

// from here on the names mean SDL3's own calls and types again
#undef SDL_Event
#undef SDL_PollEvent
#undef SDL_SetEventFilter
#undef SDL_Init
#undef SDL_CreateWindow
#undef SDL_GetDesktopDisplayMode

// *** events ***

// SDL3 event to the client's event: SDL2's layout, SDL 1.2's keysym numbering
// (as sr_TranslateEvent in rScreen.cpp does for SDL2); false if the client has no use for it
// The character SDL 1.2 put into the keysym: what the player's layout types with these modifiers,
// so chat and menu fields work on non-US keyboards. While a text line is open the system's text replaces it
// (sr_PollEvent: dead keys, input methods). The game's fields take Latin-1, so a character above it stays out here.
static Uint32 sr_SDLLayoutKey( SDL_Scancode scancode, SDL_Keymod mod )
{
    return SDL_GetKeyFromScancode( scancode, mod, false );
}

Uint32 ( *sr_layoutKey )( SDL_Scancode scancode, SDL_Keymod mod ) = &sr_SDLLayoutKey;

static Uint32 sr_SDLEventKey( SDL_Scancode scancode )
{
    return SDL_GetKeyFromScancode( scancode, SDL_KMOD_NONE, true );
}

Uint32 ( *sr_eventKey )( SDL_Scancode scancode ) = &sr_SDLEventKey;

// the key without modifiers, as SDL 1.2 and SDL2 reported it (SDL_HINT_KEYCODE_OPTIONS applies, see sr_SDL3Init)
int sr_KeysymOfScancode( SDL_Scancode scancode )
{
    Uint32 const keycode = sr_eventKey( scancode );
    int sym = 0;
    if ( keycode & SDLK_SCANCODE_MASK )
        sym = sr_KeysymFromScancode( scancode );
    else if ( keycode < 256 )
        sym = static_cast< int >( keycode );  // ASCII and Latin-1 exist in SDL 1.2, nothing above
    if ( sym == 0 && scancode != SDL_SCANCODE_UNKNOWN )
        sym = sr_KeysymFromScancode( scancode );
    return sym;
}

namespace
{
struct sr_LayoutKey
{
    char const * code;
    SDL_Scancode scancode;
};

// the page's names of the keys that type the layout's characters; every other key (F keys, arrows, the numpad,
// modifiers, Enter, Space...) is the same on every layout
sr_LayoutKey const sr_layoutKeys[] = {
    { "KeyA", SDL_SCANCODE_A }, { "KeyB", SDL_SCANCODE_B }, { "KeyC", SDL_SCANCODE_C }, { "KeyD", SDL_SCANCODE_D },
    { "KeyE", SDL_SCANCODE_E }, { "KeyF", SDL_SCANCODE_F }, { "KeyG", SDL_SCANCODE_G }, { "KeyH", SDL_SCANCODE_H },
    { "KeyI", SDL_SCANCODE_I }, { "KeyJ", SDL_SCANCODE_J }, { "KeyK", SDL_SCANCODE_K }, { "KeyL", SDL_SCANCODE_L },
    { "KeyM", SDL_SCANCODE_M }, { "KeyN", SDL_SCANCODE_N }, { "KeyO", SDL_SCANCODE_O }, { "KeyP", SDL_SCANCODE_P },
    { "KeyQ", SDL_SCANCODE_Q }, { "KeyR", SDL_SCANCODE_R }, { "KeyS", SDL_SCANCODE_S }, { "KeyT", SDL_SCANCODE_T },
    { "KeyU", SDL_SCANCODE_U }, { "KeyV", SDL_SCANCODE_V }, { "KeyW", SDL_SCANCODE_W }, { "KeyX", SDL_SCANCODE_X },
    { "KeyY", SDL_SCANCODE_Y }, { "KeyZ", SDL_SCANCODE_Z },
    { "Digit1", SDL_SCANCODE_1 }, { "Digit2", SDL_SCANCODE_2 }, { "Digit3", SDL_SCANCODE_3 }, { "Digit4", SDL_SCANCODE_4 },
    { "Digit5", SDL_SCANCODE_5 }, { "Digit6", SDL_SCANCODE_6 }, { "Digit7", SDL_SCANCODE_7 }, { "Digit8", SDL_SCANCODE_8 },
    { "Digit9", SDL_SCANCODE_9 }, { "Digit0", SDL_SCANCODE_0 },
    { "Backquote", SDL_SCANCODE_GRAVE }, { "Minus", SDL_SCANCODE_MINUS }, { "Equal", SDL_SCANCODE_EQUALS },
    { "BracketLeft", SDL_SCANCODE_LEFTBRACKET }, { "BracketRight", SDL_SCANCODE_RIGHTBRACKET },
    { "Backslash", SDL_SCANCODE_BACKSLASH }, { "Semicolon", SDL_SCANCODE_SEMICOLON }, { "Quote", SDL_SCANCODE_APOSTROPHE },
    { "Comma", SDL_SCANCODE_COMMA }, { "Period", SDL_SCANCODE_PERIOD }, { "Slash", SDL_SCANCODE_SLASH },
    { "IntlBackslash", SDL_SCANCODE_NONUSBACKSLASH }, { "IntlRo", SDL_SCANCODE_INTERNATIONAL1 },
    { "IntlYen", SDL_SCANCODE_INTERNATIONAL3 },
};
} // namespace

SDL_Scancode sr_ScancodeOfLayoutCode( char const * code )
{
    if ( code )
        for ( sr_LayoutKey const & key : sr_layoutKeys )
            if ( strcmp( key.code, code ) == 0 )
                return key.scancode;
    return SDL_SCANCODE_UNKNOWN;
}

char const * sr_LayoutCode( int index )
{
    int const count = static_cast< int >( sizeof( sr_layoutKeys ) / sizeof( sr_layoutKeys[0] ) );
    return index >= 0 && index < count ? sr_layoutKeys[index].code : NULL;
}

static SDL_AtomicInt sr_keymapChanges;

// sees every event as SDL queues it, whatever the client's filter does with it
static bool SDLCALL sr_KeymapWatch( void *, SDL_Event * event )
{
    if ( event->type == SDL_EVENT_KEYMAP_CHANGED )
        SDL_AddAtomicInt( &sr_keymapChanges, 1 );
    return true;
}

unsigned sr_KeymapChanges()
{
    return static_cast< unsigned >( SDL_GetAtomicInt( &sr_keymapChanges ) );
}

#ifdef _WIN32
bool sr_altGrIsRightAlt = true;
#else
bool sr_altGrIsRightAlt = false;
#endif

static Uint16 sr_TypedCharacter( SDL_Scancode scancode, SDL_Keymod mod, int sym )
{
    Uint16 const usLayout = sr_UnicodeFromKeysym( sym, mod );
    if ( usLayout < 32 && usLayout != 0 )
        return usLayout; // control keys
    if ( usLayout == 127 )
        return usLayout;
    if ( sym >= 256 && sym <= 265 )
        return ( mod & SDL_KMOD_NUM ) ? static_cast< Uint16 >( '0' + sym - 256 ) : 0;

    // AltGr. Windows reports it as Right Alt (with Left Ctrl from the raw keyboard), never as SDL_KMOD_MODE, and Ctrl+Alt
    // types what AltGr types. SDL's keymap keeps the layout's AltGr characters at SDL_KMOD_MODE; with Right Alt it gave
    // the key's own character: on a French layout " for # (AltGr+3), ' for { (AltGr+4), à for @ (AltGr+0)
    bool const altGr = sr_altGrIsRightAlt && ( ( mod & SDL_KMOD_RALT ) || ( ( mod & SDL_KMOD_CTRL ) && ( mod & SDL_KMOD_ALT ) ) );
    if ( altGr )
    {
        SDL_Keymod const level3 = static_cast< SDL_Keymod >( ( mod & ~( SDL_KMOD_CTRL | SDL_KMOD_ALT ) ) | SDL_KMOD_MODE );
        Uint32 const typed = sr_layoutKey( scancode, level3 );
        // a key with nothing at AltGr types nothing (as Alt and a letter on a US layout)
        if ( ( typed & SDLK_SCANCODE_MASK ) || typed < 32 || typed >= 256 )
            return 0;
        return static_cast< Uint16 >( typed );
    }

    Uint32 const typed = sr_layoutKey( scancode, mod );
    if ( ( typed & SDLK_SCANCODE_MASK ) || typed < 32 )
        return usLayout;
    return typed < 256 ? static_cast< Uint16 >( typed ) : 0;
}

// window points to pixels: with SDL_WINDOW_HIGH_PIXEL_DENSITY (macOS, sr_CreateWindow) the game draws in pixels
// (sr_WindowResized) and SDL reports the mouse in points. 1 everywhere else.
static float sr_PixelScale( SDL_WindowID id )
{
#ifdef __APPLE__
    SDL_Window * window = SDL_GetWindowFromID( id );
    float const scale = window ? SDL_GetWindowPixelDensity( window ) : 0.0f;
    return scale > 0.0f ? scale : 1.0f;
#else
    (void)id;
    return 1.0f;
#endif
}

static bool sr_FromSDL3( SDL_Event const & in, sr_Event & out )
{
    memset( &out, 0, sizeof( out ) );

    switch ( in.type )
    {
    case SDL_EVENT_QUIT:
        out.type = in.type;
        return true;

    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
    {
        // SDL 1.2 reported no key repeats unless asked to
        if ( in.key.repeat )
            return false;

        // the key without modifiers, as SDL 1.2 and SDL2 reported it
        SDL_Scancode const scancode = in.key.scancode;
        int const sym = sr_KeysymOfScancode( scancode );

        sr_KeyboardEvent & key = out.key;
        key.type = in.type;
        key.timestamp = in.key.timestamp;
        key.windowID = in.key.windowID;
        key.state = in.key.down ? SDL_PRESSED : SDL_RELEASED;
        key.keysym.scancode = scancode;
        key.keysym.sym = sym;
        key.keysym.mod = in.key.mod;
        key.origin = 3; // sr_PollEvent pairs it (rKeyOrigin.h)
        sr_SetKeysymUnicode( key.keysym, sr_TypedCharacter( scancode, in.key.mod, sym ) );
        return true;
    }

    case SDL_EVENT_MOUSE_MOTION:
    {
        // SDL3 moves in fractions of pixels; keep the remainders so slow
        // relative movement still adds up
        static float restX = 0, restY = 0;
        float const xrel = in.motion.xrel + restX;
        float const yrel = in.motion.yrel + restY;

        sr_MouseMotionEvent & motion = out.motion;
        motion.type = in.type;
        motion.timestamp = in.motion.timestamp;
        motion.windowID = in.motion.windowID;
        motion.state = in.motion.state;
        float const scale = sr_PixelScale( in.motion.windowID );
        motion.x = static_cast< Sint32 >( in.motion.x * scale );
        motion.y = static_cast< Sint32 >( in.motion.y * scale );
        motion.xrel = static_cast< Sint32 >( xrel );
        motion.yrel = static_cast< Sint32 >( yrel );
        restX = xrel - motion.xrel;
        restY = yrel - motion.yrel;
        return true;
    }

    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    {
        sr_MouseButtonEvent & button = out.button;
        button.type = in.type;
        button.timestamp = in.button.timestamp;
        button.windowID = in.button.windowID;
        // SDL 1.2 numbers: 4 and 5 were the wheel, the side buttons 6 and 7 (SDL3's 4 and 5)
        button.button = in.button.button > 3 ? in.button.button + 2 : in.button.button;
        button.state = in.button.down ? SDL_PRESSED : SDL_RELEASED;
        button.clicks = in.button.clicks;
        float const scale = sr_PixelScale( in.button.windowID );
        button.x = static_cast< Sint32 >( in.button.x * scale );
        button.y = static_cast< Sint32 >( in.button.y * scale );
        return true;
    }

    case SDL_EVENT_MOUSE_WHEEL:
    {
        // SDL 1.2 reported the wheel as buttons 4 and 5, and old key maps bind them (ZOOM_IN, ZOOM_OUT);
        // sr_PollEvent adds the release
        if ( in.wheel.y == 0 )
            return false;

        sr_MouseButtonEvent & button = out.button;
        button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        button.timestamp = in.wheel.timestamp;
        button.windowID = in.wheel.windowID;
        button.button = ( in.wheel.y > 0 ) == ( in.wheel.direction == SDL_MOUSEWHEEL_NORMAL ) ? 4 : 5;
        button.state = SDL_PRESSED;
        button.clicks = 1;
        float const scale = sr_PixelScale( in.wheel.windowID );
        button.x = static_cast< Sint32 >( in.wheel.mouse_x * scale );
        button.y = static_cast< Sint32 >( in.wheel.mouse_y * scale );
        return true;
    }

    default:
        if ( in.type >= SDL_EVENT_WINDOW_FIRST && in.type <= SDL_EVENT_WINDOW_LAST )
        {
            sr_WindowEvent & window = out.window;
            window.type = SDL_WINDOWEVENT;
            window.timestamp = in.window.timestamp;
            window.windowID = in.window.windowID;
            window.event = in.type;
            return true;
        }

        // typed text (sr_PollEvent takes it while a text line is open), and everything
        // the SDL2 client never looked at
        return false;
    }
}

// SDL3 events are translated where they leave SDL, in sr_FromSDL3
bool sr_TranslateEvent( sr_Event & )
{
    return true;
}

// *** typed text ***

// The system's text input is on only while a text line is open (uMenu: an item that takes text), so play never sees
// it (and an input method stays off then). While it is on, a key press that types a character is followed in SDL's
// queue by its text (SDL_EVENT_TEXT_INPUT, made from the same key message): the text is the character, so a dead key
// and the letter after it give one accented letter, and a key the input method takes gives none. Text that comes
// alone (an input method's result, an on-screen keyboard) is a key press of its own with no key (sym 0), one for each
// Latin-1 character. Text with anything outside Latin-1 is one SDL_EVENT_TEXT_INPUT event (sr_TextOf).
// It is also on while the keys are the page's (sr_TextInputForPage): a key the window still gets then goes on to the page
// as the character it typed (gDesktopTakeKey), a dead key and its letter as the one accented letter.
static bool sr_textLine = false;
static bool sr_textPage = false;
// on in the window now (sr_PollEvent checks it again: a new window starts without)
static bool sr_textOn = false;

static void sr_TextInputApply()
{
    bool const on = sr_textLine || sr_textPage;
    if ( !sr_window )
    {
        sr_textOn = false;
        return;
    }
    if ( on != SDL_TextInputActive( sr_window ) )
    {
        if ( on )
            SDL_StartTextInput( sr_window );
        else
            SDL_StopTextInput( sr_window );
    }
    sr_textOn = on && SDL_TextInputActive( sr_window );
}

void sr_TextInput( bool on )
{
    sr_textLine = on;
    sr_TextInputApply();
}

bool sr_TextInputOn()
{
    return sr_textLine;
}

void sr_TextInputForPage( bool on )
{
    sr_textPage = on;
    sr_TextInputApply();
}

bool sr_TextInputNow()
{
    return sr_textOn;
}

// the texts of the last SDL_EVENT_TEXT_INPUT events given out: a few, for events the client keeps in its own queue
static int const sr_textSlots = 16;
static std::string sr_texts[ sr_textSlots ];
static Uint32 sr_nextTextSlot = 0;

char const * sr_TextOf( sr_Event const & event )
{
    if ( event.type != SDL_EVENT_TEXT_INPUT )
        return "";
    return sr_texts[ event.text.slot % sr_textSlots ].c_str();
}

// UTF-8 to code points; a broken sequence is one U+FFFD
static std::vector< Uint32 > sr_CodePoints( char const * text )
{
    std::vector< Uint32 > out;
    for ( unsigned char const * c = reinterpret_cast< unsigned char const * >( text ); c && *c; )
    {
        int const length = *c >= 0xF0 ? 4 : *c >= 0xE0 ? 3 : *c >= 0xC0 ? 2 : 1;
        Uint32 code = length == 1 ? *c : *c & ( 0x3F >> ( length - 1 ) );
        bool good = !( *c >= 0x80 && *c < 0xC0 );
        int k = 1;
        for ( ; good && k < length; ++k )
        {
            good = ( c[k] & 0xC0 ) == 0x80;
            code = ( code << 6 ) | ( c[k] & 0x3F );
        }
        out.push_back( good ? code : 0xFFFD );
        c += good ? length : 1;
    }
    return out;
}

static bool sr_Printable( Uint32 code )
{
    return code >= 32 && code != 127 && !( code >= 0x80 && code < 0xA0 );
}

// events made from one SDL event: given out one at a time
static std::deque< sr_Event > sr_pending;

// SDL's typed text as the client's events, appended to sr_pending, from its character `first` on (the key press that
// typed it took the ones before)
static void sr_QueueText( SDL_Event const & in, std::vector< Uint32 > const & codes, size_t first )
{
    bool latin1 = true;
    for ( size_t i = first; i < codes.size(); ++i )
        latin1 = latin1 && codes[i] < 0x100;
    if ( !latin1 )
    {
        sr_Event text;
        memset( &text, 0, sizeof( text ) );
        text.text.type = SDL_EVENT_TEXT_INPUT;
        text.text.timestamp = in.text.timestamp;
        text.text.windowID = in.text.windowID;
        text.text.slot = sr_nextTextSlot++;
        // what the key press did not take
        std::string utf8;
        for ( size_t i = first; i < codes.size(); ++i )
        {
            char buffer[5] = { 0, 0, 0, 0, 0 };
            SDL_UCS4ToUTF8( codes[i], buffer );
            utf8 += buffer;
        }
        sr_texts[ text.text.slot % sr_textSlots ] = utf8;
        sr_pending.push_back( text );
        return;
    }
    for ( size_t i = first; i < codes.size(); ++i )
    {
        if ( !sr_Printable( codes[i] ) )
            continue;
        sr_Event key;
        memset( &key, 0, sizeof( key ) );
        key.key.type = SDL_EVENT_KEY_DOWN;
        key.key.timestamp = in.text.timestamp;
        key.key.windowID = in.text.windowID;
        key.key.state = SDL_PRESSED;
        key.key.origin = 3;
        sr_SetKeysymUnicode( key.key.keysym, static_cast< Uint16 >( codes[i] ) );
        sr_pending.push_back( key );
    }
}

// the text SDL queued right behind a key press, taken out of the queue; false if none
static bool sr_TextOfKey( SDL_Event & text )
{
    return SDL_PeepEvents( &text, 1, SDL_PEEKEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST ) == 1 && text.type == SDL_EVENT_TEXT_INPUT
        && SDL_PeepEvents( &text, 1, SDL_GETEVENT, SDL_EVENT_TEXT_INPUT, SDL_EVENT_TEXT_INPUT ) == 1;
}

static int ( *sr_eventFilter )( void *, sr_Event * ) = NULL;
static void * sr_eventFilterData = NULL;

// the thread that runs the game (sr_SDL3Init). Raw keyboard events come from SDL's raw input thread: the event filter only
// marks them (reserved: this; SDL leaves the field unset, so the filter writes it for every key event), and the client's filter
// sees them here, on the game's thread
static SDL_ThreadID sr_gameThread = 0;
static Uint32 const sr_filterLater = 0x52415721;
// a key queued while the system's text input was on: the client's filter sees it in sr_PollEvent too (sr_SDL3EventFilter)
static Uint32 const sr_filterAtPoll = 0x54585421;

int sr_PollEvent( sr_Event * event )
{
    if ( !event )
        return SDL_PollEvent( NULL );

    sr_TextInputApply();
    if ( !sr_pending.empty() )
    {
        *event = sr_pending.front();
        sr_pending.pop_front();
        return 1;
    }

    SDL_Event in;
    while ( SDL_PollEvent( &in ) )
    {
        // a key event takes its keyboard message (rKeyOrigin.h); SDL's repeats take none
        Uint8 origin = 3;
        bool const keyEvent = in.type == SDL_EVENT_KEY_DOWN || in.type == SDL_EVENT_KEY_UP;
        bool const filterLater = keyEvent && in.key.reserved == sr_filterLater;
        if ( keyEvent && !in.key.repeat )
            origin = sr_KeyOriginOf( in.key.raw, in.key.down, in.key.timestamp, filterLater );

        if ( sr_textOn && in.type == SDL_EVENT_TEXT_INPUT )
        {
            // text with no key press before it
            sr_QueueText( in, sr_CodePoints( in.text.text ), 0 );
            if ( sr_pending.empty() )
                continue;
            *event = sr_pending.front();
            sr_pending.pop_front();
            return 1;
        }
        if ( sr_textOn && in.type == SDL_EVENT_KEY_DOWN && in.key.repeat )
        {
            // the system's repeat of a held key: the client repeats keys itself (uMenu), so its text goes too
            SDL_Event text;
            sr_TextOfKey( text );
            continue;
        }
        if ( !sr_FromSDL3( in, *event ) )
            continue;
        if ( keyEvent )
            event->key.origin = origin;
        bool const filterAtPoll = keyEvent && in.key.reserved == sr_filterAtPoll;
        if ( ( filterLater || filterAtPoll ) && sr_eventFilter && !sr_eventFilter( sr_eventFilterData, event ) )
            continue;

        if ( sr_textOn && in.type == SDL_EVENT_KEY_DOWN )
        {
            Uint16 const typed = sr_KeysymUnicode( event->key.keysym );
            if ( sr_Printable( typed ) )
            {
                // the character is what the system typed for this key: none (a dead key, a key of the input method),
                // or another (the accented letter after a dead key)
                SDL_Event text;
                std::vector< Uint32 > codes;
                if ( sr_TextOfKey( text ) )
                    codes = sr_CodePoints( text.text.text );
                Uint16 const first = !codes.empty() && codes[0] < 0x100 && sr_Printable( codes[0] ) ? static_cast< Uint16 >( codes[0] ) : 0;
                sr_SetKeysymUnicode( event->key.keysym, first );
                if ( !codes.empty() )
                    sr_QueueText( text, codes, first ? 1 : 0 );
            }
        }

        if ( in.type == SDL_EVENT_MOUSE_WHEEL )
        {
            // the release of the wheel "button"
            sr_Event release = *event;
            release.button.type = SDL_EVENT_MOUSE_BUTTON_UP;
            release.button.state = SDL_RELEASED;
            sr_pending.push_back( release );
        }
        return 1;
    }

    return 0;
}

// takes an event as SDL queues it, before the game sees it: the page's keys and mouse on Linux (gPageHostLinux.cpp)
bool ( *sr_SDL3EventTap )( void const * event ) = NULL;

// runs as SDL queues an event; the client's filter sees the translated copy,
// sr_PollEvent translates the queued original the same way later
bool sr_SDL3InputToPage = false;

static bool sr_IsInputEvent( Uint32 type )
{
    switch ( type )
    {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_TEXT_EDITING:
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL:
        return true;
    default:
        return false;
    }
}

static bool SDLCALL sr_SDL3EventFilter( void *, SDL_Event * event )
{
    // a key from SDL's raw input thread (Windows raw keyboard): queued as it is, the client's filter is not for other threads
    if ( event->type == SDL_EVENT_KEY_DOWN || event->type == SDL_EVENT_KEY_UP )
    {
        bool const elsewhere = sr_gameThread && SDL_GetCurrentThreadID() != sr_gameThread;
        event->key.reserved = elsewhere ? sr_filterLater : 0;
        if ( elsewhere )
            return true;
    }
    // before anything is dropped here: the page wants key repeats too (Linux helper)
    if ( sr_SDL3EventTap && sr_SDL3EventTap( event ) )
        return false;
    // macOS: the webview is the first responder and takes the input itself
    if ( sr_SDL3InputToPage && sr_IsInputEvent( event->type ) )
        return false;
    // typed text, and the system's repeats of a held key with the text they type: sr_PollEvent sorts them out
    if ( sr_textOn && ( event->type == SDL_EVENT_TEXT_INPUT || ( event->type == SDL_EVENT_KEY_DOWN && event->key.repeat ) ) )
        return true;
    // a key while the system's text input is on: the client's filter sees it in sr_PollEvent, with the character its text
    // typed. Here it would see the layout's character, and during a game it keeps what SDL queues between the game's polls
    // in its own queue (gArmagetron.cpp, su_StoreSDLEvent; Linux pumps in the middle of a frame): the key went on with that
    // character, its text after it as a second key press
    if ( sr_textOn && ( event->type == SDL_EVENT_KEY_DOWN || event->type == SDL_EVENT_KEY_UP ) )
    {
        event->key.reserved = sr_filterAtPoll;
        return true;
    }

    sr_Event translated;
    if ( !sr_FromSDL3( *event, translated ) )
        return false;

    return !sr_eventFilter || sr_eventFilter( sr_eventFilterData, &translated ) != 0;
}

void sr_SetEventFilter( int ( *filter )( void *, sr_Event * ), void * userdata )
{
    sr_eventFilter = filter;
    sr_eventFilterData = userdata;
    SDL_SetEventFilter( filter ? &sr_SDL3EventFilter : NULL, NULL );
}

// *** init ***

#ifdef __APPLE__
// ANGLE's back end (sr_SDL3Init): EGL_PLATFORM_ANGLE_TYPE_OPENGL_ANGLE or EGL_PLATFORM_ANGLE_TYPE_METAL_ANGLE
static SDL_EGLAttrib const sr_angleOpenGL = 0x320D;
static SDL_EGLAttrib const sr_angleMetal = 0x3489;
static SDL_EGLAttrib sr_angleType = sr_angleOpenGL;

// the attributes of eglGetPlatformDisplay; SDL frees the list
static SDL_EGLAttrib * SDLCALL sr_AngleAttributes( void * )
{
    SDL_EGLAttrib * const attributes = static_cast< SDL_EGLAttrib * >( SDL_malloc( 3 * sizeof( SDL_EGLAttrib ) ) );
    if ( !attributes )
        return NULL;
    attributes[0] = 0x3203; // EGL_PLATFORM_ANGLE_TYPE_ANGLE
    attributes[1] = sr_angleType;
    attributes[2] = 0x3038; // EGL_NONE
    return attributes;
}

// whether Apple's OpenGL has a hardware renderer for a 4.1 core context: a virtual Mac has only the software one.
// CGLChoosePixelFormat from the OpenGL framework, loaded for this question with its names kept local (its glGetString
// once stood in for the game's, desktop/mac/README.md); ANGLE's OpenGL back end loads the framework itself
static bool sr_HardwareOpenGL()
{
    void * const framework = dlopen( "/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_LAZY | RTLD_LOCAL );
    if ( !framework )
        return false;
    typedef int ( *ChoosePixelFormat )( int const * attributes, void ** format, int * count );
    typedef int ( *DestroyPixelFormat )( void * format );
    ChoosePixelFormat const choose = reinterpret_cast< ChoosePixelFormat >( dlsym( framework, "CGLChoosePixelFormat" ) );
    DestroyPixelFormat const destroy = reinterpret_cast< DestroyPixelFormat >( dlsym( framework, "CGLDestroyPixelFormat" ) );
    bool found = false;
    if ( choose && destroy )
    {
        // kCGLPFAAccelerated, kCGLPFANoRecovery (no software fallback), kCGLPFAOpenGLProfile kCGLOGLPVersion_GL4_Core
        int const attributes[] = { 73, 72, 99, 0x4100, 0 };
        void * format = NULL;
        int count = 0;
        if ( choose( attributes, &format, &count ) == 0 && format )
        {
            found = true;
            destroy( format );
        }
    }
    dlclose( framework );
    return found;
}
#endif

int sr_SDL3Init( SDL_InitFlags flags )
{
    // key events keep SDL2's keycodes, so old key maps (KEYBOARD lines in user.cfg)
    // still match: no "french_numbers" (SDL3's default turns the French number row
    // into 1..0 where SDL 1.2 and SDL2 reported &, é, ...). "latin_letters" stays:
    // letter keys of non-Latin layouts, unbindable before, become a..z.
    // The SDL_KEYCODE_OPTIONS environment variable overrides this.
    SDL_SetHint( SDL_HINT_KEYCODE_OPTIONS, "latin_letters" );
    // Windows: the game's own message hook, which reads where each key message came from, and SDL's raw keyboard
    // (SDL_HINT_WINDOWS_RAW_KEYBOARD) for key events stamped as they come in (rKeyOrigin.h; setting RAW_KEYBOARD, the
    // SDL_WINDOWS_RAW_KEYBOARD environment variable overrides it). Its key events come from SDL's raw input thread.
    sr_gameThread = SDL_GetCurrentThreadID();
    sr_KeyOriginStart();

#ifdef __APPLE__
    // GLES on macOS is ANGLE on Metal: libEGL.dylib and libGLESv2.dylib in the bundle's Frameworks
    // (desktop/mac/build_client_mac.sh), or beside the executable in a build folder. SDL would only look in the system's
    // library paths. The SDL_EGL_LIBRARY and SDL_OPENGL_LIBRARY variables override this.
    {
        char const * const base = SDL_GetBasePath();
        if ( base )
        {
            for ( char const * folder : { "../Frameworks/", "" } )
            {
                std::string const egl = std::string( base ) + folder + "libEGL.dylib";
                std::string const gles = std::string( base ) + folder + "libGLESv2.dylib";
                if ( access( egl.c_str(), R_OK ) == 0 && access( gles.c_str(), R_OK ) == 0 )
                {
                    SDL_SetHint( SDL_HINT_EGL_LIBRARY, egl.c_str() );
                    SDL_SetHint( SDL_HINT_OPENGL_LIBRARY, gles.c_str() );
                    break;
                }
            }
        }
    }
#endif

    if ( !SDL_Init( flags ) )
        return -1;
    // the page names the keys with the layout too (sr_KeymapChanges); once, also after another init
    SDL_RemoveEventWatch( &sr_KeymapWatch, NULL );
    SDL_AddEventWatch( &sr_KeymapWatch, NULL );
#ifdef __APPLE__
    // ANGLE's OpenGL back end, on Apple's OpenGL (itself on Metal on Apple Silicon): its frames are not held back by
    // CAMetalLayer's few drawables, as the Metal back end's are (desktop/mac/README.md). A Mac with no hardware OpenGL (a
    // virtual Mac) gets the Metal back end. RC_ANGLE_BACKEND=gl or metal takes that one, for comparison.
    {
        char const * const backend = SDL_getenv( "RC_ANGLE_BACKEND" );
        bool openGL = false;
        char const * why = "";
        if ( backend && SDL_strcmp( backend, "gl" ) == 0 )
            openGL = true, why = "RC_ANGLE_BACKEND";
        else if ( backend && SDL_strcmp( backend, "metal" ) == 0 )
            openGL = false, why = "RC_ANGLE_BACKEND";
        else if ( sr_HardwareOpenGL() )
            openGL = true, why = "hardware OpenGL";
        else
            openGL = false, why = "no hardware OpenGL";
        sr_angleType = openGL ? sr_angleOpenGL : sr_angleMetal;
        printf( "NATIVE: ANGLE back end %s (%s)\n", openGL ? "OpenGL" : "Metal", why );
        SDL_GL_SetAttribute( SDL_GL_EGL_PLATFORM, 0x3202 ); // EGL_PLATFORM_ANGLE_ANGLE
        SDL_EGL_SetAttributeCallbacks( &sr_AngleAttributes, NULL, NULL, NULL );
    }
#endif
    return 0;
}

// *** video ***

bool sr_SDL3ExclusiveFullscreen = false;
// off while the page may need to show (rScreen.cpp sr_ScreenFullscreenKind)
bool sr_SDL3ExclusiveAllowed = true;

// the display at a place in SDL's list of displays; 0 if there is none
static SDL_DisplayID sr_DisplayAt( int index )
{
    int count = 0;
    SDL_DisplayID * displays = SDL_GetDisplays( &count );
    if ( !displays )
        return 0;
    SDL_DisplayID const display = index >= 0 && index < count ? displays[ index ] : 0;
    SDL_free( displays );
    return display;
}

SDL_DisplayID sr_SDL3FullscreenDisplay( SDL_Window * window, SDL_Rect const * place )
{
    int count = 0;
    SDL_free( SDL_GetDisplays( &count ) );
    int const index = sr_FullscreenDisplayIndex( currentScreensetting.displayIndex, count );
    SDL_DisplayID display = index >= 0 ? sr_DisplayAt( index ) : 0;
    if ( !display && window )
        display = SDL_GetDisplayForWindow( window );
    if ( !display && place )
        display = SDL_GetDisplayForRect( place );
    return display ? display : SDL_GetPrimaryDisplay();
}

// the display mode for w x h on display at ARMAGETRON_REFRESH_RATE (the closest it has); no size (the desktop's resolution)
// is the display's own size
static bool sr_FullscreenMode( SDL_DisplayID display, int w, int h, SDL_DisplayMode & mode )
{
    if ( w <= 0 || h <= 0 )
    {
        SDL_DisplayMode const * desktop = SDL_GetDesktopDisplayMode( display );
        if ( !desktop )
            return false;
        w = desktop->w;
        h = desktop->h;
    }
    float const rate = currentScreensetting.refreshRate > 0 ? float( currentScreensetting.refreshRate ) : 0.0f;
    return SDL_GetClosestFullscreenDisplayMode( display, w, h, rate, false, &mode );
}

// fullscreen with a display mode: NATIVE_FULLSCREEN_EXCLUSIVE, or a refresh rate the display does not run at now. Never
// while the page may need to show
// On macOS fullscreen stays borderless: a display mode leaves ANGLE's layer at the desktop's contents scale, and the
// frame then fills only the bottom-left quarter of the screen (a 2x Retina desktop, a 1x mode). The display keeps its
// own refresh rate.
static bool sr_TakesMode( SDL_DisplayID )
{
    return false;
}

static bool sr_WantsMode( SDL_DisplayID display )
{
    return sr_SDL3ExclusiveAllowed && sr_TakesMode( display );
}

bool sr_SDL3FullscreenTakesMode( SDL_Window * window )
{
    return sr_TakesMode( sr_SDL3FullscreenDisplay( window, NULL ) );
}

void sr_SDL3SetFullscreen( SDL_Window * window, int w, int h )
{
    SDL_DisplayID const display = sr_SDL3FullscreenDisplay( window, NULL );
    // another display: out of fullscreen, to the middle of that display, then fullscreen there
    if ( SDL_GetDisplayForWindow( window ) != display )
    {
        if ( SDL_GetWindowFlags( window ) & SDL_WINDOW_FULLSCREEN )
        {
            SDL_SetWindowFullscreen( window, false );
            SDL_SyncWindow( window );
        }
        SDL_SetWindowPosition( window, SDL_WINDOWPOS_CENTERED_DISPLAY( display ), SDL_WINDOWPOS_CENTERED_DISPLAY( display ) );
        SDL_SyncWindow( window );
    }
    // SDL3's fullscreen is borderless unless the window has a display mode
    SDL_DisplayMode mode;
    bool const withMode = sr_WantsMode( display ) && sr_FullscreenMode( display, w, h, mode );
    if ( !SDL_SetWindowFullscreenMode( window, withMode ? &mode : NULL ) && withMode )
        SDL_SetWindowFullscreenMode( window, NULL );
    SDL_SetWindowFullscreen( window, true );
}

SDL_Window * sr_CreateWindow( char const * title, int x, int y, int w, int h, Uint32 flags )
{
    if ( flags & SDL_WINDOW_FULLSCREEN )
    {
        // x and y: SDL_WINDOWPOS_CENTERED_DISPLAY of the display to fill (rScreen.cpp)
        SDL_DisplayID const display = SDL_WINDOWPOS_ISCENTERED( x ) && ( x & 0xFFFF ) ? SDL_DisplayID( x & 0xFFFF ) : SDL_GetPrimaryDisplay();
        SDL_DisplayMode mode;
        if ( sr_WantsMode( display ) && sr_FullscreenMode( display, w, h, mode ) )
        {
            SDL_Window * exclusive = SDL_CreateWindow( title, w, h, ( flags & ~SDL_WindowFlags( SDL_WINDOW_FULLSCREEN ) ) | SDL_WINDOW_HIDDEN );
            if ( exclusive )
            {
                SDL_SetWindowPosition( exclusive, SDL_WINDOWPOS_CENTERED_DISPLAY( display ), SDL_WINDOWPOS_CENTERED_DISPLAY( display ) );
                SDL_SetWindowFullscreenMode( exclusive, &mode );
                SDL_SetWindowFullscreen( exclusive, true );
                SDL_ShowWindow( exclusive );
                SDL_SyncWindow( exclusive );
                return exclusive;
            }
        }
        x = y = SDL_WINDOWPOS_CENTERED_DISPLAY( display );
    }
#ifdef __APPLE__
    // Retina: the drawable has the display's pixels (Info.plist NSHighResolutionCapable, desktop/mac), unless NATIVE_RETINA
    // asks for points (rScreen.cpp): then SDL gives ANGLE's layer a contents scale of 1 and macOS scales the frame up
    if ( sr_RetinaPixels() )
        flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
#endif
    // a fullscreen window fills the display its place is on
    SDL_PropertiesID const props = SDL_CreateProperties();
    SDL_SetStringProperty( props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, title );
    SDL_SetNumberProperty( props, SDL_PROP_WINDOW_CREATE_X_NUMBER, x );
    SDL_SetNumberProperty( props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, y );
    SDL_SetNumberProperty( props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, w );
    SDL_SetNumberProperty( props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, h );
    SDL_SetNumberProperty( props, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, flags );
    SDL_Window * window = SDL_CreateWindowWithProperties( props );
    SDL_DestroyProperties( props );
    return window;
}

std::vector< rDisplayInfo > sr_Displays()
{
    std::vector< rDisplayInfo > list;
    int count = 0;
    SDL_DisplayID * displays = SDL_GetDisplays( &count );
    if ( !displays )
        return list;
    SDL_DisplayID const primary = SDL_GetPrimaryDisplay();
    SDL_DisplayID const windowDisplay = sr_window ? SDL_GetDisplayForWindow( sr_window ) : 0;
    // fullscreen's size: ARMAGETRON_SCREENMODE, else (the desktop's resolution) each display's own size
    rScreenSize size = currentScreensetting.res;
    size.UpdateSize();
    for ( int i = 0; i < count; ++i )
    {
        rDisplayInfo info;
        info.index = i;
        char const * name = SDL_GetDisplayName( displays[i] );
        info.name = name ? name : "";
        info.main = displays[i] == primary;
        info.window = displays[i] == windowDisplay;
        SDL_DisplayMode const * desktop = SDL_GetDesktopDisplayMode( displays[i] );
        info.rate = desktop ? int( std::lround( desktop->refresh_rate ) ) : 0;
        // the rates of the modes at fullscreen's size, else of all its modes (as 0.4's menu)
        int modeCount = 0;
        SDL_DisplayMode ** modes = SDL_GetFullscreenDisplayModes( displays[i], &modeCount );
        std::vector< rModeRate > rates;
        for ( int m = 0; modes && m < modeCount; ++m )
            rates.push_back( rModeRate{ modes[m]->w, modes[m]->h, modes[m]->refresh_rate } );
        SDL_free( modes );
        int const w = size.width > 0 && size.height > 0 ? size.width : desktop ? desktop->w : 0;
        int const h = size.width > 0 && size.height > 0 ? size.height : desktop ? desktop->h : 0;
        info.rates = sr_ModeRates( rates, w, h );
        list.push_back( info );
    }
    SDL_free( displays );
    return list;
}

int sr_GetNumDisplayModes( int )
{
    int count = 0;
    SDL_DisplayMode ** modes = SDL_GetFullscreenDisplayModes( SDL_GetPrimaryDisplay(), &count );
    if ( !modes )
        return -1;
    SDL_free( modes );
    return count;
}

int sr_GetDisplayMode( int, int modeIndex, SDL_DisplayMode * mode )
{
    int count = 0;
    SDL_DisplayMode ** modes = SDL_GetFullscreenDisplayModes( SDL_GetPrimaryDisplay(), &count );
    if ( !modes )
        return -1;
    int ret = -1;
    if ( modeIndex >= 0 && modeIndex < count )
    {
        *mode = *modes[ modeIndex ];
        ret = 0;
    }
    SDL_free( modes );
    return ret;
}

int sr_GetDesktopDisplayMode( int, SDL_DisplayMode * mode )
{
    SDL_DisplayMode const * desktop = SDL_GetDesktopDisplayMode( SDL_GetPrimaryDisplay() );
    if ( !desktop )
        return -1;
    *mode = *desktop;
    return 0;
}

#endif // SDL3
