// SPDX-License-Identifier: GPL-2.0-or-later

// Drop in: the viewer of a replay takes a cycle and drives it with their own keys and their own game camera, in the
// round as recorded. The game's own physics drive the cycle (wall acceleration, turn speed loss, turn delay, rubber,
// brake); every other cycle keeps following the record. The driven cycle crashes on all walls, its own too, as in a game.
//
// How: the driven cycle is taken out of the record's hands (gReplay.cpp skips its states, deaths, respawns, Interpolate
// and HoldBeforeDeath) and gCycle::Vulnerable() is true for it alone. The replay plays on at speed 1.
// Nothing a driven cycle does changes the record's world for good: the world is built again from the record when the
// drop in ends. With no drop in running every question below has the answer that changes nothing (no cycle is driven,
// held or the judge; a lag comes back as given). The page's calls: web/wasm/API.md "Drop in".
//
// A drop in's judge (REPLAY_DROPIN_JUDGE 1; web/wasm/API.md "Drop in judge"): online a player's own client never ends
// their cycle, the server decides. With the judge the cycle the viewer drives runs by a client's rules for its own cycle
// (it stands at a wall with its rubber used up, it never dies by its own decision), and a hidden second cycle, the
// judge, is that player's cycle as a server holds it: it gets each of the viewer's turns and brake changes half a ping
// (REPLAY_DROPIN_PING) after the viewer made them, as a client stamps them (gDestination: place, distance, game time, the
// time the rubber ran out), steps its Lag() (half the ping) behind the server's clock, and decides by the server's own
// code: the destinations' time tolerance (CYCLE_TIME_TOLERANCE), the move back of a late turn with its own lag credit
// (eLagPool), the death with the packet loss tolerance and the credit. The judge meets the recorded walls and its own,
// the recorded cycles die on its wall (solid walls); the driven cycle and the judge never meet each other's walls. The
// judge's death reaches the driven cycle half a ping later: it dies there, at the judge's place. A steady ping, no
// loss, no jitter (the server's ping variance term is 0); the server's place corrections (its syncs) are not shown.

#ifndef ArmageTron_gReplayWhatIf_H
#define ArmageTron_gReplayWhatIf_H

#include "gRecordFormat.h"
#include "eCoord.h"

#include <string>
#include <vector>

class eGrid;
class gCycle;
class gCycleMovement;
class eGameObject;
class gGame;
class gPlayerWall;

namespace gReplayWhatIf
{
//! a driven cycle's run
struct Result
{
    int player = -1;
    std::vector< gRecord::CycleState > states;  //!< from the start, each turn and brake change, samples; the last at the end
    bool crashed = false;
    float crashT = 0;
    float crashX = 0, crashY = 0;
    float endT = 0;         //!< the crash's time, else the end
    float startDistance = 0;    //!< the cycle's distance where it left the record
};

#ifndef DEDICATED
//! the player's cycle is driven now (gReplay.cpp leaves it alone)
bool Driven( int player );
//! the cycle is driven now (gCycle::Vulnerable)
bool Driven( gCycle const & cycle );
//! a driven cycle crashed (gCycle::KillAt, gCycle::Kill): it dies here, as a recorded death would
void Crashed( gCycle & cycle, eCoord const & place );
//! a driven cycle turned (gCycle::DoTurn): the turn's row, at its corner
void Turned( gCycle & cycle, int dir );

// *** drop in
//! The page's replayDropIn: {"player": id}, with "mode", "walls" and "countdown" (API.md "Drop in"). False with a reason when refused.
bool DropInStart( std::string const & request, std::string & error );
//! Ends the drop in now (reason: ended, seek, load, close, end): the result as JSON, "null" without a drop in. The
//! replay is back at the time the drop in started, paused, its world built again from the record (not with rebuild
//! false: the game ends).
std::string DropInEnd( char const * reason, bool rebuild = true );
bool DropInOn();
//! the cycle takes the viewer's turn and brake keys now (gCycle::ActNow)
bool Steered( gCycle const & cycle );
//! the cycle runs on its own clock and the game's step leaves it alone (gCycle::Timestep): the judge
bool Held( gCycle const & cycle );
//! once a frame of the replay, before its clock moves (gReplay::PlayFrame; dt: real seconds since the last frame)
void DropInFrame( gGame * game, double dt );
//! replayState's dropIn
std::string DropInStateJson();

// *** a drop in's judge (REPLAY_DROPIN_JUDGE, above)
//! the cycle is the judge (a server's: gCycle::OnNotifyNewDestination, gCycleMovement's destinations and death)
bool IsJudge( gCycleMovement const & cycle );
//! the cycle is the one the viewer drives while a judge decides for it (a client's own: gCycleMovement::TimestepCore,
//! its turns and brake changes are sent: gCycleMovement::AddDestination)
bool AsClient( gCycleMovement const & cycle );
//! the judge's Lag() (gCycle::Lag); false for any other cycle
bool JudgeLag( gCycleMovement const & cycle, REAL & lag );
//! the server's clock the judge steps by (TimestepCore's lagNow, the lag slide's ideal time); currentTime for any
//! other cycle
REAL ServerNow( gCycleMovement const & cycle, REAL currentTime );
//! how far the judge may be stepped ahead to reach its next turn (a dedicated server's MAX_SIMULATE_AHEAD)
REAL JudgeSimulateAhead();
//! the judge's lag credit left (as eLag::Credit), and a lag slide's credit taken (as eLag::TakeCredit)
REAL JudgeCredit();
REAL JudgeTakeCredit( REAL lag );
//! the driven cycle's command as a client sends it (gCycleMovement::AddDestination): it reaches the judge half a
//! ping later
void Send( gCycleMovement const & cycle );
//! the wall is there for the cycle (gCycle::EdgeIsDangerous): not for the judge the driven cycle's wall since the drop
//! in started, not for the driven cycle the judge's
bool WallFor( gCycle const & cycle, gPlayerWall const & wall, REAL alpha );
//! a wall of `owner` counts as the cycle's own (gSensor's wall type, gCycleMovement's rubber use): for the judge, the
//! driven cycle's (the one player's cycle, the server's copy and the client's)
bool OwnWall( eGameObject const * cycle, gCycle const & owner );
#else
inline bool Driven( gCycle const & ) { return false; }
inline void Crashed( gCycle &, eCoord const & ) {}
inline void Turned( gCycle &, int ) {}
inline bool Steered( gCycle const & ) { return false; }
inline bool Held( gCycle const & ) { return false; }
inline bool IsJudge( gCycleMovement const & ) { return false; }
inline bool AsClient( gCycleMovement const & ) { return false; }
inline bool JudgeLag( gCycleMovement const &, REAL & ) { return false; }
inline REAL ServerNow( gCycleMovement const &, REAL currentTime ) { return currentTime; }
inline REAL JudgeSimulateAhead() { return 0; }
inline REAL JudgeCredit() { return 0; }
inline REAL JudgeTakeCredit( REAL lag ) { return lag; }
inline void Send( gCycleMovement const & ) {}
inline bool WallFor( gCycle const &, gPlayerWall const &, REAL ) { return true; }
inline bool OwnWall( eGameObject const *, gCycle const & ) { return false; }
#endif
}

#ifndef DEDICATED
//! the replay's world as gReplayWhatIf needs it (gReplay.cpp)
struct gReplayWorld
{
    static bool Live();
    static gGame * Game();
    static eGrid * Grid();
    static gCycle * CycleOf( int player );
    static std::vector< gRecord::CycleState > const * StatesOf( int player );
    static double Shown();
    static double Start();
    static double End();
    static bool SeekPending();
    static void SetPlaying( bool playing );
    static double Speed();
    static void SetSpeed( double speed );
    static void Crash( gCycle & c, float t, eCoord const & place );
    //! before the world is changed: the shown time and the camera (its cycle, mode and pose) are kept
    static void Keep();
    //! the world built again at the kept time, the clock and the camera as kept
    static void Restore( gGame * game );
    //! a drop in: the viewer's camera is the game's own, with the viewer's own camera settings (on), or the replay's again
    static void DriveCamera( bool on );
    //! this cycle alone steps to time t
    static void StepCycle( gCycle & c, double t );
};
#endif

#endif
