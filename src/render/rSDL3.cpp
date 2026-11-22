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

#include <string.h>

#ifdef __APPLE__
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
// so chat and menu fields work on non-US keyboards (no dead keys: SDL3's text input would have them).
// The game's fields take Latin-1, so a character above it stays out, as it did with SDL 1.2.
static Uint16 sr_TypedCharacter( SDL_Scancode scancode, SDL_Keymod mod, int sym )
{
    Uint16 const usLayout = sr_UnicodeFromKeysym( sym, mod );
    if ( usLayout < 32 && usLayout != 0 )
        return usLayout; // control keys
    if ( usLayout == 127 )
        return usLayout;
    if ( sym >= 256 && sym <= 265 )
        return ( mod & SDL_KMOD_NUM ) ? static_cast< Uint16 >( '0' + sym - 256 ) : 0;

    Uint32 const typed = SDL_GetKeyFromScancode( scancode, mod, false );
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
        // (SDL_HINT_KEYCODE_OPTIONS applies, see sr_SDL3Init)
        SDL_Scancode const scancode = in.key.scancode;
        Uint32 const keycode = SDL_GetKeyFromScancode( scancode, SDL_KMOD_NONE, true );
        int sym = 0;
        if ( keycode & SDLK_SCANCODE_MASK )
            sym = sr_KeysymFromScancode( scancode );
        else if ( keycode < 256 )
            sym = static_cast< int >( keycode );  // ASCII and Latin-1 exist in SDL 1.2, nothing above
        if ( sym == 0 && scancode != SDL_SCANCODE_UNKNOWN )
            sym = sr_KeysymFromScancode( scancode );

        sr_KeyboardEvent & key = out.key;
        key.type = in.type;
        key.timestamp = in.key.timestamp;
        key.windowID = in.key.windowID;
        key.state = in.key.down ? SDL_PRESSED : SDL_RELEASED;
        key.keysym.scancode = scancode;
        key.keysym.sym = sym;
        key.keysym.mod = in.key.mod;
        key.origin = sr_KeyOriginOf( in.key.timestamp );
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

        // text input (the characters come from the key events), and everything
        // the SDL2 client never looked at
        return false;
    }
}

// SDL3 events are translated where they leave SDL, in sr_FromSDL3
bool sr_TranslateEvent( sr_Event & )
{
    return true;
}

int sr_PollEvent( sr_Event * event )
{
    if ( !event )
        return SDL_PollEvent( NULL );

    // the release of the last wheel "button"
    static sr_Event wheelRelease;
    static bool wheelReleasePending = false;
    if ( wheelReleasePending )
    {
        wheelReleasePending = false;
        *event = wheelRelease;
        return 1;
    }

    SDL_Event in;
    while ( SDL_PollEvent( &in ) )
        if ( sr_FromSDL3( in, *event ) )
        {
            if ( in.type == SDL_EVENT_MOUSE_WHEEL )
            {
                wheelRelease = *event;
                wheelRelease.button.type = SDL_EVENT_MOUSE_BUTTON_UP;
                wheelRelease.button.state = SDL_RELEASED;
                wheelReleasePending = true;
            }
            return 1;
        }

    return 0;
}

// takes an event as SDL queues it, before the game sees it: the page's keys and mouse on Linux (gPageHostLinux.cpp)
bool ( *sr_SDL3EventTap )( void const * event ) = NULL;
static int ( *sr_eventFilter )( void *, sr_Event * ) = NULL;
static void * sr_eventFilterData = NULL;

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
    // while the keyboard message that made it is still being dispatched: its origin (rKeyOrigin.h)
    if ( event->type == SDL_EVENT_KEY_DOWN || event->type == SDL_EVENT_KEY_UP )
        sr_KeyOriginQueued( event->key.timestamp );
    // before anything is dropped here: the page wants key repeats too (Linux helper)
    if ( sr_SDL3EventTap && sr_SDL3EventTap( event ) )
        return false;
    // macOS: the webview is the first responder and takes the input itself
    if ( sr_SDL3InputToPage && sr_IsInputEvent( event->type ) )
        return false;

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
// the attributes of eglGetPlatformDisplay; SDL frees the list
static SDL_EGLAttrib * SDLCALL sr_AngleMetal( void * )
{
    SDL_EGLAttrib * const attributes = static_cast< SDL_EGLAttrib * >( SDL_malloc( 3 * sizeof( SDL_EGLAttrib ) ) );
    if ( !attributes )
        return NULL;
    attributes[0] = 0x3203; // EGL_PLATFORM_ANGLE_TYPE_ANGLE
    attributes[1] = 0x3489; // EGL_PLATFORM_ANGLE_TYPE_METAL_ANGLE
    attributes[2] = 0x3038; // EGL_NONE
    return attributes;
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
    // Windows: the game's own message hook, which reads where each key message came from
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
#ifdef __APPLE__
    // ANGLE's default display on macOS is its OpenGL back end, on Apple's deprecated OpenGL (a virtual Mac gets the software
    // renderer there). The Metal back end, as Chrome asks for it. RC_ANGLE_BACKEND=gl keeps the default, for comparison.
    char const * const backend = SDL_getenv( "RC_ANGLE_BACKEND" );
    if ( !backend || SDL_strcmp( backend, "gl" ) != 0 )
    {
        SDL_GL_SetAttribute( SDL_GL_EGL_PLATFORM, 0x3202 ); // EGL_PLATFORM_ANGLE_ANGLE
        SDL_EGL_SetAttributeCallbacks( &sr_AngleMetal, NULL, NULL, NULL );
    }
#endif
    return 0;
}

// *** video ***

bool sr_SDL3ExclusiveFullscreen = false;
// off while the page may need to show (rScreen.cpp sr_ScreenFullscreenKind)
bool sr_SDL3ExclusiveAllowed = true;

// the display mode for w x h; no size (the desktop's resolution) is the desktop's own mode
static bool sr_ExclusiveMode( int w, int h, SDL_DisplayMode & mode )
{
    SDL_DisplayID const display = SDL_GetPrimaryDisplay();
    if ( w <= 0 || h <= 0 )
    {
        SDL_DisplayMode const * desktop = SDL_GetDesktopDisplayMode( display );
        if ( !desktop )
            return false;
        w = desktop->w;
        h = desktop->h;
    }
    return SDL_GetClosestFullscreenDisplayMode( display, w, h, 0.0f, false, &mode );
}

void sr_SDL3SetFullscreen( SDL_Window * window, int w, int h )
{
    // SDL3's fullscreen is borderless unless the window has a display mode
    SDL_DisplayMode mode;
    SDL_SetWindowFullscreenMode( window, sr_SDL3ExclusiveFullscreen && sr_SDL3ExclusiveAllowed && sr_ExclusiveMode( w, h, mode ) ? &mode : NULL );
    SDL_SetWindowFullscreen( window, true );
}

SDL_Window * sr_CreateWindow( char const * title, int x, int y, int w, int h, Uint32 flags )
{
    if ( ( flags & SDL_WINDOW_FULLSCREEN ) && sr_SDL3ExclusiveFullscreen && sr_SDL3ExclusiveAllowed )
    {
        SDL_DisplayMode mode;
        if ( sr_ExclusiveMode( w, h, mode ) )
        {
            SDL_Window * exclusive = SDL_CreateWindow( title, w, h, ( flags & ~SDL_WindowFlags( SDL_WINDOW_FULLSCREEN ) ) | SDL_WINDOW_HIDDEN );
            if ( exclusive )
            {
                SDL_SetWindowFullscreenMode( exclusive, &mode );
                SDL_SetWindowFullscreen( exclusive, true );
                SDL_ShowWindow( exclusive );
                SDL_SyncWindow( exclusive );
                return exclusive;
            }
        }
    }
#ifdef __APPLE__
    // Retina: the drawable has the display's pixels (Info.plist NSHighResolutionCapable, desktop/mac)
    flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
#endif
    SDL_Window * window = SDL_CreateWindow( title, w, h, flags );
    if ( window && !( flags & SDL_WINDOW_FULLSCREEN ) )
        SDL_SetWindowPosition( window, x, y );
    return window;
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
