// The client's own recording of its games: with RECORD_LOCAL 1 (off by default; the page turns it on),
// a client in a network game builds each round it sees from start to end into a game record (gRecordFormat.h, the
// compact public form, version 2) from what the server sends it: the round's map and its gameplay settings (an allow
// list), teams, players and their public auths (RECORD_AUTHS from the page, the server's login lines), cycles
// (gRecordLocalRound.h), deaths, zones and players leaving. At the round's end the file
// goes to the host: a `recordRound` event to the page (gBrowserApi.cpp), or with RECORD_LOCAL_DIR (test runs) a file.
// Spectating counts too. A round joined in its middle (or the setting turned on in it) is recorded from there, the
// trails that stand then included; a round that is left, or cut by a disconnect, is recorded up to there. Flush gives
// what there is of a round that goes on (the page asks when it may be closed). The map file the client loaded goes into
// the round (gRecord::Ev_MapFile), so a replay builds the same arena.
//
// The hooks must never slow or break play: with the setting off each is one test of a flag, and anything odd drops the
// round, never the game. A dropped round is recorded again once, from the next frame in play, as a round joined there;
// each drop is a `RECORD_LOCAL:` line on stderr with its reason.
//
// With RECORD_LOCAL_VIEW 1 too (off by default), the local players' own views (gRecord::Ev_View, gViewCapture.h) go into
// a view file of the round (Finished::view): the compact form with the round's start and the views. It stays on the
// device: the page gets the round as before, and RECORD_LOCAL_DIR writes it beside the round's file.

#ifndef ArmageTron_gRecordLocal_H
#define ArmageTron_gRecordLocal_H

#include <cstdint>
#include <string>
#include <vector>

namespace gRecord
{
struct View;
}

class gCycle;
class gNetPlayerWall;
class gZone;

namespace gRecordLocal
{
extern bool s_active;   //!< the setting is on and the client is in a network game

//! whether the hooks have anything to do
inline bool On() { return s_active; }

// *** the game's hooks
void CycleSynced( gCycle & cycle, bool alive );     //!< gCycle::ReadSync, a new sync taken (lastSyncMessage_)
void CycleGone( gCycle const & cycle );             //!< ~gCycle: a new cycle at its address is another life
void WallCreated( gNetPlayerWall & wall );          //!< a wall of the server came in
void ZoneSynced( gZone & zone );                    //!< gZone::ReadSync
void ZoneRemoved( gZone & zone );                   //!< ~gZone
void PlayEntered();                                 //!< the round comes into play: its setup is complete
void PlayLeft( bool leaving );                      //!< the round left play (leaving: the game is being left)
void Frame( bool inPlay );                          //!< once a frame of a game (gGame::GameLoop)
void Reset();                                       //!< a game starts or ends: nothing open goes on
//! the map file the client loaded (gGame.cpp sg_ParseMap: its name as MAP_FILE has it, and the bytes it parsed; empty
//! if past gRecord::Limits::kMaxMap): a round on that map holds it (gRecord::Ev_MapFile). Kept with the setting off too,
//! so a recording turned on in a round has it
void MapLoaded( std::string const & name, std::string const & bytes );
//! RECORD_LOCAL_VIEW 1 and a round is being recorded: the views are wanted
bool ViewWanted();
void View( gRecord::View const & view );            //!< a local player's own view (gViewCapture.cpp)

//! the serial of the round being recorded, or -1 (a chat line's round for the page)
int RecordingRound();
//! the game time its recording began at; only while RecordingRound() is not -1
float RecordingSince();
//! when its recording began (Finished::unixTime of its file); only while RecordingRound() is not -1
int64_t RecordingUnix();
//! why no round is recorded now, for the page's clip note: "off" (the setting is off), "between" (the next round has
//! not come into play), "dropped" (this round's recording stopped); 0 while one is
char const * NotRecordingWhy();

//! the round being recorded as it is now, to the host (Finished::running true); it goes on
void Flush();

//! a finished round, for the host
struct Finished
{
    std::vector< uint8_t > bytes;   //!< the record file
    std::vector< uint8_t > view;    //!< the round's view file (RECORD_LOCAL_VIEW 1); empty: no views
    uint32_t serial = 0;
    int64_t unixTime = 0;
    std::string map;
    float start = 0, end = 0;
    bool joined = false;            //!< the recording began in the round's middle
    bool ended = true;              //!< the round's end was seen (else left, cut, or still running)
    bool running = false;           //!< the round goes on; a later file of the same serial and time takes its place
    bool haveSelf = false;          //!< the local player is known
    int selfId = 0;
    std::string selfName;
    int selfScore = 0;
    std::string selfTeam;           //!< "" without a team
    bool spectating = false;
    std::string winner;             //!< the winning team's name, "" if not known
    int players = 0;                //!< the players with a cycle in the round
};

typedef void ( *Sink )( Finished const & round );
//! where finished rounds go (the page host sets it); without one, RECORD_LOCAL_DIR
void SetSink( Sink sink );
}

#endif
