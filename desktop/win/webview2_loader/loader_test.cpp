// The loader's own test, with a window that is never shown. The same calls as gPageHostWin32.cpp.
//   loader_test real <data folder> [debug port] [hold seconds]    version, environment, Environment3, composition controller
//   loader_test plant-control                                     loads WebView2Loader.dll on purpose: the planted DLL works
//   loader_test sim-<case> <data folder>                          the registry of a PC without a good runtime, this process only
// Cases, and what must happen: none, stale, old: no version, and a creation that fails. junk, noentry: a version, and a
// creation that fails. good: a version (the simulation does read the registry). Exit code 0: as expected.
#include <windows.h>
#include <objbase.h>
#include <winhttp.h>
#include <cstdio>
#include <string>

#include "webview2_loader.hh"
#include "webview2_env_options.h"

static webview::detail::mswebview2::loader sg_loader;
static HWND sg_window;
static int sg_stage = 0;
static int sg_port = 0, sg_hold = 0;

static IID const sg_iidEnvironment3 = {0x80a22ae3, 0xbe7c, 0x4ce2, {0xaf, 0xe1, 0x5a, 0x50, 0x05, 0x6c, 0xde, 0xeb}};

template < class I > struct Base : I
{
    ULONG rc = 1;
    HRESULT STDMETHODCALLTYPE QueryInterface( REFIID, void ** p ) override
    {
        *p = this;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++rc; }
    ULONG STDMETHODCALLTYPE Release() override { return --rc; }
};

struct CompDone : Base< ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler >
{
    HRESULT STDMETHODCALLTYPE Invoke( HRESULT hr, ICoreWebView2CompositionController * c ) override
    {
        printf( "composition controller hr=0x%08lx %s\n", (unsigned long)hr, c ? "ok" : "null" );
        fflush( stdout );
        sg_stage = ( SUCCEEDED( hr ) && c ) ? 2 : -2;
        if ( c )
            c->AddRef();
        PostQuitMessage( 0 );
        return S_OK;
    }
} sg_compDone;

struct EnvDone : Base< ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler >
{
    HRESULT STDMETHODCALLTYPE Invoke( HRESULT hr, ICoreWebView2Environment * e ) override
    {
        printf( "environment hr=0x%08lx %s\n", (unsigned long)hr, e ? "ok" : "null" );
        fflush( stdout );
        if ( !e )
        {
            sg_stage = -1;
            PostQuitMessage( 0 );
            return S_OK;
        }
        e->AddRef();
        PWSTR v = nullptr;
        e->get_BrowserVersionString( &v );
        if ( v )
            printf( "environment version %ls\n", v );
        ICoreWebView2Environment3 * e3 = nullptr;
        HRESULT const q = e->QueryInterface( sg_iidEnvironment3, reinterpret_cast< void ** >( &e3 ) );
        printf( "Environment3 hr=0x%08lx\n", (unsigned long)q );
        fflush( stdout );
        if ( !e3 )
        {
            sg_stage = -1;
            PostQuitMessage( 0 );
            return S_OK;
        }
        sg_stage = 1;
        HRESULT const c = e3->CreateCoreWebView2CompositionController( sg_window, &sg_compDone );
        printf( "create call hr=0x%08lx\n", (unsigned long)c );
        fflush( stdout );
        return S_OK;
    }
} sg_envDone;

static HRESULT Create( wchar_t const * data )
{
    ICoreWebView2EnvironmentOptions * options = gWebView2OptionsFromEnvironment();
    printf( "options: %s\n", options ? "from the variable" : "none" );
    HRESULT const h = sg_loader.create_environment_with_options( data, options, &sg_envDone );
    if ( options )
        options->Release();
    printf( "create environment call hr=0x%08lx\n", (unsigned long)h );
    fflush( stdout );
    return h;
}

static bool Version()
{
    LPWSTR t = nullptr;
    HRESULT const h = sg_loader.get_available_browser_version_string( &t );
    printf( "version hr=0x%08lx %ls\n", (unsigned long)h, t ? t : L"(none)" );
    fflush( stdout );
    bool const ok = SUCCEEDED( h ) && t;
    if ( t )
        CoTaskMemFree( t );
    return ok;
}

static void AskDebugPort()
{
    std::string body;
    HINTERNET const s = WinHttpOpen( L"loader_test", WINHTTP_ACCESS_TYPE_NO_PROXY, nullptr, nullptr, 0 );
    HINTERNET const c = s ? WinHttpConnect( s, L"127.0.0.1", static_cast< INTERNET_PORT >( sg_port ), 0 ) : nullptr;
    HINTERNET const r = c ? WinHttpOpenRequest( c, L"GET", L"/json/version", nullptr, nullptr, nullptr, 0 ) : nullptr;
    if ( r && WinHttpSendRequest( r, nullptr, 0, nullptr, 0, 0, 0 ) && WinHttpReceiveResponse( r, nullptr ) )
    {
        char buffer[ 512 ];
        DWORD got = 0;
        while ( WinHttpReadData( r, buffer, sizeof( buffer ), &got ) && got )
            body.append( buffer, got );
    }
    printf( "debug port %d: %s\n", sg_port, body.empty() ? "NO ANSWER" : body.substr( 0, 120 ).c_str() );
    fflush( stdout );
    if ( body.empty() )
        sg_stage = -3;
}

static bool Fake( HKEY root, wchar_t const * value )
{
    HKEY key = nullptr;
    wchar_t const * const sub = L"SOFTWARE\\Microsoft\\EdgeUpdate\\ClientState\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}";
    if ( RegCreateKeyExW( root, sub, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, nullptr ) != ERROR_SUCCESS )
        return false;
    RegSetValueExW( key, L"EBWebView", 0, REG_SZ, reinterpret_cast< BYTE const * >( value ), static_cast< DWORD >( ( wcslen( value ) + 1 ) * sizeof( wchar_t ) ) );
    RegCloseKey( key );
    return true;
}

static wchar_t const * const sg_testKey = L"Software\\RetrocyclesLoaderTest";

static void EndSimulation()
{
    RegOverridePredefKey( HKEY_LOCAL_MACHINE, nullptr );
    RegOverridePredefKey( HKEY_CURRENT_USER, nullptr );
    RegDeleteTreeW( HKEY_CURRENT_USER, sg_testKey );
}

// a real runtime's path, from the real registry, before the simulation starts
static std::wstring RealRuntime()
{
    wchar_t const * const sub = L"SOFTWARE\\Microsoft\\EdgeUpdate\\ClientState\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}";
    for ( HKEY root : { HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER } )
    {
        webview::detail::reg_key key( root, sub, 0, KEY_READ | KEY_WOW64_32KEY );
        if ( key.is_open() )
        {
            std::wstring const value = key.query_string( L"EBWebView" );
            if ( !value.empty() )
                return value;
        }
    }
    return std::wstring();
}

static int Simulate( std::string const & name, std::wstring const & data )
{
    std::wstring const real = RealRuntime();
    RegDeleteTreeW( HKEY_CURRENT_USER, sg_testKey );
    HKEY machine = nullptr, user = nullptr;
    RegCreateKeyExW( HKEY_CURRENT_USER, ( std::wstring( sg_testKey ) + L"\\m" ).c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &machine, nullptr );
    RegCreateKeyExW( HKEY_CURRENT_USER, ( std::wstring( sg_testKey ) + L"\\u" ).c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &user, nullptr );
    if ( !machine || !user )
    {
        printf( "no test key\n" );
        return 3;
    }

    std::wstring const folder = data + L"\\rt\\157.0.4341.42";
    bool wantVersion = false;
    if ( name == "stale" )
        Fake( machine, ( data + L"\\gone\\157.0.4341.42" ).c_str() );
    else if ( name == "old" )
        Fake( machine, ( data + L"\\rt\\100.0.1000.0" ).c_str() );
    else if ( name == "junk" || name == "noentry" )
    {
        Fake( user, folder.c_str() );
        wantVersion = true;
    }
    else if ( name == "good" )
    {
        Fake( user, real.c_str() );
        wantVersion = true;
    }
    else if ( name != "none" )
        return 3;

    RegOverridePredefKey( HKEY_LOCAL_MACHINE, machine );
    RegOverridePredefKey( HKEY_CURRENT_USER, user );
    bool const version = Version();
    bool created = false;
    if ( name != "good" )
    {
        HRESULT const h = Create( data.c_str() );
        created = SUCCEEDED( h );
        // a call that says yes must answer through the handler: the client would wait for it
        printf( "handler ran: %s\n", sg_stage ? "yes" : "no" );
    }
    EndSimulation();
    bool const ok = version == wantVersion && !created;
    printf( "sim-%s: %s\n", name.c_str(), ok ? "AS EXPECTED" : "WRONG" );
    fflush( stdout );
    return ok ? 0 : 1;
}

int main( int argc, char ** argv )
{
    SetErrorMode( SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX );
    std::string const mode = argc > 1 ? argv[ 1 ] : "";
    if ( mode == "plant-control" )
    {
        HMODULE const m = LoadLibraryW( L"WebView2Loader.dll" );
        printf( "plant control: %s\n", m ? "loaded" : "not there" );
        return m ? 0 : 1;
    }
    if ( argc < 3 )
    {
        printf( "usage: see the top of loader_test.cpp\n" );
        return 2;
    }
    wchar_t data[ MAX_PATH ];
    MultiByteToWideChar( CP_UTF8, 0, argv[ 2 ], -1, data, MAX_PATH );
    CoInitializeEx( nullptr, COINIT_APARTMENTTHREADED );
    if ( mode.rfind( "sim-", 0 ) == 0 )
        return Simulate( mode.substr( 4 ), data );

    sg_port = argc > 3 ? atoi( argv[ 3 ] ) : 0;
    sg_hold = argc > 4 ? atoi( argv[ 4 ] ) : 0;
    if ( !Version() )
        return 1;
    WNDCLASSA wc{};
    wc.lpfnWndProc = DefWindowProcA;
    wc.lpszClassName = "t";
    wc.hInstance = GetModuleHandle( nullptr );
    RegisterClassA( &wc );
    // never shown
    sg_window = CreateWindowExA( WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, "t", "t", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, wc.hInstance, nullptr );
    if ( FAILED( Create( data ) ) )
        return 1;
    SetTimer( nullptr, 1, 30000, nullptr );
    MSG msg;
    while ( GetMessage( &msg, nullptr, 0, 0 ) > 0 )
    {
        if ( msg.message == WM_TIMER )
        {
            printf( "timeout stage=%d\n", sg_stage );
            break;
        }
        TranslateMessage( &msg );
        DispatchMessage( &msg );
    }
    if ( sg_stage == 2 && sg_port )
        AskDebugPort();
    printf( "WebView2Loader.dll in this process: %s\n", GetModuleHandleW( L"WebView2Loader.dll" ) ? "YES" : "no" );
    printf( "result stage=%d\n", sg_stage );
    fflush( stdout );
    if ( sg_hold )
        Sleep( sg_hold * 1000 );
    TerminateProcess( GetCurrentProcess(), sg_stage == 2 ? 0 : 1 );
    return 0;
}
