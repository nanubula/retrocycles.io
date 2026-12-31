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

#ifndef ArmageTron_gReplay_H
#define ArmageTron_gReplay_H

/* The replay player: plays one round of a game record (gRecordFormat.h, read
   and checked by gReplayRound.h) as a local game. The game runs standalone;
   its players are plain objects that only the record moves, its cycles are spawned and
   forced to each recorded state at its time, deaths, scores, teams and zones
   come from the record. The local players are spectators with the normal
   cameras. The clock is the player's own: play, pause, speed, seek (a seek
   back rebuilds the round from its start and runs forward without drawing; a
   short one takes the cycles back on their lines, gReplay.cpp "The short way
   back"), step. The next round can be given while one plays.

   The page API (web/wasm/API.md "Replays") and the native `--replay <file>`
   both call the functions below. Nothing here writes a setting to the
   player's own configuration: the record's settings go only to the network
   settings (what a server could set), and they are restored when the replay
   closes. */

#include "defs.h"

#include <cstddef>
#include <cstdint>
#include <string>

class gCycle;

class eGrid;
class gGame;

#ifndef DEDICATED

class eGameObject;
namespace gReplay
{
// *** the page / host API

//! Reads one round. Without a replay running it becomes the round to start (StartWanted() is then true; the
//! caller starts the game: gBrowser.cpp in the browser, sg_ReplayGame natively). With a replay running it becomes
//! the next round, played when the current one ends (at once if the current one is already at its end).
//! False with a reason for a file the player cannot play; nothing changes then.
bool Load( uint8_t const * data, size_t size, std::string & error );

void Play();
void Pause();
//! Moves to this time of the round (seconds from its start; clamped to 0..length). Pauses nothing.
void Seek( double t );
//! Playing speed, clamped to 1/16..16.
void Speed( double x );
//! Pauses and moves by this many seconds (negative: back).
void Step( double seconds );
//! The camera follows this player (its id in the record). False if the player has no cycle to watch now.
bool Follow( int playerId );
//! "next" / "prev": the next or previous player to follow; "mode": the next camera; or a camera by name
//! (inside, custom, free, follow, smart, server). False if that is not possible now.
bool Camera( std::string const & what );
//! Ends the replay; the game ends at the next frame.
void Close();

//! A scripted camera over the replay (web/wasm/API.md "replayView"): the spec as flat JSON, "mode" game, orbit,
//! chase, fly or pose and its numbers. False for a spec it cannot use; nothing changes then. "mode" player with
//! "player" an id: the player's own view, the game camera on the player's cycle with the player's camera
//! settings, view mode and camera keys at their times; only for a player LoadViews gave views of in this round.
bool View( std::string const & spec );
//! A round's view file (gReplayView.h: the round's start and the views the page may show), kept by its round's serial
//! for that round. False with a reason for a file that does not read; nothing changes then.
bool LoadViews( uint8_t const * data, size_t size, std::string & error );
//! the player whose view is shown, or -1
int OwnView();
//! The split view (replayView mode "split"): the viewer's camera drawn into the left and the right half of the
//! screen, each over its zone. False when there is no split view: the game draws its viewports as always.
bool RenderViews();
//! The fly camera's input: the held movement (forward, right, up; each -1..1) if hasMove, the look to add now
//! (radians: yaw to the left, pitch up), fast: 1 on, 0 off, -1 as it was. Only in the fly view.
void Fly( bool hasMove, double forward, double right, double up, double yaw, double pitch, int fast );
//! A glance key of the viewer went down or up (0 forward, 1 back, 2 right, 3 left): the glance of a game (the
//! player's own glance settings, CAMERA_GLANCE_RETURN too). Only from a game camera on a cycle: a press in a scripted
//! view or the free camera does nothing (false); a release always ends the glance.
bool Glance( int key, bool down );

//! The name a cycle's name tag shows for this player name of the record, if the page gives one (REPLAY_NAMES).
bool ShownName( std::string const & recorded, std::string & shown );

//! Reads a round and holds it ready in a slot (0 to 7; web/wasm/API.md "A round held ready"), for a cut to it: Swap.
//! t: the round time the cut goes to if it names none. It replaces the round the slot held; no data empties the slot.
//! Only while a replay runs; the slots are emptied when it ends. In the browser the round's map is fetched now if it
//! is not in the cache. False with a reason for a file the player cannot play; the slot is then as it was.
bool Prepare( uint8_t const * data, size_t size, int slot, double t, std::string & error );
//! A cut to the round held in a slot, at round time t (not finite: the time Prepare was given): the game's next frame
//! builds that round's world at that time, once, and draws it; the clock plays or stands as it did. The round shown
//! goes back to its own slot, if it came from one (so a cut back needs no file). False with a reason: nothing held
//! there, or no round is shown now (one is being built).
bool Swap( int slot, double t, std::string & error );
//! a cut waits for the game to build its round (gGame does it in the frame that asked)
bool SwapNow();
//! The replay viewer's name labels are on (REPLAY_NAME_PX > 0, their capitals' height in pixels of a 1080-line
//! picture): over each live cycle its name in its team's colour with a dark outline, steady, never over another
//! label, drawn over the finished picture. 0: the game's own labels; below 0: no labels at all.
bool LabelsOn();
//! REPLAY_NAME_FOLLOWED 0 and the camera rides this cycle (the game's cameras on a cycle, the chase): its name stays off,
//! with the replay's labels and with the game's. From any other camera every name shows.
bool NameHidden( eGameObject const * cycle );

//! A round file's summary as JSON (web/wasm/API.md "replayInfo"), read without playing it; "null" if unreadable.
std::string InfoJson( uint8_t const * data, size_t size );

//! A clip's still (gArmagetron.cpp --replay-still-at auto): the round time to show for the window
//! [from, to] of a round file. The window's last crash, a quarter second after it (its shock ring and shards out): the
//! followed cycle's own or one near it first, else one ahead of it on screen; with eye and target (a fixed camera,
//! [x, y, z]) one ahead of that camera; with neither (follow below 0) any crash, and follow becomes its cycle. No such
//! crash: the window's end (and, with nothing followed, the first cycle alive then). -1 for a file it cannot read.
double StillAt( uint8_t const * data, size_t size, double from, double to, int & follow, double const * eye = nullptr, double const * target = nullptr );
//! The record id of the round's player of this name (colour codes, case and blanks ignored, as the page compares
//! names); -1 for none.
int PlayerNamed( uint8_t const * data, size_t size, std::string const & name );

//! The state as JSON (web/wasm/API.md "replayState").
std::string StateJson();

//! A replay is wanted or running.
bool Active();
//! The shown time (seconds from the round's start) and the round's length.
double Time();
double Length();
//! The round is up and at its end, with nothing left to apply.
bool AtEnd();
//! The round's world is up (its map loaded, its setup made); false while it loads, and for good when its map failed.
bool RoundLive();
//! A next round is queued.
bool HasNext();
//! A round was loaded and the game for it is not running yet.
bool StartWanted();

// *** the game's hooks (gGame.cpp and friends)

//! The game being played is a replay.
bool On();
//! The game starts (true) or ended (false): mode flags, the network settings saved and restored.
void GameStarted();
void GameEnded();
//! update_settings: the round to play now, its settings applied.
void BeginRound();
//! the singlePlayer flag of the room that recorded the round
bool SinglePlayer();
//! the map file the round's recording game loaded (gRecordFormat.h Ev_MapFile) if the round's map is at this path;
//! empty: none, the map by its path
std::string const & MapFile( std::string const & path );
//! init_game_objects: teams, players, zones and cycles of the round's setup.
void SetupRound( eGrid * grid );
//! once a frame while the round is played. True: the next round should start.
bool PlayFrame( gGame * game );

//! The test harness' keys while a replay plays; true if the key was taken.
enum Key
{
    Key_None,
    Key_Toggle,         //!< Space: play / pause
    Key_Back,           //!< [: 5 s back
    Key_Forward,        //!< ]: 5 s on
    Key_StepBack,       //!< ,: a step back
    Key_StepForward,    //!< .: a step on
    Key_Slower,         //!< -: half the speed
    Key_Faster,         //!< =: double the speed
    Key_Start,          //!< Home: the start of the round
    Key_End,            //!< End: the end of the round
};
bool HandleKey( Key key );
//! A cycle a short seek back left behind (another one of the record took its place): it and its walls are not drawn
//! and its walls stop nothing (gNetPlayerWall, gReplayMarks' hidden cycles), until the next world is built
bool Discarded( gCycle const * cycle );
}

#else

// the dedicated server plays no replays
namespace gReplay
{
enum Key { Key_None };
inline bool Active() { return false; }
inline bool StartWanted() { return false; }
inline bool On() { return false; }
inline void GameStarted() {}
inline void GameEnded() {}
inline void BeginRound() {}
inline bool SinglePlayer() { return false; }
inline std::string const & MapFile( std::string const & ) { static std::string const none; return none; }
inline void SetupRound( eGrid * ) {}
inline bool PlayFrame( gGame * ) { return false; }
inline bool SwapNow() { return false; }
inline bool HandleKey( Key ) { return false; }
inline bool Discarded( gCycle const * ) { return false; }
}

#endif // DEDICATED

#endif
