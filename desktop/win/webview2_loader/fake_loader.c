// A test DLL: proves whether anything loaded it. On load it writes "<its own path>.loaded". It has no WebView2 exports.
// The test plants it as WebView2Loader.dll, and as a runtime DLL with no entry point.
#include <windows.h>

BOOL WINAPI DllMain( HINSTANCE self, DWORD why, LPVOID reserved )
{
    (void)reserved;
    if ( why == DLL_PROCESS_ATTACH )
    {
        wchar_t path[ MAX_PATH + 16 ];
        DWORD const n = GetModuleFileNameW( self, path, MAX_PATH );
        if ( n && n < MAX_PATH )
        {
            lstrcatW( path, L".loaded" );
            HANDLE const f = CreateFileW( path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
            if ( f != INVALID_HANDLE_VALUE )
                CloseHandle( f );
        }
    }
    return TRUE;
}
