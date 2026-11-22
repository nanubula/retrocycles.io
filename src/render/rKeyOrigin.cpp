// See rKeyOrigin.h.

#include "rKeyOrigin.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <SDL3/SDL.h>
#endif

namespace
{
uint8_t const sr_unknown = 3;

// the last few key events as SDL queued them: a game takes them a frame later at most
struct Kept
{
    uint64_t timestamp;
    uint8_t origin;
};
Kept sr_kept[ 64 ] = {};
unsigned sr_next = 0;

// the origin of the message that the queue gave last, while its dispatch runs; reset by the next message of any kind
uint8_t sr_current = sr_unknown;
bool sr_currentIsKey = false;

#ifdef _WIN32
// INPUT_MESSAGE_SOURCE of winuser.h (Windows 8 and newer), looked up at run time
struct Source
{
    int deviceType;
    int originId;
};
typedef BOOL( WINAPI * GetSource )( Source * );
GetSource sr_getSource = nullptr;

bool ( *sr_clientHook )( void *, tagMSG * ) = nullptr;
void * sr_clientData = nullptr;

bool SDLCALL sr_Hook( void *, MSG * msg )
{
    UINT const m = msg->message;
    sr_currentIsKey = m == WM_KEYDOWN || m == WM_KEYUP || m == WM_SYSKEYDOWN || m == WM_SYSKEYUP;
    sr_current = sr_unknown;
    if ( sr_currentIsKey && sr_getSource )
    {
        Source source = { 0, 0 };
        if ( sr_getSource( &source ) )
            // IMO_HARDWARE 1, IMO_INJECTED 2, IMO_SYSTEM 4, IMO_UNAVAILABLE 0
            sr_current = source.originId == 1 ? 0 : source.originId == 2 ? 1 : 2;
    }
    return sr_clientHook ? sr_clientHook( sr_clientData, msg ) : true;
}
#endif
}

#ifdef _WIN32
void sr_SetWindowsMessageHook( bool ( *hook )( void *, tagMSG * ), void * userdata )
{
    sr_clientHook = hook;
    sr_clientData = userdata;
}
#endif

void sr_KeyOriginStart()
{
#ifdef _WIN32
    static bool started = false;
    if ( started )
        return;
    started = true;
    HMODULE const user32 = GetModuleHandleW( L"user32.dll" );
    if ( user32 )
        sr_getSource = reinterpret_cast< GetSource >( reinterpret_cast< void * >( GetProcAddress( user32, "GetCurrentInputMessageSource" ) ) );
    SDL_SetWindowsMessageHook( &sr_Hook, nullptr );
#endif
}

void sr_KeyOriginQueued( uint64_t timestamp )
{
    Kept & kept = sr_kept[ sr_next++ % ( sizeof( sr_kept ) / sizeof( sr_kept[ 0 ] ) ) ];
    kept.timestamp = timestamp;
    // a key event with no keyboard message behind it (SDL's own, as at a focus change) is unknown
    kept.origin = sr_currentIsKey ? sr_current : sr_unknown;
}

uint8_t sr_KeyOriginOf( uint64_t timestamp )
{
    for ( Kept const & kept : sr_kept )
        if ( kept.timestamp == timestamp && timestamp != 0 )
            return kept.origin;
    return sr_unknown;
}
