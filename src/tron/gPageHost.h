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

#ifndef ArmageTron_GPAGEHOST_H
#define ArmageTron_GPAGEHOST_H

/* The webview that shows the page over the game window. One small interface; the code behind it
   is per system: WebView2's composition controller on Windows (gPageHostWin32.cpp), the system's WebKitGTK in a
   helper process on Linux (gPageHostLinux.cpp), WKWebView on macOS (gPageHostMac.mm). Other systems have none (the
   functions say so), and those clients play with the classic interface. Text goes both ways as one string
   per message (postMessage), never a blocking call. */

#include <string>

enum gPageHostState
{
    gPageHost_Off,       //!< not started, or none on this system
    gPageHost_Starting,  //!< the webview is on its way
    gPageHost_Up,        //!< the webview runs; the page may still be loading
    gPageHost_Failed,    //!< it could not start: the client goes on without a page
    gPageHost_Ended      //!< it ran and stopped by itself (Linux: the helper process died); gPageHostStart may run again
};

//! can a webview run here at all? If not, why says so in a few words
bool gPageHostAvailable( std::string & why );
//! starts the webview over the window (an SDL_Window) with the page from folder/index.html; its own data goes into
//! dataFolder. Comes up while the message loop runs (gPageHostGetState).
bool gPageHostStart( void * window, std::string const & folder, std::string const & dataFolder );
gPageHostState gPageHostGetState();
//! the reason of gPageHost_Failed
std::string const & gPageHostError();
//! one message to the page
void gPageHostPost( std::string const & text );
//! shown over the game, or taken away from the window entirely (no cost while hidden)
void gPageHostSetVisible( bool visible );
//! the player only watches: a fullscreen window that grew for the page keeps its size when the page hides (Windows)
void gPageHostKeepSize( bool keep );
//! keys and mouse to the page (true) or to the game
void gPageHostSetInput( bool page );
//! the mouse to the page while the keys stay with the game (a choice over a running game, the team bar); the input
//! (gPageHostSetInput) comes first
void gPageHostSetPointer( bool pointer );
//! tells the system the window is fullscreen, so the taskbar stays behind it while the webview has the focus
void gPageHostSetFullscreen( bool fullscreen );
//! the window changed its size
void gPageHostResize( int width, int height );
//! closes the webview and all it holds (its processes end soon after); gPageHostStart may run again
void gPageHostStop();
//! the player's default browser at url (http or https only). In a test build (AA_DESKTOP_TEST_BUILD) a test names a
//! command of its own instead, which gets the url; other builds ignore testCommand
void gPageHostOpenUrl( std::string const & url, std::string const & testCommand );

//! the page's messages (gBrowserDesktop.cpp); runs inside the message loop, so it only queues
void gPageHostOnMessage( std::string const & text );

/* Bytes from the page (a replay's record file) without a text copy: WebView2's shared buffers on Windows. Elsewhere
   there are none (gBrowserDesktop.cpp has the stand-ins), and the page sends base64 in one message. */
//! the page can write into buffers the game makes
bool gPageHostSharedBuffers();
//! makes a buffer of size bytes and gives it to the page (its additionalData {"id":id}); false if it could not
bool gPageHostShareBuffer( int id, size_t size );
//! the first size bytes the page wrote into buffer id, which then goes; false without such a buffer
bool gPageHostTakeBuffer( int id, size_t size, std::string & bytes );

//! the system's Save dialog over the window for a video (name proposed, in the player's Videos folder); false when the
//! player cancels or there is none. path is UTF-8
bool gPageHostSaveFile( std::string const & name, std::string & path );
//! moves a file (UTF-8 paths) to another place, over a file there, across drives too
bool gPageHostMoveFile( std::string const & from, std::string const & to );

#endif
