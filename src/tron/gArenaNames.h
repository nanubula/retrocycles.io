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

#ifndef ArmageTron_ARENA_NAMES_H
#define ArmageTron_ARENA_NAMES_H

#include "defs.h"
#include "eCoord.h"

#include <string>
#include <vector>

//! The team names a replay shows in the arena: on a banner on the stands behind each team's base,
//! and the teams and their scores on the scoreboards. The replay sets
//! them (gReplay), the stadium draws them (gStadium). Nothing is set outside a replay.
struct gArenaTeam
{
    std::string name;       //!< as shown (Latin-1)
    REAL r = 1, g = 1, b = 1;
    bool hasBase = false;   //!< the team has a place in the arena: its zone, else where its cycles start
    eCoord base;
    REAL baseRadius = 0;    //!< the zone's radius (0: the cycles' start)
};

//! the teams to show and the scoreboards' text ("" keeps STADIUM_SCOREBOARD)
void gArenaNamesSet( std::vector< gArenaTeam > const & teams, std::string const & board );
void gArenaNamesClear();

//! the teams set (empty outside a replay)
std::vector< gArenaTeam > const & gArenaNamesTeams();
//! the scoreboards' text while a replay sets one
bool gArenaNamesBoard( std::string & text );
//! counts every change (the stadium rebuilds what it caches from it)
unsigned gArenaNamesSerial();

#endif
