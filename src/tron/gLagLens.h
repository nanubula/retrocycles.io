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

// The lag lens on the client: in a network game, the last 30 s of the player's own cycle as the client
// saw it (gLagLensRing.h has the rows): rubber before and after each sync, the destinations sent with their stamps, the
// position corrections, frame time, ping and the clock's offset, about 20 samples a second. Nothing leaves the device
// by itself: the page puts it into a bug report (web/page/src/bugs, API.md getLagRing).
//
// A snapshot is kept (the last two, in memory) when the own cycle dies while the client's meter still showed rubber left
// and it was grinding (gLagLens::UnforeseenDeath), and when the player presses LAG_SNAPSHOT (unbound by default). Each one
// is a `lagSnapshot` event to the page ({why, at}).
//
// The hooks cost one test of the network state when not in a network game, and a few stores in a fixed ring in one.

#ifndef ArmageTron_gLagLens_H
#define ArmageTron_gLagLens_H

#include <string>

namespace gLagLens
{
// *** the game's hooks (client only)
void Frame();                                                       //!< once a frame of a game (gGame::GameLoop)
void RoundStarted();                                                //!< the round comes into play (gGame::SetState)
//! gCycle::ReadSync of the own cycle, a new sync taken: the client's time and rubber before it, the sync's time and
//! rubber, the cycle's spent rubber; dies: the sync kills the cycle
void Synced( float clientTime, float rubberBefore, float syncTime, float syncRubber, float spent, bool dies );
//! the own cycle's position was corrected by a sync (m) and its rubber is now rubberAfter
void Corrected( float size, float rubberAfter );
//! the own cycle sent a destination (a turn or a brake change) stamped with this game time
void DestinationSent( float stamp, bool braking, float spent );

//! keeps a snapshot now (why: "key", "death"); the lagSnapshot event tells the page
void Save( char const * why );

//! {"now": the ring now, "saved": [the snapshots kept, oldest first]} (API.md getLagRing)
std::string Json();
}

#endif
