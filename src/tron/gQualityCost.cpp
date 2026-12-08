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

#include "gQualityCost.h"

gQualityCost::gQualityCost()
    : low_( 0 ), lowAge_( 0 ), round_( 0 ), inPlay_( false ), cap_( steps - 1 ), returnTo_( -1 ), sureTrip_( false ), lastStep_( -1 ), lastMs_( 0 ), why_( "" )
{
    for ( int i = 0; i < steps; ++i )
    {
        at_[i] = 0;
        passed_[i] = false;
        sureRound_[i] = -1;
    }
}

bool gQualityCost::Steady( int step, double ms, double & value )
{
    if ( lastStep_ == step && lastMs_ > 0 )
    {
        double const ratio = ms > lastMs_ ? ms / lastMs_ : lastMs_ / ms;
        if ( ratio <= steady )
        {
            value = ( ms + lastMs_ ) / 2;
            lastStep_ = -1; // the next measure takes two new windows
            return true;
        }
    }
    lastStep_ = step;
    lastMs_ = ms;
    return false;
}

int gQualityCost::Window( int step, double ms, bool inPlay )
{
    why_ = "";
    if ( step < 0 || step >= steps || ms <= 0 )
        return step;
    if ( !inPlay )
    {
        // another scene: what was half measured does not carry over, and a trip to Low ends (the next round's Low would
        // be compared with this round's step)
        lastStep_ = -1;
        inPlay_ = false;
        if ( returnTo_ >= 0 )
        {
            int const back = returnTo_;
            returnTo_ = -1;
            why_ = "the round ended: back from measuring Low";
            return back;
        }
        return step;
    }
    if ( !inPlay_ )
        ++round_;
    inPlay_ = true;
    if ( low_ > 0 )
        ++lowAge_;
    double value = 0;
    if ( !Steady( step, ms, value ) )
        return step;
    at_[step] = value;

    if ( step == 0 )
    {
        low_ = value;
        lowAge_ = 0;
        int const back = returnTo_;
        returnTo_ = -1;
        if ( back > 0 && back <= cap_ )
        {
            // the step that sent us here, judged by its measure from just before
            if ( at_[back] > low_ * limit )
            {
                passed_[back] = false;
                cap_ = back - 1;
                why_ = "the step costs more than a third of Low's frame rate";
                return cap_;
            }
            passed_[back] = true;
            if ( sureTrip_ )
                sureRound_[back] = round_;
            why_ = "Low measured, the step costs little: back to it";
            return back;
        }
        return step;
    }

    if ( step > cap_ )
    {
        why_ = "above this session's cap";
        return cap_;
    }
    // a step is capped only by the Low measured right after it (above): one heavy moment (a death's wide spectator view,
    // a long wall) is the step's cost only if Low, in the same moment, is not as slow
    bool const stale = low_ <= 0 || lowAge_ > freshWindows;
    bool const costly = low_ > 0 && value > low_ * limit;
    // kept by a trip to be sure in this round already: its look stays until the round ends
    bool const sure = passed_[step] && sureRound_[step] == round_;
    if ( ( costly && !sure ) || ( stale && !passed_[step] ) )
    {
        returnTo_ = step;
        sureTrip_ = costly;
        why_ = low_ <= 0 ? "measuring Low's frame rate" : costly ? "the step looks costly: measuring Low again to be sure"
                                                                : "measuring Low again before judging this step";
        return 0;
    }
    passed_[step] = true;
    return step;
}
