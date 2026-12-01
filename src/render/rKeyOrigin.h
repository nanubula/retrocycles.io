#ifndef ArmageTron_RKEYORIGIN_H
#define ArmageTron_RKEYORIGIN_H

// Where the system says a key event came from (SDL3 builds). On Windows the game asks GetCurrentInputMessageSource while it takes each
// keyboard message from its queue: a keyboard device, a program (SendInput), or the system. No keyboard hook, nothing outside this
// game's own window. Other systems give no such mark: every key is "unknown" there.
//
// Windows also reads the keyboard with SDL's raw keyboard (SDL_HINT_WINDOWS_RAW_KEYBOARD, setting RAW_KEYBOARD): the key events
// then come from raw input on SDL's own thread, stamped as they come in, not at the 15.6 ms steps of the messages' clock. Raw input
// is registered for the foreground only (no RIDEV_INPUTSINK) and the messages still come. The origin stays the messages': each
// message waits in rKeyOriginPairs, and the game pairs each key event with the oldest waiting message of the same key and
// direction as it takes the event (sr_PollEvent, the game's thread).
//
// The numbers are those of gIntegrityInputOrigin (gIntegrityProtocol.h): 0 hardware, 1 injected, 2 other, 3 unknown.

#include <cstdint>

#ifdef _WIN32
struct tagMSG;
//! the one SDL message hook of the game is this file's; the page host's hook goes through here (same signature as SDL_WindowsMessageHook)
void sr_SetWindowsMessageHook( bool ( *hook )( void * userdata, tagMSG * msg ), void * userdata );
//! the page host (gPageHostWin32.cpp): raw keyboard off while the page has the keys. SDL's keyboard focus stays with the window
//! then (the window stays in the foreground), so raw input would give the game the keys typed into the page.
void sr_RawKeyboardForPage( bool page );
#endif

//! sr_SDL3Init, before the video starts: installs the message hook and sets SDL's raw keyboard hint on Windows; nothing elsewhere
void sr_KeyOriginStart();
//! as the game takes a key event (not a repeat): the origin of its message, from the event's raw code, direction and timestamp;
//! 3 (unknown) if none. mayFollow: the event did not come from a message (raw input), so its message may still be in the queue: one pump more.
uint8_t sr_KeyOriginOf( uint16_t raw, bool down, uint64_t timestamp, bool mayFollow );

#endif
