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

#ifndef ArmageTron_gLineup_H
#define ArmageTron_gLineup_H

// The next round's lineup: the teams' players in their places (a place is the player's index in the
// team's list, which gives the spawn point) and the spectators. A room with LINEUP 1 (gLineupRoom.h) sends it to each
// client that announced "lineup" in its capabilities (381), on every change, as lineup_state (391). The client shows it
// in the page's LINEUP view, and moves players with the room's /lineup command.
// This file is the part both sides share: the message, its words, and the rules of a move. No game objects here: the
// players and teams are their network ids.

#include <string>
#include <vector>

namespace gLineup
{
//! server -> client: the lineup as words (Encode); only to clients that announced CAPABILITY
unsigned short const DESCRIPTOR = 391;

//! the capability a client announces (381) when it shows the lineup
char const * const CAPABILITY = "lineup";

//! the most teams, players on a team, and spectators (or leaders) a message carries; a longer one does not decode
size_t const MAX_TEAMS = 16;
size_t const MAX_TEAM_PLAYERS = 64;
size_t const MAX_LIST = 256;

//! a team of the next round: its network id, its player limit (TEAM_MAX_PLAYERS; 0: none) and its players by place
struct Team
{
    unsigned short id = 0;
    unsigned short max = 0;
    std::vector< unsigned short > players;
};

//! the next round's lineup
struct Plan
{
    std::vector< Team > teams;
    std::vector< unsigned short > spectators;
};

//! what a client gets: the lineup, and what this client's players may do with it
struct State
{
    bool on = false;            //!< the room has LINEUP 1; false: no lineup (the rest is empty)
    bool canManage = false;     //!< a player of this client may move every player (ACCESS_LEVEL_LINEUP)
    unsigned int revision = 0;  //!< goes up with each change; a move names it (@revision) and is refused when it is old
    Plan plan;
    std::vector< unsigned short > leaders; //!< the players who may move every player
};

bool operator==( Team const & a, Team const & b );
bool operator==( Plan const & a, Plan const & b );
inline bool operator!=( Plan const & a, Plan const & b ) { return !( a == b ); }

//! the message's words: version 1, flags (1 on, 2 canManage), revision (low, high), the team count, each team (id, max,
//! count, ids), the spectators (count, ids), the leaders (count, ids)
void Encode( State const & state, std::vector< unsigned short > & words );
//! false: not a lineup this version knows, too long, or not exactly its own length
bool Decode( unsigned short const * words, size_t count, State & state );
//! the page's `lineup` event: {on, canManage, revision, teams: [{id, max, players}], spectators, leaders}
std::string Json( State const & state );

//! one move: a player to a place (a team, or the spectators), or two players swapped (teams and places)
struct Move
{
    enum Kind { Place, Swap };
    Kind kind = Place;
    unsigned short player = 0;
    unsigned short other = 0; //!< Swap: the other player
    int team = -1;            //!< Place: the team's index in the plan; -1 the spectators
    int place = -1;           //!< Place: 0 based, in the team without the player; -1 or past the end: the last
};

enum Result
{
    Result_Ok,
    Result_NoPlayer,  //!< a player the plan does not have
    Result_NoTeam,    //!< a team index the plan does not have
    Result_SelfOnly,  //!< the actor may move only their own player
    Result_Full,      //!< the team has no room: a swap is the way in
    Result_NoChange,  //!< the move leaves the lineup as it is
    Result_SpectatorSwap //!< a swap of a team player with a spectator, which only the leaders may make
};

//! where a player is: the team's index (-1 the spectators) and the place; false if the plan does not have the player
bool Find( Plan const & plan, unsigned short player, int & team, int & place );

//! whether `actor` may make the move (`manage`: the actor may move every player; else only themselves: a place for
//! themselves, or a swap with themselves in it between two team players: never a swap that takes a team player's place
//! for a spectator or sends a team player to the spectators), and whether it changes the lineup
Result Check( Plan const & plan, Move const & move, unsigned short actor, bool manage );

//! the plan after the move (Check said Result_Ok)
Plan Apply( Plan const & plan, Move const & move );

//! client: where a lineup_state goes (the browser API's `lineup` event); none: it is dropped
typedef void Callback( State const & state );
void SetCallback( Callback * callback );

//! server: sends the state to a connection (only one that announced CAPABILITY; false otherwise)
bool Send( int user, State const & state );
}

#endif
