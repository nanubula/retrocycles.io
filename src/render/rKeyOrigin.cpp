// See rKeyOrigin.h.

#include "rKeyOrigin.h"
#include "rKeyOriginPairs.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <SDL3/SDL.h>
#include "tConfiguration.h"
#endif

namespace
{
// the keyboard messages of the game's queue, waiting for their key events (the game's thread only)
rKeyOriginPairs sr_pairs;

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
    bool const down = m == WM_KEYDOWN || m == WM_SYSKEYDOWN;
    if ( down || m == WM_KEYUP || m == WM_SYSKEYUP )
    {
        uint8_t origin = 3;
        Source source = { 0, 0 };
        if ( sr_getSource && sr_getSource( &source ) )
            // IMO_HARDWARE 1, IMO_INJECTED 2, IMO_SYSTEM 4, IMO_UNAVAILABLE 0
            origin = source.originId == 1 ? 0 : source.originId == 2 ? 1 : 2;

        // the key as SDL reads it from the message: a message with no scan code (a virtual key) gets the key's own
        unsigned scanCode = ( msg->lParam >> 16 ) & 0x7F;
        bool extended = ( msg->lParam & 0x01000000 ) != 0;
        if ( scanCode == 0 )
        {
            UINT const mapped = MapVirtualKeyW( static_cast< UINT >( msg->wParam ), MAPVK_VK_TO_VSC_EX );
            scanCode = mapped & 0xFF;
            extended = ( mapped >> 8 ) == 0xE0;
        }

        // the message's time on SDL's clock: it came in this long before now (GetTickCount's clock, 15.6 ms steps)
        DWORD const age = GetTickCount() - static_cast< DWORD >( msg->time );
        uint64_t const now = SDL_GetTicksNS();
        uint64_t const ageNs = age < 60000 ? static_cast< uint64_t >( age ) * 1000000 : 0;
        // bit 30 of a press: the key was down before, a repeat of a held key
        sr_pairs.Message( sr_KeyOfMessage( scanCode, extended ), down, origin, now > ageNs ? now - ageNs : 0,
                          down && ( msg->lParam & 0x40000000 ) );
    }
    return sr_clientHook ? sr_clientHook( sr_clientData, msg ) : true;
}

// RAW_KEYBOARD: SDL's raw keyboard (rKeyOrigin.h). The SDL_WINDOWS_RAW_KEYBOARD environment variable, when set, decides instead.
bool sr_rawKeyboard = true;
bool sr_rawKeyboardPage = false;

void sr_RawKeyboardSet( bool wanted )
{
    char const * const env = SDL_getenv( "SDL_WINDOWS_RAW_KEYBOARD" );
    if ( env && *env )
        wanted = !( SDL_strcmp( env, "0" ) == 0 || SDL_strcasecmp( env, "false" ) == 0 );
    // as an override: the page's "off" must hold against an environment variable that says "1"
    SDL_SetHintWithPriority( SDL_HINT_WINDOWS_RAW_KEYBOARD, wanted && !sr_rawKeyboardPage ? "1" : "0", SDL_HINT_OVERRIDE );
}

bool sr_RawKeyboardChange( bool const & wanted )
{
    sr_RawKeyboardSet( wanted );
    return true;
}

tConfItem< bool > sr_rawKeyboardConf( "RAW_KEYBOARD", sr_rawKeyboard, &sr_RawKeyboardChange );
#endif
}

#ifdef _WIN32
void sr_SetWindowsMessageHook( bool ( *hook )( void *, tagMSG * ), void * userdata )
{
    sr_clientHook = hook;
    sr_clientData = userdata;
}

void sr_RawKeyboardForPage( bool page )
{
    sr_rawKeyboardPage = page;
    sr_RawKeyboardSet( sr_rawKeyboard );
}
#endif

void sr_KeyOriginStart()
{
#ifdef _WIN32
    sr_RawKeyboardSet( sr_rawKeyboard );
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

uint8_t sr_KeyOriginOf( uint16_t raw, bool down, uint64_t timestamp, bool mayFollow )
{
#ifdef _WIN32
    // raw input can come a moment before Windows queues the message: the hook sees what is there now
    if ( mayFollow )
        SDL_PumpEvents();
#else
    (void)mayFollow;
#endif
    return sr_pairs.Take( sr_KeyOfEvent( raw ), down, timestamp );
}
