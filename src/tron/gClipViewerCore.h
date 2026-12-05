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

#ifndef ArmageTron_CLIP_VIEWER_CORE_H
#define ArmageTron_CLIP_VIEWER_CORE_H

// The clip viewer's rules with no game code and no system calls (gClipViewer.h is the rest; tested alone in
// src/test/gClipViewerCore_test.cpp): where its window goes over the game's, when the Esc menu offers CLIPS, when it
// closes by itself (the round ends), and the messages between the game and the viewer.

#include <string>

//! a rectangle in the screen's pixels
struct gClipRect
{
    int x, y, w, h;
};

//! the viewer's window over the game's client area: 5% of it free on each side, at least 640 x 400 where the game's
//! area has that much, never past the game's area
gClipRect gClipViewerPlace( gClipRect const & game );

//! what the game knows of the local player now
struct gClipFacts
{
    bool inGame;         // a network game or Training runs
    bool exclusive;      // a fullscreen window with its own display mode: another window over it would change the mode
    bool cycleAlive;     // the player's cycle lives
    bool inPlay;         // the round is in play (GS_PLAY)

    gClipFacts(): inGame( false ), exclusive( false ), cycleAlive( false ), inPlay( false ) {}
};

//! the Esc menu offers CLIPS: in a game, not an exclusive fullscreen, and no live cycle of the player in play (dead,
//! watching, between rounds)
bool gClipViewerLaneOffered( gClipFacts const & facts );

//! the viewer closes by itself when the round ends: the game leaves play (GS_PLAY), as the page's
//! `round` event "ended" counts it, the match's last round too. Not at a respawn or a join in the round: the end of a
//! round cannot be told in advance, so there is no countdown. Fed once a frame while the viewer shows
class gClipRoundWatch
{
public:
    gClipRoundWatch(): known_( false ), inPlay_( false ) {}

    //! the viewer shows from now: what the round does before is not this showing's
    void Start( bool inPlay ) { known_ = true; inPlay_ = inPlay; }

    //! true when the round left play since the last step and the player wants the close (`autoClose`)
    bool Step( bool inPlay, bool autoClose )
    {
        bool const ended = known_ && inPlay_ && !inPlay;
        known_ = true;
        inPlay_ = inPlay;
        return ended && autoClose;
    }

private:
    bool known_, inPlay_;
};

//! the messages, in the registered window message's wParam (lParam: the value)
enum gClipMessage
{
    // the viewer to the game
    gClipMessage_Hello = 1,    // lParam: the viewer's message window
    gClipMessage_Ready = 2,    // its page is ready: a SHOW shows it at once
    gClipMessage_Shown = 3,
    gClipMessage_Hidden = 4,   // lParam: gClipBack
    gClipMessage_AutoClose = 5,// lParam: the player's new choice (0 or 1)
    gClipMessage_Failed = 6,   // no page could run in the viewer: it quits
    // the game to the viewer
    gClipMessage_Show = 16,    // lParam: the game's window (it can change: a new display mode makes a new one)
    gClipMessage_Hide = 17,    // lParam: gClipBack (gClipBack_Round: the round ended)
    gClipMessage_Quit = 18,
    gClipMessage_Options = 19  // lParam: 1 with auto close on; before each SHOW
};

//! why the viewer hid
enum gClipBack
{
    gClipBack_Player = 0,  // Esc or BACK TO GAME
    gClipBack_Game = 1,    // the game came to the front (a click on it)
    gClipBack_Round = 2    // the round ended (auto close)
};

//! a message's number is one of the list for its side
bool gClipMessageFromViewer( unsigned long long wParam );
bool gClipMessageFromGame( unsigned long long wParam );

//! the --clip-viewer argument: the game's message window as a decimal number, nothing else; 0 on anything else
unsigned long long gClipViewerParseHost( std::string const & text );

#endif
