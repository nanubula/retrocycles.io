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

// The Windows taskbar's view of an installed desktop client: gDesktopTaskbar.h says why.

#include "gDesktopTaskbar.h"

#if defined( WIN32 ) && defined( AA_SDL3 ) && !defined( __EMSCRIPTEN__ )

#include "rScreen.h"
#include "rSDL.h"

#include <cstdio>
#include <cstring>
#include <string>

#ifndef WINVER
#define WINVER 0x0A00
#endif
#include <windows.h>
#include <objbase.h>
#include <propidl.h>
#include <propsys.h>

namespace
{
// <install> of an install or a portable folder (app\release.txt beside the exe), else empty
std::wstring s_root;
// <install>\Retrocycles.exe (an older Classic install: Retrocycles Classic.exe), else empty
std::wstring s_launcher;

bool Exists( std::wstring const & path )
{
    return GetFileAttributesW( path.c_str() ) != INVALID_FILE_ATTRIBUTES;
}

void FindInstall()
{
    wchar_t exe[MAX_PATH * 4];
    DWORD const length = GetModuleFileNameW( nullptr, exe, sizeof( exe ) / sizeof( exe[0] ) );
    if ( length == 0 || length >= sizeof( exe ) / sizeof( exe[0] ) )
        return;
    std::wstring const path( exe, length );
    size_t const slash = path.find_last_of( L"\\/" );
    if ( slash == std::wstring::npos )
        return;
    std::wstring const folder = path.substr( 0, slash );
    size_t const up = folder.find_last_of( L"\\/" );
    if ( up == std::wstring::npos || _wcsicmp( folder.substr( up + 1 ).c_str(), L"app" ) != 0 || !Exists( folder + L"\\release.txt" ) )
        return;
    s_root = folder.substr( 0, up );
    for ( wchar_t const * name : { L"Retrocycles.exe", L"Retrocycles Classic.exe" } )
        if ( Exists( s_root + L"\\" + name ) )
        {
            s_launcher = s_root + L"\\" + name;
            break;
        }
}

// this process's command line after the program's own name, as the system gave it
std::wstring ArgumentsTail()
{
    wchar_t const * line = GetCommandLineW();
    if ( *line == L'"' )
    {
        ++line;
        while ( *line && *line != L'"' )
            ++line;
        if ( *line )
            ++line;
    }
    else
        while ( *line && *line != L' ' && *line != L'\t' )
            ++line;
    while ( *line == L' ' || *line == L'\t' )
        ++line;
    return line;
}

// the launcher, with this start's arguments: true if it runs
bool StartLauncher()
{
    std::wstring line = L"\"" + s_launcher + L"\"";
    std::wstring const tail = ArgumentsTail();
    if ( !tail.empty() )
        line += L" " + tail;
    STARTUPINFOW info;
    ZeroMemory( &info, sizeof( info ) );
    info.cb = sizeof( info );
    PROCESS_INFORMATION process;
    if ( !CreateProcessW( s_launcher.c_str(), &line[0], nullptr, nullptr, FALSE, 0, nullptr, s_root.c_str(), &info, &process ) )
        return false;
    CloseHandle( process.hThread );
    CloseHandle( process.hProcess );
    return true;
}

// shell32's functions for the taskbar ID, looked up: the headers ask for Windows 7 macros the rest of the build does not set
typedef HRESULT ( WINAPI * SetProcessIdFn )( PCWSTR );
typedef HRESULT ( WINAPI * WindowStoreFn )( HWND, REFIID, void ** );

FARPROC Shell32( char const * name )
{
    HMODULE const shell = GetModuleHandleW( L"shell32.dll" ) ? GetModuleHandleW( L"shell32.dll" ) : LoadLibraryW( L"shell32.dll" );
    return shell ? GetProcAddress( shell, name ) : nullptr;
}

// System.AppUserModel.* (propkey.h): ID 5, RelaunchCommand 2, RelaunchIconResource 3, RelaunchDisplayNameResource 4
PROPERTYKEY Key( DWORD id )
{
    PROPERTYKEY key;
    key.fmtid = { 0x9F4C2855, 0x9F79, 0x4B39, { 0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3 } };
    key.pid = id;
    return key;
}

bool Put( IPropertyStore * store, DWORD id, std::wstring const & text )
{
    PROPVARIANT value;
    PropVariantInit( &value );
    size_t const bytes = ( text.size() + 1 ) * sizeof( wchar_t );
    value.pwszVal = static_cast< LPWSTR >( CoTaskMemAlloc( bytes ) );
    if ( !value.pwszVal )
        return false;
    memcpy( value.pwszVal, text.c_str(), bytes );
    value.vt = VT_LPWSTR;
    PROPERTYKEY const key = Key( id );
    bool const ok = SUCCEEDED( store->SetValue( key, value ) );
    PropVariantClear( &value );
    return ok;
}

// the game window's taskbar ID, and the launcher as the program a pin of it starts. After each screen mode change: SDL may
// have made a new window.
void TagWindow()
{
    static HWND tagged = nullptr;
    if ( s_launcher.empty() || !sr_window )
        return;
    HWND const window = static_cast< HWND >( SDL_GetPointerProperty( SDL_GetWindowProperties( sr_window ), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr ) );
    if ( !window || window == tagged )
        return;
    WindowStoreFn const storeFor = reinterpret_cast< WindowStoreFn >( Shell32( "SHGetPropertyStoreForWindow" ) );
    if ( !storeFor )
        return;
    IPropertyStore * store = nullptr;
    if ( FAILED( storeFor( window, IID_IPropertyStore, reinterpret_cast< void ** >( &store ) ) ) || !store )
        return;
    bool const ok = Put( store, 2, L"\"" + s_launcher + L"\"" ) && Put( store, 3, s_launcher + L",0" ) && Put( store, 4, L"Retrocycles" ) &&
                    Put( store, 5, L"" GDESKTOP_TASKBAR_ID ) && SUCCEEDED( store->Commit() );
    store->Release();
    if ( ok )
        tagged = window;
    printf( "NATIVE: taskbar %s\n", ok ? "window tagged" : "window not tagged" );
    fflush( stdout );
}

rCallbackAfterScreenModeChange s_tagWindow( &TagWindow );
}

bool gDesktopTaskbarEarly( int argc, char ** argv )
{
    FindInstall();
    if ( s_launcher.empty() )
        return false;

    // the launcher always gives the folders first; a pin of the game's own window, made before it had a taskbar ID, gives
    // no argument at all. Only that start goes on through the launcher: one with arguments of its own (a support person's
    // --version, a test's folders) is someone's deliberate run of this exe, and stays one.
    (void)argv;
    if ( argc == 1 && StartLauncher() )
        return true;

    SetProcessIdFn const setId = reinterpret_cast< SetProcessIdFn >( Shell32( "SetCurrentProcessExplicitAppUserModelID" ) );
    if ( setId )
        setId( L"" GDESKTOP_TASKBAR_ID );
    return false;
}

#else

bool gDesktopTaskbarEarly( int, char ** )
{
    return false;
}

#endif
