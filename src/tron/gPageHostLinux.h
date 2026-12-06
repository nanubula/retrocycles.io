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

#ifndef ArmageTron_GPAGEHOSTLINUX_H
#define ArmageTron_GPAGEHOSTLINUX_H

/* The page over the game on Linux: the system's WebKitGTK 4.1 in a helper process,
   retrocycles-page-host (desktop/linux/page-host). The game side is gPageHostLinux.cpp, the install screen for a system
   without WebKitGTK gPageInstallLinux.cpp.

   The two processes share one socket and one block of shared memory. A message is one type byte, a 4-byte length in
   the machine's order, then the bytes. The page's frames go through the shared memory (BGRA, premultiplied alpha, rows
   at the frame's width); the socket says which rows changed, and the game's ack frees the memory for the next frame.
   This header has no game code in it: the helper includes it too. */

#include <cstdint>
#include <string>
#include <vector>

// the largest page frame; a bigger window stretches it
static int const gPageWireMaxWidth = 3840, gPageWireMaxHeight = 2160;
static size_t const gPageWireShmBytes = size_t( gPageWireMaxWidth ) * gPageWireMaxHeight * 4;

// the helper's exit codes the game tells apart (127: the loader found no WebKitGTK)
static int const gPageWireExitMissing = 127, gPageWireExitWebProcess = 4;

// the helpers beside the game: one for WebKitGTK 4.1 (libsoup 3), and one for the WebKitGTK 4.0 (libsoup 2) of older
// systems such as Ubuntu 20.04 and Debian 11, from the same source. The game takes the 4.1 one when its libraries are there
static char const * const gPageWireHelper = "retrocycles-page-host";
static char const * const gPageWireHelperOlder = "retrocycles-page-host-4.0";

// WebKit's sandbox: its web process and D-Bus proxy run in bubblewrap, at the paths the distributions' WebKitGTK is
// built with
static char const * const gPageWireBwrap = "/usr/bin/bwrap";
static char const * const gPageWireDBusProxy = "/usr/bin/xdg-dbus-proxy";

enum gPageWireType : char
{
    // game to helper
    gPageWire_Post = 'P',    //!< one message to the page
    gPageWire_Visible = 'V', //!< 1 byte: shown (1) or hidden (0); hidden draws nothing
    gPageWire_Focus = 'G',   //!< 1 byte: the page has the keys
    gPageWire_Key = 'K',     //!< gPageWireKey
    gPageWire_Motion = 'M',  //!< gPageWireMouse
    gPageWire_Button = 'B',  //!< gPageWireMouse
    gPageWire_Wheel = 'W',   //!< gPageWireMouse
    gPageWire_Resize = 'R',  //!< two int32: width, height
    gPageWire_Ack = 'a',     //!< the last frame is copied
    // helper to game
    gPageWire_Hello = 'h',   //!< the helper's libraries loaded: WebKitGTK's version
    gPageWire_Loaded = 'L',  //!< the page finished loading
    gPageWire_Frame = 'f',   //!< gPageWireFrame: rows of the frame in the shared memory
    gPageWire_Message = 'm', //!< one message from the page
    gPageWire_Url = 'u',     //!< a link for the player's own browser
    gPageWire_Log = 'l'      //!< a line for the game's log
};

struct gPageWireKey
{
    uint32_t keyval;   //!< GDK keyval (an X keysym)
    uint32_t state;    //!< GDK modifier mask
    uint32_t time;     //!< ms
    uint16_t hardware; //!< the X keycode
    uint8_t down;
    uint8_t modifier;  //!< the key is Shift, Ctrl or Alt
};

struct gPageWireMouse
{
    int32_t x, y;     //!< in page pixels
    int32_t button;   //!< 1 left, 2 middle, 3 right
    int32_t down;
    int32_t clicks;
    float dx, dy;     //!< the wheel
};

struct gPageWireFrame
{
    int32_t width, height; //!< the whole frame
    int32_t firstRow, rows; //!< what changed, at full width
};

//! one message, framed
void gPageWireAppend( std::string & out, char type, void const * bytes, uint32_t length );

//! the messages in a byte stream, in order, as they come in pieces
class gPageWireReader
{
public:
    void Add( char const * bytes, size_t length );
    //! the next whole message; false: none yet
    bool Next( char & type, std::string & bytes );
    //! a length that cannot be real: the other side is broken
    bool Broken() const { return broken_; }
private:
    std::string buffer_;
    size_t at_ = 0;
    bool broken_ = false;
};

//! whether the system /etc/os-release describes has only WebKitGTK 4.0 in its packages (Ubuntu 20.04 and the
//! distributions made from it, Debian 11): its WebKitGTK is the older helper's
bool gPageWireOlderWebKit( std::string const & osRelease );
//! what installs WebKitGTK on the system /etc/os-release describes (its text): 4.1, or 4.0 where the packages have
//! only that; empty if the family is unknown
std::string gPageWireInstallCommand( std::string const & osRelease );
//! the command for each family the install screen lists, one "Name: command" per line
std::string gPageWireInstallCommands();

//! whether WebKit's web process gets its own network namespace: yes, except on an X display that is not local
//! (DISPLAY does not start with ':'), which it reaches over the network
bool gPageWireSandboxUnshareNet( bool x11, char const * display );
//! the bubblewrap command that tries what WebKit's sandbox needs: the namespaces of its web process and D-Bus proxy,
//! the mounts it cannot do without, and the program `run` inside. Exit 0: the sandbox can run
std::vector< std::string > gPageWireSandboxProbe( std::string const & run, bool unshareNet );

// ---- the game's side (gPageHostLinux.cpp, gPageInstallLinux.cpp) -------------------------------------------------

//! the helper cannot start because a library is missing: the install screen applies
bool gPageHostLinuxLibraryMissing();
//! the library the loader did not find, as it says (libwebkit2gtk-4.1.so.0 or libwebkit2gtk-4.0.so.37), or empty
std::string const & gPageHostLinuxMissingName();
//! looks for the helper and its libraries again (after an install)
void gPageHostLinuxCheckAgain();
//! the command for this system, or empty
std::string gPageHostLinuxInstallCommand();
//! puts text on the system's clipboard
void gPageHostLinuxCopy( std::string const & text );

//! the install screen in the classic menus: true if the page can run when it closes
bool gPageHostLinuxInstallScreen();
class uMenu;
class uMenuItem;
//! the main menu's way to the install screen while the library is missing, or NULL
uMenuItem * gPageHostLinuxMenuItem( uMenu * menu );
//! the install screen found the library: the page should start now (asks once)
bool gPageHostLinuxRetryWanted();

#endif
