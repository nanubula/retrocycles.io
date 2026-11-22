// A test runtime for the real client: stands in for EmbeddedBrowserWebView.dll. RC_STUB_RUNTIME says what it does.
//   silent: takes the call and never answers. refuse (or nothing): the call fails. fail: answers with a failure.
#include <windows.h>

__declspec( dllexport ) HRESULT STDMETHODCALLTYPE CreateWebViewEnvironmentWithOptionsInternal( BOOL check, int kind, PCWSTR data, IUnknown * options, IUnknown * handler )
{
    (void)check;
    (void)kind;
    (void)data;
    (void)options;
    char what[ 16 ] = "";
    GetEnvironmentVariableA( "RC_STUB_RUNTIME", what, sizeof( what ) );
    if ( !lstrcmpA( what, "silent" ) )
        return S_OK;
    if ( !lstrcmpA( what, "fail" ) )
    {
        // Invoke is the first method after IUnknown's three
        typedef HRESULT ( STDMETHODCALLTYPE * Invoke )( IUnknown *, HRESULT, void * );
        void ** table = *(void ***)handler;
        ( (Invoke)table[ 3 ] )( handler, E_FAIL, NULL );
        return S_OK;
    }
    return E_FAIL;
}
