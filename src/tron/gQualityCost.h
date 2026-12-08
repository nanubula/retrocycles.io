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

#ifndef ArmageTron_QUALITY_COST_H
#define ArmageTron_QUALITY_COST_H

/* Auto quality's cost rule for the desktop client's uncapped frames, with no game code
   (gBrowserQuality.cpp feeds it; tested alone in src/test/gQualityCost_test.cpp).

   Auto judges a frame by a budget: the display's refresh interval, or for uncapped frames the old 60 fps rule.
   Uncapped frames at 2700 fps are always far under that, so Auto would go up to Ultra, and bloom could take the rate to
   900 fps, still "fast". With uncapped frames the frame time itself is the cost, so this rule
   measures it: Auto keeps no step whose frame time is more than LIMIT times Low's (a frame rate more than a third below
   Low's).

   How it measures, so that one noisy number cannot decide a session:
   - only while a round is in play: the start of the game (page, threads, loading) and the menus are another scene;
   - a measure is two windows in a row at the same step that agree within STEADY; their mean is the step's time;
   - a step passes against a measure of Low at most FRESH windows old; else Low is measured first (one step down to Low
     and back);
   - a step that looks too costly is capped only by a Low measured right after it: one heavy moment (a death's wide
     spectator view, a long wall, a whole machine that slowed) costs Low as much, and then the step stays;
   - a trip to Low ends with the round: Low is never compared with a step of another round;
   - a step that a "to be sure" trip kept is not sent on another one in the same round: a step near the limit
     would else switch its look off and on every few seconds;
   - a step that is too costly caps the session: Auto walks down to the first step that passes and never tries a step
     above the cap again. */

class gQualityCost
{
public:
    static int const steps = 4;           //!< Auto's ladder: Low, Medium, High, Ultra
    static double constexpr limit = 1.5;  //!< a step may take at most this times Low's frame time
    static double constexpr steady = 1.2; //!< two windows make a measure when they agree within this ratio
    static int const freshWindows = 12;   //!< a step passes against a measure of Low at most this many windows in play old

    gQualityCost();

    //! after one window of uncapped frames at step with their mean frame time in ms, and whether a round was in play:
    //! the step to go to (step: stay)
    int Window( int step, double ms, bool inPlay );

    //! the highest step Auto may try in this session
    int Cap() const
    {
        return cap_;
    }

    //! the last move from Window() goes to Low only to measure it (not a step to remember)
    bool Measuring() const
    {
        return returnTo_ >= 0;
    }

    //! why the last Window() moved, for the log ("" when it did not)
    char const * Why() const
    {
        return why_;
    }

    //! Low's measured frame time in ms (0: not measured yet)
    double Low() const
    {
        return low_;
    }

private:
    bool Steady( int step, double ms, double & value );

    double low_;         // Low's measured frame time (0: not measured)
    int lowAge_;         // windows in play since Low was measured
    double at_[steps];   // each step's last measure (0: none)
    bool passed_[steps]; // judged against a recent Low and found cheap enough
    int sureRound_[steps]; // the round in which a "to be sure" trip last kept this step (-1: none)
    int round_;          // counts the rounds (a window in play after one outside play)
    bool inPlay_;        // the last window was in play
    int cap_;
    int returnTo_;       // the step that waits for a measure of Low (-1: none)
    bool sureTrip_;      // that trip is one to be sure (the step looked costly)
    int lastStep_;       // the previous window in play, for STEADY (-1: none)
    double lastMs_;
    char const * why_;
};

#endif
