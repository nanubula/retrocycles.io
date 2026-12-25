// One round of a game record (gRecordFormat.h), read and checked for the replay player (gReplay.h). No game code here,
// so the fuzz run (src/test/record_fuzz.cpp) links it alone.
//
// A record file is untrusted input. The codec already refuses what it cannot decode; this layer also refuses numbers the
// game cannot use (a cycle a million units away, a round of a week, a direction of length zero), so the player never
// builds a world from them.

#ifndef ArmageTron_gReplayRound_H
#define ArmageTron_gReplayRound_H

#include "gRecordFormat.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace gReplay
{
//! Limits of a round the player accepts.
struct RoundLimits
{
    static constexpr size_t kMaxBytes = 64u << 20;     //!< a file
    static constexpr size_t kMaxEvents = gRecord::Limits::kMaxEvents;  //!< events in a round
    static constexpr float kMaxCoord = 100000;         //!< positions, distances of zones
    static constexpr float kMaxSpeed = 10000;          //!< speeds, zone growth
    static constexpr float kMaxLength = 4 * 3600;      //!< a round's length, seconds
    static constexpr float kMinTime = -1000;           //!< the earliest game time
    static constexpr int kMaxPlayers = 256;
    static constexpr int kMaxTeams = 256;
    static constexpr int kMaxZones = 4096;
};

//! A checked round: its settings, setup and timed events in the order of the file.
struct Round
{
    std::vector< gRecord::Event > events;   //!< from the first Ev_RoundBegin on; no clocks, no chat metadata
    std::string settings;                   //!< the setting lines that came before the round's start
    gRecord::RoundBegin begin;
    std::string mapFile;                    //!< the map file the recording game loaded (Ev_MapFile); empty: none whole
    float start = 0;                        //!< the round's first game time (its first clock, else the setup's time)
    float end = 0;                          //!< the round's end (Ev_RoundEnd, else the last event)
    bool ended = false;                     //!< the file holds the round's end
    bool partial = false;                   //!< the file was truncated or bad after the setup: the rest is left out
    int players = 0, teams = 0, zones = 0;  //!< distinct ids seen
};

//! Reads one round from a record file. False with a reason for a file the player cannot play; round is then undefined.
bool ReadRound( uint8_t const * data, size_t size, Round & round, std::string & error );

//! Moves the times of the cycles' states so that they agree with their places, each by a few hundredths of a second (the
//! record's times are less exact than its places, and the cycle would hop). The number of states moved.
size_t RetimeRound( Round & round );

//! The value of one setting in a round's setting lines ("NAME value"). False if the lines do not set it.
bool SettingOf( std::string const & settings, std::string const & name, std::string & value );

//! A place and a driving direction: a spawn point of a map (map units) or a cycle's spawn (grid units).
struct Spot
{
    float x = 0, y = 0, dx = 0, dy = 0;
};

//! The arena's size factor (REAL_ARENA_SIZE_FACTOR) of a round from its cycles' spawns and the map's spawn points: the
//! first cycle at a spawn point is at the point times the factor, the others are set back from it. 0 if no spawn is
//! at a spawn point (a map whose points are all at its origin, a round without spawns).
float SizeFromSpawns( std::vector< Spot > const & points, std::vector< Spot > const & spawns );
}

#endif
