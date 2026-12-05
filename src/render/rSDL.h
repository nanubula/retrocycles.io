#ifndef AT_SDL_H
#define AT_SDL_H

#include "config.h"

#ifndef DEDICATED
#include <SDL.h>
#include <SDL_version.h>

#if SDL_VERSION_ATLEAST(2,0,0)
/* SDL2 compatibility layer (--enable-sdl2 / the Emscripten build).

   The client keeps the SDL 1.2 shape: key events are translated in
   sr_TranslateEvent to the SDL 1.2 keysym numbering so keymap[] indices,
   config files (KEYBOARD 273 ...) and recordings stay compatible. The SDLK_*
   names the code compares against are redefined to those numbers below. */

#define SDL_OPENGL SDL_WINDOW_OPENGL

typedef SDL_Keysym SDL_keysym;
typedef SDL_Keycode SDLKey;
typedef Uint16 SDLMod;      // SDL_Keysym::mod is a plain Uint16 in SDL2

// SDL 1.2 keysym range, plus the mouse pseudo keys uInput.h adds on top
#define SDLK_LAST 323

#if SDL_VERSION_ATLEAST(3,0,0)
// SDL3's keycodes are macros (SDL2's were enum values); --enable-sdl3, see render/sdl3/sdl3compat.h
#undef SDLK_UNKNOWN
#undef SDLK_BACKSPACE
#undef SDLK_RETURN
#undef SDLK_ESCAPE
#undef SDLK_SPACE
#undef SDLK_DELETE
#undef SDLK_KP_ENTER
#undef SDLK_UP
#undef SDLK_DOWN
#undef SDLK_RIGHT
#undef SDLK_LEFT
#undef SDLK_HOME
#undef SDLK_END
#undef SDLK_NUMLOCK
#undef SDLK_COMPOSE
#endif

// SDL 1.2 values of the keysyms the code names explicitly
#define SDLK_UNKNOWN 0
#define SDLK_BACKSPACE 8
#define SDLK_RETURN 13
#define SDLK_ESCAPE 27
#define SDLK_SPACE 32
#define SDLK_DELETE 127
#define SDLK_KP_ENTER 271
#define SDLK_UP 273
#define SDLK_DOWN 274
#define SDLK_RIGHT 275
#define SDLK_LEFT 276
#define SDLK_HOME 278
#define SDLK_END 279
#define SDLK_NUMLOCK 300
#define SDLK_COMPOSE 314

#define KMOD_META KMOD_GUI

// SDL 1.2 application state, see sr_GetAppState
#define SDL_APPMOUSEFOCUS 0x01
#define SDL_APPINPUTFOCUS 0x02
#define SDL_APPACTIVE     0x04
#define SDL_GetAppState sr_GetAppState
Uint8 sr_GetAppState();

//! the unicode character an SDL 1.2 keysym carried; stored in the unused
//! word of the SDL2 keysym by sr_TranslateEvent
inline Uint16 sr_KeysymUnicode( SDL_Keysym const & k ){ return static_cast< Uint16 >( k.unused ); }
inline void sr_SetKeysymUnicode( SDL_Keysym & k, Uint16 unicode ){ k.unused = unicode; }

//! rewrites an SDL2 event in place to SDL 1.2 conventions; false if it should be dropped
bool sr_TranslateEvent( SDL_Event & event );

//! the SDL2 keycode behind an SDL 1.2 keysym number, for SDL_GetKeyName
SDL_Keycode sr_KeycodeFromKeysym( int sym );

//! SDL 1.2 keysym number of a key without an ASCII keycode, from its scancode; 0 if unknown
int sr_KeysymFromScancode( SDL_Scancode scancode );

//! the physical key (SDL scancode = USB HID usage) that gives this SDL 1.2 keysym with the keyboard layout of now, as the
//! key events translate it; -1 if none
int sr_ScancodeFromKeysym( int sym );

//! the character SDL 1.2 would have reported for a US layout key press
Uint16 sr_UnicodeFromKeysym( int sym, Uint16 mod );

struct SDL_Window;
extern SDL_Window * sr_window;
//! flags the next window is made with besides the game's own (the clip viewer's: hidden, borderless, no taskbar button)
extern unsigned long long sr_windowExtraFlags;

#else // SDL 1.2

inline Uint16 sr_KeysymUnicode( SDL_keysym const & k ){ return k.unicode; }
inline void sr_SetKeysymUnicode( SDL_keysym & k, Uint16 unicode ){ k.unicode = unicode; }

#endif // SDL_VERSION_ATLEAST(2,0,0)

#if SDL_VERSION_ATLEAST(3,0,0)
//! the system's typed text (an input method, accented letters made with dead keys, an on-screen keyboard) while a
//! text line is open, never during play (rSDL3.cpp): a Latin-1 character comes as its key press's character (or a
//! key press of its own, with no key), text outside Latin-1 as an SDL_EVENT_TEXT_INPUT event (sr_TextOf)
void sr_TextInput( bool on );
bool sr_TextInputOn();
//! the same typed text while the keys are the page's (gBrowserDesktop.cpp): the keys the window gets before the
//! page has the focus go on as the characters they typed (gDesktopTakeKey)
void sr_TextInputForPage( bool on );
//! the system's text input is on in the window now (for the line or the page)
bool sr_TextInputNow();
//! the UTF-8 text of an SDL_EVENT_TEXT_INPUT event that sr_PollEvent gave; "" for another event
char const * sr_TextOf( SDL_Event const & event );
//! the character a key types with the player's layout and these modifiers (SDL's keymap; a test sets its own layout)
extern Uint32 ( *sr_layoutKey )( SDL_Scancode scancode, SDL_Keymod mod );
//! the keycode of a key in key events, without modifiers, with the player's layout (SDL's keymap with
//! SDL_HINT_KEYCODE_OPTIONS, see sr_SDL3Init; a test sets its own layout)
extern Uint32 ( *sr_eventKey )( SDL_Scancode scancode );
//! the SDL 1.2 keysym a key's events carry with the player's layout: the key's character up to Latin-1, else the US
//! layout's number of the key (sr_KeysymFromScancode); 0 if none
int sr_KeysymOfScancode( SDL_Scancode scancode );
//! the keys whose character depends on the layout, by the page's name (KeyboardEvent.code; SDL scancodes are the same
//! USB HID positions): their scancode, SDL_SCANCODE_UNKNOWN for any other name
SDL_Scancode sr_ScancodeOfLayoutCode( char const * code );
//! the index'th of those names, NULL past the last
char const * sr_LayoutCode( int index );
//! how many times the player's layout changed since the start (SDL_EVENT_KEYMAP_CHANGED)
unsigned sr_KeymapChanges();
//! Right Alt, and Ctrl with Alt, are AltGr: the key's character is the layout's at SDL_KMOD_MODE (Windows, where SDL
//! never reports SDL_KMOD_MODE)
extern bool sr_altGrIsRightAlt;
#else
inline void sr_TextInput( bool ) {}
inline bool sr_TextInputOn() { return false; }
inline void sr_TextInputForPage( bool ) {}
inline bool sr_TextInputNow() { return false; }
#endif

#else // DEDICATED
// no SDL at all; the SDL2 branches guarded with this stay off
#define SDL_VERSION_ATLEAST(a,b,c) 0
#define SDLK_LAST 1024
typedef int SDL_keysym;
typedef int SDL_Event;
typedef unsigned char Uint8;
typedef unsigned int Uint32;
typedef int SDL_AudioSpec;
inline void sr_TextInput( bool ) {}
inline bool sr_TextInputOn() { return false; }
inline void sr_TextInputForPage( bool ) {}
inline bool sr_TextInputNow() { return false; }
#endif

#endif
