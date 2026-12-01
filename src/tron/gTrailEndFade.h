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

#ifndef ArmageTron_TRAIL_END_FADE_H
#define ArmageTron_TRAIL_END_FADE_H

// TRAIL_END_FADE comes from Tom11w's fork of Armagetron Advanced
// (https://gitlab.com/Tom11w/armagetronad, branch macos0.2.9.3.0), GPL-2.0.
//
// The tail of a trail is cut at (distance - walls length). Under lag that cut is uncertain by
// about speed * lag: the server may already have removed that stretch. TRAIL_END_FADE draws it
// at half alpha; TRAIL_END_FADE_SCALE multiplies its length. The arithmetic is here, without
// game code, for the unit tests (test/gTrailEndFade_test.cpp); gWall.cpp draws it.

#include "defs.h"

class gCycle;

//! the faded band, in distance along the trail: begin is the tail cut, end is speed * lag ahead
struct gTrailEndFadeBand
{
    REAL begin = 0;
    REAL end = 0;
};

//! the alpha of the band (TRAIL_END_FADE)
static REAL const gTrailEndFadeAlpha = .5;

//! the band of a trail with this distance, walls length (0 or less: endless walls), speed and lag;
//! false if there is none
inline bool gTrailEndFadeBandOf( REAL distance, REAL wallsLength, REAL speed, REAL lag, REAL scale, gTrailEndFadeBand & band )
{
    if ( wallsLength <= 0 )
    {
        return false;
    }
    REAL const span = speed * lag * scale;
    if ( !( span > 0 ) )
    {
        return false;
    }
    band.begin = distance - wallsLength;
    band.end = band.begin + span;
    return true;
}

//! whether the stretch from older to newer (in distance along the trail) is partly in the band
inline bool gTrailEndFadeTouches( gTrailEndFadeBand const & band, REAL older, REAL newer )
{
    return newer > band.begin && older < band.end;
}

//! the share of a stretch of wall, from older to newer and already cut at the tail, that is in
//! the band: 0 none, 1 all of it, else the fraction from the older end where the band ends
inline REAL gTrailEndFadeSplit( gTrailEndFadeBand const & band, REAL older, REAL newer )
{
    if ( newer <= older || older >= band.end )
    {
        return 0;
    }
    if ( newer <= band.end )
    {
        return 1;
    }
    return ( band.end - older ) / ( newer - older );
}

#ifndef DEDICATED
//! the band of this cycle's trail now; false while TRAIL_END_FADE is off, the cycle is dead,
//! its walls are endless or it has no lag (gWall.cpp)
bool sg_TrailEndFadeBand( gCycle const * cycle, gTrailEndFadeBand & band );
#endif

#endif
