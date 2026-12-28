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

/* The page over the game window on Windows: a WebView2 composition controller whose DirectComposition
   visual sits on a topmost target of the game's own window. The game draws its GL frames as if nothing were there.
   While the page is hidden the target is gone, so the window presents as it does without any page.

   Input: keys go to whichever window has the focus,
   so the page gets them through MoveFocus and the game through SetFocus (SDL's raw keyboard is off meanwhile: it reads the
   keys of the foreground window, whichever window inside has the focus). The window itself keeps every mouse
   message; while the page has the input, an SDL message hook hands them to the webview before SDL sees them.

   AA_WEBVIEW2 comes from desktop/win/build_client_win.sh, with the WebView2 SDK's headers. The loader is compiled in
   (desktop/win/webview2_loader). It looks for the runtime at run time, so the client starts on a PC without one and
   plays classic. */

#include "gPageHost.h"
#include "rKeyOrigin.h"
#include "gClipViewer.h"

#if defined( WIN32 ) && defined( AA_WEBVIEW2 )

#ifndef WINVER
#define WINVER 0x0A00
#endif
#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <dcomp.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <knownfolders.h>
#include <SDL3/SDL.h>
#include "WebView2.h"
#include "webview2_loader.hh"
#include "webview2_env_options.h"

#include <cstdio>
#include <functional>
#include <map>

// mingw attaches no __uuidof to the WebView2 interfaces: the ones we query for
static const IID sg_iidController = {0x4d00c0d1, 0x9434, 0x4eb6, {0x80, 0x78, 0x86, 0x97, 0xa5, 0x60, 0x33, 0x4f}};
static const IID sg_iidController2 = {0xc979903e, 0xd4ca, 0x4228, {0x92, 0xeb, 0x47, 0xee, 0x3f, 0xa9, 0x6e, 0xab}};
static const IID sg_iidEnvironment3 = {0x80a22ae3, 0xbe7c, 0x4ce2, {0xaf, 0xe1, 0x5a, 0x50, 0x05, 0x6c, 0xde, 0xeb}};
static const IID sg_iidSettings9 = {0x0528a73b, 0xe92d, 0x49f4, {0x92, 0x7a, 0xe5, 0x47, 0xdd, 0xda, 0xa3, 0x7d}};
static const IID sg_iidComposition4 = {0x7c367b9b, 0x3d2b, 0x450f, {0x9e, 0x58, 0xd6, 0x1a, 0x20, 0xf4, 0x86, 0xaa}};
static const IID sg_iidWebView3 = {0xa0d6df20, 0x3b92, 0x416d, {0xaa, 0x0c, 0x43, 0x7a, 0x9c, 0x72, 0x78, 0x57}};
// the shared buffers (gPageHostShareBuffer)
static const IID sg_iidEnvironment12 = {0xf503db9b, 0x739f, 0x48dd, {0xb1, 0x51, 0xfd, 0xfc, 0xf2, 0x53, 0xf5, 0x4e}};
static const IID sg_iidWebView17 = {0x702e75d4, 0xfd44, 0x434d, {0x9d, 0x70, 0x1a, 0x68, 0xa6, 0xb1, 0x19, 0x2a}};
static const IID sg_iidSettings4 = {0xcb56846c, 0x4168, 0x4d53, {0xb0, 0x4f, 0x03, 0xb6, 0xd6, 0x79, 0x6f, 0xf2}};

// the interface ids of our handlers (WebView2.h), for their QueryInterface
template < class I > struct gIid;
#define gIID( I, a, b, c, ... ) \
    template <> struct gIid< I > { static IID const & Get() { static IID const id = { a, b, c, { __VA_ARGS__ } }; return id; } };
gIID( ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, 0x4e8a3389, 0xc9d8, 0x4bd2, 0xb6, 0xb5, 0x12, 0x4f, 0xee, 0x6c, 0xc1, 0x4d )
gIID( ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler, 0x02fab84b, 0x1428, 0x4fb7, 0xad, 0x45, 0x1b, 0x2e, 0x64, 0x73, 0x61, 0x84 )
gIID( ICoreWebView2WebMessageReceivedEventHandler, 0x57213f19, 0x00e6, 0x49fa, 0x8e, 0x07, 0x89, 0x8e, 0xa0, 0x1e, 0xcb, 0xd2 )
gIID( ICoreWebView2NewWindowRequestedEventHandler, 0xd4c185fe, 0xc81c, 0x4989, 0x97, 0xaf, 0x2d, 0x3f, 0xa7, 0xab, 0x56, 0x51 )
gIID( ICoreWebView2NavigationStartingEventHandler, 0x9adbe429, 0xf36d, 0x432b, 0x9d, 0xdc, 0xf8, 0x88, 0x1f, 0xbd, 0x76, 0xe3 )
gIID( ICoreWebView2CursorChangedEventHandler, 0x9da43ccc, 0x26e1, 0x4dad, 0xb5, 0x6c, 0xd8, 0x96, 0x1c, 0x94, 0xc5, 0x71 )
gIID( ICoreWebView2ProcessFailedEventHandler, 0x79e0aea4, 0x990b, 0x42d9, 0xaa, 0x1d, 0x0f, 0xcc, 0x2e, 0x5b, 0xc7, 0xf1 )
#undef gIID

static std::string sg_Narrow( wchar_t const * w )
{
    int n = WideCharToMultiByte( CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr );
    std::string s( n > 0 ? n - 1 : 0, '\0' );
    if ( n > 1 )
        WideCharToMultiByte( CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr );
    return s;
}

static std::wstring sg_Widen( std::string const & s )
{
    int n = MultiByteToWideChar( CP_UTF8, 0, s.c_str(), -1, nullptr, 0 );
    std::wstring w( n > 0 ? n - 1 : 0, L'\0' );
    if ( n > 1 )
        MultiByteToWideChar( CP_UTF8, 0, s.c_str(), -1, &w[0], n );
    return w;
}

// the completion and event handlers: one template, a std::function per use
template < class I > struct gCom : I
{
    ULONG refs = 1;
    // IUnknown and the handler's own interface, nothing else
    HRESULT STDMETHODCALLTYPE QueryInterface( REFIID iid, void ** out ) override
    {
        if ( !out )
            return E_POINTER;
        if ( IsEqualIID( iid, IID_IUnknown ) || IsEqualIID( iid, gIid< I >::Get() ) )
        {
            *out = this;
            AddRef();
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        ULONG const left = --refs;
        if ( !left )
            delete this;
        return left;
    }
    virtual ~gCom() {}
};

struct gEnvDone : gCom< ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler >
{
    std::function< HRESULT( HRESULT, ICoreWebView2Environment * ) > f;
    HRESULT STDMETHODCALLTYPE Invoke( HRESULT hr, ICoreWebView2Environment * e ) override { return f( hr, e ); }
};
struct gCompDone : gCom< ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler >
{
    std::function< HRESULT( HRESULT, ICoreWebView2CompositionController * ) > f;
    HRESULT STDMETHODCALLTYPE Invoke( HRESULT hr, ICoreWebView2CompositionController * c ) override { return f( hr, c ); }
};
// the page's own origin: a name that resolves nowhere, mapped onto the page's folder (sg_OnController)
static wchar_t const sg_origin[] = L"https://desktop.retrocycles.invalid/";

static bool sg_Own( wchar_t const * uri )
{
    return uri && wcsncmp( uri, sg_origin, wcslen( sg_origin ) ) == 0;
}

// only the page at its own origin talks to the game
struct gMessageReceived : gCom< ICoreWebView2WebMessageReceivedEventHandler >
{
    HRESULT STDMETHODCALLTYPE Invoke( ICoreWebView2 *, ICoreWebView2WebMessageReceivedEventArgs * a ) override
    {
        LPWSTR source = nullptr;
        bool const own = SUCCEEDED( a->get_Source( &source ) ) && sg_Own( source );
        if ( source )
            CoTaskMemFree( source );
        if ( !own )
            return S_OK;
        LPWSTR text = nullptr;
        if ( SUCCEEDED( a->TryGetWebMessageAsString( &text ) ) && text )
        {
            gPageHostOnMessage( sg_Narrow( text ) );
            CoTaskMemFree( text );
        }
        return S_OK;
    }
};
#ifdef AA_DESKTOP_TEST_BUILD
static std::string sg_testBrowser;
#endif

void gPageHostOpenUrl( std::string const & url, std::string const & testCommand )
{
#ifdef AA_DESKTOP_TEST_BUILD
    // first: a test names its browser before any link can open the player's own
    if ( !testCommand.empty() )
        sg_testBrowser = testCommand;
#else
    (void)testCommand;
#endif
    if ( url.compare( 0, 8, "https://" ) != 0 && url.compare( 0, 7, "http://" ) != 0 )
        return;
#ifdef AA_DESKTOP_TEST_BUILD
    if ( !sg_testBrowser.empty() )
    {
        std::wstring line = sg_Widen( sg_testBrowser + " \"" + url + "\"" );
        STARTUPINFOW start;
        PROCESS_INFORMATION process;
        ZeroMemory( &start, sizeof( start ) );
        start.cb = sizeof( start );
        if ( CreateProcessW( nullptr, &line[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &start, &process ) )
        {
            CloseHandle( process.hThread );
            CloseHandle( process.hProcess );
        }
        else
        {
            printf( "NATIVE: the test command did not start (%lu)\n", GetLastError() );
            fflush( stdout );
        }
        return;
    }
#endif
    ShellExecuteW( nullptr, L"open", sg_Widen( url ).c_str(), nullptr, nullptr, SW_SHOWNORMAL );
}

// a link that opens a new window goes to the player's own browser
struct gNewWindow : gCom< ICoreWebView2NewWindowRequestedEventHandler >
{
    HRESULT STDMETHODCALLTYPE Invoke( ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs * a ) override
    {
        LPWSTR uri = nullptr;
        if ( SUCCEEDED( a->get_Uri( &uri ) ) && uri )
        {
            gPageHostOpenUrl( sg_Narrow( uri ), std::string() );
            CoTaskMemFree( uri );
        }
        a->put_Handled( TRUE );
        return S_OK;
    }
};

/* The page's own deep links, as the site serves them (web/page/vite.config.ts tournamentPaths): a clip's link /clip/<token>,
   a replay share link /replay/<token>, a pickup match's /pickup/<id> and the Tournaments paths are the page. The folder mapping has no such files, so a
   navigation to one goes to index.html?route=<path> instead, and the page takes its path back before it starts
   (web/page/src/desktopRoute.ts). Empty: not such a path; else the address to go to */
static std::wstring sg_DeepLink( std::wstring const & uri )
{
    size_t const origin = wcslen( sg_origin ) - 1;
    std::wstring path = uri.substr( origin ), rest;
    size_t const query = path.find_first_of( L"?#" );
    if ( query != std::wstring::npos )
    {
        rest = path.substr( query );
        path.erase( query );
    }
    auto token = []( std::wstring const & s, size_t most )
    {
        if ( s.empty() || s.size() > most )
            return false;
        for ( wchar_t c : s )
            if ( !( ( c >= L'a' && c <= L'z' ) || ( c >= L'A' && c <= L'Z' ) || ( c >= L'0' && c <= L'9' ) || c == L'_' || c == L'-' ) )
                return false;
        return true;
    };
    bool deep = path == L"/tournaments";
    static wchar_t const * const prefixes[] = { L"/tournaments/teams/", L"/tournaments/team/", L"/tournaments/", L"/replay/", L"/clip/", L"/pickup/" };
    for ( wchar_t const * prefix : prefixes )
        if ( !deep && path.compare( 0, wcslen( prefix ), prefix ) == 0 )
        {
            deep = token( path.substr( wcslen( prefix ) ), 64 );
            break;
        }
    if ( !deep )
        return std::wstring();
    // the query goes along (its first ? becomes &)
    if ( !rest.empty() && rest[0] == L'?' )
        rest[0] = L'&';
    return std::wstring( sg_origin ) + L"index.html?route=" + path + rest;
}

// the page and its frames never leave its origin: a link the player clicks to another address goes to the player's own
// browser, any other navigation away is cancelled
struct gNavigationStarting : gCom< ICoreWebView2NavigationStartingEventHandler >
{
    bool frame = false;
    HRESULT STDMETHODCALLTYPE Invoke( ICoreWebView2 * webview, ICoreWebView2NavigationStartingEventArgs * a ) override
    {
        LPWSTR uri = nullptr;
        if ( FAILED( a->get_Uri( &uri ) ) )
            uri = nullptr;
        if ( sg_Own( uri ) )
        {
            std::wstring const deep = frame ? std::wstring() : sg_DeepLink( uri );
            CoTaskMemFree( uri );
            if ( !deep.empty() && webview )
            {
                a->put_Cancel( TRUE );
                webview->Navigate( deep.c_str() );
            }
            return S_OK;
        }
        BOOL user = FALSE;
        if ( !frame && uri && SUCCEEDED( a->get_IsUserInitiated( &user ) ) && user )
            gPageHostOpenUrl( sg_Narrow( uri ), std::string() );
        if ( uri )
            CoTaskMemFree( uri );
        a->put_Cancel( TRUE );
        return S_OK;
    }
};

static gPageHostState sg_state = gPageHost_Off;
static std::string sg_error;
static HWND sg_window = nullptr;
static webview::detail::mswebview2::loader sg_loader;
// when the running start began: the runtime's answer has a time limit
static ULONGLONG sg_startingSince = 0;
static IDCompositionDevice * sg_dcomp = nullptr;
static IDCompositionTarget * sg_target = nullptr;
static IDCompositionVisual * sg_root = nullptr, * sg_web = nullptr;
static ICoreWebView2Environment * sg_env = nullptr;
static ICoreWebView2CompositionController * sg_comp = nullptr;
static ICoreWebView2Controller * sg_controller = nullptr;
static ICoreWebView2 * sg_webview = nullptr;
static bool sg_visible = false, sg_input = false;
// a size that came while the page was hidden: it is given to the webview when the page shows (gPageHostResize)
static RECT sg_bounds = { 0, 0, 0, 0 };
static bool sg_boundsWaiting = false;
// the mouse only (gPageHostSetPointer): the keys stay with the game window
static bool sg_pointer = false;
static HCURSOR sg_cursor = nullptr;
// a start that was stopped before its callbacks came: they close what they brought
static int sg_generation = 0;

static void sg_Fail( std::string const & why )
{
    sg_state = gPageHost_Failed;
    sg_error = why;
    printf( "NATIVE: page host failed: %s\n", why.c_str() );
    fflush( stdout );
}

// the page's cursor, or the arrow until the webview has named one: never the empty cursor the game set in a fullscreen
// game (a menu opened over it without a move of the mouse kept the cursor hidden)
static void sg_PageCursor()
{
    SetCursor( sg_cursor ? sg_cursor : LoadCursor( NULL, IDC_ARROW ) );
}

struct gCursorChanged : gCom< ICoreWebView2CursorChangedEventHandler >
{
    HRESULT STDMETHODCALLTYPE Invoke( ICoreWebView2CompositionController * c, IUnknown * ) override
    {
        c->get_Cursor( &sg_cursor );
        if ( ( sg_input || sg_pointer ) && sg_cursor )
            SetCursor( sg_cursor );
        return S_OK;
    }
};

// WM_SETCURSOR is sent to the window procedure, never posted, so the message hook does not see it. SDL's procedure
// answers it in the client area with SDL's own cursor (the arrow) at each move of the mouse, and the page's cursor (a hand
// over a button, the caret over a field) was gone at once. While the page has the mouse this procedure answers first
static WNDPROC sg_sdlProc = nullptr;
static LRESULT CALLBACK sg_WindowProc( HWND hwnd, UINT m, WPARAM w, LPARAM l )
{
    if ( m == WM_SETCURSOR && LOWORD( l ) == HTCLIENT && sg_comp && ( sg_input || sg_pointer ) )
    {
        sg_PageCursor();
        return TRUE;
    }
    return CallWindowProcW( sg_sdlProc, hwnd, m, w, l );
}

static void sg_HookCursor( bool on )
{
    if ( !sg_window )
        return;
    if ( on && !sg_sdlProc )
        sg_sdlProc = reinterpret_cast< WNDPROC >( SetWindowLongPtrW( sg_window, GWLP_WNDPROC, reinterpret_cast< LONG_PTR >( &sg_WindowProc ) ) );
    else if ( !on && sg_sdlProc )
    {
        // only when nothing has replaced this procedure since
        if ( reinterpret_cast< WNDPROC >( GetWindowLongPtrW( sg_window, GWLP_WNDPROC ) ) == &sg_WindowProc )
            SetWindowLongPtrW( sg_window, GWLP_WNDPROC, reinterpret_cast< LONG_PTR >( sg_sdlProc ) );
        sg_sdlProc = nullptr;
    }
}

// rScreen.cpp: a borderless window moves with a drag from here
bool sr_WindowDragAt( int x, int y );

// while the page has the input: the mouse goes to the webview, SDL never sees it
static bool SDLCALL sg_MessageHook( void *, MSG * msg )
{
    if ( msg->hwnd != sg_window )
        return true;
    UINT const m = msg->message;
    // a press that came as a click where a drag moves the window: Windows asks the window's hit test (rScreen.cpp) only
    // while no window holds the mouse capture. With a capture held (this hook's own for the webview, or SDL's), the press
    // comes here as a click. The window moves as from a press on its title bar
    if ( m == WM_LBUTTONDOWN && sr_WindowDragAt( static_cast< short >( LOWORD( msg->lParam ) ), static_cast< short >( HIWORD( msg->lParam ) ) ) )
    {
        POINT at = { static_cast< short >( LOWORD( msg->lParam ) ), static_cast< short >( HIWORD( msg->lParam ) ) };
        ClientToScreen( sg_window, &at );
        ReleaseCapture();
        SendMessageW( sg_window, WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM( at.x, at.y ) );
        return false;
    }
    if ( !sg_comp || !( sg_input || sg_pointer ) )
        return true;
    if ( ( m >= WM_MOUSEFIRST && m <= WM_MOUSELAST ) || m == WM_MOUSELEAVE )
    {
        POINT at = { static_cast< short >( LOWORD( msg->lParam ) ), static_cast< short >( HIWORD( msg->lParam ) ) };
        UINT32 data = 0;
        if ( m == WM_MOUSEWHEEL || m == WM_MOUSEHWHEEL )
        {
            data = static_cast< UINT32 >( static_cast< short >( HIWORD( msg->wParam ) ) );
            ScreenToClient( sg_window, &at );
        }
        else if ( m == WM_XBUTTONDOWN || m == WM_XBUTTONUP || m == WM_XBUTTONDBLCLK )
            data = HIWORD( msg->wParam );
        if ( m == WM_LBUTTONDOWN )
            SetCapture( sg_window );
        if ( m == WM_LBUTTONUP )
            ReleaseCapture();
        sg_comp->SendMouseInput( static_cast< COREWEBVIEW2_MOUSE_EVENT_KIND >( m ),
                                 static_cast< COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS >( LOWORD( msg->wParam ) ), data, at );
        // the mouse only: a click never takes the keys from the game
        if ( !sg_input && ( m == WM_LBUTTONDOWN || m == WM_LBUTTONUP ) && GetFocus() != sg_window )
            SetFocus( sg_window );
        return false;
    }
    return true;
}

static bool sg_MakeTarget()
{
    if ( sg_target )
        return true;
    if ( FAILED( sg_dcomp->CreateTargetForHwnd( sg_window, TRUE, &sg_target ) ) )
        return false;
    sg_target->SetRoot( sg_root );
    sg_dcomp->Commit();
    return true;
}

static void sg_DropTarget()
{
    if ( !sg_target )
        return;
    sg_target->SetRoot( nullptr );
    sg_target->Release();
    sg_target = nullptr;
    sg_dcomp->Commit();
}

// the browser process or the page's renderer stopped (killed, crashed, out of memory): the webview shows nothing more and takes no
// input. The page has ended, as when the Linux helper stops: the game goes on classic, and a new page comes when one is wanted
// (gBrowserDesktop.cpp, PageLost). Other kinds (a GPU or utility process) the runtime starts again by itself: a log line only.
struct gProcessFailed : gCom< ICoreWebView2ProcessFailedEventHandler >
{
    HRESULT STDMETHODCALLTYPE Invoke( ICoreWebView2 *, ICoreWebView2ProcessFailedEventArgs * args ) override
    {
        COREWEBVIEW2_PROCESS_FAILED_KIND kind = COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED;
        if ( args )
            args->get_ProcessFailedKind( &kind );
        printf( "NATIVE: page process failed, kind %d\n", static_cast< int >( kind ) );
        fflush( stdout );
        bool const browser = kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED;
        if ( ( browser || kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED ) && sg_state == gPageHost_Up )
        {
            sg_state = gPageHost_Ended;
            sg_error = browser ? "the WebView2 browser process stopped" : "the page's process stopped";
        }
        return S_OK;
    }
};

static std::wstring sg_folder;

// rScreen.cpp: a borderless window moves with a drag on the page's parts marked app-region: drag (shell.css)
extern bool ( *sr_windowCaptionAt )( int x, int y );
static bool sg_CaptionAt( int x, int y )
{
    if ( !sg_comp || !sg_visible )
        return false;
    ICoreWebView2CompositionController4 * c4 = nullptr;
    if ( FAILED( sg_comp->QueryInterface( sg_iidComposition4, reinterpret_cast< void ** >( &c4 ) ) ) || !c4 )
        return false;
    POINT at = { x, y };
    COREWEBVIEW2_NON_CLIENT_REGION_KIND kind = COREWEBVIEW2_NON_CLIENT_REGION_KIND_CLIENT;
    bool const caption = SUCCEEDED( c4->GetNonClientRegionAtPoint( at, &kind ) ) && kind == COREWEBVIEW2_NON_CLIENT_REGION_KIND_CAPTION;
    c4->Release();
    return caption;
}

static HRESULT sg_OnController( ICoreWebView2CompositionController * comp )
{
    sg_comp = comp;
    comp->AddRef();
    if ( FAILED( comp->put_RootVisualTarget( sg_web ) ) )
        return sg_Fail( "no visual target" ), S_OK;
    sg_dcomp->Commit();
    comp->QueryInterface( sg_iidController, reinterpret_cast< void ** >( &sg_controller ) );
    ICoreWebView2Controller2 * c2 = nullptr;
    if ( SUCCEEDED( sg_controller->QueryInterface( sg_iidController2, reinterpret_cast< void ** >( &c2 ) ) ) && c2 )
    {
        COREWEBVIEW2_COLOR clear = { 0, 0, 0, 0 };
        c2->put_DefaultBackgroundColor( clear );
        c2->Release();
    }
    RECT bounds;
    GetClientRect( sg_window, &bounds );
    sg_controller->put_Bounds( bounds );
    sg_controller->put_IsVisible( sg_visible );
    sg_controller->get_CoreWebView2( &sg_webview );
    ICoreWebView2Settings * settings = nullptr;
    if ( SUCCEEDED( sg_webview->get_Settings( &settings ) ) && settings )
    {
        settings->put_IsStatusBarEnabled( FALSE );
        settings->put_AreDefaultContextMenusEnabled( FALSE );
        settings->put_IsZoomControlEnabled( FALSE );
        settings->put_AreDevToolsEnabled( FALSE );
        // no autofill of form fields and no offer to keep passwords: the game keeps the session itself (an older
        // runtime has no such settings, and then nothing changes)
        ICoreWebView2Settings4 * s4 = nullptr;
        if ( SUCCEEDED( settings->QueryInterface( sg_iidSettings4, reinterpret_cast< void ** >( &s4 ) ) ) && s4 )
        {
            s4->put_IsGeneralAutofillEnabled( FALSE );
            s4->put_IsPasswordAutosaveEnabled( FALSE );
            s4->Release();
        }
        // the page's app-region: drag parts, for sg_CaptionAt (an older runtime has no such setting: Alt and a drag only)
        ICoreWebView2Settings9 * s9 = nullptr;
        if ( SUCCEEDED( settings->QueryInterface( sg_iidSettings9, reinterpret_cast< void ** >( &s9 ) ) ) && s9 )
        {
            s9->put_IsNonClientRegionSupportEnabled( TRUE );
            s9->Release();
            sr_windowCaptionAt = sg_CaptionAt;
        }
        settings->Release();
    }
    EventRegistrationToken token;
    gMessageReceived * received = new gMessageReceived;
    sg_webview->add_WebMessageReceived( received, &token );
    received->Release();
    gNewWindow * newWindow = new gNewWindow;
    sg_webview->add_NewWindowRequested( newWindow, &token );
    newWindow->Release();
    gNavigationStarting * navigation = new gNavigationStarting;
    sg_webview->add_NavigationStarting( navigation, &token );
    navigation->Release();
    gNavigationStarting * frameNavigation = new gNavigationStarting;
    frameNavigation->frame = true;
    sg_webview->add_FrameNavigationStarting( frameNavigation, &token );
    frameNavigation->Release();
    gProcessFailed * failed = new gProcessFailed;
    sg_webview->add_ProcessFailed( failed, &token );
    failed->Release();
    gCursorChanged * cursor = new gCursorChanged;
    comp->add_CursorChanged( cursor, &token );
    cursor->Release();

    // the page's own origin (sg_origin)
    ICoreWebView2_3 * w3 = nullptr;
    if ( FAILED( sg_webview->QueryInterface( sg_iidWebView3, reinterpret_cast< void ** >( &w3 ) ) ) || !w3 )
        return sg_Fail( "the WebView2 runtime is too old" ), S_OK;
    w3->SetVirtualHostNameToFolderMapping( L"desktop.retrocycles.invalid", sg_folder.c_str(), COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS );
    w3->Release();
    // the mark for the page itself only, not for its frames; the clip viewer's page is the viewer alone (ClipViewerApp.tsx)
    sg_webview->AddScriptToExecuteOnDocumentCreated( gClipViewer::Viewer()
        ? L"if(window===window.top&&location.origin==='https://desktop.retrocycles.invalid')window.__rcDesktop={host:'webview2',viewer:true};"
        : L"if(window===window.top&&location.origin==='https://desktop.retrocycles.invalid')window.__rcDesktop={host:'webview2'};", nullptr );
    if ( FAILED( sg_webview->Navigate( L"https://desktop.retrocycles.invalid/index.html" ) ) )
        return sg_Fail( "navigation refused" ), S_OK;
    sg_state = gPageHost_Up;
    gPageHostSetVisible( sg_visible );
    gPageHostSetInput( sg_input );
    return S_OK;
}

bool gPageHostAvailable( std::string & why )
{
    LPWSTR text = nullptr;
    if ( FAILED( sg_loader.get_available_browser_version_string( &text ) ) || !text )
    {
        why = "the WebView2 runtime is not installed";
        return false;
    }
    printf( "NATIVE: WebView2 runtime %s\n", sg_Narrow( text ).c_str() );
    fflush( stdout );
    CoTaskMemFree( text );
    return true;
}

bool gPageHostStart( void * window, std::string const & folder, std::string const & dataFolder )
{
    std::string why;
    if ( !gPageHostAvailable( why ) )
        return sg_Fail( why ), false;
    sg_window = static_cast< HWND >( SDL_GetPointerProperty( SDL_GetWindowProperties( static_cast< SDL_Window * >( window ) ), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr ) );
    if ( !sg_window )
        return sg_Fail( "no window" ), false;
    sg_folder = sg_Widen( folder );
    CoInitializeEx( nullptr, COINIT_APARTMENTTHREADED );
    if ( FAILED( DCompositionCreateDevice( nullptr, __uuidof( IDCompositionDevice ), reinterpret_cast< void ** >( &sg_dcomp ) ) ) )
        return sg_Fail( "no DirectComposition" ), false;
    sg_dcomp->CreateVisual( &sg_root );
    sg_dcomp->CreateVisual( &sg_web );
    sg_root->AddVisual( sg_web, FALSE, nullptr );
    // the game's one SDL message hook is rKeyOrigin's: it passes each message on to this one
    sr_SetWindowsMessageHook( &sg_MessageHook, nullptr );
    sg_HookCursor( true );

    sg_state = gPageHost_Starting;
    sg_startingSince = GetTickCount64();
    std::wstring const data = sg_Widen( dataFolder );
    gEnvDone * done = new gEnvDone;
    int const generation = ++sg_generation;
    done->f = [generation]( HRESULT hr, ICoreWebView2Environment * env ) -> HRESULT
    {
        if ( generation != sg_generation )
            return S_OK;
        if ( FAILED( hr ) || !env )
            return sg_Fail( "the WebView2 environment did not start" ), S_OK;
        sg_env = env;
        env->AddRef();
        ICoreWebView2Environment3 * e3 = nullptr;
        if ( FAILED( env->QueryInterface( sg_iidEnvironment3, reinterpret_cast< void ** >( &e3 ) ) ) || !e3 )
            return sg_Fail( "the WebView2 runtime is too old" ), S_OK;
        gCompDone * made = new gCompDone;
        int const madeGeneration = ++sg_generation;
        made->f = [madeGeneration]( HRESULT hr, ICoreWebView2CompositionController * comp ) -> HRESULT
        {
            if ( madeGeneration != sg_generation )
            {
                ICoreWebView2Controller * late = nullptr;
                if ( SUCCEEDED( hr ) && comp && SUCCEEDED( comp->QueryInterface( sg_iidController, reinterpret_cast< void ** >( &late ) ) ) && late )
                {
                    late->Close();
                    late->Release();
                }
                return S_OK;
            }
            if ( FAILED( hr ) || !comp )
                return sg_Fail( "the composition controller did not start" ), S_OK;
            return sg_OnController( comp );
        };
        e3->CreateCoreWebView2CompositionController( sg_window, made );
        made->Release();
        e3->Release();
        return S_OK;
    };
    // no options unless a test run of a test build asks for browser arguments (webview2_env_options.h)
    ICoreWebView2EnvironmentOptions * options = gWebView2OptionsFromEnvironment();
    if ( options )
    {
        printf( "NATIVE: test build: browser arguments from WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS\n" );
        fflush( stdout );
    }
    HRESULT const hr = sg_loader.create_environment_with_options( data.c_str(), options, done );
    if ( options )
        options->Release();
    done->Release();
    if ( FAILED( hr ) )
        return sg_Fail( "the WebView2 environment was refused" ), false;
    return true;
}

gPageHostState gPageHostGetState()
{
    // the loader's call into the runtime is undocumented: a runtime that takes it and never answers means classic menus
    if ( sg_state == gPageHost_Starting && GetTickCount64() - sg_startingSince > 30000 )
    {
        ++sg_generation;
        sg_Fail( "the WebView2 runtime did not answer" );
    }
    return sg_state;
}

std::string const & gPageHostError()
{
    return sg_error;
}

void gPageHostPost( std::string const & text )
{
    if ( sg_webview )
    {
            sg_webview->PostWebMessageAsString( sg_Widen( text ).c_str() );
    }
}

/* A borderless window that covers its monitor exactly lets the GL driver flip the game's frames straight to the display
   (PresentMon: Legacy Flip) while it has the focus. That path leaves out the compositor, and so the page's visual too: the
   page showed only while another window had the focus. While the page shows, the window is one row taller than the
   monitor (the row is off the screen), which the driver cannot flip; the compositor then draws the game and the page.
   With the page hidden it is the monitor's size again, and the game flips as it does without a page. A flip-model swap
   chain of the game's own (ANGLE, or the driver's GL through WGL_NV_DX_interop) would need none of this, but both drew
   about half the frames of the driver's own swap (desktop/win/README.md, "Present paths") and are gone.
   Nothing else stops the flip (measured): another window over the game (a pixel, a square of 64, topmost or
   owned, layered or not), or the window one row higher with its size kept. Capture programs see each change of size and
   path (README, "Present paths"), and some monitors go black for a moment at each (every Esc of a
   spectator, whose Esc menu is the page's). So while the player only watches, the row stays once it is there (sg_keepRow):
   no fps lost, 8 to 15 ms more to the screen (measured). */
static bool sg_keepRow = false;
static void sg_Overhang()
{
    if ( !sg_window )
        return;
    HMONITOR const monitor = MonitorFromWindow( sg_window, MONITOR_DEFAULTTONEAREST );
    MONITORINFO info;
    info.cbSize = sizeof( info );
    RECT r;
    if ( !monitor || !GetMonitorInfo( monitor, &info ) || !GetWindowRect( sg_window, &r ) )
        return;
    RECT const & m = info.rcMonitor;
    if ( ( GetWindowLong( sg_window, GWL_STYLE ) & WS_CAPTION ) == WS_CAPTION || IsIconic( sg_window ) )
        return;
    if ( r.left != m.left || r.top != m.top || r.right != m.right )
        return;
    bool const want = sg_visible && sg_target;
    int height = 0;
    if ( want && r.bottom == m.bottom )
        height = m.bottom - m.top + 1;
    else if ( !want && !sg_keepRow && r.bottom == m.bottom + 1 )
        height = m.bottom - m.top;
    if ( height )
        SetWindowPos( sg_window, nullptr, m.left, m.top, m.right - m.left, height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER );
}

void gPageHostKeepSize( bool keep )
{
    if ( keep == sg_keepRow )
        return;
    sg_keepRow = keep;
    sg_Overhang();
}

void gPageHostSetVisible( bool visible )
{
    sg_visible = visible;
    if ( !sg_controller )
        return;
    if ( visible )
        sg_MakeTarget();
    if ( visible && sg_boundsWaiting )
    {
        sg_boundsWaiting = false;
        sg_controller->put_Bounds( sg_bounds );
    }
    sg_controller->put_IsVisible( visible );
    if ( !visible )
        sg_DropTarget();
    sg_Overhang();
}

void gPageHostSetInput( bool page )
{
    sg_input = page;
    if ( !sg_controller )
        return;
    // the window stays in the foreground, so SDL's raw keyboard would read the page's keys for the game (rKeyOrigin.h)
    sr_RawKeyboardForPage( page );
    // SDL keeps a key down whose release the other side gets: its next press would count as a repeat and be dropped.
    // The focus moves inside one top level window, so SDL does not do this itself
    SDL_ResetKeyboard();
    if ( page )
    {
        sg_controller->MoveFocus( COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC );
        sg_PageCursor();
    }
    else
    {
        if ( GetCapture() == sg_window )
            ReleaseCapture();
        SetFocus( sg_window );
    }
}

void gPageHostSetPointer( bool pointer )
{
    sg_pointer = pointer;
    // the page's cursor at once, not at the next move of the mouse
    if ( pointer && sg_controller )
        sg_PageCursor();
}

void gPageHostSetFullscreen( bool fullscreen )
{
    // the shell judges "fullscreen" by the window that has the focus, and here that can be the webview's
    static ITaskbarList2 * taskbar = nullptr;
    static bool marked = false;
    if ( !sg_window || ( !fullscreen && !marked ) )
        return;
    marked = fullscreen;
    if ( !taskbar && FAILED( CoCreateInstance( CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_ITaskbarList2, reinterpret_cast< void ** >( &taskbar ) ) ) )
        return;
    taskbar->HrInit();
    taskbar->MarkFullscreenWindow( sg_window, fullscreen );
}

void gPageHostResize( int width, int height )
{
    if ( !sg_controller )
        return;
    RECT const bounds = { 0, 0, width, height };
    // a hidden webview takes its new size when it shows: put_Bounds makes the document visible again (WebView2 sends
    // visibilitychange "visible", with IsVisible still false). The hidden page in a fullscreen game then thought it showed:
    // the window changes size when the page hides there (sg_Overhang). A page that shows takes it at once
    if ( !sg_visible )
    {
        sg_bounds = bounds;
        sg_boundsWaiting = true;
    }
    else
        sg_controller->put_Bounds( bounds );
    // a new size or fullscreen state: SDL sets the monitor's size again
    sg_Overhang();
}

// FOLDERID_Videos (knownfolders.h), and the Save dialog's class and interface: mingw attaches no __uuidof to them
static const GUID sg_folderVideos = {0x18989b1d, 0x99b5, 0x455b, {0x84, 0x1c, 0xab, 0x7c, 0x74, 0xe4, 0xdd, 0xfc}};
static const CLSID sg_clsidSaveDialog = {0xc0b4e2f3, 0xba21, 0x4773, {0x8d, 0xba, 0x33, 0x5e, 0xc9, 0x46, 0xeb, 0x8b}};
static const IID sg_iidSaveDialog = {0x84bccd23, 0x5fde, 0x4cdb, {0xae, 0xa4, 0xaf, 0x64, 0xb8, 0x3d, 0x78, 0xab}};
static const IID sg_iidShellItem = {0x43826d1e, 0xe718, 0x42ee, {0xbc, 0x55, 0xa1, 0xe2, 0x61, 0xc3, 0x7b, 0xfe}};

bool gPageHostSaveFile( std::string const & name, std::string & path )
{
    IFileSaveDialog * dialog = nullptr;
    if ( FAILED( CoCreateInstance( sg_clsidSaveDialog, nullptr, CLSCTX_INPROC_SERVER, sg_iidSaveDialog, reinterpret_cast< void ** >( &dialog ) ) ) || !dialog )
        return false;
    COMDLG_FILTERSPEC const types[] = { { L"MP4 video", L"*.mp4" } };
    dialog->SetFileTypes( 1, types );
    dialog->SetDefaultExtension( L"mp4" );
    dialog->SetFileName( sg_Widen( name ).c_str() );
    // the Videos folder unless the player chose another one before (the dialog remembers it)
    IShellItem * videos = nullptr;
    if ( SUCCEEDED( SHGetKnownFolderItem( sg_folderVideos, KF_FLAG_DEFAULT, nullptr, sg_iidShellItem, reinterpret_cast< void ** >( &videos ) ) ) && videos )
    {
        dialog->SetDefaultFolder( videos );
        videos->Release();
    }
    bool ok = false;
    if ( SUCCEEDED( dialog->Show( sg_window ) ) )
    {
        IShellItem * item = nullptr;
        if ( SUCCEEDED( dialog->GetResult( &item ) ) && item )
        {
            wchar_t * chosen = nullptr;
            if ( SUCCEEDED( item->GetDisplayName( SIGDN_FILESYSPATH, &chosen ) ) && chosen )
            {
                path = sg_Narrow( chosen );
                ok = true;
                CoTaskMemFree( chosen );
            }
            item->Release();
        }
    }
    dialog->Release();
    // the dialog took the focus: the page or the game gets it back as before
    gPageHostSetInput( sg_input );
    return ok;
}

bool gPageHostMoveFile( std::string const & from, std::string const & to )
{
    return MoveFileExW( sg_Widen( from ).c_str(), sg_Widen( to ).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED | MOVEFILE_WRITE_THROUGH ) != 0;
}

// the buffers the page has to write into, by the page's id
static std::map< int, ICoreWebView2SharedBuffer * > sg_buffers;

static void sg_DropBuffers()
{
    for ( auto & b : sg_buffers )
    {
        b.second->Close();
        b.second->Release();
    }
    sg_buffers.clear();
}

bool gPageHostSharedBuffers()
{
    if ( !sg_env || !sg_webview )
        return false;
    ICoreWebView2Environment12 * e12 = nullptr;
    ICoreWebView2_17 * w17 = nullptr;
    bool const ok = SUCCEEDED( sg_env->QueryInterface( sg_iidEnvironment12, reinterpret_cast< void ** >( &e12 ) ) ) && e12
        && SUCCEEDED( sg_webview->QueryInterface( sg_iidWebView17, reinterpret_cast< void ** >( &w17 ) ) ) && w17;
    if ( e12 )
        e12->Release();
    if ( w17 )
        w17->Release();
    return ok;
}

bool gPageHostShareBuffer( int id, size_t size )
{
    if ( !sg_env || !sg_webview || size == 0 || sg_buffers.count( id ) )
        return false;
    ICoreWebView2Environment12 * e12 = nullptr;
    ICoreWebView2_17 * w17 = nullptr;
    ICoreWebView2SharedBuffer * buffer = nullptr;
    bool ok = SUCCEEDED( sg_env->QueryInterface( sg_iidEnvironment12, reinterpret_cast< void ** >( &e12 ) ) ) && e12
        && SUCCEEDED( sg_webview->QueryInterface( sg_iidWebView17, reinterpret_cast< void ** >( &w17 ) ) ) && w17
        && SUCCEEDED( e12->CreateSharedBuffer( size, &buffer ) ) && buffer;
    if ( ok )
    {
        std::wstring const data = L"{\"id\":" + std::to_wstring( id ) + L"}";
        ok = SUCCEEDED( w17->PostSharedBufferToScript( buffer, COREWEBVIEW2_SHARED_BUFFER_ACCESS_READ_WRITE, data.c_str() ) );
    }
    if ( ok )
        sg_buffers[ id ] = buffer;
    else if ( buffer )
    {
        buffer->Close();
        buffer->Release();
    }
    if ( e12 )
        e12->Release();
    if ( w17 )
        w17->Release();
    return ok;
}

bool gPageHostTakeBuffer( int id, size_t size, std::string & bytes )
{
    auto const it = sg_buffers.find( id );
    if ( it == sg_buffers.end() )
        return false;
    ICoreWebView2SharedBuffer * buffer = it->second;
    sg_buffers.erase( it );
    UINT64 have = 0;
    BYTE * data = nullptr;
    bool const ok = SUCCEEDED( buffer->get_Size( &have ) ) && SUCCEEDED( buffer->get_Buffer( &data ) ) && data && size <= have;
    if ( ok )
        bytes.assign( reinterpret_cast< char const * >( data ), size );
    buffer->Close();
    buffer->Release();
    return ok;
}

void gPageHostStop()
{
    ++sg_generation;
    sg_DropBuffers();
    if ( sg_controller )
        sg_controller->Close();
    sr_SetWindowsMessageHook( nullptr, nullptr );
    sg_HookCursor( false );
    if ( GetCapture() == sg_window && sg_window )
        ReleaseCapture();
    if ( sg_webview )
        sg_webview->Release();
    if ( sg_controller )
        sg_controller->Release();
    if ( sg_comp )
        sg_comp->Release();
    if ( sg_env )
        sg_env->Release();
    sg_webview = nullptr;
    sg_controller = nullptr;
    sg_comp = nullptr;
    sg_env = nullptr;
    sg_cursor = nullptr;
    if ( sg_dcomp )
        sg_DropTarget();
    if ( sg_web )
        sg_web->Release();
    if ( sg_root )
        sg_root->Release();
    if ( sg_dcomp )
        sg_dcomp->Release();
    sg_web = nullptr;
    sg_root = nullptr;
    sg_dcomp = nullptr;
    sg_visible = false;
    sg_boundsWaiting = false;
    sg_input = false;
    sr_RawKeyboardForPage( false );
    sg_pointer = false;
    sg_error.clear();
    if ( sg_window )
        SetFocus( sg_window );
    sg_state = gPageHost_Off;
}

#elif !defined( __APPLE__ ) && !( defined( __linux__ ) && defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ ) )

// no webview on this system yet: the classic interface. Linux: gPageHostLinux.cpp, macOS: gPageHostMac.mm

bool gPageHostAvailable( std::string & why )
{
    why = "no webview on this system";
    return false;
}

bool gPageHostStart( void *, std::string const &, std::string const & )
{
    return false;
}

gPageHostState gPageHostGetState()
{
    return gPageHost_Off;
}

std::string const & gPageHostError()
{
    static std::string const none;
    return none;
}

void gPageHostPost( std::string const & )
{
}

void gPageHostSetVisible( bool )
{
}

void gPageHostKeepSize( bool )
{
}

void gPageHostSetInput( bool )
{
}

void gPageHostSetPointer( bool )
{
}

void gPageHostSetFullscreen( bool )
{
}

void gPageHostResize( int, int )
{
}

void gPageHostStop()
{
}

void gPageHostOpenUrl( std::string const &, std::string const & )
{
}

#endif
