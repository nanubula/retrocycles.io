// A round's views for the replay's "Player's view": what each player's own client said of its camera
// (gRecord::Ev_View) in the round's view file, which the page gets from the platform only for the players the viewer
// may see. The replay does not move a camera from the poses: it runs the game's own camera on the player's
// cycle with the player's camera settings, view mode and camera keys at their times (gReplay.cpp). The poses, when a
// room sent them (CAMERA_REPORT_POSES), only check that rebuild.
//
// This file is the data only, with no game code, so the tests link it alone.

#ifndef ArmageTron_gReplayView_H
#define ArmageTron_gReplayView_H

#include "gRecordFormat.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace gReplayView
{
//! one player's views of a round, in time order
struct Track
{
    std::vector< gRecord::View > events;    //!< keys, modes and settings
    std::vector< gRecord::View > poses;
};

//! a player's camera at one time: the settings and the mode said last, and the camera keys held
struct State
{
    float settings[ gRecord::ViewSetting_Count ];
    bool have[ gRecord::ViewSetting_Count ];
    int mode = -1;          //!< eCamMode; -1: none said yet
    unsigned held = 0;      //!< one bit per gRecord::ViewKey
    State();
};

//! A round's view file, read. Load replaces what was there.
class Views
{
public:
    //! A view file (a record file with the round's start and Ev_View events). False with a reason for a file that does
    //! not read, has no round start or no views; nothing changes then.
    bool Load( uint8_t const * data, size_t size, std::string & error );
    void Clear();

    bool Empty() const { return tracks_.empty(); }
    uint32_t Serial() const { return serial_; }
    std::vector< int > Players() const;
    //! the player's views; null for a player with none
    Track const * Of( int player ) const;

private:
    uint32_t serial_ = 0;
    std::map< int, Track > tracks_;
};

//! The state at time t: the last setting of each kind and the last mode at or before t, and the keys down then. A
//! setting or mode said only after t counts from the start (the client says all its settings with its first views,
//! so before them the player's camera was already that one).
State StateAt( Track const & track, double t );

//! The keys, modes and settings with from < time <= to, in order.
void Between( Track const & track, double from, double to, std::vector< gRecord::View > & out );

//! The glance key held at t (gRecord::ViewKey 0-3: forward, back, right, left; the last one pressed), or -1.
int GlanceAt( Track const & track, double t );

//! The pose at t, between the two recorded poses round it (the yaw the short way round). False: t is not between two
//! poses less than maxGap seconds apart.
bool PoseAt( Track const & track, double t, gRecord::View & out, double maxGap = .5 );
}

#endif
