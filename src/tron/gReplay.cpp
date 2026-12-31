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

// The replay player; see gReplay.h.

#include "gReplay.h"

#ifndef DEDICATED

#include "gReplayRound.h"
#include "gReplayView.h"
#include "gReplayWhatIf.h"
#include "gArenaNames.h"

#include "eAdvWall.h"
#include "eCamera.h"
#include "eFloor.h"
#include "eGrid.h"
#include "eSound.h"
#include "eRectangle.h"
#include "ePlayer.h"
#include "rViewport.h"
#include "rScreen.h"
#include "rRender.h"
#include "rGL.h"
#include "gText.h"
#include "tSysTime.h"
#include "eTeam.h"
#include "eTimer.h"
#include "gCycle.h"
#include "gExplosion.h"
#include "gArena.h"
#include "gGame.h"
#include "gWall.h"
#include "gWinZone.h"
#include "nConfig.h"
#include "tConfiguration.h"
#include "tSysTime.h"
#ifdef __EMSCRIPTEN__
#include "tResourceManager.h"
#endif

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <vector>

using namespace gRecord;

// gGame.cpp
void sg_ReplayLeave();
extern gArena Arena;

//! reads and writes the private state of cycles, walls and zones for the player
struct gReplayAccess
{
    struct Deviation
    {
        float pos = 0;      //!< where the cycle was on its own against the recorded place
        float corner = -1;  //!< a turn: the new wall's start against the recorded place
        float lastTime = 0; //!< how far the cycle was simulated
        float speed = 0;    //!< the cycle's own speed then
    };
    static Deviation ApplyState( gCycle & c, CycleState const & s );
    static gCycle * Spawn( eGrid * grid, ePlayerNetID * player, CycleState const & s );
    static void Die( gCycle & c, Death const & d );
    //! the cycle's wall, if it has none yet (and CYCLE_WALL_TIME has passed)
    static void FirstWall( gCycle & c );
    static void ApplyZone( gZone & z, Zone const & in );
    static gZone * CreateZone( eGrid * grid, Zone const & in );
    static void StepTo( gCycle & c, float t );
    //! the cycle at this place at time t, on its line: a state between two recorded ones
    static void Place( gCycle & c, float t, eCoord const & place, float distance, float speed, float rubber, float brakeReservoir );
    //! a cycle driven past this distance is put back at the place, standing (HoldBeforeDeath)
    static void Hold( gCycle & c, float t, eCoord const & place, float distance );
    //! a short seek back (ShortBack): the cycle at its recorded state a, as it was then (its line, its brake)
    static void Back( gCycle & c, CycleState const & a );
    //! its wall changed after time t (a turn, its first wall, a part of it dropped into the grid): it is built again
    static bool WallSince( gCycle const & c, float t );
    //! left behind by a short seek back: dead with no explosion and nothing said, its wall given to the grid (where it
    //! stops nothing: gReplay::Discarded)
    static void Discard( gCycle & c );
    //! its current wall's ends (false: none)
    static bool WallEnds( gCycle const & c, eCoord & beg, eCoord & end );
    //! a zone back at time t (a short seek back): its turn and its place then
    static void ZoneBack( gZone & z, float t );
};

namespace
{
//! a player of the record, moved by the record alone
class gReplayPlayer: public ePlayerNetID
{
public:
    gReplayPlayer(): ePlayerNetID( -1 ) {}
    bool IsHuman() const override { return false; }
};

// files for the checks of the test runs; never saved
tString s_checkFile;
#if !defined(AA_SDL3) || defined(AA_DESKTOP_TEST_BUILD)
tSettingItem< tString > s_checkFileConf( "REPLAY_CHECK_FILE", s_checkFile );
#endif
FILE * s_check = 0;

// how far a fast forward simulates in one step
REAL s_stepSeconds = .05f;
// a seek to the round's first seconds plays them again from the start rather than building the world from the record
REAL const kSeekPlayUpTo = 30;
tSettingItem< REAL > s_stepSecondsConf( "REPLAY_FF_STEP", s_stepSeconds );

// *** the rounds

gReplay::Round s_current, s_next;
bool s_haveCurrent = false, s_haveNext = false;
bool s_startWanted = false;     // a round waits for its game
bool s_on = false;              // the game is a replay
bool s_leaving = false;

// rounds held ready (gReplay::Prepare, API.md "A round held ready"): read and checked, each in a slot. The game has one
// grid, so a round held is its record, not its world: a cut to it (gReplay::Swap) builds the world once, at the cut's
// time, in the frame that asks for it. The round shown is moved out of its slot and comes back to it when another
// takes its place, so the page can cut to and fro between the rounds of its slots without giving a file again.
int const kHeldSlots = 8;
struct Held
{
    bool have = false;
    bool out = false;           //!< its round is the one shown (s_current)
    gReplay::Round round;
    double at = 0;              //!< the round time a cut goes to, if the cut names none
};
Held s_held[ kHeldSlots ];
int s_currentSlot = -1;         // the slot the shown round came from; -1: none (replayLoad's round)
bool s_swapWanted = false;      // a cut to s_swapSlot at s_swapAt: the next frame starts it (PlayFrame, BeginRound)
int s_swapSlot = -1;
double s_swapAt = 0;
bool s_swapPending = false;     // the cut's round is set up: its first frame goes to the cut's time
double s_swapStarted = 0;
#ifdef __EMSCRIPTEN__
bool s_prefetching = false;     // a held round's map is being fetched ahead (polled by PlayFrame)
#endif

//! the shown round back into the slot it came from, before another round takes its place
void CurrentHome()
{
    if ( s_currentSlot >= 0 && s_held[ s_currentSlot ].have && s_held[ s_currentSlot ].out )
    {
        s_held[ s_currentSlot ].round = std::move( s_current );
        s_held[ s_currentSlot ].out = false;
    }
    s_currentSlot = -1;
}

// *** the clock

bool s_playing = true;
double s_speed = 1;
double s_clock = 0;             // the game time shown
double s_lastWall = -1;
bool s_seekWanted = false;
double s_seekTo = 0;            // game time
bool s_roundLive = false;       // the round's world exists (SetupRound ran)
bool s_atStart = false;         // the next frame starts the round's clock
bool s_nextWanted = false;      // move to the next round at the next frame
int s_winner = -1;              // the record's winning team, once the round's end is applied (0: none)
bool s_building = false;        // a seek's rebuild: the setup leaves its spawns to BuildAt
std::vector< CycleState > s_setupSpawns;

// *** the world

EventQueue s_queue;

// each cycle's recorded states in the order of the file, and how many of them were applied. Between two states on one
// line the cycle is placed where the record puts it, not where the game would drive it: the old records hold a state
// at each turn only, and a cycle simulated alone for seconds misses the acceleration of the walls around it.
struct Track
{
    std::vector< CycleState > states;
    size_t applied = 0;
    std::vector< Death > deaths;   //!< the cycle's deaths in the round, in time order
    std::vector< size_t > spawns;  //!< the indices of its spawns in states
};
std::map< uint16_t, Track > s_tracks;

// *** the short way back. A seek back builds the world again (RebuildWorld: 15 to 80 ms, in a round's first 30 s the
// more the later). A seek back of at most REPLAY_SHORT_BACK seconds over which nothing happened but the cycles' states
// (and the players' and teams' looks and scores) takes the cycles back on their lines instead, as the game's lag
// compensation steps a cycle back on its wall (gCycle.cpp), and keeps the events it took back to apply them again
// (s_redo). A cycle whose wall changed in between (a turn) is built again from its own states, as BuildAt builds each
// cycle, and the old one is left behind: not drawn, its walls stop nothing (gReplay::Discarded), until the next world.
// Anything else in between (a spawn, a death, a zone, the settings, the round's end), a drop in, a what-if, the
// player's own view, or many cycles left behind already: the world built again, as before
struct Applied
{
    float at = 0;       //!< when it was due
    Event e;
    Zone before;        //!< Ev_Zone: the zone as it was (put back when the event is taken back)
};
std::deque< Applied > s_history;    //!< the events applied that a short way back takes back, oldest first
float s_backFrom = -1e9f;           //!< no short way back to before this time (s_history does not reach further)
int s_backFromType = 0;             //!< the event there, if it was one (the seek's log line)
std::deque< Applied > s_redo;       //!< taken back: applied again before anything in the queue (which comes after)
std::vector< tJUST_CONTROLLED_PTR< gCycle > > s_discarded;
std::set< gCycle const * > s_discardedSet;
size_t const kDiscardMost = 64;
// (0: off, until gCycle.cpp leaves the walls of a cycle left behind undrawn and a wall's tail is put back: without that the picture has
// walls that are not driven yet, and trails that are too short)
REAL s_shortBack = 0;
tSettingItem< REAL > s_shortBackConf( "REPLAY_SHORT_BACK", s_shortBack );
// the check of the short way back: after each one the world is built again the long way and the two are compared
// (stdout "REPLAY: short back check"); never saved
bool s_shortBackCheck = false;
size_t s_shortAgain = 0;          // the cycles the last short way back built again (the seek's log line)
tSettingItem< bool > s_shortBackCheckConf( "REPLAY_SHORT_BACK_CHECK", s_shortBackCheck );

//! an event applied (ApplyDue): kept for a short way back, or the point no short way back goes past. before: a zone's
//! state before its event (none: a new zone, which a short way back does not take away)
void Remember( float at, Event const & e, Zone const * before = nullptr )
{
    switch ( e.type )
    {
    case Ev_Zone:
        if ( !before )
        {
            s_backFrom = std::max( s_backFrom, at );
            s_backFromType = e.type;
            s_history.clear();
            break;
        }
        // fall through
    case Ev_Cycle:
    case Ev_Player:
    case Ev_Team:
    {
        Applied a;
        a.at = at;
        a.e = e;
        if ( before )
            a.before = *before;
        s_history.push_back( std::move( a ) );
        // a little more than the most a short way back goes
        float const keep = float( s_shortBack ) + 1;
        while ( !s_history.empty() && s_history.front().at < at - keep )
        {
            s_backFrom = std::max( s_backFrom, s_history.front().at );
            s_backFromType = 0;
            s_history.pop_front();
        }
        break;
    }
    // nothing in the world (Apply leaves them)
    case Ev_SetupDone:
    case Ev_Clock:
    case Ev_Text:
        break;
    default:
        s_backFrom = std::max( s_backFrom, at );
        s_backFromType = e.type;
        s_history.clear();
        break;
    }
}

bool s_interpolate = true;
tSettingItem< bool > s_interpolateConf( "REPLAY_INTERPOLATE", s_interpolate );
// a cycle after its last recorded state before its death: the game drives it on, and a replay's cycles cannot die
// (gCycle::Vulnerable), so it drove through the wall it died on and vanished on the far side. It is held at its death's
// place until the death's time, as the game's rubber holds a cycle at a wall (HoldBeforeDeath). 0: the old drive on,
// for comparing; never saved
bool s_holdDeath = true;
tSettingItem< bool > s_holdDeathConf( "REPLAY_DEATH_HOLD", s_holdDeath );

// the states' times made to agree with their places (RetimeRound, gReplayRound.h). 0: the times of the record, as before
// (read when a round is loaded: a round loaded before keeps its times). Never saved
bool s_retime = true;
tSettingItem< bool > s_retimeConf( "REPLAY_RETIME", s_retime );

float s_simulated = 0;          // the world is simulated and its events applied up to here
std::map< uint16_t, tCONTROLLED_PTR( gReplayPlayer ) > s_players;
std::map< uint16_t, tJUST_CONTROLLED_PTR< gCycle > > s_cycles;
std::map< uint16_t, tCONTROLLED_PTR( eTeam ) > s_teams;
std::map< uint16_t, tJUST_CONTROLLED_PTR< gZone > > s_zones;
std::map< uint16_t, Zone > s_zoneStates;     // each zone's last state from the record (its colour, its place)
std::map< uint16_t, eCoord > s_teamStarts;   // where each team's cycles start this round (their mean)
// each team's base as first found this round (its zone's place and radius): kept when the zone falls and goes, so
// the team's name stays behind its own base
std::map< uint16_t, std::pair< eCoord, REAL > > s_teamBases;

// the team names the arena shows (gArenaNames.h; the page sets them from the match): entries
// "<the record's team name>=<the name to show>[=#rrggbb]" split by ";", side a first; never saved
class gReplayTeamsConf: public tConfItemLine
{
public:
    gReplayTeamsConf( char const * title, tString & s ): tConfItemBase( title ), tConfItemLine( title, s ) {}
    bool Save() override { return false; }
};
tString s_teamNames;
gReplayTeamsConf s_teamNamesConf( "REPLAY_TEAMS", s_teamNames );
// the player names the cycles' name tags show (the page sets them from the match's rosters): entries
// "<the record's player name>=<the name to show>" split by ";"; never saved
tString s_playerNames;
gReplayTeamsConf s_playerNamesConf( "REPLAY_NAMES", s_playerNames );
// the name labels' height in pixels of a 1080-line picture (gReplay::LabelsOn); 0: the game's labels; below 0: none
REAL s_namePx = 0;
tSettingItem< REAL > s_namePxConf( "REPLAY_NAME_PX", s_namePx );
// the name over the cycle the camera rides (gReplay::NameHidden); 0: the others' names only
bool s_nameFollowed = true;
tSettingItem< bool > s_nameFollowedConf( "REPLAY_NAME_FOLLOWED", s_nameFollowed );
// where the name labels may not show (the play page's menu over the picture): rectangles "x0,y0,x1,y1" split by ";",
// shares of the picture from its top left; a label that would touch one fades out. Never saved
tString s_nameAvoid;
gReplayTeamsConf s_nameAvoidConf( "REPLAY_NAME_AVOID", s_nameAvoid );
// each team's cycles in shades of the team's colour (the page sets it for records whose teammates share one
// colour: the pickup matches rebuilt from match logs): the first player by id in the team's colour, each next one
// lighter, the last kShadeWhite of the way to white; cycles, walls, explosions and name labels; never saved
bool s_shades = false;
tSettingItem< bool > s_shadesConf( "REPLAY_SHADES", s_shades );
// the replay's sound effects (the play page turns them off for the list behind its home menu; the music plays on):
// read by the mixer while a replay runs (eSound.h se_effectsMuted); never saved
bool s_replaySound = true;
tSettingItem< bool > s_replaySoundConf( "REPLAY_SOUND", s_replaySound );
bool ReplaySoundMuted()
{
    return !s_replaySound && gReplay::Active();
}
struct ReplaySoundHook
{
    ReplaySoundHook() { se_effectsMuted = &ReplaySoundMuted; }
} s_replaySoundHook;
REAL const kShadeWhite = .6f;
eGrid * s_grid = 0;

// the camera's choice and where it stood, kept over a rebuild
int s_follow = -1;
int s_cameraMode = -1;
eCamera::Pose s_cameraPose;
bool s_havePose = false;

// each map played as the map gives it, in map units (a place times the arena's size factor is a grid place): its
// spawn points, for the rounds whose records do not say the arena's size, and its rim, for replayInfo
struct MapShape
{
    std::vector< gReplay::Spot > points;
    bool haveBounds = false;
    eCoord low, high;
};
std::map< std::string, MapShape > s_mapShapes;
bool s_rebuildWanted = false;   // the round's arena was built at another size than the record's: built again
bool s_wrongArena = false;      // the round's arena size is not known and its cycles drive outside the rim

// *** check numbers (REPLAY_CHECK_FILE)

struct Stat
{
    std::vector< float > values;
    void Add( float v ) { values.push_back( v ); }
    void Print( char const * name )
    {
        if ( values.empty() || !s_check )
            return;
        std::sort( values.begin(), values.end() );
        size_t n = values.size();
        std::fprintf( s_check, "STAT %s n=%d p50=%.6f p95=%.6f p99=%.6f max=%.6f\n", name, int( n ), values[ n / 2 ], values[ size_t( n * .95 ) ],
                      values[ size_t( n * .99 ) ], values[ n - 1 ] );
        values.clear();
    }
};
Stat s_devTurn, s_devSample, s_corner;
bool s_measure = false;         // only while played forward from the start, not again after a seek back

ePlayer * Viewer()
{
    return ePlayer::PlayerConfig( 0 );
}

eCamera * ViewerCamera()
{
    ePlayer * p = Viewer();
    return p ? static_cast< eCamera * >( p->cam ) : 0;
}

float StartTime()
{
    return s_current.start;
}

float EndTime()
{
    return s_current.end;
}

// each player's shade in the round, by id: worked out once a round (the first time it is asked), so a teammate who
// joins or leaves later changes no one's colour; a new round starts again (Load, BeginRound, GameEnded: a round's number and
// time do not tell the rounds of two records apart, a record made from a match log has no time)
std::map< uint16_t, gRealColor > s_shadeOf;

//! with REPLAY_SHADES, a player's shade of their team's colour (gReplay.cpp s_shades); false: no shade
bool ShadeFor( ePlayerNetID const * player, gRealColor & out )
{
    eTeam const * team = player ? player->CurrentTeam() : 0;
    if ( !s_shades || !team )
        return false;
    int n = 0, rank = -1, id = -1;
    for ( auto const & p : s_players )
        if ( p.second && p.second->CurrentTeam() == team )
        {
            if ( static_cast< ePlayerNetID const * >( p.second ) == player )
            {
                rank = n;
                id = p.first;
            }
            ++n;
        }
    if ( rank < 0 )
        return false;
    auto const known = s_shadeOf.find( uint16_t( id ) );
    if ( known != s_shadeOf.end() )
    {
        out = known->second;
        return true;
    }
    REAL const f = n > 1 ? kShadeWhite * rank / ( n - 1 ) : 0;
    REAL const c[3] = { team->R() / 15.f, team->G() / 15.f, team->B() / 15.f };
    out.r = c[0] + ( 1 - c[0] ) * f;
    out.g = c[1] + ( 1 - c[1] ) * f;
    out.b = c[2] + ( 1 - c[2] ) * f;
    s_shadeOf[ uint16_t( id ) ] = out;
    return true;
}

// *** settings

bool AllowSetting( std::string const & name )
{
    // maps by path from the default repository, whatever the record's servers were; and no camera forbidden
    static char const * const denied[] = { "MAP_URI", "RESOURCE_REPOSITORY", "CAMERA_FORBID", "CAMERA_OVERRIDE_CUSTOM_SERVER" };
    for ( char const * prefix : denied )
        if ( name.compare( 0, std::strlen( prefix ), prefix ) == 0 )
            return false;
    return true;
}

//! the record's setting lines, to the network settings only: what a server could set, never the player's own
void ApplySettings( std::string const & lines )
{
    bool const print = tConfItemBase::printChange;
    tConfItemBase::printChange = false;
    tCurrentAccessLevel elevator( tAccessLevel_Owner, true );
    size_t at = 0;
    while ( at < lines.size() )
    {
        size_t end = lines.find( '\n', at );
        if ( end == std::string::npos )
            end = lines.size();
        std::string line = lines.substr( at, end - at );
        at = end + 1;
        size_t const space = line.find( ' ' );
        std::string const name = line.substr( 0, space );
        if ( name.empty() || !AllowSetting( name ) )
            continue;
        auto const item = tConfItemBase::GetConfItemMap().find( tString( name.c_str() ) );
        if ( item == tConfItemBase::GetConfItemMap().end() || !dynamic_cast< nConfItemBase * >( item->second ) )
            continue;
        // a map with a download address: the path only (old records name hosts that are gone)
        if ( name == "MAP_FILE" && space != std::string::npos )
        {
            size_t const paren = line.find( '(', space );
            if ( paren != std::string::npos )
                line.resize( paren );
        }
        std::istringstream s( line );
        tConfItemBase::LoadLine( s );
    }
    tConfItemBase::printChange = print;
}

// the server's arena size factor (gArena.cpp): a record of the client's own recording from an older client does not
// hold it, and the arena was built at the default size (cycles outside the rim on a server with another SIZE_FACTOR)
char const * const kArenaSize = "REAL_ARENA_SIZE_FACTOR";

//! the cycles' spawns of a round's setup
std::vector< gReplay::Spot > SetupSpawns( gReplay::Round const & round )
{
    std::vector< gReplay::Spot > spawns;
    for ( Event const & e : round.events )
    {
        if ( e.type == Ev_SetupDone )
            break;
        if ( e.type == Ev_Spawn )
        {
            gReplay::Spot s;
            s.x = e.cycle.x;
            s.y = e.cycle.y;
            s.dx = e.cycle.dx;
            s.dy = e.cycle.dy;
            spawns.push_back( s );
        }
    }
    return spawns;
}

//! the round's arena size factor: as its settings say, else from its spawns and the spawn points of its map (once a
//! round on that map was built); 0 if not known
float RoundSize( gReplay::Round const & round )
{
    std::string value;
    if ( gReplay::SettingOf( round.settings, kArenaSize, value ) )
    {
        float const size = float( std::atof( value.c_str() ) );
        return std::isfinite( size ) && size > 0 ? size : 0;
    }
    auto const shape = s_mapShapes.find( round.begin.map );
    return shape == s_mapShapes.end() ? 0 : gReplay::SizeFromSpawns( shape->second.points, SetupSpawns( round ) );
}

//! the arena size of the current round into its settings (they are applied again at each build) and now
void SetRoundSize( float size )
{
    char line[64];
    std::snprintf( line, sizeof line, "%s %.6g\n", kArenaSize, double( size ) );
    s_current.settings += line;
    ApplySettings( line );
    std::printf( "REPLAY: round %u: the arena size %.4g, from the spawns\n", s_current.begin.serial, double( size ) );
    std::fflush( stdout );
}

// *** the world

eTeam * TeamFor( uint16_t id )
{
    if ( id == 0 )
        return 0;
    auto it = s_teams.find( id );
    if ( it != s_teams.end() )
        return it->second;
    eTeam * team = tNEW( eTeam );
    s_teams[ id ] = team;
    return team;
}

//! a name of the record as the game's Latin-1. A room writes the game's own bytes; a converted old recording may
//! hold UTF-8: text that is valid UTF-8 with every character below 256 is taken as that.
tString GameText( std::string const & text )
{
    std::string latin;
    bool multi = false;
    for ( size_t i = 0; i < text.size(); ++i )
    {
        unsigned char const c = text[i];
        if ( c < 0x80 )
        {
            latin += char( c );
            continue;
        }
        unsigned char const next = i + 1 < text.size() ? text[ i + 1 ] : 0;
        if ( ( c == 0xc2 || c == 0xc3 ) && ( next & 0xc0 ) == 0x80 )
        {
            latin += char( ( ( c & 0x03 ) << 6 ) | ( next & 0x3f ) );
            ++i;
            multi = true;
            continue;
        }
        // not UTF-8 of Latin-1: the bytes as they are
        return tString( text.c_str() );
    }
    return tString( multi ? latin.c_str() : text.c_str() );
}

void ApplyTeam( Team const & t )
{
    eTeam * team = TeamFor( t.id );
    if ( !team )
        return;
    team->SetLook( t.r, t.g, t.b, GameText( t.name ) );
    team->SetScore( t.score );
}

void ApplyPlayer( Player const & p )
{
    tCONTROLLED_PTR( gReplayPlayer ) & slot = s_players[ p.id ];
    if ( !slot )
        slot = tNEW( gReplayPlayer );
    gReplayPlayer * player = slot;
    player->SetName( GameText( p.name ) );
    player->r = p.r;
    player->g = p.g;
    player->b = p.b;
    player->ping = p.ping;
    player->SetScore( p.score );
    eTeam * team = TeamFor( p.team );
    if ( team != player->CurrentTeam() )
    {
        player->SetTeamForce( team );
        player->UpdateTeamForce();
    }
}

void RemovePlayer( uint16_t id )
{
    auto cycle = s_cycles.find( id );
    if ( cycle != s_cycles.end() )
    {
        if ( cycle->second && cycle->second->Alive() )
            cycle->second->Kill();
        s_cycles.erase( cycle );
    }
    auto it = s_players.find( id );
    if ( it == s_players.end() )
        return;
    if ( it->second )
        it->second->RemoveFromGame();
    s_players.erase( it );
}

void ApplyZone( Zone const & z )
{
    s_zoneStates[ z.id ] = z;
    auto it = s_zones.find( z.id );
    if ( it == s_zones.end() )
    {
        if ( s_grid )
            s_zones[ z.id ] = gReplayAccess::CreateZone( s_grid, z );
        // the test runs: each zone the replay makes (or cannot make: no grid yet)
        if ( s_check )
            std::fprintf( s_check, "ZONE %u id=%d t=%.3f pos=%.2f,%.2f radius=%.2f+%.2f/s velocity=%.2f,%.2f color=%.3f,%.3f,%.3f effect=%s %s\n",
                          s_current.begin.serial, z.id, z.t, z.posOffset[0], z.posOffset[1], z.radiusOffset, z.radiusSlope, z.posSlope[0],
                          z.posSlope[1], z.r, z.g, z.b, z.effect.empty() ? "-" : z.effect.c_str(), s_grid ? "made" : "no_grid" );
    }
    else if ( it->second )
        gReplayAccess::ApplyZone( *it->second, z );
}

void ZoneGone( uint16_t id )
{
    s_zoneStates.erase( id );
    auto it = s_zones.find( id );
    if ( it == s_zones.end() )
        return;
    if ( it->second )
        it->second->RemoveFromGame();
    s_zones.erase( it );
}

void Apply( Event & e )
{
    switch ( e.type )
    {
    case Ev_Settings:
        ApplySettings( e.settings );
        break;
    case Ev_Team:
        ApplyTeam( e.team );
        break;
    case Ev_Player:
        ApplyPlayer( e.player );
        break;
    case Ev_PlayerGone:
        // a driven cycle's end is its own (gReplayWhatIf)
        if ( !gReplayWhatIf::Driven( e.id ) )
            RemovePlayer( e.id );
        break;
    case Ev_Zone:
        ApplyZone( e.zone );
        break;
    case Ev_ZoneGone:
        ZoneGone( e.id );
        break;
    case Ev_Spawn:
    {
        ++s_tracks[ e.cycle.player ].applied;
        auto it = s_players.find( e.cycle.player );
        if ( it == s_players.end() || !it->second || !s_grid || gReplayWhatIf::Driven( e.cycle.player ) )
            break;
        tJUST_CONTROLLED_PTR< gCycle > & cycle = s_cycles[ e.cycle.player ];
        if ( cycle && cycle->Alive() )
            cycle->Kill();
        cycle = gReplayAccess::Spawn( s_grid, it->second, e.cycle );
        if ( s_check && s_measure )
            std::fprintf( s_check, "SPAWN %u %d %.5f %.5f %.5f\n", s_current.begin.serial, e.cycle.player, e.cycle.t, e.cycle.x, e.cycle.y );
        break;
    }
    case Ev_Cycle:
    {
        ++s_tracks[ e.cycle.player ].applied;
        auto it = s_cycles.find( e.cycle.player );
        if ( it == s_cycles.end() || !it->second || !it->second->Alive() || gReplayWhatIf::Driven( e.cycle.player ) )
            break;
        gCycle & cycle = *it->second;
        gReplayAccess::StepTo( cycle, e.cycle.t );
        gReplayAccess::Deviation const d = gReplayAccess::ApplyState( cycle, e.cycle );
        if ( s_measure )
        {
            if ( e.cycle.kind == Cycle_Sample )
                s_devSample.Add( d.pos );
            else
                s_devTurn.Add( d.pos );
            if ( d.corner >= 0 )
                s_corner.Add( d.corner );
            // the far ones, one by one
            if ( s_check && d.pos > 1 )
                std::fprintf( s_check, "FAR %u %d %d %.5f %.3f speed=%.3f record=%.3f\n", s_current.begin.serial, e.cycle.kind, e.cycle.player, e.cycle.t, d.pos, d.speed, e.cycle.speed );
        }
        break;
    }
    case Ev_Death:
    {
        auto it = s_cycles.find( e.death.player );
        if ( it == s_cycles.end() || !it->second || !it->second->Alive() || gReplayWhatIf::Driven( e.death.player ) )
            break;
        gCycle & cycle = *it->second;
        gReplayAccess::StepTo( cycle, e.death.t );
        gReplayAccess::Die( cycle, e.death );
        if ( s_check && s_measure )
            std::fprintf( s_check, "DEATH %u %d %.5f %.5f %.5f %d\n", s_current.begin.serial, e.death.player, e.death.t, e.death.x, e.death.y, e.death.cause );
        break;
    }
    default:
        break;
    }
}

void WriteFinal()
{
    if ( !s_check )
        return;
    s_devTurn.Print( "turn_before_forcing" );
    s_devSample.Print( "sample_before_forcing" );
    s_corner.Print( "turn_corner" );
    std::fprintf( s_check, "ROUND_END %u %.5f winner=%d\n", s_current.begin.serial, s_clock, s_winner );
    for ( auto const & p : s_players )
        if ( p.second )
        {
            auto const c = s_cycles.find( p.first );
            bool const alive = c != s_cycles.end() && c->second && c->second->Alive();
            std::fprintf( s_check, "FINAL %u %d %d alive=%d team=%d\n", s_current.begin.serial, p.first, p.second->Score(), alive ? 1 : 0,
                          p.second->CurrentTeam() ? int( p.second->CurrentTeam()->Score() ) : -1 );
        }
    for ( auto const & t : s_teams )
        if ( t.second )
            std::fprintf( s_check, "FINAL_TEAM %u %d %d\n", s_current.begin.serial, t.first, t.second->Score() );
    std::fflush( s_check );
}

//! a zone's state before its event is applied (Remember)
Zone const * ZoneBefore( Event const & e, Zone & keep )
{
    if ( e.type != Ev_Zone )
        return nullptr;
    auto const it = s_zoneStates.find( e.zone.id );
    if ( it == s_zoneStates.end() || !s_zones.count( e.zone.id ) )
        return nullptr;
    keep = it->second;
    return &keep;
}

//! applies the events due at time t
void ApplyDue( float t )
{
    // what a short way back took back was before everything in the queue
    while ( !s_redo.empty() && s_redo.front().at <= t )
    {
        Applied a = std::move( s_redo.front() );
        s_redo.pop_front();
        Zone keep;
        Zone const * before = ZoneBefore( a.e, keep );
        Apply( a.e );
        Remember( a.at, a.e, before );
    }
    if ( !s_redo.empty() )
        return;
    while ( !s_queue.Empty() && s_queue.FrontDue( t ) )
    {
        Event & e = s_queue.Front().e;
        bool const end = e.type == Ev_RoundEnd;
        if ( end )
            s_winner = e.roundEnd.winnerTeam;
        Zone keep;
        Zone const * before = end ? nullptr : ZoneBefore( e, keep );
        if ( !end )
            Apply( e );
        Remember( s_queue.Front().at, e, before );
        s_queue.Pop();
        if ( end && s_measure )
        {
            WriteFinal();
            s_measure = false;
        }
    }
}

//! the cycles between two of their states, at time t
void Interpolate( float t )
{
    if ( !s_interpolate )
        return;
    for ( auto & c : s_cycles )
    {
        if ( !c.second || !c.second->Alive() || gReplayWhatIf::Driven( c.first ) )
            continue;
        auto tr = s_tracks.find( c.first );
        if ( tr == s_tracks.end() || tr->second.applied == 0 || tr->second.applied >= tr->second.states.size() )
            continue;
        CycleState const & a = tr->second.states[ tr->second.applied - 1 ];
        CycleState const & b = tr->second.states[ tr->second.applied ];
        float const span = b.t - a.t;
        if ( span <= 1e-4f || t <= a.t || t >= b.t )
            continue;
        // b on a's line, ahead by the distance between them: else the game drives
        float const along = b.distance - a.distance;
        float const ex = a.x + a.dx * along - b.x, ey = a.y + a.dy * along - b.y;
        if ( along < 0 || ex * ex + ey * ey > .25f )
            continue;
        // the distance as a cubic with the recorded speeds at both ends, kept between them. The end speeds are scaled to
        // the segment's average speed (along / span): recorded speeds that do not agree with it made the cycle surge,
        // overshoot and wait (rubber against a wall); with no speed or no distance, linear in time
        float const u = ( t - a.t ) / span;
        float const u2 = u * u, u3 = u2 * u;
        float const mean = ( a.speed + b.speed ) * .5f;
        float s = along * u;
        if ( mean > 1e-3f && along > 1e-4f )
        {
            float const k = along / ( span * mean );
            s = ( u3 - 2 * u2 + u ) * span * a.speed * k + ( -2 * u3 + 3 * u2 ) * along + ( u3 - u2 ) * span * b.speed * k;
        }
        if ( s < 0 )
            s = 0;
        if ( s > along )
            s = along;
        gReplayAccess::Place( *c.second, t, eCoord( a.x + a.dx * s, a.y + a.dy * s ), a.distance + s,
                              a.speed + ( b.speed - a.speed ) * u, a.rubber + ( b.rubber - a.rubber ) * u,
                              a.brakeReservoir + ( b.brakeReservoir - a.brakeReservoir ) * u );
    }
}

//! a cycle whose next record of it is its death never passes the death's place: driven on by the game beyond the death's
//! distance, it is put at that distance on its line (the death's place when the line does not reach it) and stands there
//! until the death's time; its wall ends there
void HoldBeforeDeath( float t )
{
    if ( !s_holdDeath )
        return;
    for ( auto & c : s_cycles )
    {
        if ( !c.second || !c.second->Alive() || gReplayWhatIf::Driven( c.first ) )
            continue;
        auto tr = s_tracks.find( c.first );
        if ( tr == s_tracks.end() || tr->second.applied == 0 || tr->second.applied > tr->second.states.size() )
            continue;
        CycleState const & a = tr->second.states[ tr->second.applied - 1 ];
        Death const * d = nullptr;
        for ( Death const & x : tr->second.deaths )
            if ( x.t >= a.t )
            {
                d = &x;
                break;
            }
        // no death to come, a state of the cycle before it, or the death is due (its event places it)
        if ( !d || t >= d->t || ( tr->second.applied < tr->second.states.size() && tr->second.states[ tr->second.applied ].t <= d->t ) )
            continue;
        eCoord const death( d->x, d->y );
        float const along = d->distance - a.distance;
        eCoord place( a.x + a.dx * along, a.y + a.dy * along );
        if ( along < 0 || ( place - death ).NormSquared() > 4 )
            place = death;
        gReplayAccess::Hold( *c.second, t, place, d->distance );
    }
}

bool s_ownSync = true;           // the player's view (OwnStep): the camera is not yet at the view's state of the shown time
void OwnStep( float t, REAL step );

//! the world and its events up to game time `to`, in steps, drawing nothing
void Advance( gGame * game, float to )
{
    REAL const step = s_stepSeconds > .001f ? s_stepSeconds : .001f;
    float t = s_simulated, before = t;
    while ( t < to )
    {
        t += step;
        if ( t > to )
            t = to;
        ApplyDue( t );
        Interpolate( t );
        OwnStep( t, REAL( t - before ) );
        before = t;
        game->Timestep( t, false );
        HoldBeforeDeath( t );
    }
    // what is due at once, also with no time passed
    ApplyDue( to );
    s_simulated = to;
}

//! A seek's world at time t, from the record and without timesteps: the events up to t, and each cycle made at a
//! recorded state from before its visible trail starts, then driven through its later states only. The trail's length
//! is not CYCLE_WALLS_LENGTH alone: it grows with the distance driven and the rubber used (CYCLE_DIST_WALL_SHRINK,
//! CYCLE_RUBBER_WALL_SHRINK) and a player may have their own (SET_CYCLE_WALLS_LENGTH); a trail built from exactly that
//! length lost its oldest stretch after a seek back. So the cycle starts twice the length back (at least
//! 200 more), and the walls' drawing cuts the trail to its real length, as it does in play.
//! The setup ran before (SetupRound with s_building: no cycles yet).
struct Life
{
    bool have = false, dead = false;
    CycleState spawn;
    std::vector< CycleState > states;
    Death death;
};

//! a player's cycle of one life at time t, from the record (BuildAt; ShortBack for one cycle): made at a recorded
//! state from before its visible trail starts, then driven through its later states
void BuildLife( uint16_t id, Life const & l, float t )
{
    REAL const length = gCycle::WallsLength();
    REAL const keep = length > 0 ? std::max( 2 * length, length + 200 ) : 0;
    REAL const stayUp = gCycle::WallsStayUpDelay();
    auto const player = s_players.find( id );
    if ( !l.have || player == s_players.end() || !player->second || !s_grid )
        return;
    // a cycle that died long ago left nothing to see
    if ( l.dead && stayUp >= 0 && t - l.death.t > stayUp + 3 )
        return;

    // the distance at t, and the last state from which the trail still shows
    CycleState const & last = l.states.empty() ? l.spawn : l.states.back();
    float const reach = l.dead ? l.death.distance : last.distance + ( t > last.t ? ( t - last.t ) * last.speed : 0 );
    size_t first = 0;   // states[first - 1] is where the cycle starts; 0: the spawn
    if ( keep > 0 )
    {
        for ( size_t k = l.states.size(); k > 0; --k )
            if ( l.states[ k - 1 ].distance <= reach - keep - 5 && l.states[ k - 1 ].kind != Cycle_Sample )
            {
                first = k;
                break;
            }
    }
    CycleState start = first ? l.states[ first - 1 ] : l.spawn;
    start.spawnTime = l.spawn.spawnTime;
    start.kind = Cycle_Sample;
    tJUST_CONTROLLED_PTR< gCycle > & cycle = s_cycles[ id ];
    cycle = gReplayAccess::Spawn( s_grid, player->second, start );
    // a cycle's first wall comes with its first timestep, and there is none here: without it the trail began at
    // the first turn (an invisible wall)
    gReplayAccess::FirstWall( *cycle );
    for ( size_t k = first; k < l.states.size(); ++k )
    {
        gReplayAccess::ApplyState( *cycle, l.states[k] );
        gReplayAccess::FirstWall( *cycle );
    }
    if ( l.dead )
        gReplayAccess::Die( *cycle, l.death );
}

void BuildAt( float t )
{
    std::map< uint16_t, Life > lives;
    // the lives before a player's present one, in the order they ended: a dead cycle's walls stand for
    // CYCLE_WALLS_STAY_UP_DELAY, past its player's respawn (else a clip of a respawn round begins without them)
    std::vector< std::pair< uint16_t, Life > > past;
    for ( CycleState const & sp : s_setupSpawns )
    {
        Life & l = lives[ sp.player ];
        l = Life();
        l.have = true;
        l.spawn = sp;
        ++s_tracks[ sp.player ].applied;
    }
    s_setupSpawns.clear();

    // the events up to t: the world's events at once, the cycles' collected
    while ( !s_queue.Empty() && s_queue.FrontDue( t ) )
    {
        Event & e = s_queue.Front().e;
        switch ( e.type )
        {
        case Ev_Spawn:
        {
            ++s_tracks[ e.cycle.player ].applied;
            Life & l = lives[ e.cycle.player ];
            if ( l.have )
            {
                // spawned again without a death in the record: it ends at its last state, as in play (Ev_Spawn)
                if ( !l.dead )
                {
                    CycleState const & last = l.states.empty() ? l.spawn : l.states.back();
                    l.dead = true;
                    l.death.player = e.cycle.player;
                    l.death.t = e.cycle.t;
                    l.death.x = last.x;
                    l.death.y = last.y;
                    l.death.distance = last.distance;
                }
                past.push_back( std::make_pair( e.cycle.player, l ) );
            }
            l = Life();
            l.have = true;
            l.spawn = e.cycle;
            break;
        }
        case Ev_Cycle:
        {
            ++s_tracks[ e.cycle.player ].applied;
            Life & l = lives[ e.cycle.player ];
            if ( l.have && !l.dead )
                l.states.push_back( e.cycle );
            break;
        }
        case Ev_Death:
        {
            Life & l = lives[ e.death.player ];
            if ( l.have && !l.dead )
            {
                l.dead = true;
                l.death = e.death;
            }
            break;
        }
        case Ev_PlayerGone:
            lives.erase( e.id );
            for ( auto & entry : past )
                if ( entry.first == e.id )
                    entry.second.have = false;
            Apply( e );
            break;
        case Ev_RoundEnd:
            s_winner = e.roundEnd.winnerTeam;
            break;
        default:
            Apply( e );
            break;
        }
        s_queue.Pop();
    }

    for ( auto const & entry : past )
        BuildLife( entry.first, entry.second, t );
    for ( auto const & entry : lives )
        BuildLife( entry.first, entry.second, t );

    // the living ones on their segment at t, or driven on from their last state
    Interpolate( t );
    for ( auto & c : s_cycles )
        if ( c.second && c.second->Alive() )
            gReplayAccess::StepTo( *c.second, t );
    HoldBeforeDeath( t );
    s_simulated = t;
    s_backFrom = t;
    s_backFromType = 0;
}

void ClearWorld()
{
    s_cycles.clear();
    s_zones.clear();
    s_zoneStates.clear();
    s_queue.Clear();
    s_tracks.clear();
    s_setupSpawns.clear();
    s_history.clear();
    s_redo.clear();
    s_backFrom = -1e9f;
    s_backFromType = 0;
    s_discardedSet.clear();
    s_discarded.clear();
}

int CameraModeByName( std::string const & name )
{
    static char const * const names[] = { "inside", "custom", "free", "follow", "smart", "server", "smartin" };
    for ( int i = 0; i < int( sizeof names / sizeof names[0] ); ++i )
        if ( name == names[i] )
            return i;
    return -1;
}

char const * CameraName( int mode )
{
    switch ( mode )
    {
    case CAMERA_IN: return "inside";
    case CAMERA_CUSTOM: return "custom";
    case CAMERA_FREE: return "free";
    case CAMERA_FOLLOW: return "follow";
    case CAMERA_SMART: return "smart";
    case CAMERA_SERVER_CUSTOM: return "server";
    case CAMERA_SMART_IN: return "smartin";
    default: return "unknown";
    }
}

//! the record id of the player whose cycle the camera watches; -1 if none
int Followed()
{
    eCamera * cam = ViewerCamera();
    if ( !cam )
        return -1;
    eGameObject const * center = cam->Center();
    if ( !center )
        return -1;
    for ( auto const & c : s_cycles )
        if ( c.second && static_cast< eGameObject const * >( c.second ) == center )
            return c.first;
    return -1;
}

bool SetCameraMode( int mode )
{
    eCamera * cam = ViewerCamera();
    if ( !cam || mode < 0 || mode >= CAMERA_COUNT )
        return false;
    for ( int i = 0; i < 2 * CAMERA_COUNT && cam->ModeNumber() != mode; ++i )
        cam->SwitchView();
    return cam->ModeNumber() == mode;
}

//! the camera as it was before a rebuild
void RestoreCamera()
{
    eCamera * cam = ViewerCamera();
    if ( !cam )
        return;
    if ( s_follow >= 0 )
    {
        auto it = s_cycles.find( uint16_t( s_follow ) );
        if ( it != s_cycles.end() && it->second )
            cam->WatchObject( it->second );
    }
    if ( s_cameraMode >= 0 )
        SetCameraMode( s_cameraMode );
    s_ownSync = true;
    // a seek: a new camera starts far off and flies in, and while the timeline is dragged it gets no time to. The free
    // camera stays where it was; the follow camera starts again behind its cycle (it keeps its offset from wherever
    // it was when its cycle changed); the others settle on what they watch at once (a second of their smoothing).
    if ( s_havePose )
    {
        if ( cam->ModeNumber() == CAMERA_FREE )
            cam->SetPose( s_cameraPose );
        else if ( cam->ModeNumber() == CAMERA_FOLLOW )
            cam->PlaceBehindCenter();
        else
            for ( int i = 0; i < 20; ++i )
                cam->Timestep( .05f );
    }
    s_havePose = false;
}

void KeepCamera()
{
    eCamera * cam = ViewerCamera();
    if ( !cam )
        return;
    int const followed = Followed();
    if ( followed >= 0 )
        s_follow = followed;
    s_cameraMode = cam->ModeNumber();
}

//! as KeepCamera, with where the camera stands (a seek inside the round)
void KeepCameraPose()
{
    KeepCamera();
    eCamera * cam = ViewerCamera();
    s_havePose = cam != 0;
    if ( cam )
        cam->GetPose( s_cameraPose );
}

// *** scripted views (gReplay::View): the viewer's camera is the free camera, placed every frame from here

struct V3
{
    REAL x = 0, y = 0, z = 0;
    V3() {}
    V3( REAL x_, REAL y_, REAL z_ ): x( x_ ), y( y_ ), z( z_ ) {}
    V3 operator+( V3 const & o ) const { return V3( x + o.x, y + o.y, z + o.z ); }
    V3 operator-( V3 const & o ) const { return V3( x - o.x, y - o.y, z - o.z ); }
    V3 operator*( REAL f ) const { return V3( x * f, y * f, z * f ); }
};

enum ViewMode { View_Game, View_Orbit, View_Chase, View_Fly, View_Pose, View_Split, View_Frame, View_Count };
char const * const s_viewNames[ View_Count ] = { "game", "orbit", "chase", "fly", "pose", "split", "frame" };

int s_view = View_Game;
int s_viewSavedMode = -1;       // the game's camera mode before the scripted view (-1: not seen yet)
REAL s_viewSavedFov = -1;       // and its field of view
REAL s_viewFov = -1;            // the view's own field of view; <= 0: the saved one
bool s_viewStarted = false;     // s_eye, s_look and s_shownFov hold the camera as shown
V3 s_eye, s_look;               // the scripted camera as last shown: its eye and the point it looks at
REAL s_shownFov = 60;
bool s_viewSnap = false;        // a seek's rebuild: the chase places itself without its springs
// the glide from the camera as it was to the new view
bool s_blendPending = false;
V3 s_blendEye, s_blendLook;
REAL s_blendFov = 60, s_blendTime = 0, s_blendLength = 0;

// orbit; what was not given comes from the arena at the first frame
bool s_orbitOnArena = true, s_orbitFitRadius = true, s_orbitAutoHeight = true, s_orbitAutoAngle = true;
bool s_orbitResolved = false;
eCoord s_orbitCenter;
REAL s_orbitRadius = 45, s_orbitHeight = 25, s_orbitSpeed = 0, s_orbitAngle = 0;
REAL s_orbitAim = 0;             // how far from the centre towards the camera it looks
// the orbit closing in as the round goes on ("zoom": [nearest, seconds]): the radius, the height and the aim at
// round time t scale by nearest + (1 - nearest) * exp(-t / seconds); nearest 1: no zoom
REAL s_orbitZoomNear = 1, s_orbitZoomSeconds = 60;
// the turn by the round's clock, not the wall's ("spinAt": the round second of the first angle): a seek lands on that
// moment's angle
bool s_orbitClocked = false;
REAL s_orbitSpinAt = 0, s_orbitAngle0 = 0, s_orbitPhase0 = 0;
// a circle that would take the eye out over the rim (a base near it): it swings to and fro over the arc inside,
// s_orbitMid +- s_orbitHalf, at s_orbitSpeed in its middle and slowing to a stop at each end
bool s_orbitSwing = false;
REAL s_orbitMid = 0, s_orbitHalf = 0, s_orbitPhase = 0;
// the cycles a base's orbit watches (its attackers, "watch"): one within "reach" of the point and the view leaves the
// circle for a framing of the base and them. It looks one way all the shot, from the arena's middle at the base (the
// side they come from), on the line through the base: it only comes closer and backs off, never moves to the side or
// swings round. It backs off at once when they need it, comes in only when they need 0.3 less (FrameHold), and
// springs of 4.5 s settle it; 34 degrees down and no higher than 150. It blends back to the circle when they go (out
// at 1.2 times the reach, so one at the edge does not flick it)
std::vector< uint16_t > s_orbitWatch;
REAL s_orbitReach = 0, s_orbitBase = 0;    // the reach; the base's own radius ("base")
bool s_frameHave = false, s_frameFresh = false;
eCoord s_frameDir( 0, 1 );                 // the way the framing looks (from the arena's middle to the base)

//! a framing's distance and depth, kept until the picture needs another (FrameFit)
struct FrameHold
{
    bool have = false;
    bool inOnly = false;     // only closer, never back: on the axis point's depth, the distance never more than it was
    REAL back = 0, along = 0;
};
FrameHold s_frameHold;

// the frame view: the listed cycles kept in the picture, looking one way ("dir"), "pitch" degrees down, "margin" round
// them, never nearer than "min", on the line through "at" (the arena's middle if not given): it only comes closer and
// backs off; springs (2.5 s) settle the eye and the look. Until "in" seconds of the round it only comes closer, on a
// straight line to "at" (the opening: the teams drive at each other until they split)
std::vector< uint16_t > s_framePlayers;
REAL s_frameInUntil = 0;
FrameHold s_frameViewHold;
// "reach" and "base": the frame view of a base ("at" its middle, "base" its radius), from behind it: the eye 1.5
// radii behind the zone (out to 2 as the view turns away from the arena's middle, from about 70 degrees on), at most "behind" units past the rim (default -6: 6 in; past it the eye is over the stands' first
// rows and looks over the rim wall, its picture's foot 4 units past the rim), looking along "dir"; only its height changes, from
// "min" to "high", and with it the angle down, from "low" degrees to "pitch" (lower is flatter: trails seen from
// straight above look worse). As low as the zone and the cycles within reach of it (out again beyond 1.2 times it)
// allow: the zone's far rim and those cycles under the picture's top edge, with "margin"; the zone's sides and a
// cycle about to die ("dying": id, round time, ...; in its last 3 s, counted from twice the reach) inside the
// picture's sides, others may be cut at the sides. Higher at once, lower only when a quarter lower does; springs of 2.5 s
REAL s_frameReach = 0, s_frameBase = 0, s_frameHigh = 150, s_frameLow = 48, s_frameBehind = -6;
// every cycle within reach packed in the zone or just round it (1.2 radii in, 1.5 out): the view comes in to 1.35
// radii whatever its angle and may go down to 1.2 radii high, so the zone fills the picture; in and out over
// kTightBlend s, eased (a faster zoom was too abrupt)
bool s_frameTight = false;
REAL s_frameTightMix = 0, s_frameTightFor = 0;
REAL const kTightBlend = 3.5f;
REAL const kTightDwell = 1.5f;   // s the cycles must stay packed (or apart) before the view goes in (or out)
// "spin" (degrees a second, with reach): the base view goes round the zone from "dir", the same view at every angle
// (the viewer's orbit camera on a base); the eye still no farther past the rim than its picture's foot allows. The
// angle goes with the round's clock from "spinAt" (round seconds; default the time the spec came): a seek lands on
// that moment's angle, a pause holds it
REAL s_frameSpin = 0, s_frameSpinAt = 0;
std::vector< uint16_t > s_frameIn;
std::vector< std::pair< uint16_t, REAL > > s_frameDying;
eCoord s_frameViewAxis( 0, 0 );
bool s_frameViewHasAxis = false;
eCoord s_frameViewDir( 0, 1 );
REAL s_framePitch = 34, s_frameMargin = 15, s_frameMin = 40;
bool s_frameViewHave = false;
V3 s_frameViewEye, s_frameViewLook, s_frameViewEyeV, s_frameViewLookV;
V3 s_frameEye, s_frameLook, s_frameEyeV, s_frameLookV;
REAL s_frameMix = 0;

// chase: springs on the cycle's smoothed path, as the attract scene's chase camera (gScene.cpp ReplayChase)
struct ChaseState
{
    int player = -1;
    bool cut = true, have = false;
    REAL yaw = 0, yawVel = 0, along = 0, alongVel = 0, lead = 0, phase = 0;
    eCoord path, head, headVel, dir = eCoord( 1, 0 ), last;
    //! on another cycle, from the start
    void Reset( int id )
    {
        player = id;
        cut = true;
        have = false;
        phase = 0;
    }
};
ChaseState s_chase;              // the chase view's
ChaseState s_splitChase[2];      // the split view's halves when they follow cycles ("chase": [a, b])
bool s_splitChasing = false;
REAL const kChaseLead = 8, kChasePath = 1.8f, kChaseTurn = 1.2f, kChaseFollow = .15f, kChaseFollowAlong = .1f;
REAL const kChasePeriod = 20;   // game seconds of one slow rise and fall

// fly
bool s_flyInit = false;
V3 s_flyEye, s_flyVel;
REAL s_flyYaw = 0, s_flyPitch = 0, s_flyAddYaw = 0, s_flyAddPitch = 0;
REAL s_flyMove[3] = { 0, 0, 0 };
bool s_flyFast = false;
REAL const kFlyPitch = 80 * M_PI / 180;

// pose
V3 s_poseEye, s_poseLook;
// a pose's path on the replay's clock: from round time s_posePathStart one sample every s_posePathStep seconds, each
// eye x, y, z then target x, y, z (none: the pose holds still)
std::vector< REAL > s_posePath;
double s_posePathStart = 0, s_posePathStep = 1;
int const kPosePathMost = 6000;   // samples: ten minutes at 0.1 s

// split: a view over each of two zones, side by side (the left one first)
eCoord s_splitCenter[2];
REAL s_splitRadius[2] = { 10, 10 };
eCoord s_splitUp[2];            // the picture's up on the floor (the way the team's cycles face at the spawn)
bool s_splitHasUp[2] = { false, false };
V3 s_splitEye[2], s_splitLook[2];
bool s_splitReady = false;

REAL Clamp( REAL v, REAL low, REAL high )
{
    return v < low ? low : v > high ? high : v;
}

// the pose's path at round time t: on the line between the two samples round it, held at its ends
void PosePathAt( double t, V3 & eye, V3 & look )
{
    int const n = int( s_posePath.size() / 6 );
    double const k = std::max( 0., std::min( double( n - 1 ), ( t - s_posePathStart ) / s_posePathStep ) );
    int const i = std::min( int( k ), n - 1 ), j = std::min( i + 1, n - 1 );
    REAL const u = REAL( k - i );
    REAL const * a = &s_posePath[ i * 6 ], * b = &s_posePath[ j * 6 ];
    eye = V3( a[0] + ( b[0] - a[0] ) * u, a[1] + ( b[1] - a[1] ) * u, a[2] + ( b[2] - a[2] ) * u );
    look = V3( a[3] + ( b[3] - a[3] ) * u, a[4] + ( b[4] - a[4] ) * u, a[5] + ( b[5] - a[5] ) * u );
}

//! the rim's bounding rectangle; false while there is no arena
bool ArenaBounds( eCoord & low, eCoord & high )
{
    eRectangle const & b = eWallRim::GetBounds();
    low = b.GetLow();
    high = b.GetHigh();
    REAL const w = high.x - low.x, h = high.y - low.y;
    return w > 1 && h > 1 && w < 1e6f && h < 1e6f;
}

//! the camera as an eye and the point 10 units ahead where it looks
void CameraPoints( eCamera * cam, V3 & eye, V3 & look, REAL & fov )
{
    eCamera::Pose p;
    cam->GetPose( p );
    eye = V3( p.pos.x, p.pos.y, p.z );
    eCoord dir = p.dir;
    REAL const len = sqrt( dir.NormSquared() );
    dir = len > 1e-4f ? dir * ( 1 / len ) : eCoord( 1, 0 );
    V3 const d( dir.x, dir.y, Clamp( p.rise, -100, 100 ) );
    look = eye + d * REAL( 10 / sqrt( d.x * d.x + d.y * d.y + d.z * d.z ) );
    fov = p.fov;
}

void PlaceCamera( eCamera * cam, V3 const & eye, V3 const & look, REAL fov )
{
    eCamera::Pose p;
    cam->GetPose( p );
    eCoord const flat( look.x - eye.x, look.y - eye.y );
    REAL const len = sqrt( flat.NormSquared() );
    p.pos = p.lastPos = eCoord( eye.x, eye.y );
    if ( len > 1e-3f )
    {
        p.dir = flat * ( 1 / len );
        p.rise = Clamp( ( look.z - eye.z ) / len, -100, 100 );
    }
    else
        p.rise = look.z < eye.z ? -100 : 100;
    p.top = eCoord( 0, 0 );
    p.z = eye.z;
    if ( fov > 1 && fov < 170 )
        p.fov = fov;
    cam->SetPose( p );
}

// *** the player's view: the game's own camera on the player's cycle, with the player's camera settings,
// view mode and camera keys as the round's view file has them (gReplayView.h). The page gives the view files it may
// show (LoadViews); the files of the last rounds stay, by their serial

std::map< uint32_t, gReplayView::Views > s_viewFiles;
int s_own = -1;                  // the player whose view is shown; -1: none
// a drop in (gReplayWorld, below)
gGame * s_game = 0;              // the replay's game, from its first frame on
bool s_driving = false;          // a drop in: the viewer's camera is the game's own; no scripted view is applied
int s_drivingOwn = -1;           // s_own before it
double s_keptClock = 0;          // gReplayWorld::Keep
bool s_keptAtStart = false, s_keptMeasure = false;
float s_ownAt = 0;               // the game time up to which the view's events are applied

gReplayView::Track const * OwnTrack( int player )
{
    auto const it = s_viewFiles.find( s_current.begin.serial );
    return it == s_viewFiles.end() ? nullptr : it->second.Of( player );
}

//! the camera mode a view's mode stands for: the free camera has no recorded moves, so it is the player's start camera
//! (or the custom one)
int OwnMode( int mode, gReplayView::State const & state )
{
    if ( mode >= 0 && mode < CAMERA_COUNT && mode != CAMERA_FREE )
        return mode;
    int const start = state.have[ gRecord::ViewSetting_StartCamera ] ? int( state.settings[ gRecord::ViewSetting_StartCamera ] ) : -1;
    return start >= 0 && start < CAMERA_COUNT && start != CAMERA_FREE ? start : int( CAMERA_CUSTOM );
}

//! the player's view ends: the viewer's own settings back
void OwnOff()
{
    if ( s_own < 0 && !eCamera::ReplayOwnOn() )
        return;
    s_own = -1;
    if ( eCamera * cam = ViewerCamera() )
        cam->ReplayKeysUp();
    eCamera::ReplayOwnOff();
}

//! the view's state at time t at once (a start, a seek, a new round): settings, mode, the keys held
void OwnSync( eCamera * cam, gReplayView::Track const & track, float t )
{
    gReplayView::State const state = gReplayView::StateAt( track, t );
    eCamera::ReplayOwnSettings( state.settings, state.have );
    cam->ReplayKeysUp();
    SetCameraMode( OwnMode( state.mode, state ) );
    for ( int key = 0; key < gRecord::ViewKey_Count; ++key )
        if ( key != gRecord::ViewKey_SwitchView && ( state.held & ( 1u << key ) ) )
            cam->ReplayKey( key, true );
    s_ownAt = t;
    s_ownSync = false;
}

//! a game step to time t: the view's keys, modes and settings due by then, then the held keys for the step
void OwnStep( float t, REAL step )
{
    if ( s_own < 0 )
        return;
    eCamera * cam = ViewerCamera();
    gReplayView::Track const * track = OwnTrack( s_own );
    if ( !cam || !track )
    {
        // a round without the player's view: the player is followed as by the game camera
        if ( eCamera::ReplayOwnOn() )
        {
            if ( cam )
                cam->ReplayKeysUp();
            eCamera::ReplayOwnOff();
        }
        s_ownSync = true;
        return;
    }
    if ( s_ownSync || t < s_ownAt )
    {
        OwnSync( cam, *track, t );
        return;
    }
    static std::vector< gRecord::View > due;
    gReplayView::Between( *track, s_ownAt, t, due );
    bool settings = false;
    for ( gRecord::View const & v : due )
    {
        if ( v.kind == gRecord::ViewKind_Key && v.key != gRecord::ViewKey_SwitchView )
            cam->ReplayKey( v.key, v.down != 0 );
        else if ( v.kind == gRecord::ViewKind_Mode )
            SetCameraMode( OwnMode( v.mode, gReplayView::StateAt( *track, v.t ) ) );
        else if ( v.kind == gRecord::ViewKind_Setting )
            settings = true;
    }
    if ( settings )
    {
        gReplayView::State const state = gReplayView::StateAt( *track, t );
        eCamera::ReplayOwnSettings( state.settings, state.have );
    }
    cam->ReplayHeldKeys( step );
    s_ownAt = t;
}

//! back to the game's own cameras, in the mode they had
void ViewOff()
{
    OwnOff();
    if ( s_view == View_Game )
        return;
    s_view = View_Game;
    eCamera * cam = ViewerCamera();
    if ( cam && s_viewSavedFov > 0 )
    {
        eCamera::Pose p;
        cam->GetPose( p );
        p.fov = s_viewSavedFov;
        cam->SetPose( p );
    }
    if ( cam && s_viewSavedMode >= 0 && SetCameraMode( s_viewSavedMode ) )
    {
        s_cameraMode = s_viewSavedMode;
        if ( cam->ModeNumber() == CAMERA_FOLLOW )
            cam->PlaceBehindCenter();
    }
}

//! a critically damped spring on each part of x towards target, settled in about settle seconds
void SpringV3( V3 & x, V3 & v, V3 const & target, REAL dt, REAL settle )
{
    REAL const w = 5.8f / std::max( settle, REAL( .01f ) ), e = exp( -w * dt );
    REAL * xs[3] = { &x.x, &x.y, &x.z };
    REAL * vs[3] = { &v.x, &v.y, &v.z };
    REAL const ts[3] = { target.x, target.y, target.z };
    for ( int i = 0; i < 3; ++i )
    {
        REAL const d = *xs[i] - ts[i], k = *vs[i] + w * d;
        *xs[i] = ts[i] + ( d + k * dt ) * e;
        *vs[i] = ( *vs[i] - w * k * dt ) * e;
    }
}

//! half the picture's width and height as tangents: the camera's field of view across the viewport's shape
void PictureHalves( REAL & halfWide, REAL & halfHigh )
{
    halfWide = REAL( tan( 40 * M_PI / 180 ) );
    REAL aspect = 16.f / 9;
    eCamera * cam = ViewerCamera();
    rViewport const * port = cam ? cam->Viewport() : 0;
    REAL const fov = s_shownFov > 1 ? s_shownFov : 60;
    if ( port && port->Height() > 0 && sr_screenHeight > 0 )
    {
        aspect = Clamp( ( port->Width() * sr_screenWidth ) / ( port->Height() * sr_screenHeight ), .2f, 5 );
        // as rViewport::Perspective widens it: the fov across, more on a picture wider than 3:2
        halfWide = Clamp( std::max( aspect / 1.5f, REAL( 1 ) ) * REAL( tan( fov * M_PI / 360 ) ), .3f, 3 );
    }
    halfHigh = halfWide / aspect;
}

//! the eye and the look that keep the points in the picture (the picture's own width: about 86 degrees on a wide
//! screen), looking along dir (a unit), pitch degrees down: the look on the line along dir through axis (never to the
//! side of it) in the middle of their depth, back far enough for the width on either side of that line and the depth
//! (and at least minBack), no farther back than the rim (6 in) lets it; there it rises a little for the distance it
//! lost (at most 15 degrees steeper), at most maxHeight. With a hold: farther back at once, nearer only when 0.3
//! less does, the depth kept until it moves by more than 0.3 of the distance
void FrameFit( std::vector< eCoord > const & points, eCoord dir, eCoord const & axis, REAL margin, REAL pitch, REAL minBack, REAL maxHeight, FrameHold * hold, V3 & eye, V3 & look )
{
    REAL halfWide, halfHigh;
    PictureHalves( halfWide, halfHigh );
    eCoord const side( -dir.y, dir.x );
    REAL const middle = axis.x * side.x + axis.y * side.y;
    REAL half = 0, l0 = 1E9f, l1 = -1E9f;
    for ( eCoord const & p : points )
    {
        REAL const across = p.x * side.x + p.y * side.y, along = p.x * dir.x + p.y * dir.y;
        half = std::max( half, REAL( fabs( across - middle ) ) );
        l0 = std::min( l0, along );
        l1 = std::max( l1, along );
    }
    REAL const wide = half + margin, deep = ( l1 - l0 ) + 2 * margin;
    REAL depth = ( l0 + l1 ) * .5f;
    REAL back = std::max( minBack, 1.1f * std::max( wide / halfWide, deep * .55f ) ) + deep * .2f;
    if ( hold && hold->inOnly )
    {
        depth = axis.x * dir.x + axis.y * dir.y;
        if ( hold->have )
            back = std::min( back, hold->back );
        hold->have = true;
        hold->back = back;
        hold->along = depth;
    }
    else if ( hold )
    {
        if ( !hold->have || back > hold->back || back < hold->back * .7f || fabs( depth - hold->along ) > .3f * hold->back )
        {
            hold->have = true;
            hold->back = back;
            hold->along = depth;
        }
        back = hold->back;
        depth = hold->along;
    }
    eCoord const at = side * middle + dir * depth;
    REAL height = back * REAL( tan( pitch * M_PI / 180 ) );
    eCoord low, high;
    if ( ArenaBounds( low, high ) )
    {
        REAL t = 1E9f;
        REAL const in = 6;
        if ( dir.x > 1e-4f )
            t = std::min( t, ( at.x - ( low.x + in ) ) / dir.x );
        if ( dir.x < -1e-4f )
            t = std::min( t, ( at.x - ( high.x - in ) ) / dir.x );
        if ( dir.y > 1e-4f )
            t = std::min( t, ( at.y - ( low.y + in ) ) / dir.y );
        if ( dir.y < -1e-4f )
            t = std::min( t, ( at.y - ( high.y - in ) ) / dir.y );
        if ( t < back && t > 1 )
        {
            REAL const far = sqrt( back * back + height * height );
            back = t;
            REAL const steepest = back * REAL( tan( std::min( pitch + 15, REAL( 80 ) ) * M_PI / 180 ) );
            height = std::min( sqrt( std::max( far * far - back * back, height * height ) ), std::max( steepest, height ) );
        }
    }
    height = Clamp( height, 8, maxHeight );
    eye = V3( at.x - dir.x * back, at.y - dir.y * back, height );
    look = V3( at.x, at.y, .5f );
}

//! the live cycles of a list, where they are
void LivePositions( std::vector< uint16_t > const & ids, std::vector< eCoord > & out )
{
    for ( uint16_t id : ids )
    {
        auto const it = s_cycles.find( id );
        if ( it != s_cycles.end() && it->second && it->second->Alive() )
            out.push_back( it->second->Position() );
    }
}

//! a cycle in its last 3 s before its death time in the frame view's "dying"
bool FrameDying( uint16_t id )
{
    REAL const now = s_simulated - StartTime();
    for ( auto const & x : s_frameDying )
        if ( x.first == id && x.second >= now && x.second <= now + 3 )
            return true;
    return false;
}

//! the frame view's step
void FrameStep( REAL dt, V3 & eye, V3 & look )
{
    std::vector< eCoord > points;
    bool const onBase = s_frameReach > 0 && s_frameViewHasAxis;
    if ( onBase )
    {
        // the base's rim round, and the cycles within reach of it
        eCoord const c = s_frameViewAxis, d = s_frameViewDir, side( -d.y, d.x );
        REAL const r = s_frameBase;
        points.push_back( c + d * r );
        points.push_back( c - d * r );
        points.push_back( c + side * r );
        points.push_back( c - side * r );
        std::vector< uint16_t > in;
        REAL farIn = 0;    // the farthest of them from the zone's middle
        for ( uint16_t id : s_framePlayers )
        {
            auto const it = s_cycles.find( id );
            if ( it == s_cycles.end() || !it->second || !it->second->Alive() )
                continue;
            eCoord const p = it->second->Position();
            bool const was = std::find( s_frameIn.begin(), s_frameIn.end(), id ) != s_frameIn.end();
            // one about to die counts from twice as far: its death stays in the picture
            if ( sqrt( ( p - c ).NormSquared() ) < s_frameReach * ( was ? 1.2f : 1 ) * ( FrameDying( id ) ? 2 : 1 ) )
            {
                in.push_back( id );
                points.push_back( p );
                farIn = std::max( farIn, REAL( sqrt( ( p - c ).NormSquared() ) ) );
            }
        }
        // all of them in the zone or just round it: in from 1.2 radii, out again past 1.5
        // packed (or apart) for kTightDwell before it changes: a cycle crossing the line and back does nothing
        // (else the view jiggles in and out)
        bool const packed = !in.empty() && farIn < r * ( s_frameTight ? 1.5f : 1.2f );
        s_frameTightFor = packed != s_frameTight ? s_frameTightFor + dt : 0;
        if ( !s_frameViewHave || s_viewSnap )
        {
            s_frameTight = packed;
            s_frameTightFor = 0;
            s_frameTightMix = packed ? 1 : 0;
        }
        else if ( s_frameTightFor >= kTightDwell )
        {
            s_frameTight = packed;
            s_frameTightFor = 0;
        }
        if ( !s_frameViewHave || s_viewSnap )
            s_frameTightMix = s_frameTight ? 1 : 0;
        else
            s_frameTightMix = Clamp( s_frameTightMix + ( s_frameTight ? 1 : -1 ) * dt / kTightBlend, 0, 1 );
        s_frameIn.swap( in );
    }
    else
        LivePositions( s_framePlayers, points );
    if ( points.empty() )
    {
        // nobody left: the view stays
        eye = s_frameViewHave ? s_frameViewEye : s_eye;
        look = s_frameViewHave ? s_frameViewLook : s_look;
        return;
    }
    eCoord axis = s_frameViewAxis, low, high;
    if ( !s_frameViewHasAxis )
        axis = ArenaBounds( low, high ) ? ( low + high ) * .5f : points[0];
    if ( !s_frameViewHave || s_viewSnap )
        s_frameViewHold = FrameHold();
    s_frameViewHold.inOnly = s_simulated - StartTime() < s_frameInUntil;
    V3 targetEye, targetLook;
    // a base view going round: the springs work in the turning frame (the zone's middle, the turn taken out), so
    // the turn itself runs exact and at its speed from a cut on, only the height and the distance settle
    REAL const spun = onBase && s_frameSpin != 0 ? REAL( fmod( s_frameSpin * ( s_simulated - StartTime() - s_frameSpinAt ), 2 * M_PI ) ) : 0;
    bool const turning = onBase && s_frameSpin != 0;
    if ( onBase )
    {
        REAL const ca = cos( spun ), sa = sin( spun );
        eCoord const d( s_frameViewDir.x * ca - s_frameViewDir.y * sa, s_frameViewDir.x * sa + s_frameViewDir.y * ca ), side( -d.y, d.x );
        // how far the rim is behind the zone
        REAL rim = 1E9f;
        bool const arena = ArenaBounds( low, high );
        if ( arena )
        {
            if ( d.x > 1e-4f )
                rim = std::min( rim, ( axis.x - low.x ) / d.x );
            if ( d.x < -1e-4f )
                rim = std::min( rim, ( axis.x - high.x ) / d.x );
            if ( d.y > 1e-4f )
                rim = std::min( rim, ( axis.y - low.y ) / d.y );
            if ( d.y < -1e-4f )
                rim = std::min( rim, ( axis.y - high.y ) / d.y );
        }
        REAL halfWide, halfHigh;
        PictureHalves( halfWide, halfHigh );
        // the fight packed round the zone: lower (else the picture shows a lot of empty field)
        REAL const tight = s_frameTightMix * s_frameTightMix * ( 3 - 2 * s_frameTightMix );
        REAL const hMin = s_frameMin + ( std::min( s_frameMin, 1.2f * s_frameBase ) - s_frameMin ) * tight, hMax = std::max( s_frameHigh, s_frameMin );
        // the angle down at a height: flatter low
        auto pitchAt = [&]( REAL h ) -> REAL
        {
            REAL const u = hMax > hMin ? Clamp( ( h - hMin ) / ( hMax - hMin ), 0, 1 ) : 1;
            return Clamp( s_frameLow + ( s_framePitch - s_frameLow ) * u, 20, 80 ) * REAL( M_PI / 180 );
        };
        // the rim beyond the zone, the way the view looks
        REAL rimAhead = 1E9f;
        if ( arena )
        {
            if ( d.x > 1e-4f )
                rimAhead = std::min( rimAhead, ( high.x - axis.x ) / d.x );
            if ( d.x < -1e-4f )
                rimAhead = std::min( rimAhead, ( low.x - axis.x ) / d.x );
            if ( d.y > 1e-4f )
                rimAhead = std::min( rimAhead, ( high.y - axis.y ) / d.y );
            if ( d.y < -1e-4f )
                rimAhead = std::min( rimAhead, ( low.y - axis.y ) / d.y );
        }
        // the eye's place on the floor at a height: 1.5 radii behind the zone, the zone near the picture's middle;
        // out to 2 as the view turns from looking at the arena's middle to looking away from it, from about 70
        // degrees round on, gradually, all of it at 180 (later is too late: the action at the sides
        // is hard to see). No farther past the rim than puts the picture's foot 4 units past it (the rim wall in the
        // picture, the stands' front wall and walkway 10 units past it not), and at most "behind"
        REAL away = rimAhead < 1.5f * s_frameBase ? 1 : 0;
        if ( arena )
        {
            eCoord const toMiddle = ( low + high ) * .5f - axis;
            REAL const l = sqrt( toMiddle.NormSquared() );
            if ( l > 1 )
                away = ( 1 - ( d.x * toMiddle.x + d.y * toMiddle.y ) / l ) * .5f;
        }
        REAL const facing = Clamp( ( away - .33f ) / .67f, 0, 1 );
        REAL const wideOut = s_frameBase * ( 1.5f + .5f * facing * facing * ( 3 - 2 * facing ) );
        REAL const outTo = wideOut + ( 1.35f * s_frameBase - wideOut ) * tight;
        auto eyeAt = [&]( REAL h ) -> eCoord
        {
            REAL back = outTo;
            if ( arena )
            {
                REAL const foot = Clamp( pitchAt( h ) + REAL( atan( halfHigh ) ), .1f, REAL( M_PI - .1f ) );
                REAL const past = Clamp( h / REAL( tan( foot ) ) + 4, -6, s_frameBehind );
                back = std::min( back, rim + past );
            }
            return axis - d * std::max( back, REAL( 0 ) );
        };
        // points 0..3 are the zone's rim (far, near, the sides), then the cycles in s_frameIn
        auto fits = [&]( REAL h ) -> bool
        {
            eCoord const e = eyeAt( h );
            REAL const p = pitchAt( h ), cp = cos( p ), sp = sin( p );
            REAL const far = REAL( tan( std::max( p - atan( halfHigh ), REAL( .05f ) ) ) );
            for ( size_t i = 0; i < points.size(); ++i )
            {
                if ( i == 1 )
                    continue;
                eCoord const q = points[i] - e;
                REAL const ahead = q.x * d.x + q.y * d.y + s_frameMargin;
                if ( ahead * far > h )
                    return false;
                bool const sides = i < 4 || ( i - 4 < s_frameIn.size() && FrameDying( s_frameIn[i - 4] ) );
                REAL const across = REAL( fabs( q.x * side.x + q.y * side.y ) ) + s_frameMargin;
                if ( sides && across > halfWide * ( std::max( ahead, REAL( 0 ) ) * cp + h * sp ) )
                    return false;
            }
            return true;
        };
        REAL h = hMin;
        while ( h < hMax && !fits( h ) )
            h += 2;
        h = std::min( h, hMax );
        FrameHold & hold = s_frameViewHold;
        if ( !hold.have || h > hold.back || h < hold.back * .75f )
        {
            hold.have = true;
            hold.back = h;
        }
        h = hold.back;
        eCoord const e = eyeAt( h );
        REAL const out = h / REAL( tan( pitchAt( h ) ) );
        targetEye = V3( e.x, e.y, h );
        targetLook = V3( e.x + d.x * out, e.y + d.y * out, .5f );
    }
    else
        FrameFit( points, s_frameViewDir, axis, s_frameMargin, s_framePitch, s_frameMin, 400, &s_frameViewHold, targetEye, targetLook );
    REAL const tc = cos( spun ), ts = sin( spun );
    auto unturn = [&]( V3 const & q ) -> V3
    {
        REAL const x = q.x - axis.x, y = q.y - axis.y;
        return V3( x * tc + y * ts, -x * ts + y * tc, q.z );
    };
    auto turn = [&]( V3 const & q ) -> V3
    { return V3( axis.x + q.x * tc - q.y * ts, axis.y + q.x * ts + q.y * tc, q.z ); };
    if ( turning )
    {
        targetEye = unturn( targetEye );
        targetLook = unturn( targetLook );
    }
    if ( !s_frameViewHave || s_viewSnap )
    {
        s_frameViewEye = targetEye;
        s_frameViewLook = targetLook;
        s_frameViewEyeV = s_frameViewLookV = V3();
        s_frameViewHave = true;
    }
    else
    {
        SpringV3( s_frameViewEye, s_frameViewEyeV, targetEye, dt, 3.0f );
        SpringV3( s_frameViewLook, s_frameViewLookV, targetLook, dt, 3.0f );
    }
    eye = turning ? turn( s_frameViewEye ) : s_frameViewEye;
    look = turning ? turn( s_frameViewLook ) : s_frameViewLook;
}

//! the orbit's eye and look moved towards the framing of the base and its watched attackers (s_orbitWatch)
void FrameWatch( REAL dt, V3 & eye, V3 & look, eCoord const & low, eCoord const & high, bool arena )
{
    bool const fresh = s_frameFresh;
    s_frameFresh = false;
    if ( s_orbitWatch.empty() || s_orbitOnArena )
    {
        s_frameMix = 0;
        s_frameHave = false;
        return;
    }
    eCoord const c = s_orbitCenter;
    REAL const zr = s_orbitBase > 0 ? s_orbitBase : s_orbitRadius * .4f;
    // in within the reach, out beyond 1.2 times it
    REAL const reach = s_frameHave ? s_orbitReach * 1.2f : s_orbitReach;
    std::vector< eCoord > live, near;
    LivePositions( s_orbitWatch, live );
    for ( eCoord const & p : live )
        if ( sqrt( ( p - c ).NormSquared() ) < reach )
            near.push_back( p );
    bool const want = !near.empty();
    if ( want )
    {
        // the base's rim round and them
        eCoord const side( -s_frameDir.y, s_frameDir.x );
        std::vector< eCoord > points( near );
        points.push_back( c + s_frameDir * zr );
        points.push_back( c - s_frameDir * zr );
        points.push_back( c + side * zr );
        points.push_back( c - side * zr );
        V3 targetEye, targetLook;
        if ( !s_frameHave )
            s_frameHold = FrameHold();
        FrameFit( points, s_frameDir, c, 12, 34, s_orbitRadius * .9f, 150, &s_frameHold, targetEye, targetLook );
        if ( !s_frameHave )
        {
            s_frameEye = targetEye;
            s_frameLook = targetLook;
            s_frameEyeV = s_frameLookV = V3();
            s_frameHave = true;
        }
        else
        {
            SpringV3( s_frameEye, s_frameEyeV, targetEye, dt, 4.5f );
            SpringV3( s_frameLook, s_frameLookV, targetLook, dt, 4.5f );
        }
    }
    // in and out over 2.5 s (at once when the shot opens on it)
    REAL const step = dt / 2.5f;
    s_frameMix = fresh ? ( want ? 1 : 0 ) : want ? std::min( REAL( 1 ), s_frameMix + step ) : std::max( REAL( 0 ), s_frameMix - step );
    if ( s_frameMix <= 0 )
    {
        s_frameHave = false;
        return;
    }
    REAL const u = s_frameMix * s_frameMix * ( 3 - 2 * s_frameMix );
    eye = eye + ( s_frameEye - eye ) * u;
    look = look + ( s_frameLook - look ) * u;
    // the circle goes on from where the framing stands
    if ( want )
    {
        s_orbitAngle = atan2( s_frameEye.y - c.y, s_frameEye.x - c.x );
        if ( s_orbitSwing )
        {
            REAL d = fmod( s_orbitAngle - s_orbitMid, REAL( 2 * M_PI ) );
            if ( d > M_PI )
                d -= 2 * M_PI;
            if ( d < -M_PI )
                d += 2 * M_PI;
            s_orbitPhase = asin( Clamp( d / std::max( s_orbitHalf, REAL( .05f ) ), -1, 1 ) );
        }
    }
}

void OrbitStep( REAL dt, V3 & eye, V3 & look )
{
    if ( !s_orbitResolved )
    {
        eCoord low, high;
        bool const arena = ArenaBounds( low, high );
        if ( s_orbitOnArena )
        {
            if ( !arena )
            {
                eye = s_eye;
                look = s_look;
                return;
            }
            s_orbitCenter = ( low + high ) * .5f;
        }
        if ( s_orbitFitRadius )
        {
            // the whole arena in view, whichever way round
            REAL const w = high.x - low.x, h = high.y - low.y;
            s_orbitRadius = s_orbitOnArena ? REAL( .65f * sqrt( w * w + h * h ) ) : 45;
        }
        if ( s_orbitAutoHeight )
            s_orbitHeight = Clamp( s_orbitRadius * .55f, .5f, 400 );
        // on from where the camera stands
        if ( s_orbitAutoAngle )
            s_orbitAngle = atan2( s_eye.y - s_orbitCenter.y, s_eye.x - s_orbitCenter.x );
        // the whole arena: the view aims between the near and the far corner, not at the centre
        s_orbitAim = 0;
        if ( s_orbitOnArena && s_orbitFitRadius )
        {
            REAL const reach = .5f * sqrt( ( high - low ).NormSquared() );
            if ( s_orbitRadius > reach + 1 )
            {
                REAL const middle = .5f * ( atan( s_orbitHeight / ( s_orbitRadius - reach ) ) + atan( s_orbitHeight / ( s_orbitRadius + reach ) ) );
                s_orbitAim = Clamp( s_orbitRadius - s_orbitHeight / tan( middle ), 0, s_orbitRadius - 1 );
            }
        }
        else if ( !s_orbitOnArena )
        {
            // a point (a base): the view aims a little nearer than it, so the point sits a little above the
            // picture's middle (the score bar above, the timeline below)
            REAL const down = atan2( s_orbitHeight, s_orbitRadius ) + REAL( 4.5 * M_PI / 180 );
            if ( down < REAL( 85 * M_PI / 180 ) )
                s_orbitAim = Clamp( s_orbitRadius - s_orbitHeight / tan( down ), 0, s_orbitRadius - 1 );
        }
        // the eye kept over the field, out of the stands: the longest arc of the circle inside the rim (a margin
        // in), swung over when the circle leaves it
        s_orbitSwing = false;
        if ( arena && !s_orbitOnArena )
        {
            int const N = 360;
            REAL const margin = 6, step = REAL( 2 * M_PI / N );
            std::vector< bool > in( N );
            int count = 0;
            for ( int i = 0; i < N; ++i )
            {
                REAL const a = i * step, x = s_orbitCenter.x + cos( a ) * s_orbitRadius, y = s_orbitCenter.y + sin( a ) * s_orbitRadius;
                in[i] = x > low.x + margin && x < high.x - margin && y > low.y + margin && y < high.y - margin;
                count += in[i] ? 1 : 0;
            }
            if ( count > 0 && count < N )
            {
                int best = 0, bestLength = 0;
                for ( int i = 0; i < N; ++i )
                {
                    if ( !in[i] || in[( i + N - 1 ) % N] )
                        continue;
                    int length = 0;
                    while ( length < N && in[( i + length ) % N] )
                        ++length;
                    if ( length > bestLength )
                    {
                        best = i;
                        bestLength = length;
                    }
                }
                if ( bestLength > 2 )
                {
                    s_orbitSwing = true;
                    s_orbitHalf = ( bestLength - 1 ) * step * .5f;
                    s_orbitMid = best * step + s_orbitHalf;
                    // on from the place on the arc nearest the angle asked for
                    REAL d = fmod( s_orbitAngle - s_orbitMid, REAL( 2 * M_PI ) );
                    if ( d > M_PI )
                        d -= 2 * M_PI;
                    if ( d < -M_PI )
                        d += 2 * M_PI;
                    s_orbitPhase = asin( Clamp( d / s_orbitHalf, -1, 1 ) );
                }
            }
        }
        s_orbitAngle0 = s_orbitAngle;
        s_orbitPhase0 = s_orbitPhase;
        s_orbitResolved = true;
    }
    if ( s_orbitClocked )
    {
        double const turned = s_orbitSpeed * ( s_clock - StartTime() - s_orbitSpinAt );
        if ( s_orbitSwing )
        {
            s_orbitPhase = fmod( s_orbitPhase0 + turned / std::max( s_orbitHalf, REAL( .05f ) ), 2 * M_PI );
            s_orbitAngle = s_orbitMid + s_orbitHalf * sin( s_orbitPhase );
        }
        else
            s_orbitAngle = fmod( s_orbitAngle0 + turned, 2 * M_PI );
    }
    else if ( s_orbitSwing )
    {
        s_orbitPhase = fmod( s_orbitPhase + s_orbitSpeed * dt / std::max( s_orbitHalf, REAL( .05f ) ), REAL( 2 * M_PI ) );
        s_orbitAngle = s_orbitMid + s_orbitHalf * sin( s_orbitPhase );
    }
    else
        s_orbitAngle = fmod( s_orbitAngle + s_orbitSpeed * dt, REAL( 2 * M_PI ) );
    REAL zoom = 1;
    if ( s_orbitZoomNear < 1 )
    {
        REAL const t = std::max( 0., s_clock - StartTime() );
        zoom = s_orbitZoomNear + ( 1 - s_orbitZoomNear ) * exp( -t / s_orbitZoomSeconds );
    }
    eCoord const out( cos( s_orbitAngle ), sin( s_orbitAngle ) );
    eye = V3( s_orbitCenter.x + out.x * s_orbitRadius * zoom, s_orbitCenter.y + out.y * s_orbitRadius * zoom, std::max( REAL( .5f ), s_orbitHeight * zoom ) );
    look = V3( s_orbitCenter.x + out.x * s_orbitAim * zoom, s_orbitCenter.y + out.y * s_orbitAim * zoom, .5f );
    eCoord low, high;
    bool const arena = ArenaBounds( low, high );
    FrameWatch( dt, eye, look, low, high, arena );
}

//! step: the springs' time (the game's while it plays, the wall clock's while it stands, so they settle);
//! played: the game time that passed (the slow rise and fall)
void ChaseStep( eCamera * cam, REAL step, REAL played, V3 & eye, V3 & look, ChaseState & c, bool watch = true )
{
    auto const it = s_cycles.find( uint16_t( c.player ) );
    gCycle * cycle = it != s_cycles.end() ? static_cast< gCycle * >( it->second ) : 0;
    if ( !cycle && !c.have )
    {
        // nothing to chase yet: the camera stays
        eye = s_eye;
        look = s_look;
        return;
    }
    bool const alive = cycle && cycle->Alive();
    if ( watch && alive && cam->Center() != cycle )
        cam->WatchObject( cycle );
    // a dead cycle stays where it exploded: the camera holds on that place
    eCoord const head = cycle ? cycle->Position() : c.last;
    // a jump (a new life, a seek) is a cut
    if ( s_viewSnap || ( c.have && ( head - c.last ).NormSquared() > 20 * 20 ) )
        c.cut = true;
    if ( c.cut )
    {
        eCoord heading = cycle ? cycle->Direction() : c.dir;
        REAL const len = sqrt( heading.NormSquared() );
        heading = len > 1e-4f ? heading * ( 1 / len ) : eCoord( 1, 0 );
        c.yaw = atan2( heading.y, heading.x );
        c.yawVel = 0;
        c.path = head - heading * .5f;
        c.head = head;
        c.headVel = eCoord( 0, 0 );
        c.along = c.alongVel = 0;
        c.lead = alive ? kChaseLead : 0;
        c.cut = false;
    }
    else if ( step > 0 )
    {
        // the critically damped spring's exact step towards goal
        auto spring = [step]( REAL & x, REAL & v, REAL goal, REAL tau )
        {
            REAL const omega = 1 / tau;
            REAL const e = exp( -omega * step );
            REAL const d = x - goal;
            REAL const k = ( v + omega * d ) * step;
            x = goal + ( d + k ) * e;
            v = ( v - omega * k ) * e;
        };
        if ( alive )
        {
            // the heading follows the smoothed path, not each turn
            c.path = c.path + ( head - c.path ) * REAL( 1 - exp( -step / kChasePath ) );
            eCoord const travel = head - c.path;
            if ( travel.NormSquared() > .01f )
            {
                REAL goal = atan2( travel.y, travel.x );
                while ( goal - c.yaw > M_PI )
                    goal -= 2 * M_PI;
                while ( goal - c.yaw < -M_PI )
                    goal += 2 * M_PI;
                spring( c.yaw, c.yawVel, goal, kChaseTurn );
            }
        }
        else
            spring( c.yaw, c.yawVel, c.yaw, kChaseTurn );
        spring( c.head.x, c.headVel.x, head.x, kChaseFollow );
        spring( c.head.y, c.headVel.y, head.y, kChaseFollow );
        spring( c.along, c.alongVel, eCoord::F( c.dir, head - c.head ), kChaseFollowAlong );
        c.lead += ( ( alive ? kChaseLead : 0 ) - c.lead ) * REAL( 1 - exp( -step / .6f ) );
    }
    c.last = head;
    c.have = true;
    c.dir = eCoord( cos( c.yaw ), sin( c.yaw ) );

    // a slow rise and fall: low and close, then higher and farther back; still once the cycle is dead
    c.phase = fmod( c.phase + ( alive ? played : 0 ), kChasePeriod );
    REAL const s = .5f - .5f * cos( 2 * M_PI * c.phase / kChasePeriod );
    REAL const height = 5 + 6 * s, back = 14 + 8 * s;
    eCoord const anchor = c.head + c.dir * c.along;
    eCoord at = anchor - c.dir * back;
    eCoord low, high;
    if ( ArenaBounds( low, high ) )
    {
        at.x = Clamp( at.x, low.x + 1.5f, high.x - 1.5f );
        at.y = Clamp( at.y, low.y + 1.5f, high.y - 1.5f );
    }
    eCoord const ahead = anchor + c.dir * c.lead;
    eye = V3( at.x, at.y, height );
    look = V3( ahead.x, ahead.y, .5f );
}

//! each zone seen from the field in front of it at about 32 degrees, still: the zone in the half's upper middle, the
//! field in front of it below, the rim near the top with a strip of the stands over it. The way it looks is against the way
//! the team's cycles face at the spawn (they face the field), else from the arena's middle to the zone.
void SplitStep()
{
    eCoord low, high;
    bool const arena = ArenaBounds( low, high );
    eCoord const middle = arena ? ( low + high ) * .5f : ( s_splitCenter[0] + s_splitCenter[1] ) * .5f;
    for ( int k = 0; k < 2; ++k )
    {
        eCoord const c = s_splitCenter[k];
        eCoord ahead = s_splitHasUp[k] ? s_splitUp[k] * -1 : c - middle;
        REAL const len = sqrt( ahead.NormSquared() );
        ahead = len > 1e-3f ? ahead * ( 1 / len ) : eCoord( 0, k ? 1 : -1 );
        // the zone as it stands (a record's first state can be a zone still growing): the largest seen
        REAL best = 40 * 40;
        for ( auto const & z : s_zones )
        {
            gZone * zone = z.second;
            if ( !zone )
                continue;
            REAL const d = ( zone->GetPosition() - c ).NormSquared();
            if ( d < best )
            {
                best = d;
                s_splitRadius[k] = std::max( s_splitRadius[k], zone->GetRadius() );
            }
        }
        REAL const r = std::max( s_splitRadius[k], REAL( 12 ) );
        // how far behind the zone's middle the rim is
        REAL wall = 1.5f * r;
        if ( arena )
        {
            REAL t = 1E9f;
            if ( ahead.x > 1e-4f )
                t = std::min( t, ( high.x - c.x ) / ahead.x );
            if ( ahead.x < -1e-4f )
                t = std::min( t, ( low.x - c.x ) / ahead.x );
            if ( ahead.y > 1e-4f )
                t = std::min( t, ( high.y - c.y ) / ahead.y );
            if ( ahead.y < -1e-4f )
                t = std::min( t, ( low.y - c.y ) / ahead.y );
            if ( t < 1E8f )
                wall = Clamp( t, r, 4 * r );
        }
        // the eye low in front of the zone, the zone seen at about 32 degrees; the view aimed into the field in front
        // of it so the rim stands near the half's top (a half sees about 33 degrees above its middle)
        REAL const height = 1.15f * r, back = 1.85f * r;
        eCoord const at = c - ahead * back;
        REAL const toRim = atan2( height, back + wall );
        REAL const toAim = std::min( toRim + REAL( 28 * M_PI / 180 ), REAL( 80 * M_PI / 180 ) );
        eCoord const aim = at + ahead * ( height / tan( toAim ) );
        s_splitEye[k] = V3( at.x, at.y, height );
        s_splitLook[k] = V3( aim.x, aim.y, 0 );
    }
    s_splitReady = true;
}

void FlyStep( REAL dt, V3 & eye, V3 & look )
{
    if ( s_flyInit )
    {
        // on from the camera as it is shown
        s_flyEye = s_eye;
        V3 const d = s_look - s_eye;
        s_flyYaw = atan2( d.y, d.x );
        s_flyPitch = Clamp( atan2( d.z, REAL( sqrt( d.x * d.x + d.y * d.y ) ) ), -kFlyPitch, kFlyPitch );
        s_flyVel = V3();
        s_flyInit = false;
    }
    s_flyYaw = fmod( s_flyYaw + s_flyAddYaw, REAL( 2 * M_PI ) );
    s_flyPitch = Clamp( s_flyPitch + s_flyAddPitch, -kFlyPitch, kFlyPitch );
    s_flyAddYaw = s_flyAddPitch = 0;

    REAL const speed = 30 * ( s_flyFast ? 3 : 1 );
    REAL const c = cos( s_flyYaw ), sn = sin( s_flyYaw );
    // forward and right on the floor, up in the world
    V3 const goal( ( c * s_flyMove[0] + sn * s_flyMove[1] ) * speed, ( sn * s_flyMove[0] - c * s_flyMove[1] ) * speed, s_flyMove[2] * speed );
    s_flyVel = s_flyVel + ( goal - s_flyVel ) * REAL( 1 - exp( -dt / .15f ) );
    s_flyEye = s_flyEye + s_flyVel * dt;
    eCoord low, high;
    if ( ArenaBounds( low, high ) )
    {
        s_flyEye.x = Clamp( s_flyEye.x, low.x - 20, high.x + 20 );
        s_flyEye.y = Clamp( s_flyEye.y, low.y - 20, high.y + 20 );
    }
    s_flyEye.z = Clamp( s_flyEye.z, .5f, 400 );
    eye = s_flyEye;
    REAL const cp = cos( s_flyPitch );
    look = eye + V3( cp * c, cp * sn, sin( s_flyPitch ) ) * 10;
}

//! the scripted view, once a frame after the game's cameras moved. dt: the wall clock's step; played: the game's
void ApplyView( REAL dt, REAL played )
{
    eCamera::nearFloor = 0;
    if ( s_view == View_Game || s_driving )
        return;
    eCamera * cam = ViewerCamera();
    if ( !cam )
        return;
    if ( !s_viewStarted || s_viewSavedMode < 0 )
    {
        REAL fov = 60;
        V3 eye, look;
        CameraPoints( cam, eye, look, fov );
        if ( s_viewSavedMode < 0 )
        {
            s_viewSavedMode = cam->ModeNumber();
            s_viewSavedFov = fov;
        }
        if ( !s_viewStarted )
        {
            s_eye = eye;
            s_look = look;
            s_shownFov = fov;
            s_viewStarted = true;
        }
    }
    if ( s_blendPending )
    {
        s_blendEye = s_eye;
        s_blendLook = s_look;
        s_blendFov = s_shownFov;
        s_blendTime = 0;
        s_blendPending = false;
    }
    if ( cam->ModeNumber() != CAMERA_FREE && !SetCameraMode( CAMERA_FREE ) )
        return;

    V3 eye = s_eye, look = s_look;
    switch ( s_view )
    {
    case View_Orbit:
        OrbitStep( dt, eye, look );
        break;
    case View_Chase:
        ChaseStep( cam, played > 0 ? played : dt, played, eye, look, s_chase );
        break;
    case View_Fly:
        FlyStep( dt, eye, look );
        break;
    case View_Pose:
        eye = s_poseEye;
        look = s_poseLook;
        // a path: where it is at the replay's clock, each frame drawn
        if ( !s_posePath.empty() )
            PosePathAt( s_clock - StartTime(), eye, look );
        break;
    case View_Frame:
        FrameStep( played > 0 ? played : dt, eye, look );
        break;
    case View_Split:
        // a cut, not a glide: two pictures cannot glide out of one. Two cycles followed: a chase camera in each half
        if ( s_splitChasing )
        {
            for ( int k = 0; k < 2; ++k )
                ChaseStep( cam, played > 0 ? played : dt, played, s_splitEye[k], s_splitLook[k], s_splitChase[k], false );
            s_splitReady = true;
        }
        else
            SplitStep();
        eye = s_splitEye[0];
        look = s_splitLook[0];
        s_blendTime = s_blendLength;
        break;
    }
    s_viewSnap = false;
    // without its own field of view the replay's stock one: the viewer's own camera (REPLAY_CAMERA_VIEW) is for the
    // game's cameras on a cycle, not for the scripted views
    REAL fov = s_viewFov > 0 ? s_viewFov : eCamera::ReplayStockFov();

    // the glide: eye and look point each on a line, eased in and out. Not between views that look ways more than 60
    // degrees apart: a cut (the eye would go through the scene and the view swing round)
    if ( s_blendTime <= 0 && s_blendTime < s_blendLength )
    {
        eCoord const was( s_blendLook.x - s_blendEye.x, s_blendLook.y - s_blendEye.y ), now( look.x - eye.x, look.y - eye.y );
        REAL const a = sqrt( was.NormSquared() ), b = sqrt( now.NormSquared() );
        if ( a > 1e-3f && b > 1e-3f && ( was.x * now.x + was.y * now.y ) < REAL( cos( 60 * M_PI / 180 ) ) * a * b )
            s_blendTime = s_blendLength;
    }
    if ( s_blendTime < s_blendLength )
    {
        s_blendTime += dt;
        REAL u = Clamp( s_blendTime / s_blendLength, 0, 1 );
        u = u * u * ( 3 - 2 * u );
        eye = s_blendEye + ( eye - s_blendEye ) * u;
        look = s_blendLook + ( look - s_blendLook ) * u;
        fov = s_blendFov + ( fov - s_blendFov ) * u;
    }
    s_eye = eye;
    s_look = look;
    s_shownFov = fov;
    // high over the floor nothing comes near the eye: a farther near plane keeps the stadium's close layers
    // (its light strips, the team banners) from flickering through each other
    eCamera::nearFloor = Clamp( eye.z * .08f, .05f, 4 );
    PlaceCamera( cam, eye, look, fov );
}

//! a flat JSON object's members: numbers (an array of numbers as several; true 1, false 0) and strings. null is
//! left out. False if the text is not such an object.
bool ReadFlatJson( std::string const & text, std::map< std::string, std::vector< double > > & numbers, std::map< std::string, std::string > & strings )
{
    size_t i = 0;
    size_t const size = text.size();
    auto space = [&]()
    {
        while ( i < size && std::isspace( (unsigned char)text[i] ) )
            ++i;
    };
    auto readString = [&]( std::string & out ) -> bool
    {
        if ( i >= size || text[i] != '"' )
            return false;
        for ( ++i; i < size && text[i] != '"'; ++i )
        {
            if ( text[i] == '\\' )
                ++i;
            if ( i < size )
                out += text[i];
        }
        if ( i >= size )
            return false;
        ++i;
        return true;
    };
    auto readNumber = [&]( double & out ) -> bool
    {
        char const * begin = text.c_str() + i;
        char * end = 0;
        out = std::strtod( begin, &end );
        if ( end == begin )
            return false;
        i += end - begin;
        return std::isfinite( out );
    };
    space();
    if ( i >= size || text[i] != '{' )
        return false;
    ++i;
    space();
    if ( i < size && text[i] == '}' )
        return true;
    for ( ;; )
    {
        space();
        std::string key;
        if ( !readString( key ) )
            return false;
        space();
        if ( i >= size || text[i] != ':' )
            return false;
        ++i;
        space();
        if ( i >= size )
            return false;
        if ( text[i] == '"' )
        {
            std::string value;
            if ( !readString( value ) )
                return false;
            strings[ key ] = value;
        }
        else if ( text[i] == '[' )
        {
            ++i;
            std::vector< double > & values = numbers[ key ];
            values.clear();
            space();
            if ( i < size && text[i] == ']' )
                ++i;
            else
                for ( ;; )
                {
                    space();
                    double v;
                    if ( !readNumber( v ) )
                        return false;
                    values.push_back( v );
                    space();
                    if ( i < size && text[i] == ',' )
                        ++i;
                    else if ( i < size && text[i] == ']' )
                    {
                        ++i;
                        break;
                    }
                    else
                        return false;
                }
        }
        else if ( text.compare( i, 4, "true" ) == 0 )
        {
            numbers[ key ] = std::vector< double >( 1, 1 );
            i += 4;
        }
        else if ( text.compare( i, 5, "false" ) == 0 )
        {
            numbers[ key ] = std::vector< double >( 1, 0 );
            i += 5;
        }
        else if ( text.compare( i, 4, "null" ) == 0 )
            i += 4;
        else
        {
            double v;
            if ( !readNumber( v ) )
                return false;
            numbers[ key ] = std::vector< double >( 1, v );
        }
        space();
        if ( i < size && text[i] == ',' )
        {
            ++i;
            continue;
        }
        return i < size && text[i] == '}';
    }
}

//! a record's team name as REPLAY_TEAMS can give it (the page trims it and has no ; or = in it)
std::string TeamNameForConfig( std::string name )
{
    for ( char & c : name )
        if ( c == ';' || c == '=' )
            c = ' ';
    size_t const first = name.find_first_not_of( " \t" );
    if ( first == std::string::npos )
        return std::string();
    return name.substr( first, name.find_last_not_of( " \t" ) - first + 1 );
}

//! the team names in the arena and the scoreboards' text (gArenaNames.h), from REPLAY_TEAMS and the round: each
//! team at the fortress zone nearest where its cycles start (both teams of an old recording can have one colour,
//! and the teams change ends between rounds), else the fortress zone of its colour, else where its cycles start
void UpdateArenaNames()
{
    std::vector< gArenaTeam > shown;
    std::vector< int > scores;
    std::set< uint16_t > shownIds; // a team once, whichever of its names comes first
    std::string const config( static_cast< char const * >( s_teamNames ) );
    size_t from = 0;
    while ( from < config.size() )
    {
        size_t end = config.find( ';', from );
        if ( end == std::string::npos )
            end = config.size();
        std::string const entry = config.substr( from, end - from );
        from = end + 1;
        size_t const eq = entry.find( '=' );
        if ( eq == std::string::npos )
            continue;
        std::string const recordName = entry.substr( 0, eq );
        std::string name = entry.substr( eq + 1 ), colour;
        size_t const eq2 = name.find( '=' );
        if ( eq2 != std::string::npos )
        {
            colour = name.substr( eq2 + 1 );
            name = name.substr( 0, eq2 );
        }
        for ( auto const & t : s_teams )
        {
            if ( !t.second )
                continue;
            std::string const teamName( static_cast< char const * >( t.second->Name() ) );
            if ( TeamNameForConfig( teamName ) != recordName || shownIds.count( t.first ) )
                continue;
            shownIds.insert( t.first );
            gArenaTeam team;
            team.name = name;
            team.r = t.second->R() / 15.f;
            team.g = t.second->G() / 15.f;
            team.b = t.second->B() / 15.f;
            unsigned rgb = 0;
            if ( colour.size() == 7 && colour[0] == '#' && std::sscanf( colour.c_str() + 1, "%6x", &rgb ) == 1 )
            {
                team.r = ( ( rgb >> 16 ) & 255 ) / 255.f;
                team.g = ( ( rgb >> 8 ) & 255 ) / 255.f;
                team.b = ( rgb & 255 ) / 255.f;
            }
            // its zone: the fortress zone nearest where its cycles start; with no start, the one nearest its colour;
            // once found, kept for the round
            auto const start = s_teamStarts.find( t.first );
            auto const kept = s_teamBases.find( t.first );
            if ( kept != s_teamBases.end() )
            {
                team.hasBase = true;
                team.base = kept->second.first;
                team.baseRadius = kept->second.second;
            }
            REAL best = start != s_teamStarts.end() ? 1e30f : .2f;
            for ( auto const & z : s_zoneStates )
            {
                if ( kept != s_teamBases.end() )
                    break;
                if ( z.second.effect != "fortress" )
                    continue;
                REAL d;
                if ( start != s_teamStarts.end() )
                    d = ( eCoord( z.second.posOffset[0], z.second.posOffset[1] ) - start->second ).NormSquared();
                else
                {
                    REAL const dr = z.second.r - t.second->R() / 15.f, dg = z.second.g - t.second->G() / 15.f,
                               db = z.second.b - t.second->B() / 15.f;
                    d = dr * dr + dg * dg + db * db;
                }
                if ( d < best )
                {
                    best = d;
                    team.hasBase = true;
                    team.base = eCoord( z.second.posOffset[0], z.second.posOffset[1] );
                    team.baseRadius = z.second.radiusOffset;
                }
            }
            if ( team.hasBase && kept == s_teamBases.end() )
                s_teamBases[ t.first ] = std::make_pair( team.base, team.baseRadius );
            if ( !team.hasBase && start != s_teamStarts.end() )
            {
                team.hasBase = true;
                team.base = start->second;
            }
            shown.push_back( team );
            scores.push_back( t.second->Score() );
            break;
        }
    }
    // the boards: "A 3 - 2 B" with two teams, else the names
    std::string board;
    if ( shown.size() == 2 )
        board = shown[0].name.substr( 0, 15 ) + "  " + std::to_string( scores[0] ) + " - " + std::to_string( scores[1] ) + "  "
            + shown[1].name.substr( 0, 15 );
    else
        for ( size_t k = 0; k < shown.size(); ++k )
            board += ( k ? "  " : "" ) + shown[k].name;
    gArenaNamesSet( shown, board );
}

//! the follow camera keeps its offset from where its cycle was when the cycle changed: it starts again behind it
void PlaceFollowCamera( eCamera * cam )
{
    if ( cam && cam->ModeNumber() == CAMERA_FOLLOW )
        cam->PlaceBehindCenter();
}

std::string JsonString( std::string const & text )
{
    std::string out = "\"";
    for ( unsigned char c : text )
    {
        if ( c == '"' || c == '\\' )
        {
            out += '\\';
            out += char( c );
        }
        else if ( c < 0x20 )
        {
            char b[8];
            std::snprintf( b, sizeof b, "\\u%04x", c );
            out += b;
        }
        else if ( c < 0x80 )
            out += char( c );
        else
        {
            // the game's strings are Latin-1
            out += char( 0xc0 | ( c >> 6 ) );
            out += char( 0x80 | ( c & 0x3f ) );
        }
    }
    return out + "\"";
}

std::string Num( double v )
{
    char b[32];
    std::snprintf( b, sizeof b, "%.4f", v );
    return b;
}
}

// *** the API

bool gReplay::LabelsOn()
{
    return s_namePx != 0 && On();
}

bool gReplay::NameHidden( eGameObject const * cycle )
{
    if ( s_nameFollowed || !On() || !cycle )
        return false;
    eCamera const * cam = ViewerCamera();
    if ( !cam || cam->Center() != cycle )
        return false;
    return s_view == View_Chase || ( s_view == View_Game && cam->ModeNumber() != CAMERA_FREE );
}

namespace
{
/* The name labels (REPLAY_NAME_PX): flat on the picture, in pixels, over each live cycle. They keep still: each
   label remembers, from frame to frame on the wall clock, where it sits against its cycle (it glides to a new place,
   a critically damped spring, instead of jumping when another label pushes it), its place in the placing order (two
   labels swap only when the one behind is a fifth nearer) and the labels that pushed it up (they keep it up while
   they are within half a capital of it). A label goes up at most one row to clear the ones placed before it; with
   no room there it fades out where it is, and comes back only when its own place is clear by half a capital (a
   crowd, the spawn, a far camera: the followed cycle's name and the nearer ones, not a tower of names). Its alpha
   follows its target at most 1 / kLabelFade a second; at the picture's edge it fades from a capital inside the
   edge to two outside it. A step back in time or one over .25 s
   (a seek, a new round) starts afresh. The split view keeps a memory for each half. */
REAL const kLabelFade = .2f, kLabelSettle = .35f;
int const kLabelMaxChars = 30;
struct LabelState
{
    bool live = false;           //!< placed last frame
    REAL ox = 0, oy = 0;         //!< where it sits against its anchor, pixels
    REAL vx = 0, vy = 0;         //!< and how fast that changes, pixels a second
    REAL alpha = 0;              //!< the alpha drawn
    int rank = 0;                //!< its place in last frame's placing order
    bool hidden = false;         //!< no room for it last frame: fading out
    std::vector< int > under;    //!< the cycles whose labels pushed it up
};
struct LabelMemory
{
    std::map< int, LabelState > states;
    REAL clock = -1E9, w = 0, h = 0;
};
LabelMemory s_labelMemory[2];
int s_labelView = 0;             //!< the half drawn (the split view's), else 0

//! the labels start afresh at their next picture: no glide from where they were, no fade (a cut)
void LabelsAfresh()
{
    for ( LabelMemory & memory : s_labelMemory )
        memory = LabelMemory();
}

struct Label
{
    std::string text;
    REAL x, foot, w, h;          //!< pixels from the picture's bottom left: the middle, the foot, the size
    REAL r, g, b, a;
    REAL order;                  //!< placing order: the followed cycle first, then the nearer
    int cycle;
    REAL ax, ay;                 //!< the anchor (over the cycle), pixels from the bottom left
    REAL edge;                   //!< the alpha at the picture's edge
    bool hidden = false;         //!< no room for it: not an obstacle to the others, fading out
};

void LabelSpring( REAL & x, REAL & v, REAL target, REAL dt, REAL settle )
{
    REAL const w = 5.8f / ( settle > .01f ? settle : .01f ), d = x - target, e = exp( -w * dt );
    REAL const k = v + w * d;
    x = target + ( d + k * dt ) * e;
    v = ( v - w * k * dt ) * e;
}

//! the name the labels show for a player: the page's (REPLAY_NAMES), else the record's without colour codes
std::string LabelName( ePlayerNetID const * player )
{
    std::string const recorded( static_cast< char const * >( player->GetName() ) );
    std::string shown;
    if ( !gReplay::ShownName( recorded, shown ) )
        shown = std::string( static_cast< char const * >( tColoredString::RemoveColors( recorded.c_str() ) ) );
    if ( (int)shown.size() > kLabelMaxChars )
        shown.resize( kLabelMaxChars );
    return shown;
}

//! REPLAY_NAME_AVOID's rectangles in pixels from the picture's bottom left: x0, y0, x1, y1 each
std::vector< REAL > AvoidRects( REAL W, REAL H )
{
    // the rectangles as the setting gives them, read again only when it changed
    static std::string parsedFrom;
    static std::vector< double > rects;
    char const * const value = static_cast< char const * >( s_nameAvoid );
    if ( parsedFrom != value )
    {
        parsedFrom = value;
        rects.clear();
        std::stringstream list( parsedFrom );
        std::string item;
        while ( std::getline( list, item, ';' ) )
        {
            double x0, y0, x1, y1;
            if ( std::sscanf( item.c_str(), " %lf , %lf , %lf , %lf", &x0, &y0, &x1, &y1 ) != 4 || x1 <= x0 || y1 <= y0 )
                continue;
            rects.insert( rects.end(), { x0, y0, x1, y1 } );
        }
    }
    std::vector< REAL > out;
    for ( size_t i = 0; i + 3 < rects.size(); i += 4 )
    {
        out.push_back( REAL( rects[i] * W ) );
        out.push_back( REAL( ( 1 - rects[i + 3] ) * H ) );
        out.push_back( REAL( rects[i + 2] * W ) );
        out.push_back( REAL( ( 1 - rects[i + 1] ) * H ) );
    }
    return out;
}

void RenderLabels( eCamera const * cam )
{
    if ( !gReplay::LabelsOn() || s_namePx <= 0 || !cam || cam != ViewerCamera() || !cam->Viewport() )
        return;
    rViewport const * port = cam->Viewport();
    REAL const W = sr_screenWidth * port->Width(), H = sr_screenHeight * port->Height();
    if ( W < 16 || H < 16 )
        return;
    REAL const S = Clamp( s_namePx, 6, 120 ) * std::min( sr_screenWidth, sr_screenHeight ) / 1080;

    LabelMemory & memory = s_labelMemory[ s_labelView ? 1 : 0 ];
    REAL const now = tSysTimeFloat();
    REAL dt = now - memory.clock;
    bool const fresh = dt < -1E-4f || dt > .25f || W != memory.w || H != memory.h;
    if ( fresh )
    {
        memory.states.clear();
        dt = 0;
    }
    dt = dt > 0 ? dt : 0;
    memory.clock = now;
    memory.w = W;
    memory.h = H;
    std::map< int, LabelState > & states = memory.states;

    float model[16], projection[16];
    glGetFloatv( GL_MODELVIEW_MATRIX, model );
    glGetFloatv( GL_PROJECTION_MATRIX, projection );
    auto project = [&]( REAL const q[3], REAL c[4] )
    {
        REAL v[4];
        for ( int r = 0; r < 4; ++r )
            v[r] = model[r] * q[0] + model[4 + r] * q[1] + model[8 + r] * q[2] + model[12 + r];
        for ( int r = 0; r < 4; ++r )
            c[r] = projection[r] * v[0] + projection[4 + r] * v[1] + projection[8 + r] * v[2] + projection[12 + r] * v[3];
    };
    auto smooth = []( REAL x ) -> REAL { x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * ( 3 - 2 * x ); };
    eGameObject const * followed = cam->Center();

    std::vector< Label > labels;
    std::set< int > seen;
    for ( auto const & it : s_cycles )
    {
        gCycle * cycle = static_cast< gCycle * >( it.second );
        if ( !cycle || !cycle->Alive() || !cycle->Player() || gReplay::NameHidden( cycle ) )
            continue;
        int const k = it.first;
        eCoord const p = cycle->Position();
        // just over the cycle, on screen and in front
        REAL const q[3] = { p.x, p.y, 1.2f };
        REAL c[4];
        project( q, c );
        if ( c[3] <= .1f )
            continue;
        REAL const sx = ( c[0] / c[3] * .5f + .5f ) * W, sy = ( c[1] / c[3] * .5f + .5f ) * H;
        REAL const in = std::min( std::min( sx, W - sx ), std::min( sy, H - sy ) );
        if ( in <= -2 * S )
            continue;

        Label label;
        label.text = LabelName( cycle->Player() );
        if ( label.text.empty() )
            continue;
        label.w = ( label.text.size() - .25f ) * S + .3f * S;
        label.h = 1.6f * S;                  // descenders below, the outline round it
        label.x = sx;
        label.foot = sy + .25f * S;
        // the team's colour: the most saturated of its cycles' (they fade towards white down the team)
        label.r = cycle->color_.r;
        label.g = cycle->color_.g;
        label.b = cycle->color_.b;
        eTeam const * team = s_shades ? 0 : cycle->Player()->CurrentTeam();
        REAL best = -1;
        for ( auto const & other : s_cycles )
        {
            gCycle const * mate = static_cast< gCycle const * >( other.second );
            if ( !mate || !team || !mate->Player() || mate->Player()->CurrentTeam() != team )
                continue;
            gRealColor const & m = mate->color_;
            REAL const saturation = std::max( m.r, std::max( m.g, m.b ) ) - std::min( m.r, std::min( m.g, m.b ) );
            if ( saturation > best )
            {
                best = saturation;
                label.r = m.r;
                label.g = m.g;
                label.b = m.b;
            }
        }
        label.a = 1;
        label.edge = smooth( ( in + 2 * S ) / ( 3 * S ) );
        label.order = cycle == followed ? -1 : c[3];
        label.cycle = k;
        label.ax = sx;
        label.ay = sy;
        seen.insert( k );
        labels.push_back( label );
    }
    for ( auto it = states.begin(); it != states.end(); )
        if ( !seen.count( it->first ) )
            it = states.erase( it );
        else
            ++it;
    if ( labels.empty() )
        return;
    std::sort( labels.begin(), labels.end(), []( Label const & l, Label const & m ) { return l.order < m.order; } );
    {
        // last frame's order for the labels it had, each new one before the first of them that is farther, then
        // one pass of swaps where the one behind is a fifth nearer; the followed cycle first
        std::vector< Label > had, order;
        for ( size_t n = 0; n < labels.size(); ++n )
            if ( states[labels[n].cycle].live )
                had.push_back( labels[n] );
        std::stable_sort( had.begin(), had.end(), [&]( Label const & l, Label const & m )
                          { return states[l.cycle].rank < states[m.cycle].rank; } );
        size_t next = 0;
        for ( size_t n = 0; n < labels.size(); ++n )
        {
            if ( states[labels[n].cycle].live )
                continue;
            while ( next < had.size() && had[next].order <= labels[n].order )
                order.push_back( had[next++] );
            order.push_back( labels[n] );
        }
        while ( next < had.size() )
            order.push_back( had[next++] );
        for ( size_t n = 0; n + 1 < order.size(); ++n )
            if ( order[n + 1].order < order[n].order * .8f )
                std::swap( order[n], order[n + 1] );
        for ( size_t n = 1; n < order.size(); ++n )
            if ( order[n].order < 0 )
                std::rotate( order.begin(), order.begin() + n, order.begin() + n + 1 );
        labels.swap( order );
    }

    REAL const gap = .2f * S, margin = .5f * S, hold = .5f * S;
    std::vector< REAL > const avoid = AvoidRects( W, H );
    auto overlaps = [&]( Label const & l, REAL x0, REAL y0, REAL x1, REAL y1, REAL grow )
    { return l.x - l.w * .5f < x1 + grow && l.x + l.w * .5f > x0 - grow && l.foot < y1 + grow && l.foot + l.h > y0 - grow; };
    auto inside = [&]( Label & l )
    {
        REAL const half = l.w * .5f;
        l.x = l.w + 2 * margin > W ? W * .5f : std::min( std::max( l.x, half + margin ), W - half - margin );
        l.foot = std::min( std::max( l.foot, margin ), H - l.h - margin );
    };
    for ( size_t n = 0; n < labels.size(); ++n )
    {
        Label & l = labels[n];
        LabelState & s = states[l.cycle];
        std::vector< int > under;
        inside( l );
        REAL const home = l.foot;
        // hidden last frame: back only when its own place is clear by the hold
        bool clear = true;
        if ( s.live && s.hidden )
            for ( size_t m = 0; m < n && clear; ++m )
                if ( !labels[m].hidden && overlaps( l, labels[m].x - labels[m].w * .5f, labels[m].foot,
                                                    labels[m].x + labels[m].w * .5f, labels[m].foot + labels[m].h, hold ) )
                    clear = false;
        for ( int pass = 0; pass < 8 && clear; ++pass )
        {
            bool moved = false;
            for ( size_t m = 0; m < n; ++m )
            {
                Label const & o = labels[m];
                if ( o.hidden )
                    continue;
                bool const was = std::find( s.under.begin(), s.under.end(), o.cycle ) != s.under.end();
                if ( overlaps( l, o.x - o.w * .5f, o.foot, o.x + o.w * .5f, o.foot + o.h, was ? hold : 0 )
                     && l.foot < o.foot + o.h + gap - .01f )
                {
                    l.foot = o.foot + o.h + gap;
                    if ( std::find( under.begin(), under.end(), o.cycle ) == under.end() )
                        under.push_back( o.cycle );
                    moved = true;
                }
            }
            if ( !moved )
                break;
        }
        // more than a row up (or still in the way after the passes): no room
        l.hidden = !clear || l.foot - home > l.h + gap + .01f;
        if ( !l.hidden )
            for ( size_t m = 0; m < n; ++m )
                if ( !labels[m].hidden && overlaps( l, labels[m].x - labels[m].w * .5f, labels[m].foot,
                                                    labels[m].x + labels[m].w * .5f, labels[m].foot + labels[m].h, 0 ) )
                    l.hidden = true;
        // over a part of the picture the page covers (or a capital from it, so the fade ends before it): no label there
        for ( size_t a = 0; a + 3 < avoid.size() && !l.hidden; a += 4 )
            if ( overlaps( l, avoid[a], avoid[a + 1], avoid[a + 2], avoid[a + 3], S ) )
                l.hidden = true;
        s.hidden = l.hidden;
        s.rank = n;
        if ( l.hidden )
        {
            // it fades where it is (new: it does not show at all)
            if ( !s.live )
                s.ox = l.x - l.ax, s.oy = home - ( l.ay + .25f * S ), s.vx = s.vy = 0;
            s.under.clear();
            continue;
        }
        // glide to the place found: the offset from the anchor springs towards it
        REAL const tx = l.x - l.ax, ty = l.foot - ( l.ay + .25f * S );
        if ( !s.live )
        {
            s.ox = tx;
            s.oy = ty;
            s.vx = s.vy = 0;
        }
        else
        {
            LabelSpring( s.ox, s.vx, tx, dt, kLabelSettle );
            LabelSpring( s.oy, s.vy, ty, dt, kLabelSettle );
        }
        s.rank = n;
        s.under.swap( under );
    }
    {
        // the alpha towards its target at most 1 / kLabelFade a second (at once afresh), then the picture's edge
        std::vector< Label > shown;
        REAL const step = dt / kLabelFade;
        for ( size_t n = 0; n < labels.size(); ++n )
        {
            Label & l = labels[n];
            LabelState & s = states[l.cycle];
            REAL const target = l.hidden ? 0 : l.a;
            if ( fresh )
                s.alpha = target;
            else if ( !s.live )
                s.alpha = std::min( target, step );
            else
                s.alpha += std::max( -step, std::min( step, target - s.alpha ) );
            s.live = true;
            l.a = s.alpha * l.edge;
            l.x = l.ax + s.ox;
            l.foot = l.ay + .25f * S + s.oy;
            inside( l );
            if ( l.a > .01f )
                shown.push_back( l );
        }
        labels.swap( shown );
    }

    // flat on the picture, in pixels, over everything
    RenderEnd();
    bool const fog = glIsEnabled( GL_FOG ), alphaTest = glIsEnabled( GL_ALPHA_TEST ), depth = glIsEnabled( GL_DEPTH_TEST ),
               lighting = glIsEnabled( GL_LIGHTING ), cull = glIsEnabled( GL_CULL_FACE );
    glDisable( GL_FOG );
    glDisable( GL_LIGHTING );
    glDisable( GL_CULL_FACE );
    glDisable( GL_DEPTH_TEST );
    ProjMatrix();
    glPushMatrix();
    glLoadIdentity();
    glOrtho( 0, W, 0, H, -1, 1 );
    ModelMatrix();
    glPushMatrix();
    glLoadIdentity();
    glEnable( GL_ALPHA_TEST );
    glAlphaFunc( GL_GREATER, .02f );
    glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    glEnable( GL_TEXTURE_2D );
    REAL const outline = std::max( (REAL)1.5, .1f * S );
    for ( size_t n = 0; n < labels.size(); ++n )
    {
        Label const & l = labels[n];
        gTextTexture * texture = gTextFor( l.text );
        gTextFrame f;
        f.right[0] = 1;
        f.right[1] = f.right[2] = 0;
        f.up[1] = 1;
        f.up[0] = f.up[2] = 0;
        f.size = S;
        f.origin[2] = 0;
        // the outline: the letters eight times round, dark; then the letters, a little lighter than the colour so a
        // dark one still reads
        for ( int o = 0; o < 9; ++o )
        {
            REAL const ox = o == 8 ? 0 : outline * cos( o * M_PI / 4 ), oy = o == 8 ? 0 : outline * sin( o * M_PI / 4 );
            f.origin[0] = l.x + ox;
            f.origin[1] = l.foot + .85f * S + oy;
            if ( o == 8 )
                gTextDraw( texture, f, l.r + ( 1 - l.r ) * .15f, l.g + ( 1 - l.g ) * .15f, l.b + ( 1 - l.b ) * .15f, l.a );
            else
                gTextDraw( texture, f, .02f, .02f, .03f, .85f * l.a );
        }
    }
    RenderEnd();
    glDisable( GL_TEXTURE_2D );
    glAlphaFunc( GL_GREATER, 0 );
    if ( !alphaTest )
        glDisable( GL_ALPHA_TEST );
    ProjMatrix();
    glPopMatrix();
    ModelMatrix();
    glPopMatrix();
    if ( fog )
        glEnable( GL_FOG );
    if ( depth )
        glEnable( GL_DEPTH_TEST );
    if ( lighting )
        glEnable( GL_LIGHTING );
    if ( cull )
        glEnable( GL_CULL_FACE );
}
}

bool gReplay::ShownName( std::string const & recorded, std::string & shown )
{
    static std::string parsedFrom;
    static std::map< std::string, std::string > names;
    // read again only when the value changed (each label of each frame asks)
    char const * const value = static_cast< char const * >( s_playerNames );
    if ( parsedFrom != value )
    {
        parsedFrom = value;
        std::string const & config = parsedFrom;
        names.clear();
        size_t from = 0;
        while ( from < config.size() )
        {
            size_t end = config.find( ';', from );
            if ( end == std::string::npos )
                end = config.size();
            std::string const entry = config.substr( from, end - from );
            from = end + 1;
            size_t const eq = entry.find( '=' );
            if ( eq == std::string::npos )
                continue;
            std::string const key( static_cast< char const * >( GameText( TeamNameForConfig( entry.substr( 0, eq ) ) ) ) );
            std::string const name( static_cast< char const * >( GameText( TeamNameForConfig( entry.substr( eq + 1 ) ) ) ) );
            if ( !key.empty() && !name.empty() )
                names[ key ] = name;
        }
    }
    if ( names.empty() || !On() )
        return false;
    auto const it = names.find( TeamNameForConfig( recorded ) );
    if ( it == names.end() )
        return false;
    shown = it->second;
    return true;
}

bool gReplay::Load( uint8_t const * data, size_t size, std::string & error )
{
    Round round;
    if ( !ReadRound( data, size, round, error ) )
    {
        con << "REPLAY: cannot play this file: " << error.c_str() << "\n";
        return false;
    }
    // the states' times made to agree with their places (REPLAY_RETIME)
    size_t const retimed = s_retime ? RetimeRound( round ) : 0;
    // the log lines of the player go to the output, not to the game's console
    std::printf( "REPLAY: round %u, %d players, %.3f s%s, %u states retimed%s\n", round.begin.serial, round.players, round.end - round.start,
                 round.partial ? ", damaged at the end" : "", unsigned( retimed ), s_retime ? "" : " (REPLAY_RETIME 0)" );
    std::fflush( stdout );
    gReplayWhatIf::DropInEnd( "load" );
    if ( !s_on && !s_startWanted )
    {
        s_current = std::move( round );
        s_haveCurrent = true;
        s_haveNext = false;
        s_shadeOf.clear();
        s_startWanted = true;
        s_playing = true;
        return true;
    }
    s_next = std::move( round );
    s_haveNext = true;
    // (a cut that has not started gives way to this round)
    s_swapWanted = false;
    // the current round is over: on to this one now
    if ( s_roundLive && s_clock >= EndTime() && s_queue.Empty() )
    {
        s_nextWanted = true;
        s_playing = true;
    }
    return true;
}

bool gReplay::Prepare( uint8_t const * data, size_t size, int slot, double t, std::string & error )
{
    if ( slot < 0 || slot >= kHeldSlots )
    {
        error = "slot: 0 to " + std::to_string( kHeldSlots - 1 );
        return false;
    }
    Round round;
    if ( data && size )
    {
        if ( !s_on )
        {
            error = "no replay";
            return false;
        }
        if ( !ReadRound( data, size, round, error ) )
            return false;
        // a held round's state times as a loaded round's (REPLAY_RETIME)
        if ( s_retime )
            RetimeRound( round );
    }
    // the slot is emptied (the round shown, if it is this slot's, plays on)
    if ( s_currentSlot == slot )
        s_currentSlot = -1;
    if ( s_swapWanted && s_swapSlot == slot )
        s_swapWanted = false;
    Held & h = s_held[ slot ];
    h = Held();
    if ( !data || !size )
        return true;
    h.have = true;
    h.at = std::isfinite( t ) && t > 0 ? t : 0;
#ifdef __EMSCRIPTEN__
    // its map into the cache now, so the cut does not wait for it (not while the game itself fetches one)
    if ( s_roundLive && !s_prefetching && round.mapFile.empty() )
    {
        std::string map = round.begin.map, value;
        if ( SettingOf( round.settings, "MAP_FILE", value ) )
            map = value;
        if ( !map.empty() && map.find( '\n' ) == std::string::npos )
            s_prefetching = tResourceManager::BrowserPrefetchBegin( NULL, map.c_str() );
    }
#endif
    h.round = std::move( round );
    return true;
}

bool gReplay::Swap( int slot, double t, std::string & error )
{
    if ( slot < 0 || slot >= kHeldSlots || !s_held[ slot ].have )
    {
        error = "no round is held in that slot";
        return false;
    }
    if ( !s_on || !s_roundLive || s_leaving )
    {
        error = "no round is shown";
        return false;
    }
    Held const & h = s_held[ slot ];
    double const to = std::isfinite( t ) ? t : h.at;
    // the round shown is that slot's: only its time
    if ( h.out && s_currentSlot == slot )
    {
        s_swapWanted = false;
        Seek( to );
        return true;
    }
    gReplayWhatIf::DropInEnd( "load" );
    s_seekWanted = false;
    s_swapWanted = true;
    s_swapSlot = slot;
    s_swapAt = to;
    return true;
}

bool gReplay::SwapNow()
{
    return s_swapWanted;
}

void gReplay::Play()
{
    // a drop in holds the clock or runs it itself
    if ( gReplayWhatIf::DropInOn() )
        return;
    s_playing = true;
    // at the end: from the start again, or on to the next round
    if ( s_roundLive && s_clock >= EndTime() )
    {
        if ( s_haveNext )
            s_nextWanted = true;
        else
            Seek( 0 );
    }
}

void gReplay::Pause()
{
    if ( gReplayWhatIf::DropInOn() )
        return;
    s_playing = false;
}

void gReplay::Seek( double t )
{
    if ( !std::isfinite( t ) )
        return;
    gReplayWhatIf::DropInEnd( "seek" );
    double const length = EndTime() - StartTime();
    if ( t < 0 )
        t = 0;
    if ( t > length )
        t = length;
    s_seekWanted = true;
    s_seekTo = StartTime() + t;
}

void gReplay::Speed( double x )
{
    if ( !std::isfinite( x ) || gReplayWhatIf::DropInOn() )
        return;
    s_speed = x < 1. / 16 ? 1. / 16 : x > 16 ? 16 : x;
}

void gReplay::Step( double seconds )
{
    if ( !std::isfinite( seconds ) )
        return;
    gReplayWhatIf::DropInEnd( "seek" );
    s_playing = false;
    double const base = s_seekWanted ? s_seekTo : s_clock;
    Seek( base + seconds - StartTime() );
}

bool gReplay::Follow( int playerId )
{
    // a drop in's camera is the driver's
    if ( gReplayWhatIf::DropInOn() )
        return false;
    ViewOff();
    eCamera * cam = ViewerCamera();
    if ( !cam || playerId < 0 )
        return false;
    auto it = s_cycles.find( uint16_t( playerId ) );
    if ( it == s_cycles.end() || !it->second || !cam->WatchObject( it->second ) )
        return false;
    s_follow = playerId;
    PlaceFollowCamera( cam );
    return true;
}

bool gReplay::Camera( std::string const & what )
{
    if ( gReplayWhatIf::DropInOn() )
        return false;
    ViewOff();
    eCamera * cam = ViewerCamera();
    if ( !cam )
        return false;
    if ( what == "next" || what == "prev" )
    {
        bool const moved = cam->WatchStep( what == "next" ? 1 : -1 );
        if ( moved )
        {
            s_follow = Followed();
            PlaceFollowCamera( cam );
        }
        return moved;
    }
    if ( what == "mode" )
    {
        cam->SwitchView();
        s_cameraMode = cam->ModeNumber();
        PlaceFollowCamera( cam );
        return true;
    }
    int const mode = CameraModeByName( what );
    if ( mode < 0 || !SetCameraMode( mode ) )
        return false;
    s_cameraMode = mode;
    PlaceFollowCamera( cam );
    return true;
}

void gReplay::Close()
{
    gReplayWhatIf::DropInEnd( "close" );
    OwnOff();
    s_viewFiles.clear();
    s_startWanted = false;
    s_haveNext = false;
    if ( s_on )
    {
        s_leaving = true;
        sg_ReplayLeave();
    }
    else
        s_haveCurrent = false;
}

bool gReplay::LoadViews( uint8_t const * data, size_t size, std::string & error )
{
    gReplayView::Views views;
    if ( !views.Load( data, size, error ) )
        return false;
    // the views of a few rounds stay: a pack's rounds come one after another
    if ( s_viewFiles.size() >= 16 && !s_viewFiles.count( views.Serial() ) )
        s_viewFiles.erase( s_viewFiles.begin() );
    uint32_t const serial = views.Serial();
    s_viewFiles[ serial ] = std::move( views );
    if ( s_own >= 0 && serial == s_current.begin.serial )
        s_ownSync = true;
    return true;
}

int gReplay::OwnView()
{
    return s_own;
}

bool gReplay::View( std::string const & spec )
{
    if ( gReplayWhatIf::DropInOn() )
        return false;
    std::map< std::string, std::vector< double > > numbers;
    std::map< std::string, std::string > strings;
    if ( !ReadFlatJson( spec, numbers, strings ) )
        return false;
    auto const name = strings.find( "mode" );
    if ( name == strings.end() )
        return false;
    // the player's view: the game camera on the player's cycle, as the player had it (only with the player's views)
    if ( name->second == "player" )
    {
        auto const it = numbers.find( "player" );
        if ( it == numbers.end() || it->second.size() != 1 || it->second[0] < 0 || it->second[0] > 65535 )
            return false;
        int const id = int( it->second[0] );
        if ( !OwnTrack( id ) || !Follow( id ) )
            return false;
        s_own = id;
        s_ownSync = true;
        // at once, also while paused
        if ( eCamera * cam = ViewerCamera() )
            OwnSync( cam, *OwnTrack( id ), float( s_clock ) );
        return true;
    }
    int view = -1;
    for ( int i = 0; i < View_Count; ++i )
        if ( name->second == s_viewNames[i] )
            view = i;
    if ( view < 0 )
        return false;
    auto number = [&]( char const * key, double & out ) -> bool
    {
        auto const it = numbers.find( key );
        if ( it == numbers.end() || it->second.size() != 1 )
            return false;
        out = it->second[0];
        return true;
    };
    auto point = [&]( char const * key, V3 & out ) -> bool
    {
        auto const it = numbers.find( key );
        if ( it == numbers.end() || it->second.size() != 3 )
            return false;
        REAL const limit = RoundLimits::kMaxCoord;
        out = V3( Clamp( it->second[0], -limit, limit ), Clamp( it->second[1], -limit, limit ), Clamp( it->second[2], -limit, limit ) );
        return true;
    };
    double v = 0;
    V3 eye, target;
    if ( view == View_Chase && ( !number( "player", v ) || v < 0 || v > 65535 ) )
        return false;
    if ( view == View_Pose && ( !point( "eye", eye ) || !point( "target", target ) ) )
        return false;
    // pose: "path" [start, step, eye x, y, z, target x, y, z, ...]: the camera along those samples on the replay's clock
    std::vector< REAL > path;
    double pathStart = 0, pathStep = 1;
    if ( view == View_Pose && numbers.count( "path" ) )
    {
        std::vector< double > const & p = numbers[ "path" ];
        if ( p.size() < 8 || ( p.size() - 2 ) % 6 != 0 || !( p[1] > 0 ) )
            return false;
        pathStart = std::max( -86400., std::min( 86400., p[0] ) );
        pathStep = std::max( .01, std::min( 60., p[1] ) );
        REAL const limit = RoundLimits::kMaxCoord;
        size_t const most = std::min( p.size(), size_t( 2 + 6 * kPosePathMost ) );
        for ( size_t i = 2; i < most; ++i )
            path.push_back( Clamp( p[i], -limit, limit ) );
    }
    // split: "a" and "b", each [x, y, radius] or [x, y, radius, upX, upY], the left zone first
    double zoneA[5] = { 0, 0, 0, 0, 0 }, zoneB[5] = { 0, 0, 0, 0, 0 };
    auto zone = [&]( char const * key, double * out ) -> bool
    {
        auto const it = numbers.find( key );
        if ( it == numbers.end() || ( it->second.size() != 3 && it->second.size() != 5 ) )
            return false;
        REAL const limit = RoundLimits::kMaxCoord;
        for ( size_t i = 0; i < it->second.size(); ++i )
            out[i] = Clamp( it->second[i], -limit, limit );
        return true;
    };
    // split on two cycles: "chase": [the left half's player, the right half's]
    int chaseA = -1, chaseB = -1;
    {
        auto const it = numbers.find( "chase" );
        if ( it != numbers.end() && it->second.size() == 2 && it->second[0] >= 0 && it->second[1] >= 0 && it->second[0] < 65536 && it->second[1] < 65536 )
        {
            chaseA = int( it->second[0] );
            chaseB = int( it->second[1] );
        }
    }
    if ( view == View_Split && chaseA < 0 && ( !zone( "a", zoneA ) || !zone( "b", zoneB ) ) )
        return false;
    if ( view == View_Game )
    {
        ViewOff();
        return true;
    }

    if ( s_view == View_Game )
    {
        // the camera as it is now is seen at the next frame
        s_viewSavedMode = -1;
        s_viewSavedFov = -1;
        s_viewStarted = false;
    }
    s_view = view;
    // a glance held on the game camera ends with it: the scripted view looks where it was told
    if ( eCamera * cam = ViewerCamera() )
        cam->StopGlance();
    s_viewFov = number( "fov", v ) ? Clamp( v, 10, 150 ) : -1;
    s_blendLength = number( "blend", v ) ? Clamp( v, 0, 30 ) : .8f;
    s_blendPending = true;
    REAL const limit = RoundLimits::kMaxCoord;
    switch ( view )
    {
    case View_Orbit:
    {
        double x, y;
        s_orbitOnArena = !( number( "x", x ) && number( "y", y ) );
        if ( !s_orbitOnArena )
            s_orbitCenter = eCoord( Clamp( x, -limit, limit ), Clamp( y, -limit, limit ) );
        s_orbitFitRadius = !number( "radius", v );
        if ( !s_orbitFitRadius )
            s_orbitRadius = Clamp( v, 1, 2000 );
        s_orbitAutoHeight = !number( "height", v );
        if ( !s_orbitAutoHeight )
            s_orbitHeight = Clamp( v, .5f, 400 );
        s_orbitSpeed = ( number( "speed", v ) ? Clamp( v, -360, 360 ) : 6 ) * M_PI / 180;
        s_orbitAutoAngle = !number( "angle", v );
        if ( !s_orbitAutoAngle )
            s_orbitAngle = fmod( v, 360. ) * M_PI / 180;
        // closing in as the round goes on: [nearest, seconds]
        s_orbitZoomNear = 1;
        {
            auto const it = numbers.find( "zoom" );
            if ( it != numbers.end() && it->second.size() == 2 && it->second[1] > 0 )
            {
                s_orbitZoomNear = Clamp( it->second[0], .1f, 1 );
                s_orbitZoomSeconds = Clamp( it->second[1], 1, 3600 );
            }
        }
        // a base's attackers to keep in the picture: player ids, the reach, the base's radius
        s_orbitWatch.clear();
        {
            auto const it = numbers.find( "watch" );
            if ( it != numbers.end() )
                for ( double id : it->second )
                    if ( id >= 0 && id < 65536 && s_orbitWatch.size() < 64 )
                        s_orbitWatch.push_back( uint16_t( id ) );
        }
        s_orbitClocked = number( "spinAt", v ) && s_orbitWatch.empty();
        s_orbitSpinAt = s_orbitClocked ? Clamp( v, -86400, 86400 ) : 0;
        s_orbitBase = number( "base", v ) ? Clamp( v, 1, 500 ) : 0;
        s_orbitReach = number( "reach", v ) ? Clamp( v, 1, 2000 ) : 3.2f * ( s_orbitBase > 0 ? s_orbitBase : s_orbitRadius * .4f );
        s_frameHave = false;
        s_frameMix = 0;
        s_frameFresh = true;
        {
            eCoord low, high;
            eCoord const middle = ArenaBounds( low, high ) ? ( low + high ) * .5f : eCoord( 0, 0 );
            eCoord way = s_orbitCenter - middle;
            REAL const l = sqrt( way.NormSquared() );
            s_frameDir = l > 1 ? way * ( 1 / l ) : eCoord( 0, 1 );
        }
        s_orbitResolved = false;
        break;
    }
    case View_Chase:
        number( "player", v );
        s_chase.Reset( int( v ) );
        break;
    case View_Fly:
        s_flyInit = true;
        s_flyMove[0] = s_flyMove[1] = s_flyMove[2] = 0;
        s_flyAddYaw = s_flyAddPitch = 0;
        s_flyFast = false;
        break;
    case View_Pose:
        s_poseEye = eye;
        s_poseLook = target;
        s_posePath.swap( path );
        s_posePathStart = pathStart;
        s_posePathStep = pathStep;
        break;
    case View_Frame:
    {
        s_framePlayers.clear();
        auto const it = numbers.find( "players" );
        if ( it != numbers.end() )
            for ( double id : it->second )
                if ( id >= 0 && id < 65536 && s_framePlayers.size() < 64 )
                    s_framePlayers.push_back( uint16_t( id ) );
        auto const d = numbers.find( "dir" );
        eCoord way( 0, 1 );
        if ( d != numbers.end() && d->second.size() == 2 )
            way = eCoord( REAL( d->second[0] ), REAL( d->second[1] ) );
        REAL const l = sqrt( way.NormSquared() );
        s_frameViewDir = l > 1e-4f ? way * ( 1 / l ) : eCoord( 0, 1 );
        s_framePitch = number( "pitch", v ) ? Clamp( v, 5, 85 ) : 34;
        s_frameMargin = number( "margin", v ) ? Clamp( v, 0, 200 ) : 15;
        s_frameMin = number( "min", v ) ? Clamp( v, 1, 1000 ) : 40;
        s_frameInUntil = number( "in", v ) ? Clamp( v, 0, 3600 ) : 0;
        s_frameReach = number( "reach", v ) ? Clamp( v, 0, 2000 ) : 0;
        s_frameBase = number( "base", v ) ? Clamp( v, 1, 500 ) : 10;
        s_frameHigh = number( "high", v ) ? Clamp( v, 1, 400 ) : 150;
        s_frameBehind = number( "behind", v ) ? Clamp( v, -500, 60 ) : -6;
        s_frameSpin = ( number( "spin", v ) ? Clamp( v, -90, 90 ) : 0 ) * REAL( M_PI / 180 );
        s_frameSpinAt = number( "spinAt", v ) ? REAL( v ) : REAL( s_simulated - StartTime() );
        s_frameLow = number( "low", v ) ? Clamp( v, 5, 85 ) : s_framePitch;
        s_frameIn.clear();
        s_frameTight = false;
        s_frameTightFor = 0;
        s_frameDying.clear();
        {
            auto const it = numbers.find( "dying" );
            if ( it != numbers.end() )
                for ( size_t i = 0; i + 1 < it->second.size() && s_frameDying.size() < 256; i += 2 )
                    if ( it->second[i] >= 0 && it->second[i] < 65536 )
                        s_frameDying.push_back( std::make_pair( uint16_t( it->second[i] ), REAL( it->second[i + 1] ) ) );
        }
        auto const at = numbers.find( "at" );
        s_frameViewHasAxis = at != numbers.end() && at->second.size() == 2;
        if ( s_frameViewHasAxis )
            s_frameViewAxis = eCoord( Clamp( at->second[0], -limit, limit ), Clamp( at->second[1], -limit, limit ) );
        s_frameViewHave = false;
        break;
    }
    case View_Split:
        s_splitChasing = chaseA >= 0;
        if ( s_splitChasing )
        {
            s_splitChase[0].Reset( chaseA );
            s_splitChase[1].Reset( chaseB );
            s_splitReady = false;
            break;
        }
        s_splitCenter[0] = eCoord( zoneA[0], zoneA[1] );
        s_splitRadius[0] = Clamp( zoneA[2], 1, 500 );
        s_splitUp[0] = eCoord( zoneA[3], zoneA[4] );
        s_splitHasUp[0] = s_splitUp[0].NormSquared() > 1e-6f;
        s_splitCenter[1] = eCoord( zoneB[0], zoneB[1] );
        s_splitRadius[1] = Clamp( zoneB[2], 1, 500 );
        s_splitUp[1] = eCoord( zoneB[3], zoneB[4] );
        s_splitHasUp[1] = s_splitUp[1].NormSquared() > 1e-6f;
        s_splitReady = false;
        break;
    }
    return true;
}

bool gReplay::RenderViews()
{
    if ( !On() || s_view != View_Split || !s_splitReady )
        return false;
    ePlayer * viewer = Viewer();
    eCamera * cam = ViewerCamera();
    rViewport * whole = cam ? cam->Viewport() : 0;
    if ( !viewer || !whole )
        return false;
    static rViewport left( 0, 0, .5f, 1 ), right( .5f, 0, .5f, 1 );
    static rViewport halves[2] = { rViewport( 0, 0, .5f, 1 ), rViewport( .5f, 0, .5f, 1 ) };
    halves[0] = rViewport( *whole, left );
    halves[1] = rViewport( *whole, right );
    for ( int k = 0; k < 2; ++k )
    {
        halves[k].Select();
        cam->SetViewport( &halves[k] );
        s_labelView = k;
        eCamera::nearFloor = Clamp( s_splitEye[k].z * .08f, .05f, 4 );
        PlaceCamera( cam, s_splitEye[k], s_splitLook[k], s_shownFov );
        viewer->Render();
    }
    s_labelView = 0;
    cam->SetViewport( whole );
    whole->Select();
    PlaceCamera( cam, s_splitEye[0], s_splitLook[0], s_shownFov );
    return true;
}

void gReplay::Fly( bool hasMove, double forward, double right, double up, double yaw, double pitch, int fast )
{
    if ( s_view != View_Fly )
        return;
    auto unit = []( double x ) -> REAL { return std::isfinite( x ) ? Clamp( x, -1, 1 ) : 0; };
    if ( hasMove )
    {
        s_flyMove[0] = unit( forward );
        s_flyMove[1] = unit( right );
        s_flyMove[2] = unit( up );
    }
    if ( fast >= 0 )
        s_flyFast = fast != 0;
    if ( std::isfinite( yaw ) )
        s_flyAddYaw += Clamp( yaw, -10, 10 );
    if ( std::isfinite( pitch ) )
        s_flyAddPitch += Clamp( pitch, -10, 10 );
}

bool gReplay::Glance( int key, bool down )
{
    eCamera * cam = ViewerCamera();
    if ( !s_on || !cam || key < 0 || key > 3 )
        return false;
    // a scripted view (orbit, fly, a fixed spot, the auto camera's wide shots) has no cycle to look from
    // (a drop in's camera is the game's own, on the driven cycle)
    if ( down && !s_driving && ( s_view != View_Game || cam->ModeNumber() == CAMERA_FREE || Followed() < 0 ) )
        return false;
    return cam->GlanceKey( key, down );
}

namespace
{
//! a game colour (0..15) as 0..255
int Colour255( int c )
{
    return int( std::lround( std::max( 0, std::min( 15, c ) ) * 255 / 15. ) );
}

std::string Colour255( int r, int g, int b )
{
    return "[" + std::to_string( Colour255( r ) ) + "," + std::to_string( Colour255( g ) ) + "," + std::to_string( Colour255( b ) ) + "]";
}
}

std::string gReplay::InfoJson( uint8_t const * data, size_t size )
{
    Round round;
    std::string error;
    if ( !data || !size || !ReadRound( data, size, round, error ) )
        return "null";
    // the page plans its cameras from these paths: at the times the cycles are drawn at (Load)
    if ( s_retime )
        RetimeRound( round );
    float const start = round.start;

    struct TeamInfo
    {
        Team last;
        int scoreStart = 0;
        bool haveStart = false;
    };
    struct ZoneInfo
    {
        Zone first, fellState;
        std::string radii;      // its radius over time: round time, radius, change a second, ... at each state
        float fell = -1, gone = -1;
        bool steady = false;    // a state that did not shrink came before
        bool haveFell = false, haveGone = false;
    };
    std::map< uint16_t, TeamInfo > teams;
    std::map< uint16_t, Player > players;
    std::map< uint16_t, std::string > auths;   // each player's last public auth (Ev_Auths)
    std::vector< ZoneInfo > zones;
    std::map< uint16_t, size_t > zoneAt;   // the zones there now, by id
    std::map< uint16_t, std::pair< eCoord, int > > starts;  // each team's spawns of the setup
    std::string deaths = "[";
    // each cycle's states (its spawn, turns, brakes and samples): time, place, heading, speed
    std::map< uint16_t, std::string > paths;
    auto addState = [&paths, start]( CycleState const & c )
    {
        char b[96];
        REAL const len = sqrt( c.dx * c.dx + c.dy * c.dy );
        REAL const dx = len > 1e-4f ? c.dx / len : 0, dy = len > 1e-4f ? c.dy / len : 0;
        // (the time to 0.1 ms: in steps of 10 ms a camera on the path shakes against the cycle)
        std::snprintf( b, sizeof b, "%.4f,%.2f,%.2f,%.3f,%.3f,%.2f", c.t - start, c.x, c.y, dx, dy, c.speed );
        std::string & out = paths[ c.player ];
        if ( !out.empty() )
            out += ",";
        out += b;
    };
    int winner = 0;
    bool setup = true;
    for ( Event const & e : round.events )
    {
        switch ( e.type )
        {
        case Ev_SetupDone:
            setup = false;
            break;
        case Ev_Team:
        {
            TeamInfo & t = teams[ e.team.id ];
            t.last = e.team;
            // the score once the setup is done
            if ( setup || !t.haveStart )
                t.scoreStart = e.team.score;
            t.haveStart = true;
            break;
        }
        case Ev_Player:
            players[ e.player.id ] = e.player;
            break;
        case Ev_PlayerGone:
            auths.erase( e.id );
            break;
        case Ev_Auths:
            for ( Auth const & a : e.auths )
                if ( a.auth.empty() )
                    auths.erase( a.player );
                else
                    auths[ a.player ] = a.auth;
            break;
        case Ev_Spawn:
        {
            auto const p = players.find( e.cycle.player );
            if ( setup && p != players.end() && p->second.team )
            {
                std::pair< eCoord, int > & sum = starts[ p->second.team ];
                sum.first = sum.first + eCoord( e.cycle.x, e.cycle.y );
                ++sum.second;
            }
            addState( e.cycle );
            break;
        }
        case Ev_Cycle:
            addState( e.cycle );
            break;
        case Ev_Death:
        {
            Death const & d = e.death;
            static char const * const causes[] = { "other", "suicide", "frag", "teamkill", "zone" };
            if ( deaths.size() > 1 )
                deaths += ",";
            deaths += "{\"t\":" + Num( d.t - start ) + ",\"player\":" + std::to_string( d.player );
            deaths += ",\"killer\":" + ( d.killer ? std::to_string( d.killer ) : std::string( "null" ) );
            deaths += ",\"cause\":" + JsonString( causes[ d.cause <= Death_Zone ? d.cause : Death_Other ] );
            deaths += ",\"x\":" + Num( d.x ) + ",\"y\":" + Num( d.y ) + "}";
            break;
        }
        case Ev_Zone:
        {
            Zone const & z = e.zone;
            auto it = zoneAt.find( z.id );
            if ( it == zoneAt.end() )
            {
                it = zoneAt.insert( std::make_pair( z.id, zones.size() ) ).first;
                zones.push_back( ZoneInfo() );
                zones.back().first = z;
            }
            ZoneInfo & info = zones[ it->second ];
            REAL const radius = z.radiusOffset + z.radiusSlope * ( z.t - z.referenceTime );
            if ( info.radii.size() < 4000 )
                info.radii += ( info.radii.empty() ? "" : "," ) + Num( std::max( 0.f, z.t - start ) ) + "," + Num( std::max( REAL( 0 ), radius ) ) + "," + Num( z.radiusSlope );
            if ( info.haveFell )
                break;
            // a fortress zone that falls collapses fast (FORTRESS_COLLAPSE_SPEED, half its radius a second);
            // a sumo zone shrinks slowly all round
            if ( z.radiusSlope >= 0 )
                info.steady = true;
            else if ( info.steady && z.radiusSlope < -.2f * std::max( radius, REAL( .01f ) ) )
            {
                info.haveFell = true;
                info.fell = z.t;
                info.fellState = z;
            }
            break;
        }
        case Ev_ZoneGone:
        {
            auto const it = zoneAt.find( e.id );
            if ( it != zoneAt.end() )
            {
                zones[ it->second ].haveGone = true;
                zones[ it->second ].gone = e.t;
                zoneAt.erase( it );
            }
            break;
        }
        case Ev_RoundEnd:
            winner = e.roundEnd.winnerTeam;
            break;
        default:
            break;
        }
    }
    deaths += "]";

    std::string json = "{\"serial\":" + std::to_string( round.begin.serial );
    json += ",\"rounds\":" + std::to_string( round.begin.rounds );
    json += ",\"unixTime\":" + std::to_string( (long long)round.begin.unixTime );
    json += ",\"length\":" + Num( round.end - start );
    json += ",\"start\":" + Num( start );
    json += ",\"ended\":" + std::string( round.ended ? "true" : "false" );
    json += ",\"partial\":" + std::string( round.partial ? "true" : "false" );
    json += ",\"map\":" + JsonString( round.begin.map );
    json += ",\"winner\":" + ( winner ? std::to_string( winner ) : std::string( "null" ) );

    std::string list = "[";
    for ( auto const & t : teams )
    {
        if ( list.size() > 1 )
            list += ",";
        Team const & last = t.second.last;
        list += "{\"id\":" + std::to_string( t.first ) + ",\"name\":" + JsonString( std::string( static_cast< char const * >( GameText( last.name ) ) ) );
        list += ",\"color\":" + Colour255( last.r, last.g, last.b );
        list += ",\"scoreStart\":" + std::to_string( t.second.scoreStart ) + ",\"scoreEnd\":" + std::to_string( last.score ) + "}";
    }
    json += ",\"teams\":" + list + "]";

    list = "[";
    for ( auto const & p : players )
    {
        if ( list.size() > 1 )
            list += ",";
        Player const & last = p.second;
        list += "{\"id\":" + std::to_string( p.first ) + ",\"name\":" + JsonString( std::string( static_cast< char const * >( GameText( last.name ) ) ) );
        list += ",\"team\":" + ( last.team ? std::to_string( last.team ) : std::string( "null" ) );
        auto const auth = auths.find( p.first );
        list += ",\"auth\":" + ( auth != auths.end() ? JsonString( auth->second ) : std::string( "null" ) );
        list += ",\"color\":" + Colour255( last.r, last.g, last.b ) + "}";
    }
    json += ",\"players\":" + list + "]";
    json += ",\"deaths\":" + deaths;
    list = "{";
    for ( auto const & p : paths )
    {
        if ( list.size() > 1 )
            list += ",";
        list += "\"" + std::to_string( p.first ) + "\":[" + p.second + "]";
    }
    json += ",\"paths\":" + list + "}";

    list = "[";
    for ( ZoneInfo const & info : zones )
    {
        Zone const & z = info.first;
        auto at = []( Zone const & s, float t ) { return eCoord( s.posOffset[0] + s.posSlope[0] * ( t - s.referenceTime ), s.posOffset[1] + s.posSlope[1] * ( t - s.referenceTime ) ); };
        eCoord const pos = at( z, z.t );
        REAL const radius = z.radiusOffset + z.radiusSlope * ( z.t - z.referenceTime );
        // its team: the one of its colour (a fortress zone is tinted its owner's); of two teams with one colour
        // (an old recording) the one whose cycles start nearest. Grey and white zones are no team's, nor deadly ones.
        int team = 0;
        REAL const hi = std::max( z.r, std::max( z.g, z.b ) ), lo = std::min( z.r, std::min( z.g, z.b ) );
        if ( hi - lo > .15f && z.effect != "death" && z.effect != "win" )
        {
            auto colourDistance = [&z]( Team const & t )
            {
                REAL const dr = z.r - t.r / 15.f, dg = z.g - t.g / 15.f, db = z.b - t.b / 15.f;
                return dr * dr + dg * dg + db * db;
            };
            REAL best = 1e30f;
            for ( auto const & t : teams )
                best = std::min( best, colourDistance( t.second.last ) );
            REAL bestStart = 1e30f;
            if ( best < .05f )
                for ( auto const & t : teams )
                {
                    if ( colourDistance( t.second.last ) > best + .001f )
                        continue;
                    auto const s = starts.find( t.first );
                    REAL const toStart = s != starts.end() ? ( s->second.first * ( 1.f / s->second.second ) - pos ).NormSquared() : 1e29f;
                    if ( !team || toStart < bestStart )
                    {
                        bestStart = toStart;
                        team = t.first;
                    }
                }
        }
        if ( list.size() > 1 )
            list += ",";
        list += "{\"id\":" + std::to_string( z.id ) + ",\"t\":" + Num( std::max( 0.f, z.t - start ) );
        list += ",\"x\":" + Num( pos.x ) + ",\"y\":" + Num( pos.y ) + ",\"radius\":" + Num( std::max( REAL( 0 ), radius ) );
        list += ",\"color\":[" + std::to_string( int( std::lround( Clamp( z.r, 0, 1 ) * 255 ) ) ) + "," + std::to_string( int( std::lround( Clamp( z.g, 0, 1 ) * 255 ) ) )
            + "," + std::to_string( int( std::lround( Clamp( z.b, 0, 1 ) * 255 ) ) ) + "]";
        list += ",\"effect\":" + JsonString( z.effect );
        list += ",\"team\":" + ( team ? std::to_string( team ) : std::string( "null" ) );
        list += ",\"fell\":" + ( info.haveFell ? Num( info.fell - start ) : std::string( "null" ) );
        if ( info.haveFell )
        {
            eCoord const fellPos = at( info.fellState, info.fell );
            if ( ( fellPos - pos ).NormSquared() > .01f )
                list += ",\"fellX\":" + Num( fellPos.x ) + ",\"fellY\":" + Num( fellPos.y );
        }
        list += ",\"gone\":" + ( info.haveGone ? Num( info.gone - start ) : std::string( "null" ) );
        list += ",\"radii\":[" + info.radii + "]}";
    }
    json += ",\"zones\":" + list + "]";

    // the rim at the round's arena size
    auto const shape = s_mapShapes.find( round.begin.map );
    float const arenaSize = RoundSize( round );
    if ( shape != s_mapShapes.end() && shape->second.haveBounds && arenaSize > 0 )
        json += ",\"bounds\":{\"x0\":" + Num( shape->second.low.x * arenaSize ) + ",\"y0\":" + Num( shape->second.low.y * arenaSize ) + ",\"x1\":"
            + Num( shape->second.high.x * arenaSize ) + ",\"y1\":" + Num( shape->second.high.y * arenaSize ) + "}";
    else
        json += ",\"bounds\":null";
    return json + "}";
}

namespace
{
//! a name as the page compares names (history.ts nameKey): no colour codes, lower case, no blanks
std::string NameKey( std::string const & name )
{
    std::string const plain( static_cast< char const * >( tColoredString::RemoveColors( name.c_str() ) ) );
    std::string key;
    for ( char c : plain )
        if ( !std::isspace( static_cast< unsigned char >( c ) ) )
            key += char( std::tolower( static_cast< unsigned char >( c ) ) );
    return key;
}
}

int gReplay::PlayerNamed( uint8_t const * data, size_t size, std::string const & name )
{
    Round round;
    std::string error;
    std::string const wanted = NameKey( name );
    if ( wanted.empty() || !data || !size || !ReadRound( data, size, round, error ) )
        return -1;
    for ( Event const & e : round.events )
        if ( e.type == Ev_Player && NameKey( e.player.name ) == wanted )
            return e.player.id;
    return -1;
}

double gReplay::StillAt( uint8_t const * data, size_t size, double from, double to, int & follow, double const * eye, double const * target )
{
    Round round;
    std::string error;
    if ( !data || !size || !ReadRound( data, size, round, error ) )
        return -1;
    double const start = round.start;
    to = std::min( to, double( round.end - start ) );
    from = std::min( from, to );
    // a little after the crash: its shock ring and shards are out, the cycle's last wall still stands
    double const kAfter = .1;
    // a crash this near the followed cycle is its own; ahead of it (within the cone) and nearer than kSeen it is on screen
    double const kNear = 25, kSeen = 120, kCone = .6;

    // each cycle's last state (and whether it is alive) as the events run
    struct Track
    {
        CycleState last;
        bool have = false, alive = false;
    };
    std::map< uint16_t, Track > tracks;
    // where a cycle is at round time t, from its last state before
    auto where = [&tracks, start]( int id, double t, eCoord & pos, eCoord & dir )
    {
        auto const it = tracks.find( uint16_t( id ) );
        if ( id < 0 || it == tracks.end() || !it->second.have )
            return false;
        CycleState const & c = it->second.last;
        REAL const len = sqrt( c.dx * c.dx + c.dy * c.dy );
        dir = len > 1e-4f ? eCoord( c.dx / len, c.dy / len ) : eCoord( 1, 0 );
        double const ahead = it->second.alive ? std::max( 0., t - ( c.t - start ) ) * c.speed : 0;
        pos = eCoord( c.x, c.y ) + dir * REAL( ahead );
        return true;
    };
    struct Crash
    {
        double t;
        int player;
        int rank;   // 2: the followed cycle's or near it, 1: on screen, 0: elsewhere
    };
    std::vector< Crash > crashes;
    for ( Event const & e : round.events )
    {
        switch ( e.type )
        {
        case Ev_Spawn:
        case Ev_Cycle:
        {
            Track & track = tracks[ e.cycle.player ];
            track.last = e.cycle;
            track.have = true;
            if ( e.type == Ev_Spawn )
                track.alive = true;
            break;
        }
        case Ev_Death:
        {
            Death const & d = e.death;
            double const t = d.t - start;
            if ( t >= from && t <= to )
            {
                eCoord const spot( d.x, d.y );
                int rank = 0;
                if ( eye && target )
                {
                    // a fixed camera: the crash is ahead of it and not too far
                    eCoord const at( eye[0], eye[1] );
                    eCoord look( target[0] - eye[0], target[1] - eye[1] );
                    REAL const lookLen = look.Norm();
                    eCoord const off( spot - at );
                    REAL const dist = off.Norm();
                    if ( lookLen > 1e-4f && dist > 1e-4f && dist < 2 * kSeen && eCoord::F( look, off ) / ( lookLen * dist ) > kCone )
                        rank = 1;
                }
                else
                {
                    eCoord pos, dir;
                    if ( d.player == follow )
                        rank = 2;
                    else if ( where( follow, t, pos, dir ) )
                    {
                        eCoord const off( spot - pos );
                        REAL const dist = off.Norm();
                        if ( dist < kNear )
                            rank = 2;
                        else if ( dist < kSeen && eCoord::F( dir, off ) / dist > kCone )
                            rank = 1;
                    }
                }
                crashes.push_back( Crash{ t, d.player, rank } );
            }
            auto const it = tracks.find( d.player );
            if ( it != tracks.end() )
            {
                it->second.alive = false;
                it->second.last.x = d.x;
                it->second.last.y = d.y;
                it->second.last.t = d.t;
            }
            break;
        }
        default:
            break;
        }
        // the events after the window do not change the choice
        if ( e.type == Ev_Death && e.death.t - start > to )
            break;
    }
    // the last crash of the best rank; without a camera to keep, any crash (and the camera on its cycle)
    bool const anyCrash = follow < 0 && !( eye && target );
    Crash const * best = nullptr;
    for ( Crash const & c : crashes )
        if ( ( c.rank > 0 || anyCrash ) && ( !best || c.rank >= best->rank ) )
            best = &c;
    if ( best )
    {
        if ( anyCrash )
            follow = best->player;
        return std::min( best->t + kAfter, to );
    }
    // no crash: the window's end, on the first cycle alive then when nothing else is followed
    if ( anyCrash )
        for ( auto const & t : tracks )
            if ( t.second.alive )
            {
                follow = t.first;
                break;
            }
    return to;
}

double gReplay::Time()
{
    return std::max( 0., ( s_seekWanted ? s_seekTo : s_clock ) - StartTime() );
}

double gReplay::Length()
{
    return s_haveCurrent ? EndTime() - StartTime() : 0;
}

bool gReplay::RoundLive()
{
    return s_on && s_roundLive;
}

bool gReplay::AtEnd()
{
    return s_on && s_roundLive && !s_seekWanted && !s_nextWanted && s_clock >= EndTime() && s_queue.Empty();
}

bool gReplay::HasNext()
{
    return s_haveNext;
}

bool gReplay::Active()
{
    return s_on || s_startWanted;
}

bool gReplay::StartWanted()
{
    return s_startWanted && !s_on;
}

std::string gReplay::StateJson()
{
    if ( !Active() || !s_haveCurrent )
        return "null";
    double const start = StartTime();
    double const shown = s_seekWanted ? s_seekTo : s_clock;
    std::string json = "{\"time\":" + Num( std::max( 0., shown - start ) );
    json += ",\"gameTime\":" + Num( shown );
    json += ",\"start\":" + Num( start );
    json += ",\"length\":" + Num( EndTime() - start );
    json += ",\"playing\":" + std::string( s_playing ? "true" : "false" );
    json += ",\"dropIn\":" + gReplayWhatIf::DropInStateJson();
#ifdef __EMSCRIPTEN__
    // what the page may ask of this client (the desktop client's page has no way to these calls)
    json += ",\"caps\":{\"prepare\":true,\"dropIn\":true}";
#endif
    {
        auto const views = s_viewFiles.find( s_current.begin.serial );
        json += ",\"views\":[";
        if ( views != s_viewFiles.end() )
        {
            bool first = true;
            for ( int id : views->second.Players() )
            {
                json += ( first ? "" : "," ) + std::to_string( id );
                first = false;
            }
        }
        json += "]";
        json += ",\"ownView\":" + std::to_string( s_own );
        gReplayView::Track const * track = s_own >= 0 ? OwnTrack( s_own ) : nullptr;
        json += ",\"glance\":" + std::to_string( track ? gReplayView::GlanceAt( *track, shown ) : -1 );
    }
    json += ",\"speed\":" + Num( s_speed );
    json += ",\"loading\":" + std::string( s_roundLive ? "false" : "true" );
    json += ",\"atEnd\":" + std::string( s_roundLive && shown >= EndTime() && s_queue.Empty() ? "true" : "false" );
    json += ",\"ended\":" + std::string( s_current.ended ? "true" : "false" );
    json += ",\"partial\":" + std::string( s_current.partial ? "true" : "false" );
    if ( s_wrongArena )
        json += ",\"wrongArena\":true";
    json += ",\"next\":" + std::string( s_haveNext ? "true" : "false" );
    json += ",\"winner\":" + ( s_winner > 0 ? std::to_string( s_winner ) : std::string( "null" ) );
    json += ",\"serial\":" + std::to_string( s_current.begin.serial );
    json += ",\"rounds\":" + std::to_string( s_current.begin.rounds );
    json += ",\"unixTime\":" + std::to_string( (long long)s_current.begin.unixTime );
    json += ",\"map\":" + JsonString( s_current.begin.map );
    int const followed = Followed();
    json += ",\"follow\":" + ( followed >= 0 ? std::to_string( followed ) : std::string( "null" ) );
    eCamera * cam = ViewerCamera();
    json += ",\"camera\":" + ( cam ? JsonString( CameraName( cam->ModeNumber() ) ) : std::string( "null" ) );
    json += ",\"view\":" + JsonString( s_viewNames[ s_view ] );
    // this client takes a pose's path (replayView "pose" with "path")
    json += ",\"posePath\":true";
    // (a drop in's camera is the game's: no scripted view is applied)
    if ( s_view != View_Game && s_viewStarted && !s_driving )
        json += ",\"eye\":[" + Num( s_eye.x ) + "," + Num( s_eye.y ) + "," + Num( s_eye.z ) + "]";
    else if ( cam )
        json += ",\"eye\":[" + Num( cam->CameraPos().x ) + "," + Num( cam->CameraPos().y ) + "," + Num( cam->CameraZ() ) + "]";
    else
        json += ",\"eye\":null";
    // the point the camera looks at (a scripted view's, else the game camera's ten units ahead)
    if ( s_view != View_Game && s_viewStarted && !s_driving )
        json += ",\"look\":[" + Num( s_look.x ) + "," + Num( s_look.y ) + "," + Num( s_look.z ) + "]";
    else if ( cam )
    {
        V3 eye, look;
        REAL fov;
        CameraPoints( cam, eye, look, fov );
        json += ",\"look\":[" + Num( look.x ) + "," + Num( look.y ) + "," + Num( look.z ) + "]";
    }
    else
        json += ",\"look\":null";
    // the game camera's last picture as drawn, with its glance: [x, y, z, yaw, pitch, fov] (a pose of the player's own
    // view has the same numbers)
    float drawn[ 6 ];
    if ( s_view == View_Game && cam && cam->Drawn( drawn ) )
    {
        json += ",\"drawn\":[";
        for ( int i = 0; i < 6; ++i )
            json += ( i ? "," : "" ) + Num( drawn[ i ] );
        json += "]";
    }
    int alive = 0;
    std::string players = "[";
    for ( auto const & p : s_players )
    {
        if ( !p.second )
            continue;
        auto const c = s_cycles.find( p.first );
        bool const living = c != s_cycles.end() && c->second && c->second->Alive();
        alive += living ? 1 : 0;
        if ( players.size() > 1 )
            players += ",";
        uint16_t team = 0;
        for ( auto const & t : s_teams )
            if ( t.second && static_cast< eTeam * >( t.second ) == p.second->CurrentTeam() )
                team = t.first;
        players += "{\"id\":" + std::to_string( p.first ) + ",\"name\":" + JsonString( std::string( static_cast< char const * >( p.second->GetName() ) ) );
        players += ",\"team\":" + ( team ? std::to_string( team ) : std::string( "null" ) );
        players += ",\"score\":" + std::to_string( p.second->Score() );
        players += ",\"alive\":" + std::string( living ? "true" : "false" );
        // where its cycle is drawn now (grid units), while it lives
        if ( living )
            players += ",\"x\":" + Num( c->second->Position().x ) + ",\"y\":" + Num( c->second->Position().y );
        players += ",\"color\":[" + std::to_string( p.second->r ) + "," + std::to_string( p.second->g ) + "," + std::to_string( p.second->b ) + "]";
        // with REPLAY_SHADES: the shade its cycle is drawn in, 0..255 a channel
        gRealColor shade;
        if ( ShadeFor( p.second, shade ) )
            players += ",\"shade\":[" + std::to_string( int( std::lround( Clamp( shade.r, 0, 1 ) * 255 ) ) ) + "," + std::to_string( int( std::lround( Clamp( shade.g, 0, 1 ) * 255 ) ) ) + ","
                       + std::to_string( int( std::lround( Clamp( shade.b, 0, 1 ) * 255 ) ) ) + "]";
        players += "}";
    }
    players += "]";
    std::string teams = "[";
    for ( auto const & t : s_teams )
    {
        if ( !t.second )
            continue;
        if ( teams.size() > 1 )
            teams += ",";
        teams += "{\"id\":" + std::to_string( t.first ) + ",\"name\":" + JsonString( std::string( static_cast< char const * >( t.second->Name() ) ) );
        teams += ",\"score\":" + std::to_string( t.second->Score() ) + "}";
    }
    teams += "]";
    json += ",\"alive\":" + std::to_string( alive );
    json += ",\"players\":" + players + ",\"teams\":" + teams + "}";
    return json;
}

// *** the hooks

bool gReplay::On()
{
    return s_on;
}

void gReplay::GameStarted()
{
    eCamera::AddAfterWorld( &RenderLabels );
    s_on = true;
    s_startWanted = false;
    s_leaving = false;
    s_roundLive = false;
    se_replayMode = true;
    // the player's own network settings, back when the replay ends (as gGame.cpp's gSettingsReverter does for a server)
    nConfItemBase::s_SaveValues();
    if ( s_checkFile.Len() > 1 && !s_check )
        s_check = std::fopen( static_cast< char const * >( s_checkFile ), "w" );
}

void gReplay::GameEnded()
{
    gReplayWhatIf::DropInEnd( "close", false );
    s_game = 0;
    OwnOff();
    ClearWorld();
    for ( auto & p : s_players )
        if ( p.second )
            p.second->RemoveFromGame();
    s_players.clear();
    s_teams.clear();
    s_shadeOf.clear();
    s_zoneStates.clear();
    s_teamStarts.clear();
    s_teamBases.clear();
    gArenaNamesClear();
    s_grid = 0;
    s_on = false;
    s_roundLive = false;
    s_haveCurrent = s_haveNext = false;
    s_nextWanted = s_seekWanted = false;
    s_rebuildWanted = s_wrongArena = false;
    s_follow = s_cameraMode = -1;
    s_view = View_Game;
    eCamera::nearFloor = 0;
    for ( Held & h : s_held )
        h = Held();
    s_currentSlot = -1;
    s_swapWanted = s_swapPending = s_building = false;
    se_replayMode = false;
    nConfItemBase::s_RevertToSavedValues();
    if ( s_check )
    {
        std::fclose( s_check );
        s_check = 0;
    }
    std::printf( "REPLAY: closed\n" );
    std::fflush( stdout );
}

void gReplay::BeginRound()
{
    if ( !s_on )
        return;
    // (the game asks for the round's settings more than once: the cut is taken at the first)
    if ( s_swapWanted && s_held[ s_swapSlot ].have && !s_held[ s_swapSlot ].out )
    {
        // a cut to a round held ready: its setup leaves the cycles to the cut's time (BuildAt), but in the round's
        // first seconds, which are played from the start as a seek there is (kSeekPlayUpTo)
        CurrentHome();
        Held & h = s_held[ s_swapSlot ];
        s_current = std::move( h.round );
        h.round = Round();
        h.out = true;
        s_currentSlot = s_swapSlot;
        s_shadeOf.clear();
        s_swapAt = std::max( 0., std::min( s_swapAt, double( s_current.end - s_current.start ) ) );
        s_swapPending = true;
        s_building = s_swapAt > kSeekPlayUpTo;
    }
    else if ( s_nextWanted && s_haveNext )
    {
        CurrentHome();
        s_current = std::move( s_next );
        s_haveNext = false;
        s_shadeOf.clear();
    }
    s_swapWanted = false;
#ifdef __EMSCRIPTEN__
    // (the game fetches the round's map itself now)
    s_prefetching = false;
#endif
    s_nextWanted = false;
    s_roundLive = false;
    // the player's view goes on in the next round from its state there (if it has the player's views)
    s_ownSync = true;
    // each round's settings stand alone
    nConfItemBase::s_RevertToDefaults();
    // the round's map, also for a record whose settings do not name it
    if ( !s_current.begin.map.empty() && s_current.begin.map.find( '\n' ) == std::string::npos )
        ApplySettings( "MAP_FILE " + s_current.begin.map + "\n" );
    ApplySettings( s_current.settings );
    // a record without the arena's size, on a map built before: its size before the arena is built
    std::string value;
    if ( !gReplay::SettingOf( s_current.settings, kArenaSize, value ) )
    {
        float const size = RoundSize( s_current );
        if ( size > 0 )
            SetRoundSize( size );
    }
}

bool gReplay::SinglePlayer()
{
    return s_current.begin.singlePlayer != 0;
}

std::string const & gReplay::MapFile( std::string const & path )
{
    static std::string const none;
    // the path without a download address, as the record names it
    std::string bare = path.substr( 0, path.find( '(' ) );
    while ( !bare.empty() && bare.back() == ' ' )
        bare.pop_back();
    return s_on && !bare.empty() && bare == s_current.begin.map ? s_current.mapFile : none;
}

void gReplay::SetupRound( eGrid * grid )
{
    s_grid = grid;
    ClearWorld();

    // the map as built, in map units
    float const built = gArena::SizeMultiplier();
    MapShape & shape = s_mapShapes[ s_current.begin.map ];
    shape.points.clear();
    for ( int k = 0; k < Arena.SpawnPointCount(); ++k )
    {
        eCoord location, direction;
        Arena.SpawnPointAt( k, location, direction );
        Spot p;
        p.x = location.x;
        p.y = location.y;
        p.dx = direction.x;
        p.dy = direction.y;
        shape.points.push_back( p );
    }
    {
        eCoord low, high;
        shape.haveBounds = built > 0 && ArenaBounds( low, high );
        if ( shape.haveBounds )
        {
            shape.low = low * ( 1 / built );
            shape.high = high * ( 1 / built );
        }
    }
    // a record without the arena's size: the size from its spawns, and the arena built again if it was another
    s_wrongArena = false;
    std::string value;
    if ( !SettingOf( s_current.settings, kArenaSize, value ) )
    {
        float const size = SizeFromSpawns( shape.points, SetupSpawns( s_current ) );
        if ( size > 0 )
        {
            SetRoundSize( size );
            s_rebuildWanted = std::fabs( size / built - 1 ) > .005f;
        }
        else if ( shape.haveBounds )
        {
            // no spawn on a spawn point: the size stays the default, unless the cycles drive outside its rim
            int outside = 0;
            REAL const margin = 5;
            for ( Event const & e : s_current.events )
                if ( ( e.type == Ev_Spawn || e.type == Ev_Cycle ) &&
                     ( e.cycle.x < shape.low.x * built - margin || e.cycle.x > shape.high.x * built + margin ||
                       e.cycle.y < shape.low.y * built - margin || e.cycle.y > shape.high.y * built + margin ) )
                    ++outside;
            s_wrongArena = outside > 0;
            if ( s_wrongArena )
            {
                std::printf( "REPLAY: cannot play round %u: it was recorded in an arena of another size (%d states outside the rim)\n",
                             s_current.begin.serial, outside );
                std::fflush( stdout );
            }
        }
    }

    // what the round plays with, for the check
    if ( s_check )
    {
        for ( char const * name : { "CYCLE_SPEED", "CYCLE_ACCEL", "CYCLE_RUBBER", "CYCLE_WALLS_LENGTH", "MAP_FILE", "REAL_CYCLE_SPEED_FACTOR", "CYCLE_DELAY" } )
        {
            auto const item = tConfItemBase::GetConfItemMap().find( tString( name ) );
            if ( item == tConfItemBase::GetConfItemMap().end() )
                continue;
            std::ostringstream value;
            item->second->WriteVal( value );
            std::fprintf( s_check, "SETTING %s %s\n", name, value.str().c_str() );
        }
        eCoord low, high;
        if ( ArenaBounds( low, high ) )
            std::fprintf( s_check, "ARENA %u size=%.5f rim=%.3f,%.3f,%.3f,%.3f wrong=%d\n", s_current.begin.serial,
                          double( gArena::SizeMultiplier() ), low.x, low.y, high.x, high.y, s_wrongArena ? 1 : 0 );
    }

    // who is in this round's setup
    std::set< uint16_t > players, teams;
    size_t i = 0;
    std::vector< Event > & events = s_current.events;
    for ( ; i < events.size(); ++i )
    {
        Event & e = events[i];
        if ( e.type == Ev_SetupDone )
        {
            ++i;
            break;
        }
        if ( e.type == Ev_Player )
        {
            players.insert( e.player.id );
            if ( e.player.team )
                teams.insert( e.player.team );
        }
        if ( e.type == Ev_Team )
            teams.insert( e.team.id );
    }
    // the others are from an earlier round, or joined later in this one
    for ( auto it = s_players.begin(); it != s_players.end(); )
    {
        if ( players.count( it->first ) )
            ++it;
        else
        {
            if ( it->second )
                it->second->RemoveFromGame();
            it = s_players.erase( it );
        }
    }
    for ( auto it = s_teams.begin(); it != s_teams.end(); )
        it = teams.count( it->first ) ? std::next( it ) : s_teams.erase( it );

    // the setup, in the order of the file (a seek's rebuild makes the cycles itself, at its time)
    s_setupSpawns.clear();
    for ( size_t k = 0; k < i; ++k )
    {
        if ( events[k].type == Ev_RoundBegin )
            continue;
        if ( s_building && events[k].type == Ev_Spawn )
            s_setupSpawns.push_back( events[k].cycle );
        else
            Apply( events[k] );
    }
    // where each team's cycles start (the setup's spawns, their players' teams)
    {
        std::map< uint16_t, uint16_t > teamOf;
        std::map< uint16_t, std::pair< eCoord, int > > sums;
        for ( size_t k = 0; k < i; ++k )
            if ( events[k].type == Ev_Player && events[k].player.team )
                teamOf[ events[k].player.id ] = events[k].player.team;
        for ( size_t k = 0; k < i; ++k )
            if ( events[k].type == Ev_Spawn && teamOf.count( events[k].cycle.player ) )
            {
                std::pair< eCoord, int > & sum = sums[ teamOf[ events[k].cycle.player ] ];
                sum.first = sum.first + eCoord( events[k].cycle.x, events[k].cycle.y );
                ++sum.second;
            }
        s_teamStarts.clear();
        s_teamBases.clear();
        for ( auto const & sum : sums )
            s_teamStarts[ sum.first ] = sum.second.first * ( 1.f / sum.second.second );
    }

    // each cycle's states, for the steps between them
    for ( Event const & e : events )
        if ( e.type == Ev_Spawn || e.type == Ev_Cycle )
        {
            Track & tr = s_tracks[ e.cycle.player ];
            if ( e.type == Ev_Spawn )
                tr.spawns.push_back( tr.states.size() );
            tr.states.push_back( e.cycle );
        }
        else if ( e.type == Ev_Death )
            s_tracks[ e.death.player ].deaths.push_back( e.death );

    // the rest by time
    for ( size_t k = i; k < events.size(); ++k )
    {
        Event copy = events[k];
        s_queue.Push( std::move( copy ) );
    }

    s_simulated = StartTime();
    s_clock = StartTime();
    s_roundLive = true;
    s_atStart = true;
    s_winner = -1;
    s_lastWall = -1;
}

namespace
{
//! one cycle of time t built again from its own states (its wall changed after t); the old one left behind. False:
//! it has no spawn to start from (nothing was changed)
bool BuildAgain( uint16_t id, float t )
{
    Track const & tr = s_tracks[ id ];
    size_t spawn = tr.states.size();
    for ( size_t k : tr.spawns )
        if ( k < tr.applied )
            spawn = k;
    if ( spawn >= tr.states.size() )
        return false;
    Life l;
    l.have = true;
    l.spawn = tr.states[ spawn ];
    l.states.assign( tr.states.begin() + spawn + 1, tr.states.begin() + tr.applied );
    tJUST_CONTROLLED_PTR< gCycle > & slot = s_cycles[ id ];
    tJUST_CONTROLLED_PTR< gCycle > old = slot;
    slot = nullptr;
    if ( old )
    {
        gReplayAccess::Discard( *old );
        s_discardedSet.insert( old );
        s_discarded.push_back( old );
    }
    BuildLife( id, l, t );
    auto const it = s_cycles.find( id );
    if ( it != s_cycles.end() && it->second && it->second->Alive() )
        gReplayAccess::StepTo( *it->second, t );
    return true;
}

//! the short way back to game time t (above, s_history); false: too far or something else happened in between, and
//! nothing was changed (the world is built again)
//! the event that stops a short way back, for the seek's log line
char const * EventInBetween()
{
    static char text[48];
    std::snprintf( text, sizeof text, "an event in between (type %d)", s_backFromType );
    return text;
}

//! the world built again at game time t (a seek's rebuild)
void RebuildWorld( gGame * game, double target )
{
    s_measure = false;
    bool const replay = target - StartTime() <= kSeekPlayUpTo;
    s_building = !replay;
    game->ReplayRebuild( StartTime() );
    s_building = false;
    if ( replay )
    {
        game->ReplaySetTime( REAL( StartTime() ) );
        Advance( game, float( target ) );
    }
    else
    {
        game->ReplaySetTime( REAL( target ) );
        BuildAt( float( target ) );
    }
    s_atStart = false;
}

char const * s_shortWhy = "";   // why the last seek back took the long way (the seek's log line)

bool ShortBack( gGame * game, float t )
{
    s_shortWhy = s_shortBack <= 0 ? "off" : t >= s_simulated || !s_grid ? "not back" : s_simulated - t > s_shortBack ? "too far"
               : t < s_backFrom ? ( s_backFromType ? EventInBetween() : "not far enough in the past kept" )
               : gReplayWhatIf::DropInOn() ? "a drop in" : s_discarded.size() >= kDiscardMost ? "many cycles left behind" : "";
    if ( *s_shortWhy )
        return false;
    size_t keep = s_history.size();
    while ( keep > 0 && s_history[ keep - 1 ].at > t )
        --keep;
    // each player's states taken back: its track has them as its last applied ones, after its spawn
    std::map< uint16_t, size_t > back;
    for ( size_t k = keep; k < s_history.size(); ++k )
        if ( s_history[k].e.type == Ev_Cycle )
            ++back[ s_history[k].e.cycle.player ];
    for ( auto const & b : back )
    {
        auto const tr = s_tracks.find( b.first );
        if ( tr == s_tracks.end() || tr->second.applied < b.second + 1 )
        {
            s_shortWhy = "a track out of step";
            return false;
        }
        for ( size_t k : tr->second.spawns )
            if ( k + b.second >= tr->second.applied && k < tr->second.applied )
            {
                s_shortWhy = "a spawn in between";
                return false;
            }
    }

    // from here on the world changes
    for ( size_t k = s_history.size(); k > keep; --k )
    {
        Applied & a = s_history[ k - 1 ];
        if ( a.e.type == Ev_Cycle )
            --s_tracks[ a.e.cycle.player ].applied;
        else if ( a.e.type == Ev_Zone )
            ApplyZone( a.before );
        s_redo.push_front( std::move( a ) );
    }
    s_history.erase( s_history.begin() + keep, s_history.end() );

    eCamera * cam = ViewerCamera();
    int rewatch = -1;
    std::vector< uint16_t > again;
    for ( auto & c : s_cycles )
    {
        gCycle * cycle = c.second;
        if ( !cycle || !cycle->Alive() || gReplayWhatIf::Driven( c.first ) )
            continue;
        if ( cycle->LastTime() <= t && !back.count( c.first ) )
            continue;
        Track const & tr = s_tracks[ c.first ];
        if ( tr.applied == 0 || tr.applied > tr.states.size() )
            continue;
        if ( gReplayAccess::WallSince( *cycle, t ) )
            again.push_back( c.first );
        else
        {
            gReplayAccess::Back( *cycle, tr.states[ tr.applied - 1 ] );
            gReplayAccess::StepTo( *cycle, t );
        }
    }
    for ( uint16_t id : again )
    {
        bool const watched = cam && cam->Center() == static_cast< eGameObject * >( s_cycles[ id ] );
        if ( BuildAgain( id, t ) && watched )
            rewatch = id;
    }
    s_shortAgain = again.size();
    for ( auto & z : s_zones )
        if ( z.second && z.second->LastTime() > t )
            gReplayAccess::ZoneBack( *z.second, t );
    Interpolate( t );
    HoldBeforeDeath( t );
    game->ReplaySetTime( REAL( t ) );
    s_simulated = t;
    // the camera on the cycle it watched, built again
    if ( rewatch >= 0 && cam )
    {
        auto const it = s_cycles.find( uint16_t( rewatch ) );
        if ( it != s_cycles.end() && it->second )
            cam->WatchObject( it->second );
    }
    if ( s_check )
        std::fprintf( s_check, "SHORT_BACK %.3f again=%u left=%u\n", t - StartTime(), unsigned( again.size() ), unsigned( s_discarded.size() ) );
    return true;
}
}

namespace
{
//! each living cycle as the check of the short way back compares them: place, distance, way, its wall's ends
struct CycleLook
{
    eCoord pos, dir, beg, end;
    float distance = 0;
    bool wall = false;
};
std::map< uint16_t, CycleLook > LookOfCycles()
{
    std::map< uint16_t, CycleLook > out;
    for ( auto const & c : s_cycles )
    {
        gCycle const * cycle = c.second;
        if ( !cycle || !cycle->Alive() )
            continue;
        CycleLook & l = out[ c.first ];
        l.pos = cycle->Position();
        l.dir = cycle->Direction();
        l.distance = cycle->GetDistance();
        l.wall = gReplayAccess::WallEnds( *cycle, l.beg, l.end );
    }
    return out;
}

void CompareLooks( double t, std::map< uint16_t, CycleLook > const & a, std::map< uint16_t, CycleLook > const & b )
{
    float pos = 0, dist = 0, end = 0, beg = 0;
    int posAt = -1, endAt = -1, begAt = -1, ways = 0, walls = 0, missing = 0;
    for ( auto const & x : b )
    {
        auto const y = a.find( x.first );
        if ( y == a.end() )
        {
            ++missing;
            continue;
        }
        float const p = ( x.second.pos - y->second.pos ).Norm();
        if ( p > pos )
        {
            pos = p;
            posAt = x.first;
        }
        dist = std::max( dist, std::fabs( x.second.distance - y->second.distance ) );
        if ( ( x.second.dir - y->second.dir ).NormSquared() > 1e-4f )
            ++ways;
        if ( x.second.wall != y->second.wall )
            ++walls;
        else if ( x.second.wall )
        {
            float const e = ( x.second.end - y->second.end ).Norm(), g = ( x.second.beg - y->second.beg ).Norm();
            if ( e > end )
            {
                end = e;
                endAt = x.first;
            }
            if ( g > beg )
            {
                beg = g;
                begAt = x.first;
            }
        }
    }
    missing += int( a.size() ) - int( b.size() - missing );
    std::printf( "REPLAY: short back check at %.3f s: %d cycles, place %.3f (%d), distance %.3f, wall end %.3f (%d), wall start %.3f (%d), ways %d, walls %d, missing %d\n",
                 t - StartTime(), int( b.size() ), pos, posAt, dist, end, endAt, beg, begAt, ways, walls, missing );
    std::fflush( stdout );
}
}

bool gReplay::Discarded( gCycle const * cycle )
{
    return !s_discardedSet.empty() && s_discardedSet.count( cycle ) > 0;
}

bool gReplay::PlayFrame( gGame * game )
{
    if ( !s_roundLive || s_leaving )
        return false;

    double const now = tRealSysTimeFloat();
    double dt = s_lastWall < 0 ? 0 : now - s_lastWall;
    s_lastWall = now;
    if ( dt < 0 )
        dt = 0;
    // a stall (a hidden tab, a long load) is no jump
    if ( dt > .25 )
        dt = .25;

    // the arena built again at the record's size (SetupRound); the round starts again
    if ( s_rebuildWanted )
    {
        s_rebuildWanted = false;
        game->ReplayRebuild( StartTime() );
        game->ReplaySetTime( REAL( StartTime() ) );
    }

    // a cut to a round held ready (Swap): the round's setup is made, now its world at the cut's time, as a seek's
    // rebuild makes it (RebuildWorld) but with the one setup
    bool const cut = s_swapPending;
    if ( s_swapPending )
    {
        s_swapPending = false;
        double const to = StartTime() + s_swapAt;
        s_measure = false;
        if ( s_building )
        {
            s_building = false;
            game->ReplaySetTime( REAL( to ) );
            BuildAt( float( to ) );
        }
        else
        {
            game->ReplaySetTime( REAL( StartTime() ) );
            Advance( game, float( to ) );
        }
        s_clock = to;
        s_viewSnap = true;
        LabelsAfresh();
        std::printf( "REPLAY: cut to round %u at %.3f s took %.1f ms\n", s_current.begin.serial, s_swapAt, ( tRealSysTimeFloat() - s_swapStarted ) * 1000 );
        std::fflush( stdout );
    }

    if ( s_atStart )
    {
        s_atStart = false;
        s_measure = s_check != 0 && !cut;
        RestoreCamera();
    }
#ifdef __EMSCRIPTEN__
    if ( s_prefetching && tResourceManager::BrowserPrefetchPoll() )
        s_prefetching = false;
#endif

    // a drop in's countdown, its cycle's own step, its end
    s_game = game;
    gReplayWhatIf::DropInFrame( game, dt );

    if ( s_swapWanted )
    {
        KeepCamera();
        s_swapStarted = tRealSysTimeFloat();
        return true;
    }

    if ( s_nextWanted && s_haveNext )
    {
        ApplyView( REAL( dt ), 0 );
        KeepCamera();
        return true;
    }

    double const clockBefore = s_clock;
    double target = s_clock;
    bool const seeking = s_seekWanted;
    if ( s_seekWanted )
    {
        s_seekWanted = false;
        target = s_seekTo;
        double const started = tRealSysTimeFloat();
        bool rebuilt = false;
        bool const must = false;   // (the review line's rebuild on demand is not in this build)
        bool shortBack = false;
        std::string longWay;   // why a seek back took the long way
        if ( target < s_simulated )
        {
            if ( must )
                longWay = "asked";
            else if ( ShortBack( game, float( target ) ) )
            {
                shortBack = true;
                if ( s_shortBackCheck )
                {
                    std::map< uint16_t, CycleLook > const quick = LookOfCycles();
                    KeepCameraPose();
                    RebuildWorld( game, target );
                    RestoreCamera();
                    CompareLooks( target, quick, LookOfCycles() );
                }
            }
            else
                longWay = s_shortWhy;
        }
        if ( !shortBack && ( must || target < s_simulated || target > s_simulated + 1 ) )
        {
            // back, or far on: the world built again at its time. In a round's first kSeekPlayUpTo seconds it is
            // played again from the start, in steps, drawing nothing: the very world of play (a rebuild from the
            // record left gaps in young trails there). Later, built from the record with no timesteps
            KeepCameraPose();
            // back, built from the record: built a little earlier and played on, so the next seeks back (a timeline
            // dragged back, a Redraw line drawn back) find their short way back (ShortBack)
            double const from = target - std::max( 0., double( s_shortBack ) );
            if ( !must && target < s_simulated && from - StartTime() > kSeekPlayUpTo && from < target )
            {
                RebuildWorld( game, from );
                Advance( game, float( target ) );
            }
            else
                RebuildWorld( game, target );
            RestoreCamera();
            s_viewSnap = true;
            rebuilt = true;
        }
        else if ( !shortBack )
            Advance( game, float( target ) );
        double const took = tRealSysTimeFloat() - started;
        std::printf( "REPLAY: seek to %.3f s took %.1f ms%s\n", target - StartTime(), took * 1000, rebuilt ? ( longWay.empty() ? std::string( " (rebuilt)" ) : " (rebuilt: " + longWay + ")" ).c_str() : shortBack ? ( " (short way back, " + std::to_string( s_shortAgain ) + " built again)" ).c_str() : "" );
        std::fflush( stdout );
        if ( s_check )
            std::fprintf( s_check, "SEEK %.3f %.3f ms rebuilt=%d\n", target - StartTime(), took * 1000, rebuilt ? 1 : 0 );
    }
    else if ( s_playing )
        target = s_clock + dt * s_speed;

    if ( target > EndTime() )
        target = EndTime();
    if ( target < StartTime() )
        target = StartTime();
    if ( target >= s_simulated )
        Advance( game, float( target ) );
    s_clock = target;

    // the round's end: the next one, if it is here
    if ( s_clock >= EndTime() && s_queue.Empty() && s_playing && !gReplayWhatIf::DropInOn() )
    {
        if ( s_haveNext )
        {
            s_nextWanted = true;
            ApplyView( REAL( dt ), 0 );
            KeepCamera();
            return true;
        }
        s_playing = false;
    }

    // standing still (paused, or stopped at the end): the game's time does not move, so the game
    // moves no camera; the free camera and the glances still follow the keys, by the wall clock
    if ( !s_playing && !seeking && dt > 0 && game->Grid() )
    {
        tList< eCamera > const & cameras = game->Grid()->Cameras();
        for ( int i = cameras.Len() - 1; i >= 0; --i )
            cameras( i )->Timestep( REAL( dt ) );
    }

    UpdateArenaNames();

    // a scripted view (the free camera keeps its pose through its own steps); a jump of the clock is no time played
    {
        double const played = s_clock - clockBefore;
        ApplyView( REAL( dt ), seeking || played < 0 || played > 1 ? 0 : REAL( played ) );
    }

    // the followed cycle changed (the turn keys, a death): the follow camera starts again behind the new one
    {
        static int lastFollowed = -1;
        int const followed = Followed();
        if ( followed != lastFollowed && followed >= 0 )
            PlaceFollowCamera( ViewerCamera() );
        lastFollowed = followed;
    }

    // the game's clock shows this time and stands still until the next frame
    se_ResetGameTimer( REAL( s_clock ) );
    if ( se_mainGameTimer )
        se_mainGameTimer->speed = 0;
    return false;
}

bool gReplay::HandleKey( Key key )
{
    // a drop in: the keys are the game's
    if ( !s_on || gReplayWhatIf::DropInOn() )
        return false;
    double const now = ( s_seekWanted ? s_seekTo : s_clock ) - StartTime();
    switch ( key )
    {
    case Key_Toggle:
        if ( s_playing )
            Pause();
        else
            Play();
        return true;
    case Key_Back:
        Seek( now - 5 );
        return true;
    case Key_Forward:
        Seek( now + 5 );
        return true;
    case Key_StepBack:
        Step( -.1 );
        return true;
    case Key_StepForward:
        Step( .1 );
        return true;
    case Key_Slower:
        Speed( s_speed / 2 );
        return true;
    case Key_Faster:
        Speed( s_speed * 2 );
        return true;
    case Key_Start:
        Seek( 0 );
        return true;
    case Key_End:
        Seek( EndTime() - StartTime() );
        return true;
    default:
        return false;
    }
}

// *** the world for a drop in (gReplayWhatIf.h)

gGame * gReplayWorld::Game()
{
    return s_on ? s_game : nullptr;
}

eGrid * gReplayWorld::Grid()
{
    return s_grid;
}

double gReplayWorld::Start()
{
    return StartTime();
}

double gReplayWorld::End()
{
    return EndTime();
}

bool gReplayWorld::SeekPending()
{
    return s_seekWanted || s_nextWanted || s_rebuildWanted || s_swapWanted || s_swapPending;
}

void gReplayWorld::SetPlaying( bool playing )
{
    s_playing = playing;
}

double gReplayWorld::Speed()
{
    return s_speed;
}

void gReplayWorld::SetSpeed( double speed )
{
    s_speed = speed;
}

void gReplayWorld::Keep()
{
    KeepCameraPose();
    s_keptClock = s_clock;
    s_keptAtStart = s_atStart;
    s_keptMeasure = s_measure;
}

void gReplayWorld::Restore( gGame * game )
{
    eCamera::Pose const pose = s_cameraPose;
    bool const havePose = s_havePose;
    // the setup puts the clock at the round's start
    RebuildWorld( game, s_keptClock );
    s_clock = s_keptClock;
    // the camera on its cycle and in its mode (RestoreCamera), then exactly where it stood, in every mode
    s_havePose = false;
    RestoreCamera();
    if ( havePose )
        if ( eCamera * cam = ViewerCamera() )
            cam->SetPose( pose );
    // a round not yet begun begins as it would have; at its start the world is the one played from the start
    if ( s_keptAtStart )
        s_atStart = true;
    if ( s_keptClock <= StartTime() )
        s_measure = s_keptMeasure;
}

void gReplayWorld::DriveCamera( bool on )
{
    if ( on && !s_driving )
    {
        // a player's own view (replayView mode player) comes back afterwards
        s_drivingOwn = s_own;
        OwnOff();
        s_driving = true;
        if ( eCamera * cam = ViewerCamera() )
        {
            // the viewer's own camera settings, as in a game (ReplayOwnSettings keeps the values it is not given),
            // with the viewer's own field of view
            float values[ eCamera::kOwnSettings ] = {};
            bool have[ eCamera::kOwnSettings ] = {};
            values[ 0 ] = cam->OwnSetting( 0 );
            have[ 0 ] = true;
            eCamera::ReplayOwnSettings( values, have );
            cam->StopGlance();
            // on the driven cycle in the viewer's start camera. The camera takes them by itself only when its center
            // changes: not when it centered on this cycle already (a scripted view holds the free camera there)
            if ( ePlayer * const p = ePlayer::PlayerConfig( 0 ) )
            {
                if ( p->netPlayer && p->netPlayer->Object() )
                    cam->WatchObject( p->netPlayer->Object() );
                SetCameraMode( int( p->startCamera ) );
            }
        }
    }
    else if ( !on && s_driving )
    {
        s_driving = false;
        eCamera::ReplayOwnOff();
        s_own = s_drivingOwn;
        s_ownSync = true;
    }
}

void gReplayWorld::StepCycle( gCycle & c, double t )
{
    gReplayAccess::StepTo( c, float( t ) );
}

gCycle * gReplayWorld::CycleOf( int player )
{
    auto const it = s_cycles.find( uint16_t( player ) );
    return it != s_cycles.end() ? (gCycle *)it->second : nullptr;
}

std::vector< CycleState > const * gReplayWorld::StatesOf( int player )
{
    auto const it = s_tracks.find( uint16_t( player ) );
    return it != s_tracks.end() ? &it->second.states : nullptr;
}

double gReplayWorld::Shown()
{
    return s_clock;
}

bool gReplayWorld::Live()
{
    return s_on && s_roundLive && s_grid;
}

void gReplayWorld::Crash( gCycle & c, float t, eCoord const & place )
{
    Death d;
    d.t = t;
    d.x = place.x;
    d.y = place.y;
    d.distance = c.GetDistance();
    gReplayAccess::Die( c, d );
}

// *** private state

void gReplayAccess::Place( gCycle & c, float t, eCoord const & place, float distance, float speed, float rubber, float brakeReservoir )
{
    c.MoveSafely( place, c.lastTime, t );
    c.lastTime = t;
    c.predictPosition_ = place;
    c.distance = distance;
    c.verletSpeed_ = speed;
    c.rubber = rubber;
    c.brakingReservoir = brakeReservoir;
    c.acceleration = 0;
    c.refreshSpaceAhead_ = true;
    if ( c.currentWall )
        c.currentWall->Update( t, place );
    // no timestep comes for this time: the model turns and rolls here
    c.AnimateDisplay( t );
}

void gReplayAccess::Hold( gCycle & c, float t, eCoord const & place, float distance )
{
    if ( c.distance <= distance )
        return;
    Place( c, t, place, distance, 0, c.rubber, c.brakingReservoir );
}

void gReplayAccess::Back( gCycle & c, CycleState const & a )
{
    // its wall's end comes back with it (gNetPlayerWall::real_Update drops what lies past it)
    Place( c, a.t, eCoord( a.x, a.y ), a.distance, a.speed, a.rubber, a.brakeReservoir );
    c.rubberMalus = a.rubberMalus;
    c.turns = a.turns;
    c.pendingTurns.clear();
    if ( c.braking != a.braking )
    {
        c.braking = a.braking;
        c.AccelerationDiscontinuity();
    }
}

bool gReplayAccess::WallSince( gCycle const & c, float t )
{
    gNetPlayerWall const * w = c.currentWall;
    return !w || w->inGrid || w->lastWall_ || w->tBeg > t + 1e-4f;
}

void gReplayAccess::ZoneBack( gZone & z, float t )
{
    // the zone's own step (its turn is by the time passed, here less than none), not the game's with its encounters
    z.gZone::Timestep( t );
}

bool gReplayAccess::WallEnds( gCycle const & c, eCoord & beg, eCoord & end )
{
    gNetPlayerWall const * w = c.currentWall;
    if ( !w )
        return false;
    beg = w->beg;
    end = w->end;
    return true;
}

void gReplayAccess::Discard( gCycle & c )
{
    if ( c.Alive() )
        c.Die( c.lastTime );
    if ( c.currentWall )
    {
        c.currentWall->CopyIntoGrid( 0 );
        c.currentWall = NULL;
    }
}

void gReplayAccess::StepTo( gCycle & c, float t )
{
    if ( t > c.lastTime )
        eGameObject::TimestepThis( t, &c );
}

gReplayAccess::Deviation gReplayAccess::ApplyState( gCycle & c, CycleState const & s )
{
    Deviation d;
    eCoord const place( s.x, s.y );
    d.pos = ( c.pos - place ).Norm();
    d.lastTime = c.lastTime;
    d.speed = c.verletSpeed_;
    bool const turn = s.kind == Cycle_Turn;

    // the wall follows: an end of a wall in the future is cut back when the wall is next updated
    c.MoveSafely( place, c.lastTime, s.t );
    c.lastTime = s.t;
    c.predictPosition_ = place;
    c.distance = s.distance;
    c.rubber = s.rubber;
    c.rubberMalus = s.rubberMalus;
    c.brakingReservoir = s.brakeReservoir;
    c.verletSpeed_ = s.speed;
    c.acceleration = 0;
    c.refreshSpaceAhead_ = true;
    if ( !turn && c.currentWall )
        c.currentWall->Update( s.t, place );

    if ( turn )
    {
        // the turn delay was the room's business
        c.lastTurnTimeLeft_ = c.lastTurnTimeRight_ = -1e6f;
        REAL const turnTime = c.lastTime;
        c.DoTurn( s.turnDir );
        c.verletSpeed_ = s.speed;
        c.rubberMalus = s.rubberMalus;
        c.rubber = s.rubber;
        c.acceleration = 0;
        c.lastTurnTimeLeft_ = c.lastTurnTimeRight_ = turnTime;
    }

    // the driving direction is the one of the record, whatever happened to the turn above
    eCoord const direction( s.dx, s.dy );
    if ( ( c.dirDrive - direction ).NormSquared() > 1e-6f )
    {
        c.SetWindingNumberWrapped( c.Grid()->DirectionWinding( direction ) );
        c.lastDirDrive = c.dirDrive;
        c.dirDrive = direction;
        c.DropWall();
    }
    c.pendingTurns.clear();
    c.turns = s.turns;
    if ( c.braking != s.braking )
    {
        c.braking = s.braking;
        c.AccelerationDiscontinuity();
    }
    if ( turn && c.currentWall )
        d.corner = ( c.currentWall->beg - place ).Norm();
    c.AnimateDisplay( s.t );
    return d;
}

gCycle * gReplayAccess::Spawn( eGrid * grid, ePlayerNetID * player, CycleState const & s )
{
    eCoord const pos( s.x, s.y ), dir( s.dx, s.dy );
    gCycle * cycle = new gCycle( grid, pos, dir, player );
    gRealColor shade;
    if ( ShadeFor( player, shade ) )
    {
        cycle->color_ = cycle->trailColor_ = shade;
        se_MakeColorValid( cycle->color_.r, cycle->color_.g, cycle->color_.b, 1.0f );
        se_MakeColorValid( cycle->trailColor_.r, cycle->trailColor_.g, cycle->trailColor_.b, .5f );
    }
    player->ControlObject( cycle );
    cycle->spawnTime_ = s.spawnTime;
    cycle->lastTime = s.t;
    cycle->lastTimeAnim = s.t;
    cycle->distance = s.distance;
    cycle->verletSpeed_ = s.speed;
    cycle->rubber = s.rubber;
    cycle->rubberMalus = s.rubberMalus;
    cycle->brakingReservoir = s.brakeReservoir;
    cycle->braking = s.braking;
    cycle->turns = s.turns;
    return cycle;
}

void gReplayAccess::FirstWall( gCycle & c )
{
    if ( !c.currentWall && c.Alive() )
        c.DropWall();
}

void gReplayAccess::Die( gCycle & c, Death const & d )
{
    eCoord const place( d.x, d.y );
    c.MoveSafely( place, c.lastTime, d.t );
    c.lastTime = d.t;
    c.pos = place;
    c.distance = d.distance;

    c.Die( d.t );
    tNEW( gExplosion )( c.grid, c.pos, d.t, c.color_, &c );
    if ( c.currentWall )
    {
        if ( c.currentWall->Pos( 1 ) > c.distance || c.currentWall->Time( 1 ) > c.lastTime )
            c.currentWall->Update( c.lastTime, c.pos );
        c.currentWall->CopyIntoGrid( 0 );
        c.currentWall = NULL;
    }
}

void gReplayAccess::ApplyZone( gZone & z, Zone const & in )
{
    z.color_.r = in.r;
    z.color_.g = in.g;
    z.color_.b = in.b;
    z.referenceTime_ = in.referenceTime;
    z.posx_.SetOffset( in.posOffset[0] );
    z.posx_.SetSlope( in.posSlope[0] );
    z.posy_.SetOffset( in.posOffset[1] );
    z.posy_.SetSlope( in.posSlope[1] );
    z.radius_.SetOffset( in.radiusOffset );
    z.radius_.SetSlope( in.radiusSlope );
    z.rotationSpeed_.SetOffset( in.rotationOffset );
    z.rotationSpeed_.SetSlope( in.rotationSlope );
}

gZone * gReplayAccess::CreateZone( eGrid * grid, Zone const & in )
{
    eCoord const pos( in.posOffset[0], in.posOffset[1] );
    gZone * zone = tNEW( gZone )( grid, pos );
    zone->createTime_ = in.createTime;
    zone->lastTime = in.t;
    ApplyZone( *zone, in );
    return zone;
}

#endif // DEDICATED
