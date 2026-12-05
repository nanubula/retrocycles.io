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

#include "gClipViewerCore.h"

#include <algorithm>

gClipRect gClipViewerPlace( gClipRect const & game )
{
    gClipRect r = game;
    if ( game.w <= 0 || game.h <= 0 )
        return r;
    // 90% of each side, but not under 640 x 400 while the game has that much
    int const w = std::min( game.w, std::max( game.w * 9 / 10, 640 ) );
    int const h = std::min( game.h, std::max( game.h * 9 / 10, 400 ) );
    r.x = game.x + ( game.w - w ) / 2;
    r.y = game.y + ( game.h - h ) / 2;
    r.w = w;
    r.h = h;
    return r;
}

bool gClipViewerLaneOffered( gClipFacts const & facts )
{
    return facts.inGame && !facts.exclusive && !( facts.cycleAlive && facts.inPlay );
}

bool gClipMessageFromViewer( unsigned long long wParam )
{
    return wParam >= gClipMessage_Hello && wParam <= gClipMessage_Failed;
}

bool gClipMessageFromGame( unsigned long long wParam )
{
    return wParam >= gClipMessage_Show && wParam <= gClipMessage_Options;
}

unsigned long long gClipViewerParseHost( std::string const & text )
{
    if ( text.empty() || text.size() > 20 )
        return 0;
    unsigned long long value = 0;
    for ( char c : text )
    {
        if ( c < '0' || c > '9' )
            return 0;
        unsigned long long const next = value * 10 + unsigned( c - '0' );
        if ( next / 10 != value )
            return 0;
        value = next;
    }
    return value;
}
