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

#ifndef ArmageTron_MATCH_PAUSE_H
#define ArmageTron_MATCH_PAUSE_H

// Room commands for organized matches: MATCH_PAUSE holds the game time in the middle of a
// round (the timer speed goes to 0, which every client follows), and play goes on only after
// a ready check: every human player present types /ready, or the organizer forces the start.
// READY_CHECK_NEW_MATCH 1 runs the same check in the countdown of each match's first round.

#include "defs.h"

class tString;
class ePlayerNetID;

//! server: true while MATCH_PAUSE or a ready check holds the game (gGame skips Analysis)
bool sg_MatchHeld();

//! server, every GS_PLAY frame: holds the timer, runs the ready check and the messages
void sg_MatchPauseTimestep( REAL gameTime );

//! server, when a round enters GS_PLAY. holdAt: the game time to hold a ready check at
//! (in the countdown, after the clients start to draw the grid)
void sg_MatchPauseRoundStarted( bool newMatch, REAL holdAt );

//! server: ends a pause or a ready check at once, with no countdown (KILL_ALL, DECLARE_ROUND_WINNER:
//! the round's end needs the winner check, which a held match skips)
void sg_MatchPauseEnd();

//! server: the chat commands /ready, /unready and /notready. Returns false for other commands.
bool sg_MatchPauseChat( ePlayerNetID * p, tString const & command );

//! server: a player's client leaves (time-out, quit) while the match is held. True: the player keeps
//! its place (team, cycle, score) until play goes on or the same account comes back, and the caller
//! leaves the player and its cycle in the game. The player and its cycle both ask; the answer is the same.
bool sg_MatchPauseKeepLeaver( ePlayerNetID * p );

//! whether a newcomer is the person whose place waits: the same account if either one is logged in
//! (authenticated, id: the authenticated name), else the same name from the same address
bool sg_MatchPauseSamePerson( bool authenticated, tString const & id, tString const & name, tString const & address,
                              bool leaverAuthenticated, tString const & leaverId, tString const & leaverName,
                              tString const & leaverAddress );

#endif
