#ifndef ArmageTron_RKEYORIGIN_H
#define ArmageTron_RKEYORIGIN_H

// Where the system says a key event came from (SDL3 builds). On Windows the game asks GetCurrentInputMessageSource while it takes each
// keyboard message from its queue: a keyboard device, a program (SendInput), or the system. No keyboard hook, no raw input, nothing outside
// this game's own window. Other systems give no such mark: every key is "unknown" there.
//
// The numbers are those of gIntegrityInputOrigin (gIntegrityProtocol.h): 0 hardware, 1 injected, 2 other, 3 unknown.

#include <cstdint>

#ifdef _WIN32
struct tagMSG;
//! the one SDL message hook of the game is this file's; the page host's hook goes through here (same signature as SDL_WindowsMessageHook)
void sr_SetWindowsMessageHook( bool ( *hook )( void * userdata, tagMSG * msg ), void * userdata );
#endif

//! sr_SDL3Init: installs the message hook on Windows; nothing elsewhere
void sr_KeyOriginStart();
//! while SDL queues a key event: the origin of the keyboard message whose dispatch made it, kept under the event's timestamp
void sr_KeyOriginQueued( uint64_t timestamp );
//! as the game takes the event: the origin kept for it, or 3 (unknown)
uint8_t sr_KeyOriginOf( uint64_t timestamp );

#endif
