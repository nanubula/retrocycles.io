// A round of the client's own recording (gRecordLocal.h), built into a game record (gRecordFormat.h, version 2).
// No game code here, so the unit test (src/test/record_local_test.cpp) links it alone.
//
// The client knows less than the room: what the server sent it. A cycle's sync is the server's state of that cycle at a
// game time (position, direction, distance, speed, rubber, brake, turns, the place of its last turn); a new wall of the
// server starts at a turn's corner (its place, direction, distance and time). From these the builder makes the states
// the replay player needs: the spawn (the first sync), a turn state on each corner, a sample at each sync, a brake
// state where the brake changed, and the death (the sync that says dead). A corner comes from the server's wall if the
// client got it, else from a sync whose turn count went up (its last turn's place; the time from the distance between
// two syncs). Each cycle's states go by distance, which only grows, so a late message cannot step a cycle back.
//
// The players' public auths (Ev_Auths) come from the host and the server's login lines (gRecordLocal.cpp): one table in
// the setup, then an event where one changed.
//
// The map file the game loaded for the round goes in the setup (gRecord::Ev_MapFile), so the replay builds the arena the
// player saw.
//
// Never written: pings (the compact form's defaults stay).

#ifndef ArmageTron_gRecordLocalRound_H
#define ArmageTron_gRecordLocalRound_H

#include "gRecordFormat.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace gRecordLocal
{
struct Vec
{
    float x = 0, y = 0;
    Vec() {}
    Vec( float ax, float ay ): x( ax ), y( ay ) {}
};

//! a cycle's state as a sync from the server gave it
struct Sync
{
    float t = 0;
    Vec pos, dir;
    float speed = 0, distance = 0, rubber = 0, malus = 0, reservoir = 0;
    uint8_t braking = 0;
    uint16_t turns = 0;
    Vec lastTurn;           //!< where the cycle last turned
    bool alive = true;
};

//! where one of the server's walls of a cycle starts
struct WallStart
{
    float t = 0;
    Vec pos, dir;
    float distance = 0;
};

//! the turn (+1 or -1) from one driving direction to another; the default takes +1 as clockwise (eAxis)
typedef int ( *TurnDirFunc )( Vec const & from, Vec const & to, void * data );

//! what a round's build found, for the checks
struct BuildStats
{
    int lives = 0, samples = 0, corners = 0, cornersFromWalls = 0, cornersFromSyncs = 0, lostCorners = 0, deaths = 0, credited = 0;
};

//! Limits of one round in memory; a round past them is dropped.
struct RoundLimits
{
    static constexpr size_t kMaxItems = 2000000;   //!< syncs, walls and other events together
    static constexpr float kMaxLength = 4 * 3600;  //!< seconds
};

class RoundBuilder
{
public:
    RoundBuilder( uint32_t serial, int64_t unixTime );

    //! when the round's recording begins (unix seconds), if later than the builder was made
    void SetBegin( int64_t unixTime ) { unixTime_ = unixTime; }

    //! the round's map and setting lines ("NAME value\n"), known when it comes into play
    void SetInfo( std::string const & map, std::string const & settings );
    //! the map file the game loaded for the round (gRecord::Ev_MapFile); empty, or past gRecord::Limits::kMaxMap: none
    void SetMapFile( std::string const & bytes ) { mapFile_ = bytes; }

    // the world's state, written where it changed: a team or player only when it differs from what was written, at
    // its place in the stream by game time t
    void Team( float t, gRecord::Team const & team );
    void Player( float t, gRecord::Player const & player );
    bool HasPlayer( uint16_t id ) const;
    void PlayerGone( float t, uint16_t id );
    //! the players' public auths now, by player id: one that differs from what was written is written at game time t (all
    //! of the setup's in one table); a player not in the map keeps what was written, a player gone loses it
    void Auths( float t, std::map< uint16_t, std::string > const & auths );
    void Zone( gRecord::Zone const & zone );
    void ZoneGone( float t, uint16_t id );

    //! a new cycle of a player (a life); returns its handle for the calls below. Riding: it rode before the recording
    //! began (a round joined in its middle); its path up to the first sync comes from its walls, as far back as they join.
    int NewLife( uint16_t player, bool riding = false );
    void LifeSync( int life, Sync const & sync );
    void DropLife( int life );      //!< it is of another round: nothing of it is written
    void LifeWall( int life, WallStart const & wall );

    //! the round's setup is complete: what came before it is the setup. Joined: the recording begins at t, in a round
    //! that runs already (the start is then t, not the first sync's time)
    void SetupDone( float t, bool joined = false );
    bool IsSetUp() const { return setupDone_; }

    //! What the server's text said about a death at game time t (gRecordLocalText.h): the victim, the killer (0: not
    //! known) and the cause (gRecord::DeathCause). At the end it goes to that victim's death nearest in time, within
    //! kCreditWindow seconds before or after it; a death no line names keeps killer 0 and cause Death_Other.
    void Credit( float t, uint16_t victim, uint16_t killer, uint8_t cause );
    static constexpr float kCreditWindow = 2;

    //! a local player's own view (gRecord::Ev_View); in the round's view file only, never in its record
    void View( gRecord::View const & view );
    //! The round's view file (the compact form: the round's start and its views by time) to out; nothing if there are no
    //! views. False if it cannot be written.
    bool FinishView( std::vector< uint8_t > & out ) const;

    //! false once the round went past its limits (it is then dropped)
    bool Ok() const { return ok_; }

    //! Builds the round's events, ending at t with this winner (0: none), and writes the compact file to out. False with a
    //! reason if the round cannot be written. The round can go on after it (the builder keeps what it has).
    bool Finish( float t, uint16_t winnerTeam, std::vector< uint8_t > & out, std::string & why, TurnDirFunc turnDir = 0,
                 void * turnData = 0, BuildStats * stats = 0 );

    //! the events Finish wrote (for the tests)
    std::vector< gRecord::Event > const & Events() const { return events_; }

private:
    struct Item
    {
        float t = 0;
        uint64_t seq = 0;
        gRecord::Event e;
    };
    struct Life
    {
        uint16_t player = 0;
        uint32_t serial = 0;
        uint64_t seq = 0;       //!< when its first sync came
        bool riding = false;    //!< it rode before the recording began
        std::vector< Sync > syncs;
        std::vector< WallStart > walls;
    };

    bool Count();
    void Add( float t, gRecord::Event && e );

    uint32_t serial_;
    int64_t unixTime_;
    std::string map_, settings_, mapFile_;
    std::vector< Item > items_;
    std::vector< Life > lives_;
    std::vector< gRecord::Team > teams_;
    std::vector< gRecord::Player > players_;
    std::vector< gRecord::Zone > zones_;
    std::map< uint16_t, std::string > auths_;
    struct DeathCredit
    {
        float t = 0;
        uint16_t victim = 0, killer = 0;
        uint8_t cause = 0;
        bool used = false;
    };
    std::vector< DeathCredit > credits_;
    uint64_t seq_ = 0, setupSeq_ = 0;
    size_t count_ = 0;
    float setupT_ = 0;
    bool setupDone_ = false, joined_ = false, ok_ = true;
    std::vector< gRecord::Event > events_;
    std::vector< gRecord::View > views_;
};

//! The round's lives by the game's cycles (gRecordLocal.cpp). A cycle's address names it only while the cycle lives: a
//! new cycle can take the address of one that is gone, so the game says Gone at a cycle's end (~gCycle), and the new
//! cycle gets a life of its own.
class LifeIndex
{
public:
    //! the life of this cycle; -1: none
    int Find( void const * cycle ) const
    {
        auto const it = lives_.find( cycle );
        return it == lives_.end() ? -1 : it->second;
    }
    void Add( void const * cycle, int life ) { lives_[ cycle ] = life; }
    void Gone( void const * cycle ) { lives_.erase( cycle ); }
    void Clear() { lives_.clear(); }
    size_t Size() const { return lives_.size(); }

private:
    std::map< void const *, int > lives_;
};

//! The zone types of our servers' line (sty+ct) whose default colour no other type has, by that colour (the client gets
//! every zone as a plain zone); 0: none of them. Win, target and teleport zones are all green, object and checkpoint
//! zones both pink: those stay unknown here.
char const * ZoneKindOfColor( float r, float g, float b );

//! A setting the recording writes: what a replay needs (gameplay, the arena's size and look), nothing else.
bool SettingAllowed( std::string const & name );
}

#endif
