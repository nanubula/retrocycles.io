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

#ifndef ArmageTron_CLIP_VIEWER_H
#define ArmageTron_CLIP_VIEWER_H

// Clips in a game: the Esc menu's CLIPS starts a second copy of the game in a replay-only mode, the clip
// viewer, over the game window: the page's Replays (web/page/src/ClipViewerApp.tsx, RecentGames.tsx) with the real
// replay and its clip tools, while the game stays connected and keeps drawing. One engine cannot do both: a replay
// rebuilds the world. The viewer shares the page's storage (the same WebView2 user data folder: one browser
// process for both), so it lists the rounds and clip drafts the game's page saved.
// The viewer stays loaded and hidden after its first use, until the game leaves its session or quits: the next CLIPS
// shows it at once. Messages between the two: a registered window message between two message-only windows, posted,
// never sent (neither side waits for the other). The rules are in gClipViewerCore.h. Windows only; elsewhere nothing is
// offered.

#include <string>

namespace gClipViewer
{
//! this process is the clip viewer (--clip-viewer)
bool Viewer();

//! the viewer can run here at all (Windows, and this is the game, not the viewer)
bool Supported();

// ---- the game's side

//! the Esc menu offers CLIPS now (gClipViewerLaneOffered with the game's facts)
bool Offered();
//! CLIPS: shows the viewer, after starting it the first time
void Open();
//! the viewer is over the game (or on its way there): the game window's focus loss is not a deactivation
bool Shown();

// ---- the viewer's side

//! the page's way back to the game (Esc, BACK TO GAME)
void Back();
//! the page's auto close switch: the game keeps the setting
void SetAutoClose( bool on );
//! the page in the viewer is ready to show
void PageReady();
//! the viewer is hidden: its frames can wait (gBrowserHostFrameEnd)
bool Idle();
//! the viewer's events to its page (`_viewer`)
void SetSink( void ( *post )( char const * type, std::string const & json ) );

// ---- both

//! once per frame of the desktop loop: the messages, the end of the round, of the session or of the game
void Frame();
//! the game quits: the viewer goes too
void Stop();
//! the viewer had no page: it tells the game and quits
void ViewerFailed();
//! a test build: the game's device session entry (DESKTOP_SESSION_STORE, which no file keeps), given to the viewer on
//! its command line; empty in a release and in the game
std::string const & TestSessionStore();
}

#endif
