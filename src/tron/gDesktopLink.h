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

#ifndef ArmageTron_GDESKTOPLINK_H
#define ArmageTron_GDESKTOPLINK_H

/* The desktop client's links: retrocycles://clip/<token>, retrocycles://replay/<token>, retrocycles://pickup/<match> and
   the Tournaments paths (retrocycles://tournaments[/team|/teams][/<slug>]), and the invites: retrocycles://join/<server id>
   and retrocycles://connect/<host:port>, each with /<invite code> after it if the sender has one. A server id is the
   platform's (A-Z a-z 0-9, then also . _ -, at most 64); host:port is a name, an IPv4 address or an IPv6 address in
   brackets, and a port; an invite code is a-z 0-9 _ -, at most 32. A connect link only fills Direct Connect's address on
   the page, it never joins. The system hands one to the launcher (desktop/launcher/launcher.c),
   which gives the page's path to the running game (gDesktopLinkWin32.cpp) or starts the game with --open <path>; the
   page goes there (web/page/src/desktopRoute.ts). A link is input from anywhere: only these routes pass, with tokens of
   A-Z a-z 0-9 _ - and their lengths, no query, no fragment, no other character. Plain C: the launcher has no C++. */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* text: a retrocycles: link (the scheme in any case, "//" after it optional, one "/" at the end allowed) or the page's
   path itself ("/clip/<token>"). On success the page's path is in out (NUL ended, at most size - 1 characters) and
   the result is 1; else 0 and out is empty. */
int gDesktopLinkRoute( char const * text, char * out, size_t size );

/* the Windows handoff: the class name of the running game's message window, and the WM_COPYDATA tag its path has */
#define GDESKTOP_LINK_WINDOW_CLASS "RetrocyclesLinks"
#define GDESKTOP_LINK_COPYDATA 0x52434c4bu /* "RCLK" */

#ifdef __cplusplus
}

#include <string>

// the game's end (gDesktopLinkWin32.cpp, page host builds): the path of the last link given (by --open on the command line
// or, on Windows, by the launcher to the running game's message window) and whether the window should come forward
//! on Windows: the message window the launcher finds; elsewhere nothing yet (a second launcher starts a second game)
void gDesktopLinkListen();
//! the path waiting for the page, "" if none
std::string const & gDesktopLinkPending();
void gDesktopLinkDone();
//! true once after a link came to the running game: its window comes forward
bool gDesktopLinkTakeRaise();
#endif

#endif
