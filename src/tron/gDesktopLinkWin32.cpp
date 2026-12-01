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

/* The game's end of the retrocycles:// links (gDesktopLink.h). A link comes as --open <path> on the command line (the
   launcher started the game for it) or, on Windows, from a second launcher while this game runs: that one finds the
   message-only window of class GDESKTOP_LINK_WINDOW_CLASS and sends the path in a WM_COPYDATA, after it allowed this
   process to take the foreground. Each path is checked again here. gBrowserDesktop.cpp gives the path to the page once
   it is ready and no game runs, and brings the window forward when a link came. */

#include "gDesktopLink.h"
#include "gBrowser.h"

#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )

#include "tCommandLine.h"
#include "tString.h"

#include <cstdio>

#ifdef WIN32
#ifndef WINVER
#define WINVER 0x0A00
#endif
#include <windows.h>
#endif

namespace
{
std::string s_pending;
bool s_raise = false;

bool Take( char const * text, bool raise )
{
    char path[400];
    if ( !gDesktopLinkRoute( text, path, sizeof( path ) ) )
    {
        printf( "NATIVE: link refused\n" );
        fflush( stdout );
        return false;
    }
    s_pending = path;
    s_raise = s_raise || raise;
    printf( "NATIVE: link to %s\n", path );
    fflush( stdout );
    return true;
}

class gLinkCommandLineAnalyzer : public tCommandLineAnalyzer
{
    bool DoAnalyze( tCommandLineParser & parser, int pass ) override
    {
        if ( pass > 0 )
            return false;
        tString value;
        if ( !parser.GetOption( value, "--open" ) )
            return false;
        Take( static_cast< char const * >( value ), false );
        return true;
    }

    void DoHelp( std::ostream & s ) override
    {
        s << "--open <path>                : the page opens this path (a clip, a share link, a tournament, an invite) when it is ready\n";
    }
};
gLinkCommandLineAnalyzer s_analyzer;

#ifdef WIN32
LRESULT CALLBACK LinkWindow( HWND window, UINT message, WPARAM w, LPARAM l )
{
    if ( message == WM_COPYDATA )
    {
        COPYDATASTRUCT const * data = reinterpret_cast< COPYDATASTRUCT const * >( l );
        if ( !data || data->dwData != GDESKTOP_LINK_COPYDATA || !data->lpData || data->cbData == 0 || data->cbData > 400 )
            return FALSE;
        std::string text( static_cast< char const * >( data->lpData ), data->cbData );
        while ( !text.empty() && text.back() == 0 )
            text.pop_back();
        if ( text.find( '\0' ) != std::string::npos )
            return FALSE;
        return Take( text.c_str(), true ) ? TRUE : FALSE;
    }
    return DefWindowProcW( window, message, w, l );
}
#endif
}

void gDesktopLinkListen()
{
#ifdef WIN32
    static bool done = false;
    if ( done )
        return;
    done = true;
    WNDCLASSW type;
    ZeroMemory( &type, sizeof( type ) );
    type.lpfnWndProc = &LinkWindow;
    type.hInstance = GetModuleHandleW( nullptr );
    type.lpszClassName = L"" GDESKTOP_LINK_WINDOW_CLASS;
    // the messages come through the game's own message loop (SDL's, on this thread)
    if ( !RegisterClassW( &type ) || !CreateWindowExW( 0, type.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, type.hInstance, nullptr ) )
    {
        printf( "NATIVE: no link window (%lu): links start another game\n", GetLastError() );
        fflush( stdout );
    }
#endif
}

std::string const & gDesktopLinkPending()
{
    return s_pending;
}

void gDesktopLinkDone()
{
    s_pending.clear();
}

bool gDesktopLinkTakeRaise()
{
    bool const raise = s_raise;
    s_raise = false;
    return raise;
}

#endif
