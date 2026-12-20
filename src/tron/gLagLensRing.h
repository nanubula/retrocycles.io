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

// The lag lens's ring: the last 30 s of the player's own cycle as the client saw it, for a bug report.
// This file holds the ring, its JSON and the rule for a death the client did not expect, with no game code, so the tests
// link it alone (test/lag_lens_test.cpp). gLagLens.h fills it from the game.
//
// A row is one sample: its kind, its age in ms before the snapshot ("at"), the client's game time, then the kind's
// fields (Fields). Kinds:
//   0 frame (about 20 a second): rubber, spent, speed, frame ms, ping ms, clock offset s
//   1 sync of the own cycle:     sync time, rubber before, rubber in the sync, rubber after the resimulation, position
//                                correction (m), spent
//   2 own destination sent:      its stamp (the game time in the message), brake (0/1), spent
//   3 death sync:                sync time, rubber before, rubber in the sync, spent
// "rubber" is the rubber used (0 none, rubberMax all); "spent" is all the rubber the client's own simulation of the cycle
// added (it only grows; the decay is not taken off), so the spending of client and server compare over the same game
// time. A field not known is null.

#ifndef ArmageTron_gLagLensRing_H
#define ArmageTron_gLagLensRing_H

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace gLagLens
{
enum Kind
{
    Kind_Frame = 0,
    Kind_Sync = 1,
    Kind_Turn = 2,
    Kind_Death = 3,
    Kind_Count
};

int const kMaxFields = 6;

//! the number of fields a row of this kind has after its time
int Fields( int kind );

struct Sample
{
    double sys = 0;         //!< the system clock (s) it was taken at
    float t = 0;            //!< the client's game time
    float v[ kMaxFields ];  //!< the kind's fields; NaN: not known
    uint8_t kind = 0;
};

//! what a snapshot says besides its rows
struct Header
{
    int64_t unixMs = 0;     //!< the device's clock at the snapshot (Date.now in the page)
    double sys = 0;         //!< the system clock at the snapshot: the rows' ages count from here
    std::string why;        //!< "now" (asked), "death" (saved at a death), "key" (LAG_SNAPSHOT)
    double gameTime = 0;
    int client = 0;         //!< sn_myNetID
    int player = 0;         //!< the own player's network id, 0 without one
    double rubberMax = 0;   //!< CYCLE_RUBBER
    std::string roundStem;  //!< the server's name for the round (not sent yet by any server): empty is null
    std::vector< std::pair< int64_t, double > > rounds; //!< (device clock ms, game time) at each recent round's start
};

//! the fixed ring, oldest first; no allocation after construction
class Ring
{
public:
    static int const kCapacity = 2048;
    static constexpr double kKeepSeconds = 30;

    Ring();
    void Clear();

    //! a new sample (its fields NaN), the oldest dropped when full
    Sample & Add( int kind, double sys, float t );
    int Count() const { return count_; }
    Sample const & At( int i ) const { return samples_[ ( start_ + i ) % kCapacity ]; }

    //! the newest sample of a kind taken at or after sys, or null
    Sample * Newest( int kind, double sinceSys );

    //! how much "spent" grew in the last seconds before sys (the frame and sync rows say it); 0 without two such rows
    float SpentIn( double sys, double seconds, float spentNow ) const;

    //! the snapshot: the header and the rows of the last kKeepSeconds before header.sys, at most maxRows (the newest)
    std::string Json( Header const & header, int maxRows = kCapacity ) const;

private:
    std::vector< Sample > samples_;
    int start_ = 0;
    int count_ = 0;
};

//! about 20 frame samples a second, whatever the frame rate
class Pace
{
public:
    static constexpr double kPeriod = .05;
    bool Due( double sys );
    void Reset() { last_ = -1; }

private:
    double last_ = -1;
};

//! a death sync the client's own meter did not foresee: it still showed a share of the rubber left (client rubber below
//! the most by kLeftShare) while the cycle was grinding (spending at least kGrindShare of the most in the last second)
float const kLeftShare = .1f;
float const kGrindShare = .02f;
bool UnforeseenDeath( float clientRubber, float rubberMax, float spentLastSecond );

//! a number as the JSON writes it: at most 4 decimals, trailing zeros gone; NaN and infinities "null"
std::string Number( double value );
}

#endif
