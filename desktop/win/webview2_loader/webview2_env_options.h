// Test runs pass browser arguments in WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS. Microsoft's loader read that variable. Ours
// does not (README.md), so a test build hands the arguments to the runtime in environment options. Without the variable there are
// no options at all, and the runtime uses its defaults.
//
// Only a test build reads it (AA_DESKTOP_TEST_BUILD, from TEST_BUILD=1 of desktop/win/build_client_win.sh): the variable
// can open a debug port that any local program can drive, so a release build removes it.

#ifndef WEBVIEW2_ENV_OPTIONS_H
#define WEBVIEW2_ENV_OPTIONS_H

#include <windows.h>
#include <objbase.h>

#include <cwchar>
#include <string>

#include "WebView2.h"

class gWebView2EnvOptions : public ICoreWebView2EnvironmentOptions
{
public:
    explicit gWebView2EnvOptions( std::wstring const & arguments ): arguments_( arguments ) {}
    virtual ~gWebView2EnvOptions() {}

    // the runtime also asks for later versions of this interface: it must get a refusal, not this object
    HRESULT STDMETHODCALLTYPE QueryInterface( REFIID id, void ** out ) override
    {
        static IID const options = {0x2fde08a8, 0x1e9a, 0x4766, {0x8c, 0x05, 0x95, 0xa9, 0xce, 0xb9, 0xd1, 0xc5}};
        if ( !out )
            return E_POINTER;
        *out = nullptr;
        if ( !IsEqualIID( id, IID_IUnknown ) && !IsEqualIID( id, options ) )
            return E_NOINTERFACE;
        *out = static_cast< ICoreWebView2EnvironmentOptions * >( this );
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement( &refs_ ); }
    ULONG STDMETHODCALLTYPE Release() override
    {
        ULONG const left = InterlockedDecrement( &refs_ );
        if ( !left )
            delete this;
        return left;
    }

    HRESULT STDMETHODCALLTYPE get_AdditionalBrowserArguments( LPWSTR * value ) override { return Copy( arguments_.c_str(), value ); }
    HRESULT STDMETHODCALLTYPE put_AdditionalBrowserArguments( LPCWSTR ) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE get_Language( LPWSTR * value ) override { return Copy( L"", value ); }
    HRESULT STDMETHODCALLTYPE put_Language( LPCWSTR ) override { return E_NOTIMPL; }
    // the runtime refuses an empty one. This is WebView2's first release: any runtime that starts at all is new enough
    HRESULT STDMETHODCALLTYPE get_TargetCompatibleBrowserVersion( LPWSTR * value ) override { return Copy( L"86.0.616.0", value ); }
    HRESULT STDMETHODCALLTYPE put_TargetCompatibleBrowserVersion( LPCWSTR ) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE get_AllowSingleSignOnUsingOSPrimaryAccount( BOOL * value ) override
    {
        if ( !value )
            return E_POINTER;
        *value = FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE put_AllowSingleSignOnUsingOSPrimaryAccount( BOOL ) override { return E_NOTIMPL; }

private:
    static HRESULT Copy( wchar_t const * text, LPWSTR * value )
    {
        if ( !value )
            return E_POINTER;
        size_t const bytes = ( wcslen( text ) + 1 ) * sizeof( wchar_t );
        *value = static_cast< LPWSTR >( CoTaskMemAlloc( bytes ) );
        if ( !*value )
            return E_OUTOFMEMORY;
        CopyMemory( *value, text, bytes );
        return S_OK;
    }

    std::wstring arguments_;
    LONG refs_ = 1;
};

// The runtime DLL (in our process) and its browser processes also read WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS on their own
// (runtime 157.0.4341.42: --remote-debugging-port came through with no options). So a release build
// removes every WEBVIEW2_* variable from its own environment before the runtime starts.
static inline void gWebView2ClearEnvironment()
{
    wchar_t * const block = GetEnvironmentStringsW();
    if ( !block )
        return;
    std::wstring names;
    for ( wchar_t const * entry = block; *entry; entry += wcslen( entry ) + 1 )
    {
        wchar_t const * const equals = wcschr( entry + 1, L'=' );
        if ( equals && _wcsnicmp( entry, L"WEBVIEW2_", 9 ) == 0 )
            names.append( entry, equals - entry ).push_back( L'\0' );
    }
    FreeEnvironmentStringsW( block );
    for ( wchar_t const * name = names.c_str(); *name; name += wcslen( name ) + 1 )
        SetEnvironmentVariableW( name, nullptr );
}

// Call it just before the runtime starts. nullptr if the variable is not set, and always in a release build, which
// clears the WEBVIEW2_* variables instead. The caller releases the options.
static inline ICoreWebView2EnvironmentOptions * gWebView2OptionsFromEnvironment()
{
#ifndef AA_DESKTOP_TEST_BUILD
    gWebView2ClearEnvironment();
    return nullptr;
#else
    wchar_t const * const name = L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS";
    DWORD const size = GetEnvironmentVariableW( name, nullptr, 0 );
    if ( size <= 1 )
        return nullptr;
    std::wstring arguments( size, L'\0' );
    arguments.resize( GetEnvironmentVariableW( name, &arguments[0], size ) );
    return new gWebView2EnvOptions( arguments );
#endif
}

#endif
