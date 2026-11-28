/* SDL3 behind the client's SDL 1.2 / SDL2 shaped code (--enable-sdl3).

   This directory is on the include path only in --enable-sdl3 builds. Its SDL.h,
   SDL_events.h, SDL_image.h, ... stand in for the SDL2 header names the sources
   include and all lead here. SDL 1.2, SDL2 and the browser build never see it.

   - SDL3's own SDL2 names (SDL_oldnames.h with SDL_ENABLE_OLD_NAMES): SDL_KEYDOWN,
     KMOD_*, SDLK_a, SDL_FreeSurface, AUDIO_S16SYS, ...
   - The game's events keep SDL2's layout (sr_Event and friends below). rSDL3.cpp
     fills them from SDL3 events, in sr_PollEvent and in front of the game's event
     filter, already in the SDL 1.2 keysym numbering of rSDL.h. SDL3 builds take
     the SDL2 branches (SDL_VERSION_ATLEAST(2,0,0)) everywhere else.
   - A few SDL2 calls whose SDL3 versions changed their signature or went away.
*/

#ifndef AA_SDL3COMPAT_H
#define AA_SDL3COMPAT_H

#ifndef SDL_ENABLE_OLD_NAMES
#define SDL_ENABLE_OLD_NAMES
#endif
#include <SDL3/SDL.h>

// *** events ***

#define SDL_RELEASED 0
#define SDL_PRESSED  1

// SDL2's single window event type; SDL3 has one event type per window event, which
// sr_WindowEvent::event carries (SDL_WINDOWEVENT_FOCUS_GAINED is SDL3's
// SDL_EVENT_WINDOW_FOCUS_GAINED through SDL_oldnames.h). 0x200 is SDL2's value and
// unused in SDL3.
#define SDL_WINDOWEVENT 0x200

// SDL2's keysym; unused carries the SDL 1.2 unicode character (rSDL.h)
struct sr_Keysym
{
    SDL_Scancode scancode;
    Sint32 sym;
    Uint16 mod;
    Uint32 unused;
};

// timestamps are SDL3's: nanoseconds on the SDL_GetTicksNS() clock
struct sr_KeyboardEvent
{
    Uint32 type;
    Uint64 timestamp;
    Uint32 windowID;
    Uint8 state;
    Uint8 repeat;
    sr_Keysym keysym;
    Uint8 origin;   // where the system says the key came from (rKeyOrigin.h): 0 hardware, 1 injected, 2 other, 3 unknown
};

struct sr_MouseMotionEvent
{
    Uint32 type;
    Uint64 timestamp;
    Uint32 windowID;
    Uint32 state;
    Sint32 x, y, xrel, yrel;
};

struct sr_MouseButtonEvent
{
    Uint32 type;
    Uint64 timestamp;
    Uint32 windowID;
    Uint8 button, state, clicks;
    Sint32 x, y;
};

struct sr_WindowEvent
{
    Uint32 type;    // SDL_WINDOWEVENT
    Uint64 timestamp;
    Uint32 windowID;
    Uint32 event;   // the SDL3 event type, SDL_EVENT_WINDOW_*
};

// text outside Latin-1 that the player typed (SDL_EVENT_TEXT_INPUT): rSDL.h's sr_TextOf gives it
struct sr_TextEvent
{
    Uint32 type;
    Uint64 timestamp;
    Uint32 windowID;
    Uint32 slot;    // where rSDL3.cpp keeps the text
};

union sr_Event
{
    Uint32 type;
    sr_KeyboardEvent key;
    sr_TextEvent text;
    sr_MouseMotionEvent motion;
    sr_MouseButtonEvent button;
    sr_WindowEvent window;
    Uint8 padding[64];
};

//! SDL_PollEvent with the event translated; quit, window, key and mouse events, and typed text while a text line is
//! open (rSDL.h sr_TextInput)
int sr_PollEvent( sr_Event * event );

//! SDL2's SDL_SetEventFilter: the filter sees translated events and returns 0 to drop them
void sr_SetEventFilter( int ( *filter )( void * userdata, sr_Event * event ), void * userdata );
//! sees each SDL3 event (an SDL_Event of SDL3, untranslated) as SDL queues it, while a filter is set (the game sets
//! one at its start); true takes it away from the game
extern bool ( *sr_SDL3EventTap )( void const * event );

//! while true, key, text and mouse events never reach the game: the page over the window has them. Windows needs none of this
//! (the webview has the focus there); on macOS SDL sees every event of the window (gPageHostMac.mm)
extern bool sr_SDL3InputToPage;

#define SDL_Event sr_Event
#define SDL_Keysym sr_Keysym
#define SDL_KeyboardEvent sr_KeyboardEvent
#define SDL_MouseMotionEvent sr_MouseMotionEvent
#define SDL_MouseButtonEvent sr_MouseButtonEvent
#define SDL_PollEvent sr_PollEvent
#define SDL_SetEventFilter sr_SetEventFilter

// *** init ***

//! SDL_Init with SDL2's return value (0 or -1); sets the hints the client needs first
int sr_SDL3Init( SDL_InitFlags flags );
#define SDL_Init( flags ) sr_SDL3Init( flags )
#define SDL_InitSubSystem( flags ) ( SDL_InitSubSystem( flags ) ? 0 : -1 )

// *** video ***

// SDL3's fullscreen window is the desktop size unless a display mode is set; the
// client never sets one, so both fullscreen flags are the same here
#define SDL_WINDOW_FULLSCREEN_DESKTOP SDL_WINDOW_FULLSCREEN

//! SDL2's SDL_CreateWindow with a position; a fullscreen window fills the display of SDL_WINDOWPOS_CENTERED_DISPLAY( x )
SDL_Window * sr_CreateWindow( char const * title, int x, int y, int w, int h, Uint32 flags );
//! fullscreen for a window that is already open, on the display sr_SDL3FullscreenDisplay gives: borderless, or the display
//! mode for w x h with NATIVE_FULLSCREEN_EXCLUSIVE or a refresh rate (ARMAGETRON_REFRESH_RATE) the display does not run at
void sr_SDL3SetFullscreen( SDL_Window * window, int w, int h );
//! the display fullscreen takes: the one ARMAGETRON_DISPLAY_INDEX names while it exists, else the window's display, else the
//! display with most of place (a window yet to open), else the main display
SDL_DisplayID sr_SDL3FullscreenDisplay( SDL_Window * window, SDL_Rect const * place );
//! fullscreen takes a display mode when the page allows it: NATIVE_FULLSCREEN_EXCLUSIVE, or a refresh rate that the
//! window's fullscreen display does not run at now
bool sr_SDL3FullscreenTakesMode( SDL_Window * window );
#define SDL_CreateWindow( title, x, y, w, h, flags ) sr_CreateWindow( title, x, y, w, h, flags )

//! SDL2's display mode queries (0 on success) on the primary display; index is ignored
int sr_GetNumDisplayModes( int displayIndex );
int sr_GetDisplayMode( int displayIndex, int modeIndex, SDL_DisplayMode * mode );
int sr_GetDesktopDisplayMode( int displayIndex, SDL_DisplayMode * mode );
#define SDL_GetNumDisplayModes( index ) sr_GetNumDisplayModes( index )
#define SDL_GetDisplayMode( index, modeIndex, mode ) sr_GetDisplayMode( index, modeIndex, mode )
#define SDL_GetDesktopDisplayMode( index, mode ) sr_GetDesktopDisplayMode( index, mode )

#define SDL_GL_GetDrawableSize SDL_GetWindowSizeInPixels
#define SDL_ShowCursor( show ) ( ( show ) ? SDL_ShowCursor() : SDL_HideCursor() )

//! SDL2's SDL_GL_GetProcAddress returned a data pointer
inline void * sr_GL_GetProcAddress( char const * name )
{
    return reinterpret_cast< void * >( SDL_GL_GetProcAddress( name ) );
}
#define SDL_GL_GetProcAddress sr_GL_GetProcAddress

// *** surfaces ***

#define SDL_SWSURFACE 0

inline SDL_Surface * sr_CreateRGBSurface( int w, int h, int depth, Uint32 r, Uint32 g, Uint32 b, Uint32 a )
{
    return SDL_CreateSurface( w, h, SDL_GetPixelFormatForMasks( depth, r, g, b, a ) );
}
#define SDL_CreateRGBSurface( flags, w, h, depth, r, g, b, a ) sr_CreateRGBSurface( w, h, depth, r, g, b, a )

// SDL3 surfaces carry a pixel format enum where SDL2 had a pointer; that enum is
// what SDL3's SDL_ConvertSurface takes
#define SDL_ConvertSurface( surface, format, flags ) SDL_ConvertSurface( surface, format )

//! the per pixel layout SDL2 kept in surface->format
inline SDL_PixelFormatDetails const * sr_SurfaceFormat( SDL_Surface const * surface )
{
    return SDL_GetPixelFormatDetails( surface->format );
}

// *** threads ***

#define SDL_mutexP( m ) SDL_LockMutex( m )
#define SDL_mutexV( m ) SDL_UnlockMutex( m )

#endif
