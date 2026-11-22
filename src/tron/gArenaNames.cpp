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

#include "gArenaNames.h"

namespace
{
std::vector< gArenaTeam > sg_arenaTeams;
std::string sg_arenaBoard;
unsigned sg_arenaSerial = 0;

bool Same( gArenaTeam const & a, gArenaTeam const & b )
{
    return a.name == b.name && a.r == b.r && a.g == b.g && a.b == b.b && a.hasBase == b.hasBase
        && ( a.base - b.base ).NormSquared() < .01f && a.baseRadius == b.baseRadius;
}
}

void gArenaNamesSet( std::vector< gArenaTeam > const & teams, std::string const & board )
{
    bool same = teams.size() == sg_arenaTeams.size() && board == sg_arenaBoard;
    for ( size_t i = 0; same && i < teams.size(); ++i )
        same = Same( teams[i], sg_arenaTeams[i] );
    if ( same )
        return;
    sg_arenaTeams = teams;
    sg_arenaBoard = board;
    ++sg_arenaSerial;
}

void gArenaNamesClear()
{
    gArenaNamesSet( std::vector< gArenaTeam >(), std::string() );
}

std::vector< gArenaTeam > const & gArenaNamesTeams()
{
    return sg_arenaTeams;
}

bool gArenaNamesBoard( std::string & text )
{
    if ( sg_arenaBoard.empty() )
        return false;
    text = sg_arenaBoard;
    return true;
}

unsigned gArenaNamesSerial()
{
    return sg_arenaSerial;
}
