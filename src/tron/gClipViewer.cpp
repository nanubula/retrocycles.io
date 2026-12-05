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

/* Clips in a game (gClipViewer.h). The game's side starts the viewer (this exe with the game's own arguments and
   --clip-viewer <its message window>, below normal priority), shows and hides it, and hides it when the round ends
   (auto close). The viewer's side places its window over the game's (gClipViewerPlace) with a dim, click-through window over
   the rest of the game, takes the foreground, and gives it back. A click on the game, Esc or BACK TO GAME in the page,
   or the round's end hide it; it stays loaded for the next time. */

#include "gClipViewer.h"
#include "gClipViewerCore.h"
#include "gBrowser.h"

#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )

#include "gGame.h"
#include "gRecordLocal.h"
#include "ePlayer.h"
#include "eTimer.h"
#include "eNetGameObject.h"
#include "rScreen.h"
#include "rSDL.h"
#include "tCommandLine.h"
#include "tConfiguration.h"
#include "tConsole.h"
#include "tSysTime.h"
#include "uMenu.h"

#include <deque>
#include <string>

#ifdef WIN32
#ifndef WINVER
#define WINVER 0x0A00
#endif
#include <windows.h>
#include <SDL3/SDL.h>
#endif

namespace
{
bool s_viewer = false;
#ifdef WIN32
unsigned long long s_hostArg = 0;
#endif
std::string s_testSessionStore;
// the player's choice: the viewer closes by itself when the round ends (a setting only where there is a viewer: the
// page's Settings row says "not in this build" elsewhere)
bool s_autoClose = true;
#ifdef WIN32
tConfItem< bool > s_autoCloseConf( "CLIP_VIEWER_AUTO_CLOSE", s_autoClose );
#endif

class gClipViewerCommandLine : public tCommandLineAnalyzer
{
    bool DoAnalyze( tCommandLineParser & parser, int pass ) override
    {
        if ( pass > 0 )
            return false;
        tString value;
#ifdef AA_DESKTOP_TEST_BUILD
        // the game's own test entry: the viewer never reads the player's saved sign-in in a test
        if ( parser.GetOption( value, "--clip-viewer-session" ) )
        {
            s_testSessionStore = std::string( static_cast< char const * >( value ) );
            return true;
        }
#endif
        if ( !parser.GetOption( value, "--clip-viewer" ) )
            return false;
#ifdef WIN32
        s_hostArg = gClipViewerParseHost( std::string( static_cast< char const * >( value ) ) );
        s_viewer = s_hostArg != 0;
#else
        // no viewer here: the option is taken and does nothing
        (void)value;
#endif
        return true;
    }

    void DoHelp( std::ostream & s ) override
    {
        s << "--clip-viewer <window>       : the clip viewer of a running game (the game starts it itself)\n";
    }
};
gClipViewerCommandLine s_commandLine;

void ( *s_post )( char const *, std::string const & ) = nullptr;

#ifdef WIN32
void ToPage( std::string const & json )
{
    if ( s_post )
        s_post( "_viewer", json );
}

UINT Message()
{
    static UINT const id = RegisterWindowMessageW( L"RetrocyclesClipViewer.1" );
    return id;
}

struct Incoming
{
    WPARAM w;
    LPARAM l;
};
std::deque< Incoming > s_in;
HWND s_own = nullptr;  // this side's message window
HWND s_peer = nullptr; // the other side's

LRESULT CALLBACK MessageProc( HWND window, UINT m, WPARAM w, LPARAM l )
{
    // the messages come through SDL's pump on this thread; the frame acts on them
    if ( m != 0 && m == Message() )
    {
        if ( s_in.size() < 64 )
            s_in.push_back( { w, l } );
        return 0;
    }
    return DefWindowProcW( window, m, w, l );
}

bool MakeMessageWindow( wchar_t const * name )
{
    if ( s_own )
        return true;
    WNDCLASSW type;
    ZeroMemory( &type, sizeof( type ) );
    type.lpfnWndProc = &MessageProc;
    type.hInstance = GetModuleHandleW( nullptr );
    type.lpszClassName = name;
    RegisterClassW( &type );
    s_own = CreateWindowExW( 0, name, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, type.hInstance, nullptr );
    return s_own != nullptr;
}

void Post( gClipMessage what, LPARAM value )
{
    if ( s_peer && Message() )
        PostMessageW( s_peer, Message(), WPARAM( what ), value );
}

HWND GameWindow()
{
    return sr_window ? static_cast< HWND >( SDL_GetPointerProperty( SDL_GetWindowProperties( sr_window ), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr ) ) : nullptr;
}

void Log( std::string const & line )
{
    gBrowserLog( ( s_viewer ? "clip viewer: " : "clips: " ) + line );
}

// ---- the game's side

enum HostState
{
    Host_None,
    Host_Starting, // started, its page not ready yet
    Host_Ready     // loaded: hidden or shown
};
HostState s_state = Host_None;
PROCESS_INFORMATION s_process = { nullptr, nullptr, 0, 0 };
double s_startedAt = -1;
bool s_wantShow = false; // CLIPS was chosen: show it once it is ready
bool s_shown = false;    // over the game, or a SHOW on its way
bool s_hiding = false;   // the round's end asked it to go
gClipRoundWatch s_round; // the round's end while it shows

void CloseProcessHandles()
{
    if ( s_process.hThread )
        CloseHandle( s_process.hThread );
    if ( s_process.hProcess )
        CloseHandle( s_process.hProcess );
    s_process = { nullptr, nullptr, 0, 0 };
}

void HostReset()
{
    CloseProcessHandles();
    s_state = Host_None;
    s_peer = nullptr;
    s_shown = s_hiding = s_wantShow = false;
    s_in.clear();
}

void Failed( char const * why )
{
    Log( why );
    if ( s_wantShow || s_shown )
        con << tOutput( "$clip_viewer_failed" );
    HostReset();
}

// the game's own command line after its program name: the same folders and test settings for the viewer
std::wstring OwnArguments()
{
    wchar_t const * line = GetCommandLineW();
    if ( !line )
        return std::wstring();
    wchar_t const * p = line;
    if ( *p == L'"' )
    {
        ++p;
        while ( *p && *p != L'"' )
            ++p;
        if ( *p )
            ++p;
    }
    else
        while ( *p && *p != L' ' && *p != L'\t' )
            ++p;
    return std::wstring( p );
}

bool Start()
{
    if ( !MakeMessageWindow( L"RetrocyclesClipHost" ) )
        return Failed( "no message window" ), false;
    wchar_t exe[ MAX_PATH * 2 ];
    DWORD const n = GetModuleFileNameW( nullptr, exe, MAX_PATH * 2 );
    if ( n == 0 || n >= MAX_PATH * 2 )
        return Failed( "no program path" ), false;
    std::wstring line = L"\"" + std::wstring( exe ) + L"\"" + OwnArguments() + L" --clip-viewer " +
                        std::to_wstring( static_cast< unsigned long long >( reinterpret_cast< uintptr_t >( s_own ) ) );
#ifdef AA_DESKTOP_TEST_BUILD
    // DESKTOP_SESSION_STORE is in no file: without it the viewer would read the default entry, the player's own
    {
        std::string const store = gDesktopSessionStore();
        if ( store.find( '"' ) == std::string::npos )
        {
            int const n = MultiByteToWideChar( CP_UTF8, 0, store.c_str(), -1, nullptr, 0 );
            std::wstring wide( n > 0 ? n - 1 : 0, L'\0' );
            if ( n > 1 )
                MultiByteToWideChar( CP_UTF8, 0, store.c_str(), -1, &wide[0], n );
            line += L" --clip-viewer-session \"" + wide + L"\"";
        }
    }
#endif

    // only the game's own output goes along (a test's log), never its sockets or other handles
    STARTUPINFOEXW start;
    ZeroMemory( &start, sizeof( start ) );
    start.StartupInfo.cb = sizeof( start );
    HANDLE handles[2];
    int count = 0;
    for ( DWORD which : { STD_OUTPUT_HANDLE, STD_ERROR_HANDLE } )
    {
        HANDLE const h = GetStdHandle( which );
        DWORD const type = h && h != INVALID_HANDLE_VALUE ? GetFileType( h ) : FILE_TYPE_UNKNOWN;
        if ( ( type == FILE_TYPE_DISK || type == FILE_TYPE_PIPE ) && SetHandleInformation( h, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT ) )
        {
            bool same = false;
            for ( int i = 0; i < count; ++i )
                same = same || handles[i] == h;
            if ( !same )
                handles[ count++ ] = h;
        }
    }
    LPPROC_THREAD_ATTRIBUTE_LIST attributes = nullptr;
    std::string list;
    if ( count > 0 )
    {
        SIZE_T size = 0;
        InitializeProcThreadAttributeList( nullptr, 1, 0, &size );
        list.resize( size );
        attributes = reinterpret_cast< LPPROC_THREAD_ATTRIBUTE_LIST >( &list[0] );
        if ( !InitializeProcThreadAttributeList( attributes, 1, 0, &size ) ||
             !UpdateProcThreadAttribute( attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles, count * sizeof( HANDLE ), nullptr, nullptr ) )
        {
            if ( attributes )
                DeleteProcThreadAttributeList( attributes );
            attributes = nullptr;
            count = 0;
        }
        else
        {
            start.lpAttributeList = attributes;
            start.StartupInfo.dwFlags |= STARTF_USESTDHANDLES;
            start.StartupInfo.hStdOutput = GetStdHandle( STD_OUTPUT_HANDLE );
            start.StartupInfo.hStdError = GetStdHandle( STD_ERROR_HANDLE );
        }
    }
    DWORD const flags = BELOW_NORMAL_PRIORITY_CLASS | ( attributes ? EXTENDED_STARTUPINFO_PRESENT : 0 );
    BOOL const ok = CreateProcessW( exe, &line[0], nullptr, nullptr, count > 0 ? TRUE : FALSE, flags, nullptr, nullptr, &start.StartupInfo, &s_process );
    DWORD const error = GetLastError();
    if ( attributes )
        DeleteProcThreadAttributeList( attributes );
    if ( !ok )
        return Failed( ( "the viewer did not start (" + std::to_string( error ) + ")" ).c_str() ), false;
    s_state = Host_Starting;
    s_startedAt = tRealSysTimeFloat();
    Log( "started, process " + std::to_string( s_process.dwProcessId ) );
    return true;
}

void ShowNow()
{
    HWND const game = GameWindow();
    if ( !s_peer || !game )
        return;
    s_wantShow = false;
    s_shown = true;
    s_hiding = false;
    s_round.Start( sg_InPlay() );
    Post( gClipMessage_Options, s_autoClose ? 1 : 0 );
    // the viewer may take the foreground: the game has it now
    AllowSetForegroundWindow( s_process.dwProcessId );
    Post( gClipMessage_Show, reinterpret_cast< LPARAM >( game ) );
    Log( "show" );
}

gClipFacts Facts()
{
    gClipFacts f;
    f.inGame = gBrowserSessionRunning();
    f.exclusive = sr_window && currentScreensetting.fullscreen && SDL_GetWindowFullscreenMode( sr_window ) != nullptr;
    ePlayer * const config = ePlayer::PlayerConfig( 0 );
    ePlayerNetID const * player = nullptr;
    if ( config )
        player = config->netPlayer;
    eNetGameObject const * const cycle = player ? player->Object() : nullptr;
    f.cycleAlive = cycle && cycle->Alive();
    f.inPlay = sg_InPlay();
    return f;
}

void HostMessages()
{
    while ( !s_in.empty() )
    {
        Incoming const m = s_in.front();
        s_in.pop_front();
        if ( !gClipMessageFromViewer( m.w ) )
            continue;
        switch ( m.w )
        {
        case gClipMessage_Hello:
        {
            // only our own viewer's window
            HWND const peer = reinterpret_cast< HWND >( m.l );
            DWORD pid = 0;
            if ( peer && GetWindowThreadProcessId( peer, &pid ) && pid == s_process.dwProcessId )
                s_peer = peer;
            break;
        }
        case gClipMessage_Ready:
            if ( !s_peer )
                break;
            if ( s_state == Host_Starting )
                Log( "ready after " + std::to_string( int( ( tRealSysTimeFloat() - s_startedAt ) * 1000 ) ) + " ms" );
            s_state = Host_Ready;
            if ( s_wantShow && gClipViewer::Offered() )
                ShowNow();
            s_wantShow = false;
            break;
        case gClipMessage_Shown:
            break;
        case gClipMessage_Hidden:
            s_shown = s_hiding = false;
            Log( m.l == gClipBack_Game ? "back: a click on the game" : m.l == gClipBack_Round ? "back: the round ended" : "back: the player" );
            break;
        case gClipMessage_AutoClose:
            s_autoClose = m.l != 0;
            break;
        case gClipMessage_Failed:
            Failed( "the viewer had no page" );
            return;
        }
    }
}

void HostFrame()
{
    if ( s_state == Host_None )
        return;
    HostMessages();
    if ( s_state == Host_None )
        return;
    if ( s_process.hProcess && WaitForSingleObject( s_process.hProcess, 0 ) == WAIT_OBJECT_0 )
    {
        Failed( "the viewer stopped" );
        return;
    }
    if ( s_state == Host_Starting && tRealSysTimeFloat() - s_startedAt > 30 )
    {
        // our own child, by its handle
        TerminateProcess( s_process.hProcess, 1 );
        Failed( "the viewer did not get ready in 30 s" );
        return;
    }
    // the session is over: the home menu has Replays itself, and the viewer's memory goes
    if ( !gBrowserSessionRunning() )
    {
        Post( gClipMessage_Quit, 0 );
        Log( "the game left its session: the viewer quits" );
        HostReset();
        return;
    }
    if ( !s_shown || s_hiding )
        return;
    // the round's end (the match's last round too) closes it at once: when it ends cannot be told before
    if ( s_round.Step( sg_InPlay(), s_autoClose ) )
    {
        s_hiding = true;
        Post( gClipMessage_Hide, gClipBack_Round );
    }
}

// ---- the viewer's side

HWND s_game = nullptr;     // the game's window, as the last SHOW said
HWND s_dim = nullptr;      // black, half see-through, clicks pass to the game
bool s_viewerShown = false;
bool s_wasFront = false;   // the viewer had the foreground since it showed
bool s_helloSent = false;
double s_hostCheckAt = 0;

LRESULT CALLBACK DimProc( HWND window, UINT m, WPARAM w, LPARAM l )
{
    if ( m == WM_NCHITTEST )
        return HTTRANSPARENT;
    return DefWindowProcW( window, m, w, l );
}

void Dim( RECT const & game, bool show )
{
    if ( !s_dim && show )
    {
        WNDCLASSW type;
        ZeroMemory( &type, sizeof( type ) );
        type.lpfnWndProc = &DimProc;
        type.hInstance = GetModuleHandleW( nullptr );
        type.hbrBackground = static_cast< HBRUSH >( GetStockObject( BLACK_BRUSH ) );
        type.lpszClassName = L"RetrocyclesClipDim";
        RegisterClassW( &type );
        s_dim = CreateWindowExW( WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, type.lpszClassName, L"", WS_POPUP,
                                 0, 0, 1, 1, nullptr, nullptr, type.hInstance, nullptr );
        if ( s_dim )
            SetLayeredWindowAttributes( s_dim, 0, 140, LWA_ALPHA );
    }
    if ( !s_dim )
        return;
    if ( show )
        SetWindowPos( s_dim, HWND_TOP, game.left, game.top, game.right - game.left, game.bottom - game.top, SWP_NOACTIVATE | SWP_SHOWWINDOW );
    else
        ShowWindow( s_dim, SW_HIDE );
}

void ViewerShow()
{
    HWND const own = GameWindow();
    if ( !own || !s_game || !IsWindow( s_game ) )
        return;
    RECT client;
    POINT corner = { 0, 0 };
    if ( !GetClientRect( s_game, &client ) || !ClientToScreen( s_game, &corner ) )
        return;
    gClipRect const game = { corner.x, corner.y, client.right - client.left, client.bottom - client.top };
    gClipRect const place = gClipViewerPlace( game );
    RECT const gameRect = { game.x, game.y, game.x + game.w, game.y + game.h };
    Dim( gameRect, true );
    SDL_ShowWindow( sr_window );
    SetWindowPos( own, HWND_TOP, place.x, place.y, place.w, place.h, SWP_SHOWWINDOW );
    SetForegroundWindow( own );
    s_viewerShown = true;
    s_wasFront = false;
    ToPage( std::string( "{\"shown\":true,\"autoClose\":" ) + ( s_autoClose ? "true" : "false" ) + "}" );
    Post( gClipMessage_Shown, 0 );
    Log( "shown " + std::to_string( place.w ) + "x" + std::to_string( place.h ) );
}

void ViewerHide( gClipBack why )
{
    if ( !s_viewerShown )
        return;
    // the game first, while this process still has the foreground to give
    if ( why != gClipBack_Game && s_game && IsWindow( s_game ) )
        SetForegroundWindow( s_game );
    SDL_HideWindow( sr_window );
    RECT const none = { 0, 0, 0, 0 };
    Dim( none, false );
    s_viewerShown = false;
    s_wasFront = false;
    ToPage( "{\"shown\":false}" );
    Post( gClipMessage_Hidden, why );
}

void Quit()
{
    uMenu::quickexit = uMenu::QuickExit_Total;
}

void ViewerFrame()
{
    if ( !s_helloSent && sr_window )
    {
        s_helloSent = true;
        s_peer = reinterpret_cast< HWND >( static_cast< uintptr_t >( s_hostArg ) );
        if ( !MakeMessageWindow( L"RetrocyclesClipViewer" ) || !IsWindow( s_peer ) )
        {
            Log( "no game to answer" );
            Quit();
            return;
        }
        Post( gClipMessage_Hello, reinterpret_cast< LPARAM >( s_own ) );
    }
    double const now = tRealSysTimeFloat();
    if ( now >= s_hostCheckAt )
    {
        s_hostCheckAt = now + 1;
        if ( !IsWindow( s_peer ) )
        {
            Log( "the game is gone" );
            Quit();
            return;
        }
    }
    while ( !s_in.empty() )
    {
        Incoming const m = s_in.front();
        s_in.pop_front();
        if ( !gClipMessageFromGame( m.w ) )
            continue;
        switch ( m.w )
        {
        case gClipMessage_Options:
            s_autoClose = m.l != 0;
            break;
        case gClipMessage_Show:
            s_game = reinterpret_cast< HWND >( m.l );
            ViewerShow();
            break;
        case gClipMessage_Hide:
            ViewerHide( gClipBack_Round );
            break;
        case gClipMessage_Quit:
            Quit();
            return;
        }
    }
    // a click on the dimmed game gives it the foreground: back to the game
    if ( s_viewerShown )
    {
        HWND const front = GetForegroundWindow();
        if ( front == GameWindow() )
            s_wasFront = true;
        else if ( s_wasFront && front && front == s_game )
            ViewerHide( gClipBack_Game );
    }
}
#endif
}

namespace gClipViewer
{
bool Viewer()
{
    return s_viewer;
}

bool Supported()
{
#ifdef WIN32
    return !s_viewer;
#else
    return false;
#endif
}

bool Offered()
{
#ifdef WIN32
    return Supported() && gClipViewerLaneOffered( Facts() );
#else
    return false;
#endif
}

void Open()
{
#ifdef WIN32
    if ( !Offered() )
        return;
    // the round that still runs, for a player who died in it: as far as it got (the page keeps it, gRecordLocal.h)
    if ( gRecordLocal::On() )
        gRecordLocal::Flush();
    s_wantShow = true;
    if ( s_state == Host_None )
    {
        if ( Start() )
            con << tOutput( "$clip_viewer_opening" );
    }
    else if ( s_state == Host_Ready )
        ShowNow();
#endif
}

bool Shown()
{
#ifdef WIN32
    return !s_viewer && s_shown;
#else
    return false;
#endif
}

void Back()
{
#ifdef WIN32
    if ( s_viewer )
        ViewerHide( gClipBack_Player );
#endif
}

void SetAutoClose( bool on )
{
    s_autoClose = on;
#ifdef WIN32
    if ( s_viewer )
        Post( gClipMessage_AutoClose, on ? 1 : 0 );
#endif
}

void PageReady()
{
#ifdef WIN32
    if ( s_viewer )
        Post( gClipMessage_Ready, 0 );
#endif
}

bool Idle()
{
#ifdef WIN32
    return s_viewer && !s_viewerShown;
#else
    return false;
#endif
}

void SetSink( void ( *post )( char const * type, std::string const & json ) )
{
    s_post = post;
}

void Frame()
{
#ifdef WIN32
    if ( s_viewer )
        ViewerFrame();
    else
        HostFrame();
#endif
}

void Stop()
{
#ifdef WIN32
    if ( !s_viewer && s_state != Host_None )
    {
        Post( gClipMessage_Quit, 0 );
        HostReset();
    }
#endif
}

std::string const & TestSessionStore()
{
    return s_testSessionStore;
}

void ViewerFailed()
{
#ifdef WIN32
    if ( !s_viewer )
        return;
    s_peer = reinterpret_cast< HWND >( static_cast< uintptr_t >( s_hostArg ) );
    if ( IsWindow( s_peer ) )
        Post( gClipMessage_Failed, 0 );
#endif
}
}

#else

// the browser build: no second process
namespace gClipViewer
{
bool Viewer() { return false; }
bool Supported() { return false; }
bool Offered() { return false; }
void Open() {}
bool Shown() { return false; }
void Back() {}
void SetAutoClose( bool ) {}
void PageReady() {}
bool Idle() { return false; }
void SetSink( void ( * )( char const *, std::string const & ) ) {}
void Frame() {}
void Stop() {}
void ViewerFailed() {}
std::string const & TestSessionStore() { static std::string const none; return none; }
}

#endif
