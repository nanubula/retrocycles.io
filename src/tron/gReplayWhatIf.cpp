// SPDX-License-Identifier: GPL-2.0-or-later

// A viewer drives a cycle of a replay; see gReplayWhatIf.h.

#include "gReplayWhatIf.h"

#ifndef DEDICATED

#include "gCycle.h"
#include "gBrowser.h"
#include "ePlayer.h"
#include "eTeam.h"
#include "gWall.h"
#include "eGrid.h"
#include "eFloor.h"
#include "eRectangle.h"
#include "eTimer.h"
#include "eLagCompensation.h"
#include "tConfiguration.h"
#include "tSysTime.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <random>
#include <set>
#include <sstream>

using namespace gRecord;

// the player's PING_CHARITY (ms, ePlayer.cpp): a server's lag for one player is at most this (a drop in's judge)
extern int pingCharity;
// the rubber a player has at a speed (gCycleMovement.cpp)
void sg_RubberValues( ePlayerNetID const * player, REAL speed, REAL & max, REAL & effectiveness );

//! reads and writes the private state of driven cycles and their destinations
struct gReplayWhatIfAccess
{
    //! the cycle forgets the turns it had queued and the destinations it drove to
    static void Prepare( gCycle & c );
    static CycleState State( gCycle const & c, uint16_t player, uint8_t kind, int8_t turnDir );
    static eTeam * Team( gCycle const & c ) { return c.team; }
    //! the rubber the cycle has used is at most this
    static void CapRubber( gCycle & c, REAL most ) { if ( c.rubber > most ) c.rubber = most; }
    static void SetTeam( gCycle & c, eTeam * team ) { c.team = team; }

    // *** a drop in's judge (gReplayWhatIf.h)
    //! a command as a client sends it (gDestination's copy of its cycle)
    struct Sent
    {
        eCoord position, direction;
        REAL gameTime = 0, distance = 0, speed = 0;
        bool braking = false;
        unsigned short turns = 0, messageID = 1;
        double made = 0, due = 0;   // the viewer's clock when it was made, the server's when it gets there
    };
    static Sent Copy( gCycle const & c );
    //! the judge as the cycle is now: its place, speed, rubber, brake, turns; the viewer's player, the cycle's team
    static void MakeJudge( gCycle & judge, gCycle const & c, ePlayerNetID * player );
    //! the command reaches the server's cycle (as new_destination_handler: AddDestination)
    static void Receive( gCycle & judge, Sent const & s );
    static REAL RubberSpeedFactor( gCycle const & c ) { return c.rubberSpeedFactor; }
    //! the destination the cycle aims for: its game time; false: none
    static bool Pending( gCycle const & c, REAL & gameTime );
    //! the wall attached to the cycle now (the judge's start: JudgeStart)
    static gNetPlayerWall * CurrentWall( gCycle const & c ) { return c.currentWall; }
};

namespace
{
// the record's players whose cycles are driven, and the driven cycles (a drop in's cycle and its judge)
std::set< int > s_drivenIds;
std::map< gCycle const *, gReplayWhatIf::Result * > s_driven;

// The viewer's ping (s) in a drop in, for the driven cycle's rubber (CYCLE_PING_RUBBER): at least 0, this value for the
// whole run (at most 1 s); below 0, the taken cycle's recorded player's ping (a new cycle: the viewer's own). Never saved
REAL s_dropPing = -1;
tSettingItem< REAL > s_dropPingConf( "REPLAY_DROPIN_PING", s_dropPing );
// The rubber a taken cycle has used when a drop in starts: at least 0, at most this much (0: a fresh tank); below 0: what
// the record says, as the recorded player had it. Never saved
REAL s_dropRubber = -1;
tSettingItem< REAL > s_dropRubberConf( "REPLAY_DROPIN_RUBBER", s_dropRubber );
// A drop in's judge (gReplayWhatIf.h): 1: a server's rules decide the driven cycle's death, for the viewer's ping
// (REPLAY_DROPIN_PING); 0: the driven cycle decides for itself, as in a game of one's own.
// Taken when a drop in starts. Never saved
int s_judgeSetting = 0;
tSettingItem< int > s_judgeSettingConf( "REPLAY_DROPIN_JUDGE", s_judgeSetting );
// the judge's lag credit (one client's, as a server keeps it)
eLagPool s_judgeCredit;
// The judge's server steps its cycles this many times a second (the rooms' DEDICATED_FPS). Never saved
REAL s_judgeFps = 40;
tSettingItem< REAL > s_judgeFpsConf( "REPLAY_DROPIN_JUDGE_FPS", s_judgeFps );
// Where in a server step the drop in starts (0 to 1 of a step); below 0: a new random place each drop in, as on a
// real server. Never saved
REAL s_judgePhase = -1;
tSettingItem< REAL > s_judgePhaseConf( "REPLAY_DROPIN_JUDGE_PHASE", s_judgePhase );
// How far the viewer's game clock runs ahead of the judge's server's (s): a client's clock, synced to its server's,
// runs ahead by about the time the server takes to answer (5 to 8 ms measured on a real room; 0 by default: with it
// the judge is further from the real room's numbers). Never saved
REAL s_judgeClock = 0;
tSettingItem< REAL > s_judgeClockConf( "REPLAY_DROPIN_CLOCK", s_judgeClock );
// How far the judge's server steps a cycle ahead to reach its next turn (s; the rooms' MAX_SIMULATE_AHEAD). Never saved
REAL s_judgeAhead = .1f;
tSettingItem< REAL > s_judgeAheadConf( "REPLAY_DROPIN_JUDGE_AHEAD", s_judgeAhead );
// The lag credit the judge's server gives at a wall (s): the spread of the lags it has seen (eLagPool::Reset). 0: a
// quiet server (no late turns seen yet); up to LAG_CREDIT_SINGLE (0.1): a busy room with jittery players. Never saved
REAL s_judgeCreditStart = 0;
tSettingItem< REAL > s_judgeCreditStartConf( "REPLAY_DROPIN_CREDIT", s_judgeCreditStart );
// A model, not the server's code ("the stamp model"): the time on a turn the viewer makes after its own rubber ran out.
// A client stamps such a turn with the end of its frame in which the rubber ran out
// (gDestination::CopyFrom). On a real room the stamp came 0 to 18 ms (mostly 0.1 to 3 ms) after the server's own
// run-out, by the client's frame and by the two sides' different steps; a server that holds the cycle at the wall
// takes the turn only if the stamp is at most about 1.2 ms after its held time. Here the judge runs the viewer's own
// motion, so the difference is the viewer's frame alone: 0 to 17 ms in a browser. 1: the stamp is the viewer's own
// run-out (taken between its frames) plus one of the measured differences (kStampOffsets), drawn once a drop in; 0: the
// stamp as the viewer's frame makes it. Never saved
int s_judgeStamp = 1;
tSettingItem< int > s_judgeStampConf( "REPLAY_DROPIN_JUDGE_STAMP", s_judgeStamp );

// *** the limits of the page's call (API.md "Drop in")
size_t const kMaxValues = 64;       // a request's values: its members, and theirs
size_t const kMaxRequest = 4096;    // characters (aa_api.js refuses a longer text before it gets here)
double const kMaxCountdown = 10;
double const kLinger = 1.5;         // s the world shows a drop in's crash before it is built again
double const kSample = .1;          // a drop in's sample rows (s)

void Emit( char const * type, std::string const & json )
{
#ifdef AA_PAGE_HOST
    gBrowserHostEmit( type, json );
#else
    (void)type;
    (void)json;
#endif
}

// *** a request's JSON: objects, lists, numbers, strings, true, false, null; no deeper than the requests are
struct Json
{
    enum Type { Null, Bool, Number, String, List, Object };
    Type type = Null;
    double number = 0;
    bool truth = false;
    std::string text;
    std::vector< Json > list;
    std::vector< std::pair< std::string, Json > > members;

    Json const * Get( char const * key ) const
    {
        if ( type != Object )
            return nullptr;
        for ( auto const & m : members )
            if ( m.first == key )
                return &m.second;
        return nullptr;
    }
    //! a finite number
    bool Finite( double & out ) const
    {
        if ( type != Number || !std::isfinite( number ) )
            return false;
        out = number;
        return true;
    }
};

struct JsonReader
{
    char const * p, * end;
    size_t values = 0;

    void Space()
    {
        while ( p < end && ( *p == ' ' || *p == '\t' || *p == '\n' || *p == '\r' ) )
            ++p;
    }
    bool Word( char const * word )
    {
        size_t const n = std::strlen( word );
        if ( size_t( end - p ) < n || std::strncmp( p, word, n ) != 0 )
            return false;
        p += n;
        return true;
    }
    bool Text( std::string & out )
    {
        if ( p >= end || *p != '"' )
            return false;
        ++p;
        out.clear();
        while ( p < end && *p != '"' )
        {
            if ( *p == '\\' )
            {
                // the requests hold no text that needs an escape: the next character as it is
                if ( ++p >= end )
                    return false;
            }
            if ( out.size() < 64 )
                out += *p;
            ++p;
        }
        if ( p >= end )
            return false;
        ++p;
        return true;
    }
    bool Value( Json & out, int depth )
    {
        // a request is small: no more values than its limits allow
        if ( depth > 6 || ++values > kMaxValues )
            return false;
        Space();
        if ( p >= end )
            return false;
        if ( *p == '{' )
        {
            ++p;
            out.type = Json::Object;
            Space();
            if ( p < end && *p == '}' )
            {
                ++p;
                return true;
            }
            for ( ;; )
            {
                Space();
                std::string key;
                if ( !Text( key ) )
                    return false;
                Space();
                if ( p >= end || *p != ':' )
                    return false;
                ++p;
                out.members.emplace_back( key, Json() );
                if ( !Value( out.members.back().second, depth + 1 ) )
                    return false;
                Space();
                if ( p < end && *p == ',' )
                {
                    ++p;
                    continue;
                }
                if ( p < end && *p == '}' )
                {
                    ++p;
                    return true;
                }
                return false;
            }
        }
        if ( *p == '[' )
        {
            ++p;
            out.type = Json::List;
            Space();
            if ( p < end && *p == ']' )
            {
                ++p;
                return true;
            }
            for ( ;; )
            {
                out.list.emplace_back();
                if ( !Value( out.list.back(), depth + 1 ) )
                    return false;
                Space();
                if ( p < end && *p == ',' )
                {
                    ++p;
                    continue;
                }
                if ( p < end && *p == ']' )
                {
                    ++p;
                    return true;
                }
                return false;
            }
        }
        if ( *p == '"' )
        {
            out.type = Json::String;
            return Text( out.text );
        }
        if ( Word( "true" ) )
        {
            out.type = Json::Bool;
            out.truth = true;
            return true;
        }
        if ( Word( "false" ) )
        {
            out.type = Json::Bool;
            return true;
        }
        if ( Word( "null" ) )
            return true;
        // a number: its characters, then strtod on a copy (the request need not end in a 0)
        char buffer[48];
        size_t n = 0;
        while ( p < end && n + 1 < sizeof buffer && ( ( *p >= '0' && *p <= '9' ) || *p == '-' || *p == '+' || *p == '.' || *p == 'e' || *p == 'E' ) )
            buffer[ n++ ] = *p++;
        buffer[ n ] = 0;
        char * rest = nullptr;
        double const v = n ? std::strtod( buffer, &rest ) : 0;
        if ( !n || !rest || *rest )
            return false;
        out.type = Json::Number;
        out.number = v;
        return true;
    }
};

bool ReadJson( std::string const & text, Json & out )
{
    if ( text.size() > kMaxRequest )
        return false;
    JsonReader r{ text.data(), text.data() + text.size() };
    if ( !r.Value( out, 0 ) )
        return false;
    r.Space();
    return r.p == r.end;
}

std::string Num( double v, int digits = 3 )
{
    char b[40];
    std::snprintf( b, sizeof b, "%.*f", digits, std::isfinite( v ) ? v : 0. );
    return b;
}

//! a row as the page takes it: the time from the round's start, the distance from the line's start
std::string RowJson( CycleState const & s, char const * kind, double start, float startDistance )
{
    REAL const len = std::sqrt( s.dx * s.dx + s.dy * s.dy );
    REAL const dx = len > 1e-4f ? s.dx / len : 0, dy = len > 1e-4f ? s.dy / len : 0;
    std::string json = "{\"t\":" + Num( s.t - start, 4 ) + ",\"x\":" + Num( s.x ) + ",\"y\":" + Num( s.y ) + ",\"dx\":" + Num( dx, 4 ) + ",\"dy\":" + Num( dy, 4 );
    json += ",\"speed\":" + Num( s.speed ) + ",\"rubber\":" + Num( s.rubber ) + ",\"brake\":" + ( s.braking ? "true" : "false" );
    json += ",\"d\":" + Num( s.distance - startDistance ) + ",\"kind\":\"" + kind + "\"";
    if ( s.kind == Cycle_Turn )
        json += std::string( ",\"turn\":\"" ) + ( s.turnDir < 0 ? "left" : "right" ) + "\"";
    return json + "}";
}

//! a result's rows, its crash and its end
std::string ResultJson( gReplayWhatIf::Result const & r, double start )
{
    std::string json = "\"rows\":[";
    for ( size_t i = 0; i < r.states.size(); ++i )
    {
        CycleState const & s = r.states[i];
        bool const last = i + 1 == r.states.size();
        char const * const kind = i == 0 ? "start" : last && r.crashed ? "crash" : s.kind == Cycle_Turn ? "turn" : s.kind == Cycle_Brake ? "brake" : last ? "end" : "sample";
        if ( i )
            json += ",";
        json += RowJson( s, kind, start, r.startDistance );
    }
    json += "],\"crash\":";
    if ( r.crashed )
        json += "{\"t\":" + Num( r.crashT - start, 4 ) + ",\"x\":" + Num( r.crashX ) + ",\"y\":" + Num( r.crashY ) + "}";
    else
        json += "null";
    json += ",\"end\":" + Num( r.endT - start, 4 );
    return json;
}

// *** a drop in
struct DropIn
{
    enum Phase { Count, Drive, Dead };
    bool on = false;
    Phase phase = Count;
    int player = -1;            // the record's player whose cycle was taken
    double from = 0;            // the game time it started at
    double count = 0;           // s of the countdown left
    double dead = 0;            // s since the crash
    bool concluded = false;     // the result is made and the page has it
    bool lingering = false;     // ... and the world still shows the crash (kLinger)
    std::string reason;         // the result's reason
    bool braking = false;
    tJUST_CONTROLLED_PTR< gCycle > cycle;
    gReplayWhatIf::Result result;
    std::string json;           // the result
    double speedBefore = 1;
    REAL pingBefore = 0;
    // solid walls (the request's "walls": "solid", SolidStep): the record's other players, where each one's cycle was
    // at the last frame, and the players whose cycles died on the driven cycle's wall, in order
    bool solid = false;
    std::vector< int > others;
    std::map< int, std::pair< gCycle const *, eCoord > > last;
    std::vector< int > felled;
    // the judge (REPLAY_DROPIN_JUDGE, gReplayWhatIf.h): the server's cycle of the viewer's player, made when the drive
    // starts; its rows (its wall, for SolidStep); the viewer's ping and the judge's Lag()
    bool judged = false;
    tJUST_CONTROLLED_PTR< gCycle > judge;
    gReplayWhatIf::Result judgeResult;
    bool judgeBraking = false;
    bool judgeStepping = false;     // the judge's own step runs (Held)
    REAL ping = 0, lag = 0;
    double judgeNow = 0;            // the server's clock at the judge's last step
    double serverFrame = 0;         // the server's last step
    std::vector< gReplayWhatIfAccess::Sent > sent;     // the commands on their way, in order
    unsigned short nextId = 2;
    // the judge's decision: alive, hold (its rubber used up, the death held off) or death (the server's clock, the
    // judge's own time and place), and when the viewer sees it (the server's clock + half the ping)
    char const * decision = "alive";
    bool judgeDead = false;
    double deathNow = 0, deathT = 0, deathSeen = 0;
    eCoord deathAt;
    bool delivering = false;        // the driven cycle dies by the judge's word now (Crashed)
    // the driven cycle's own rubber run-out (the viewer's clock; below 0: its rubber is not used up), taken between
    // its last frame before the run-out and the one it ran out in (OwnRunOut); the stamp model's difference (s)
    double ownRunOut = -1, ownPrevT = -1, ownPrevRubber = 0, ownRate = 0;
    double stampOffset = 0;
    // the driven cycle's past as the judge has it (WallFor): its wall laid before the judge's start (judgeFrom) is the
    // judge's own past wall; the part of it that was attached at the start ends where the judge starts, so the judge
    // does not meet it before its first turn (as a cycle never meets its own last wall)
    double judgeFrom = 0;
    tJUST_CONTROLLED_PTR< gNetPlayerWall > judgeLastWall;
    unsigned short judgeTurns = 0;
};
DropIn s_drop;
// the reason of a drop in that was left; its dropInLeft event is still to send (DropInFrame, Leave)
std::string s_left;

ePlayerNetID * ViewerPlayer()
{
    ePlayer * p = ePlayer::PlayerConfig( 0 );
    return p ? static_cast< ePlayerNetID * >( p->netPlayer ) : nullptr;
}
}

// *** private state

void gReplayWhatIfAccess::Prepare( gCycle & c )
{
    c.pendingTurns.clear();
    while ( c.destinationList )
        delete c.destinationList;
    c.currentDestination = nullptr;
    c.lastDestination = nullptr;
}

CycleState gReplayWhatIfAccess::State( gCycle const & c, uint16_t player, uint8_t kind, int8_t turnDir )
{
    CycleState s;
    s.player = player;
    s.kind = kind;
    s.turnDir = turnDir;
    s.braking = c.braking ? 1 : 0;
    s.turns = c.turns;
    s.t = c.LastTime();
    s.x = c.Position().x;
    s.y = c.Position().y;
    s.dx = c.Direction().x;
    s.dy = c.Direction().y;
    s.distance = c.distance;
    s.speed = c.verletSpeed_;
    s.rubber = c.rubber;
    s.rubberMalus = c.rubberMalus;
    s.brakeReservoir = c.brakingReservoir;
    return s;
}

gReplayWhatIfAccess::Sent gReplayWhatIfAccess::Copy( gCycle const & c )
{
    // what a client's AddDestination sends (gDestination::CopyFrom: a used up rubber backdates the time)
    gDestination const d( c );
    Sent s;
    s.position = d.position;
    s.direction = d.direction;
    s.gameTime = d.gameTime;
    s.distance = d.distance;
    s.speed = d.speed;
    s.braking = d.braking;
    s.turns = d.turns;
    s.made = c.LastTime();
    return s;
}

void gReplayWhatIfAccess::MakeJudge( gCycle & j, gCycle const & c, ePlayerNetID * player )
{
    j.player = player;
    j.team = c.team;
    j.spawnTime_ = c.spawnTime_;
    j.lastTime = c.lastTime;
    j.lastTimeAnim = c.lastTimeAnim;
    j.pos = c.pos;
    j.dir = c.dir;
    j.dirDrive = c.dirDrive;
    j.lastDirDrive = c.lastDirDrive;
    j.windingNumber_ = c.windingNumber_;
    j.windingNumberWrapped_ = c.windingNumberWrapped_;
    j.verletSpeed_ = c.verletSpeed_;
    j.acceleration = c.acceleration;
    j.lastTimestep_ = c.lastTimestep_;
    j.distance = c.distance;
    j.rubber = c.rubber;
    j.rubberMalus = c.rubberMalus;
    j.rubberSpeedFactor = c.rubberSpeedFactor;
    j.rubberDepleteTime_ = c.rubberDepleteTime_;
    j.brakingReservoir = c.brakingReservoir;
    j.braking = c.braking;
    j.turns = c.turns;
    j.lastTurnPos_ = c.lastTurnPos_;
    j.lastTurnTimeLeft_ = c.lastTurnTimeLeft_;
    j.lastTurnTimeRight_ = c.lastTurnTimeRight_;
    j.lastTimeAlive_ = c.lastTimeAlive_;
    j.pendingTurns.clear();
    j.FindCurrentFace();
    if ( !j.currentWall )
        j.DropWall();
}

void gReplayWhatIfAccess::Receive( gCycle & j, Sent const & s )
{
    gDestination * d = tNEW( gDestination )( j );
    d->position = s.position;
    d->direction = s.direction;
    d->gameTime = s.gameTime;
    d->distance = s.distance;
    d->speed = s.speed;
    d->braking = s.braking;
    d->chatting = false;
    d->turns = s.turns;
    d->messageID = s.messageID;
    j.AddDestination( d );
}

bool gReplayWhatIfAccess::Pending( gCycle const & c, REAL & gameTime )
{
    if ( !c.currentDestination )
        return false;
    gameTime = c.currentDestination->gameTime;
    return true;
}

// *** the driven cycle

bool gReplayWhatIf::Driven( int player )
{
    return s_drivenIds.count( player ) > 0;
}

bool gReplayWhatIf::Driven( gCycle const & cycle )
{
    return s_driven.count( &cycle ) > 0;
}

namespace
{
void JudgeDied( gCycle & judge, eCoord const & place );
}

void gReplayWhatIf::Crashed( gCycle & cycle, eCoord const & place )
{
    // a drop in's judge: the server decides (the viewer hears of it half a ping later); the driven cycle dies by the
    // judge's word only, as a client's own cycle (KillAt and Kill on a client do nothing)
    if ( s_drop.on && s_drop.judged )
    {
        if ( s_drop.judge && &cycle == static_cast< gCycle * >( s_drop.judge ) )
        {
            JudgeDied( cycle, place );
            return;
        }
        if ( &cycle == static_cast< gCycle * >( s_drop.cycle ) && !s_drop.delivering )
            return;
    }
    auto const it = s_driven.find( &cycle );
    if ( it == s_driven.end() || !cycle.Alive() )
        return;
    Result & r = *it->second;
    r.crashed = true;
    r.crashT = cycle.LastTime();
    r.crashX = place.x;
    r.crashY = place.y;
    r.endT = r.crashT;
    gReplayWorld::Crash( cycle, cycle.LastTime(), place );
    CycleState s = gReplayWhatIfAccess::State( cycle, uint16_t( r.player < 0 ? 0 : r.player ), Cycle_Sample, 0 );
    s.x = place.x;
    s.y = place.y;
    r.states.push_back( s );
    if ( s_drop.on && static_cast< gCycle const * >( static_cast< gCycle * >( s_drop.cycle ) ) == &cycle && s_drop.phase == DropIn::Drive )
    {
        s_drop.phase = DropIn::Dead;
        s_drop.dead = 0;
    }
}

void gReplayWhatIf::Turned( gCycle & cycle, int dir )
{
    auto const it = s_driven.find( &cycle );
    if ( it == s_driven.end() || !cycle.Alive() )
        return;
    Result & r = *it->second;
    // at the corner, with the speed the turn left
    r.states.push_back( gReplayWhatIfAccess::State( cycle, uint16_t( r.player < 0 ? 0 : r.player ), Cycle_Turn, int8_t( dir < 0 ? -1 : 1 ) ) );
}

namespace
{
//! the rows of a driven cycle after a step (its turns' rows come from Turned): a brake change, a sample when one is due
void Rows( gCycle & c, gReplayWhatIf::Result & r, bool & braking, double sample, bool forced )
{
    if ( !c.Alive() )
        return;
    uint16_t const player = uint16_t( r.player < 0 ? 0 : r.player );
    if ( ( c.GetBraking() != 0 ) != braking )
    {
        braking = c.GetBraking() != 0;
        r.states.push_back( gReplayWhatIfAccess::State( c, player, Cycle_Brake, 0 ) );
        if ( !forced )
            return;
    }
    if ( forced || r.states.empty() || c.LastTime() - r.states.back().t >= sample - 1e-6 )
        r.states.push_back( gReplayWhatIfAccess::State( c, player, Cycle_Sample, 0 ) );
}
}

// *** drop in

namespace
{
//! a setting's value now, as a number
bool SettingNumber( char const * name, double & out )
{
    tConfItemBase::tConfItemMap const & map = tConfItemBase::GetConfItemMap();
    auto const found = map.find( tString( name ) );
    if ( found == map.end() || !found->second )
        return false;
    tConfItemBase * const item = found->second;
    std::ostringstream s;
    item->WriteVal( s );
    char * rest = nullptr;
    std::string const text = s.str();
    out = std::strtod( text.c_str(), &rest );
    return rest != text.c_str() && std::isfinite( out );
}

//! the dropInLeft event of the drop in that was left, when the replay can take the next one
void SendLeft()
{
    if ( s_left.empty() )
        return;
    std::string const reason = s_left;
    s_left.clear();
    Emit( "dropInLeft", "{\"reason\":\"" + reason + "\"}" );
}

// *** the judge (gReplayWhatIf.h)

//! the packet loss tolerance a server's cycle has now with no turn on its way (gCycleMovement::TimestepCore, without
//! the ping variance term)
REAL JudgeTolerance()
{
    double loss = 0;
    SettingNumber( "CYCLE_PACKETLOSS_TOLERANCE", loss );
    return REAL( s_drop.lag * loss ) + s_judgeCredit.Credit();
}

//! the judge now as JSON (replayState's dropIn.judge, the result's judge); times from the round's start
std::string JudgeJson()
{
    DropIn const & d = s_drop;
    if ( !d.judge )
        return "null";
    double const start = gReplayWorld::Start();
    gCycle const & j = *d.judge;
    REAL most = 0, effect = 0;
    sg_RubberValues( j.Player(), j.Speed(), most, effect );
    REAL pend = 0;
    bool const pending = gReplayWhatIfAccess::Pending( j, pend );
    std::string json = "{\"t\":" + Num( j.LastTime() - start, 4 ) + ",\"now\":" + Num( d.judgeNow - start, 4 );
    json += ",\"x\":" + Num( j.Position().x, 3 ) + ",\"y\":" + Num( j.Position().y, 3 ) + ",\"distance\":" + Num( j.GetDistance(), 3 );
    json += ",\"speed\":" + Num( j.Speed(), 3 ) + ",\"rubber\":" + Num( j.GetRubber(), 4 ) + ",\"rubberMax\":" + Num( most, 4 );
    json += ",\"effectiveness\":" + Num( effect, 4 ) + ",\"rubberSpeedFactor\":" + Num( gReplayWhatIfAccess::RubberSpeedFactor( j ), 4 );
    json += ",\"ping\":" + Num( d.ping, 4 ) + ",\"lag\":" + Num( d.lag, 4 ) + ",\"credit\":" + Num( s_judgeCredit.Credit(), 4 );
    json += ",\"tolerance\":" + Num( JudgeTolerance(), 4 ) + ",\"pending\":" + ( pending ? Num( pend - start, 4 ) : std::string( "null" ) );
    json += ",\"onTheWay\":" + std::to_string( d.sent.size() ) + ",\"decision\":\"" + d.decision + "\"";
    // the driven cycle's own run-out (null: its rubber is not used up) and the stamp model's difference (s)
    json += ",\"ownRunOut\":" + ( d.ownRunOut >= 0 ? Num( d.ownRunOut - start, 4 ) : std::string( "null" ) );
    json += ",\"stampOffset\":" + ( s_judgeStamp ? Num( d.stampOffset, 5 ) : std::string( "null" ) ) + ",\"death\":";
    if ( d.judgeDead )
        json += "{\"now\":" + Num( d.deathNow - start, 4 ) + ",\"t\":" + Num( d.deathT - start, 4 ) + ",\"x\":" + Num( d.deathAt.x, 3 ) +
            ",\"y\":" + Num( d.deathAt.y, 3 ) + ",\"seen\":" + Num( d.deathSeen - start, 4 ) + "}";
    else
        json += "null";
    return json + "}";
}

//! a number from 0 to 1, a new one each time
double Random01()
{
    static std::mt19937 rng{ unsigned( tRealSysTimeFloat() * 1e6 ) };
    return std::uniform_real_distribution< double >( 0, 1 )( rng );
}

//! the stamp model (REPLAY_DROPIN_JUDGE_STAMP): stamp minus the server's held time (ms) of the 83 late turns that
//! reached a real room's server while it held the cycle at the wall; the 32 at most 1.01 ms were taken, the others not
double const kStampOffsets[] = {
    -0.1, 0.06, 0.14, 0.18, 0.21, 0.26, 0.27, 0.3, 0.3, 0.35, 0.36, 0.42, 0.42, 0.45, 0.51, 0.55, 0.58, 0.61, 0.63, 0.64,
    0.66, 0.66, 0.67, 0.72, 0.72, 0.76, 0.79, 0.81, 0.85, 0.88, 0.94, 0.96, 1.01, 1.16, 1.17, 1.2, 1.25, 1.26, 1.27,
    1.29, 1.38, 1.39, 1.4, 1.49, 1.49, 1.51, 1.52, 1.54, 1.55, 1.57, 1.6, 1.61, 1.61, 1.66, 1.7, 1.77, 1.77, 1.8, 1.86,
    1.88, 1.88, 1.92, 2.21, 2.26, 2.34, 2.35, 2.48, 2.48, 2.85, 2.85, 3.06, 3.58, 3.7, 3.73, 4.17, 5.07, 5.23, 5.6,
    7.73, 9.29, 10.56, 11.72, 17.88 };

//! the driven cycle's own run-out, taken back into its frame: from its rubber at the last frame before (and how fast
//! it rose then) to its most; at most the time it says (the end of that frame)
double OwnRunOutNow( DropIn const & d, gCycle const & c )
{
    double const stamp = c.RubberDepleteTime();
    REAL most = 0, effect = 0;
    sg_RubberValues( c.Player(), c.Speed(), most, effect );
    if ( d.ownPrevT < 0 || d.ownRate <= 0 || d.ownPrevT > stamp )
        return stamp;
    return std::max( d.ownPrevT, std::min( stamp, d.ownPrevT + ( most - d.ownPrevRubber ) / d.ownRate ) );
}

//! once a frame of the drive: the driven cycle's rubber, for its own run-out (OwnRunOutNow)
void TrackOwnRunOut( DropIn & d )
{
    if ( !d.cycle )
        return;
    gCycle const & c = *d.cycle;
    if ( c.RubberDepleteTime() > 0 )
    {
        if ( d.ownRunOut < 0 )
            d.ownRunOut = OwnRunOutNow( d, c );
        return;
    }
    // (the driven cycle stands at the wall for the verdict and stops using rubber, so a little comes back and its
    // depletion time goes to 0; a real client still drives into the wall and stays used up: keep the run-out while the
    // rubber is near its most)
    if ( d.ownRunOut >= 0 )
    {
        REAL most = 0, effect = 0;
        sg_RubberValues( c.Player(), c.Speed(), most, effect );
        if ( c.GetRubber() > most * .97f )
            return;
    }
    d.ownRunOut = -1;
    double const t = c.LastTime();
    if ( t > d.ownPrevT + 1e-6 )
    {
        if ( d.ownPrevT >= 0 )
            d.ownRate = ( c.GetRubber() - d.ownPrevRubber ) / ( t - d.ownPrevT );
        d.ownPrevT = t;
        d.ownPrevRubber = c.GetRubber();
    }
}

//! the drive starts: the judge is made as the driven cycle is now; its server's steps start at a phase
void JudgeStart()
{
    DropIn & d = s_drop;
    gCycle & c = *d.cycle;
    gCycle * const j = new gCycle( c.Grid(), c.Position(), c.Direction(), nullptr );
    d.judge = j;
    d.judgeFrom = c.LastTime();
    d.judgeLastWall = gReplayWhatIfAccess::CurrentWall( c );
    gReplayWhatIfAccess::MakeJudge( *j, c, ViewerPlayer() );
    d.judgeTurns = j->GetTurns();
    s_driven[ j ] = &d.judgeResult;
    d.judgeResult = gReplayWhatIf::Result();
    d.judgeResult.player = d.player;
    d.judgeResult.startDistance = j->GetDistance();
    d.judgeResult.endT = j->LastTime();
    d.judgeResult.states.push_back( gReplayWhatIfAccess::State( *j, uint16_t( d.player < 0 ? 0 : d.player ), Cycle_Sample, 0 ) );
    d.judgeBraking = j->GetBraking() != 0;
    d.judgeNow = c.LastTime() - s_judgeClock;
    double const step = 1. / std::max( REAL( 1 ), s_judgeFps );
    double const phase = s_judgePhase >= 0 ? std::min( double( s_judgePhase ), 1. ) : Random01();
    d.serverFrame = d.judgeNow - phase * step;
    s_judgeCredit.Reset( d.judgeNow, s_judgeCreditStart );
    int const offsets = int( sizeof kStampOffsets / sizeof kStampOffsets[0] );
    d.stampOffset = kStampOffsets[ std::min( offsets - 1, int( Random01() * offsets ) ) ] * .001;
    d.decision = "alive";
}

//! the judge to the server's clock `now`: each command when it gets there (the server's handler, with its lag slide),
//! between them the server's steps, each to its clock less the judge's lag
void JudgeStep( double now )
{
    DropIn & d = s_drop;
    if ( !d.judge )
        return;
    gCycle & j = *d.judge;
    struct Stepping
    {
        Stepping() { s_drop.judgeStepping = true; }
        ~Stepping() { s_drop.judgeStepping = false; }
    } stepping;
    double const step = 1. / std::max( REAL( 1 ), s_judgeFps );
    auto const stepTo = [&]( double t )
    {
        d.judgeNow = std::max( d.judgeNow, t );
        double const target = d.judgeNow - d.lag - eLag::Threshold();
        if ( j.Alive() && target > j.LastTime() + 1e-7 )
            gReplayWorld::StepCycle( j, target );
        if ( !j.Alive() )
            return;
        Rows( j, d.judgeResult, d.judgeBraking, kSample, false );
        REAL most = 0, effect = 0;
        sg_RubberValues( j.Player(), j.Speed(), most, effect );
        d.decision = j.GetRubber() >= most - 1e-4f ? "hold" : "alive";
    };
    size_t next = 0;
    while ( !d.judgeDead )
    {
        double const frame = d.serverFrame + step;
        if ( next < d.sent.size() && d.sent[ next ].due <= std::min( frame, now ) + 1e-9 )
        {
            // as a server's loop: the message is taken first (its lag slide), then the cycle that asked for it is
            // stepped at once (an urgent step)
            gReplayWhatIfAccess::Sent const s = d.sent[ next++ ];
            d.judgeNow = std::max( d.judgeNow, s.due );
            if ( j.Alive() )
                gReplayWhatIfAccess::Receive( j, s );
            stepTo( s.due );
            continue;
        }
        if ( frame > now + 1e-9 )
            break;
        d.serverFrame = frame;
        stepTo( frame );
    }
    d.sent.erase( d.sent.begin(), d.sent.begin() + std::min( next, d.sent.size() ) );
}

//! the judge's death reaches the viewer (half a ping after the server decided): the driven cycle dies at the judge's
//! place, as a client shows the server's death
void JudgeDeliver( double now )
{
    DropIn & d = s_drop;
    if ( !d.judgeDead || d.phase != DropIn::Drive || !d.cycle || !d.cycle->Alive() || now < d.deathSeen - 1e-9 )
        return;
    d.delivering = true;
    gReplayWhatIf::Crashed( *d.cycle, d.deathAt );
    d.delivering = false;
}

void JudgeDied( gCycle & judge, eCoord const & place )
{
    DropIn & d = s_drop;
    if ( d.judgeDead || !judge.Alive() )
        return;
    d.judgeDead = true;
    d.decision = "death";
    d.deathNow = d.judgeNow;
    d.deathT = judge.LastTime();
    d.deathAt = place;
    d.deathSeen = d.judgeNow + d.ping * .5 + s_judgeClock;
    gReplayWhatIf::Result & r = d.judgeResult;
    r.crashed = true;
    r.crashT = judge.LastTime();
    r.crashX = place.x;
    r.crashY = place.y;
    r.endT = r.crashT;
    CycleState s = gReplayWhatIfAccess::State( judge, uint16_t( d.player < 0 ? 0 : d.player ), Cycle_Sample, 0 );
    s.x = place.x;
    s.y = place.y;
    r.states.push_back( s );
    // (no explosion: nobody sees the judge)
    judge.Die( judge.LastTime() );
}

//! the run's result is made and goes to the page, once; lingering: the drop in is not left yet (the world shows the
//! crash)
void Conclude( char const * reason, bool lingering = false )
{
    DropIn & d = s_drop;
    if ( d.concluded )
        return;
    d.concluded = true;
    d.lingering = lingering;
    d.reason = reason;
    gReplayWhatIf::Result & r = d.result;
    if ( d.cycle && d.cycle->Alive() )
    {
        Rows( *d.cycle, r, d.braking, kSample, true );
        r.endT = d.cycle->LastTime();
    }
    else if ( !r.crashed && !r.states.empty() )
        r.endT = r.states.back().t;
    double const start = gReplayWorld::Start();
    d.json = "{\"player\":" + ( d.player >= 0 ? std::to_string( d.player ) : std::string( "null" ) );
    d.json += ",\"mode\":\"running\",\"from\":" + Num( d.from - start, 4 );
    d.json += "," + ResultJson( r, start ) + ",\"reason\":\"" + reason + "\"";
    if ( d.judged )
        d.json += ",\"judge\":" + JudgeJson();
    // (replayDropInEnd's answer is the same text: there the drop in is left when the page has it)
    Emit( "dropInEnd", d.json + ",\"lingering\":" + ( lingering ? "true" : "false" ) + "}" );
    d.json += ",\"lingering\":false}";
}

//! the viewer is a spectator again, the driven cycle is gone; with rebuild the replay is back where the drop in started
void Leave( bool rebuild )
{
    DropIn & d = s_drop;
    s_driven.clear();
    s_drivenIds.clear();
    if ( !d.on )
        return;
    d.on = false;
    if ( d.judge )
    {
        tJUST_CONTROLLED_PTR< gCycle > const judge = d.judge;
        d.judge = nullptr;
        d.judgeLastWall = nullptr;
        d.sent.clear();
        judge->RemoveFromGame();
    }
    if ( ePlayerNetID * const viewer = ViewerPlayer() )
    {
        if ( viewer->Object() )
            viewer->ClearObject();
        viewer->ping = d.pingBefore;
    }
    d.cycle = nullptr;
    gReplayWorld::DriveCamera( false );
    gReplayWorld::SetSpeed( d.speedBefore );
    gReplayWorld::SetPlaying( false );
    if ( rebuild && gReplayWorld::Game() && gReplayWorld::Live() )
        gReplayWorld::Restore( gReplayWorld::Game() );
    // the page hears of it at the replay's next frame, when the seek or the round that ended it is done (the caller
    // may be in the middle of one); a game that ends has no next frame
    s_left = d.reason.empty() ? "ended" : d.reason;
    if ( !rebuild )
        SendLeft();
}

//! where the way p0 to p1 crosses the wall a to b: the share of the way (0 to 1). False when they do not cross (two
//! parallel lines never do: a cycle that drives along a wall is not in it)
bool Cross( eCoord const & p0, eCoord const & p1, eCoord const & a, eCoord const & b, REAL & at )
{
    REAL const rx = p1.x - p0.x, ry = p1.y - p0.y, sx = b.x - a.x, sy = b.y - a.y;
    REAL const den = rx * sy - ry * sx;
    if ( std::fabs( den ) < 1e-9f )
        return false;
    REAL const qx = a.x - p0.x, qy = a.y - p0.y;
    REAL const t = ( qx * sy - qy * sx ) / den, u = ( qx * ry - qy * rx ) / den;
    if ( t < 0 || t > 1 || u < 0 || u > 1 )
        return false;
    at = t;
    return true;
}

//! A drop in with solid walls: the recorded cycles die on the wall the driven cycle lays, as in a game. A recorded
//! cycle is put on its record's line each frame (gReplay.cpp Interpolate and ApplyState, MoveSafely) and never asks the
//! grid what it passed, so the crossing is found here, once a frame: each recorded cycle's way since the last frame
//! against the driven cycle's way since the drop in started (the result's rows, then the cycle's place now), as far
//! back as its wall is long, and for as long as its wall stands after its crash. The cycle that crosses dies at the
//! crossing as a recorded death (explosion, its wall ends there); the record's later rows of it find no living cycle
//! (a respawn of the record brings it back). dt: real seconds since the last frame
void SolidStep( double dt )
{
    DropIn & d = s_drop;
    if ( !d.solid || !d.cycle || d.phase == DropIn::Count )
        return;
    // (with a judge, on the judge's wall: the server's)
    gCycle & own = d.judge ? *d.judge : *d.cycle;
    std::vector< CycleState > const & rows = d.judge ? d.judgeResult.states : d.result.states;
    if ( rows.empty() )
        return;
    bool const alive = own.Alive() && ( d.judge || d.phase == DropIn::Drive );
    // the wall of a crashed cycle stands for the room's delay (below 0: for good)
    REAL const stay = gCycle::WallsStayUpDelay();
    bool const stands = alive || stay < 0 || d.dead < stay;
    // the driven wall's points with the cycle's distance at each
    std::vector< std::pair< eCoord, REAL > > wall;
    if ( stands )
    {
        wall.reserve( rows.size() + 1 );
        for ( CycleState const & s : rows )
            wall.emplace_back( eCoord( s.x, s.y ), s.distance );
        if ( alive )
            wall.emplace_back( own.Position(), own.GetDistance() );
    }
    REAL const length = own.ThisWallsLength();
    REAL const tail = length > 0 && !wall.empty() ? wall.back().second - length : -1e30f;
    for ( int const id : d.others )
    {
        gCycle * const c = gReplayWorld::CycleOf( id );
        if ( !c || !c->Alive() )
        {
            d.last.erase( id );
            continue;
        }
        eCoord const now = c->Position();
        auto & was = d.last[ id ];
        if ( was.first != c )
        {
            was = std::make_pair( static_cast< gCycle const * >( c ), now );
            continue;
        }
        eCoord const from = was.second;
        was.second = now;
        REAL const way = ( now - from ).Norm();
        // (not a way at all, or no drive: a cycle put somewhere else)
        if ( way < 1e-5f || way > 5 + c->Speed() * REAL( dt ) * 4 )
            continue;
        REAL first = 2;
        for ( size_t i = 0; i + 1 < wall.size(); ++i )
        {
            if ( wall[ i + 1 ].second <= tail )
                continue;
            eCoord a = wall[ i ].first;
            eCoord const b = wall[ i + 1 ].first;
            REAL const span = wall[ i + 1 ].second - wall[ i ].second;
            if ( wall[ i ].second < tail && span > 1e-6f )
                a = a + ( b - a ) * ( ( tail - wall[ i ].second ) / span );
            REAL at = 0;
            if ( Cross( from, now, a, b, at ) && at < first )
                first = at;
        }
        if ( first > 1 )
            continue;
        gReplayWorld::Crash( *c, c->LastTime(), from + ( now - from ) * first );
        d.felled.push_back( id );
        d.last.erase( id );
    }
}
}

bool gReplayWhatIf::DropInStart( std::string const & request, std::string & error )
{
    DropIn & d = s_drop;
    // (the drop in before this one was left: the page hears of it first)
    SendLeft();
    if ( !gReplayWorld::Game() || !gReplayWorld::Live() )
    {
        error = "no replay";
        return false;
    }
    if ( d.on )
    {
        error = "a drop in runs";
        return false;
    }
    if ( gReplayWorld::SeekPending() )
    {
        error = "the replay is not at its time yet (a seek)";
        return false;
    }
    Json req;
    if ( !ReadJson( request, req ) || req.type != Json::Object )
    {
        error = "the request does not read";
        return false;
    }
    Json const * const jMode = req.Get( "mode" );
    if ( !jMode || jMode->type != Json::String || jMode->text != "running" )
    {
        error = "mode is not \"running\"";
        return false;
    }
    // "walls": "pass" (the recorded cycles pass through the driven cycle's wall) or "solid" (they die on it)
    bool solid = false;
    if ( Json const * const j = req.Get( "walls" ) )
    {
        if ( j->type != Json::String || ( j->text != "pass" && j->text != "solid" ) )
        {
            error = "walls is not \"pass\" or \"solid\"";
            return false;
        }
        solid = j->text == "solid";
    }
    double countdown = 3;
    if ( Json const * const j = req.Get( "countdown" ) )
        if ( !j->Finite( countdown ) || countdown < 0 || countdown > kMaxCountdown )
        {
            error = "countdown is not between 0 and " + Num( kMaxCountdown, 0 ) + " s";
            return false;
        }
    double const now = gReplayWorld::Shown();
    if ( now < 0 || now >= gReplayWorld::End() - .05 )
    {
        error = now < 0 ? "the round has not started" : "the round is over";
        return false;
    }
    ePlayerNetID * const viewer = ViewerPlayer();
    eGrid * const grid = gReplayWorld::Grid();
    if ( !viewer || !grid || viewer->Object() )
    {
        error = "no viewer to drive";
        return false;
    }

    // the cycle: a recorded one, alive now
    Json const * const jPlayer = req.Get( "player" );
    double id = -1;
    if ( !jPlayer || !jPlayer->Finite( id ) || id < 0 || id > 65535 || id != std::floor( id ) )
    {
        error = "player is not a player id";
        return false;
    }
    int const player = int( id );
    gCycle * const cycle = gReplayWorld::StatesOf( player ) ? gReplayWorld::CycleOf( player ) : nullptr;
    if ( !cycle || !cycle->Alive() )
    {
        error = "player " + std::to_string( player ) + " has no living cycle now";
        return false;
    }

    // from here on the world is changed
    gReplayWorld::Keep();
    d = DropIn();
    d.on = true;
    d.player = player;
    d.from = now;
    d.count = countdown;
    d.phase = countdown > 0 ? DropIn::Count : DropIn::Drive;
    d.speedBefore = gReplayWorld::Speed();
    d.pingBefore = viewer->ping;
    d.solid = solid;
    if ( solid )
        for ( int other = 0; other < 65536; ++other )
            if ( other != player && gReplayWorld::StatesOf( other ) )
                d.others.push_back( other );
    gReplayWorld::SetPlaying( false );
    // the cycle leaves the record as it is now: its speed, rubber and brake, its player's ping for its rubber
    eTeam * const team = gReplayWhatIfAccess::Team( *cycle );
    if ( cycle->Player() )
        viewer->ping = cycle->Player()->ping;
    gReplayWhatIfAccess::Prepare( *cycle );
    if ( s_dropRubber >= 0 )
        gReplayWhatIfAccess::CapRubber( *cycle, s_dropRubber );
    s_drivenIds.insert( player );
    viewer->ControlObject( cycle );
    gReplayWhatIfAccess::SetTeam( *cycle, team );
    if ( s_dropPing >= 0 )
        viewer->ping = std::min( s_dropPing, REAL( 1 ) );
    // the judge (made when the drive starts, JudgeStart): the server's Lag() for a steady ping is half of it, at most
    // the ping charity (se_GetPing)
    d.judged = s_judgeSetting != 0;
    d.ping = viewer->ping;
    d.lag = std::min( d.ping * REAL( .5 ), REAL( pingCharity * .001 ) );
    d.cycle = cycle;
    d.braking = cycle->GetBraking() != 0;
    d.result.player = player;
    d.result.startDistance = cycle->GetDistance();
    d.result.endT = float( now );
    d.result.states.push_back( gReplayWhatIfAccess::State( *cycle, uint16_t( player < 0 ? 0 : player ), Cycle_Sample, 0 ) );
    s_driven[ cycle ] = &d.result;
    gReplayWorld::DriveCamera( true );
    if ( d.phase == DropIn::Drive )
    {
        gReplayWorld::SetSpeed( 1 );
        gReplayWorld::SetPlaying( true );
    }
    return true;
}

std::string gReplayWhatIf::DropInEnd( char const * reason, bool rebuild )
{
    if ( !s_drop.on )
    {
        Leave( false );
        // (the game ends: the event of a drop in left a moment ago goes now)
        if ( !rebuild )
            SendLeft();
        return "null";
    }
    Conclude( reason );
    std::string const json = s_drop.json;
    Leave( rebuild );
    return json;
}

bool gReplayWhatIf::DropInOn()
{
    return s_drop.on;
}

bool gReplayWhatIf::Steered( gCycle const & cycle )
{
    return s_drop.on && s_drop.phase == DropIn::Drive && static_cast< gCycle const * >( static_cast< gCycle * >( s_drop.cycle ) ) == &cycle;
}

bool gReplayWhatIf::Held( gCycle const & cycle )
{
    // the judge steps by the server's clock (JudgeStep), never with the world
    return s_drop.on && s_drop.judge && !s_drop.judgeStepping && &cycle == static_cast< gCycle const * >( static_cast< gCycle * >( s_drop.judge ) );
}

void gReplayWhatIf::DropInFrame( gGame *, double dt )
{
    DropIn & d = s_drop;
    if ( !d.on )
    {
        if ( !gReplayWorld::SeekPending() )
            SendLeft();
        return;
    }
    if ( !d.cycle )
    {
        DropInEnd( "ended" );
        return;
    }
    gCycle & c = *d.cycle;
    switch ( d.phase )
    {
    case DropIn::Count:
        d.count -= dt;
        if ( d.count > 0 )
            break;
        d.count = 0;
        d.phase = DropIn::Drive;
        gReplayWorld::SetSpeed( 1 );
        gReplayWorld::SetPlaying( true );
        break;
    case DropIn::Drive:
        if ( d.judged && !d.judge )
            JudgeStart();
        // the judge to the server's clock (the viewer's: a game's clocks agree), and its word to the viewer
        if ( d.judged )
        {
            // (the driven cycle's own run-out, before the judge's word can end it in this frame)
            TrackOwnRunOut( d );
            double const now = gReplayWorld::Shown();
            JudgeStep( now - s_judgeClock );
            JudgeDeliver( now );
        }
        if ( d.phase == DropIn::Drive && c.Alive() )
        {
            Rows( c, d.result, d.braking, kSample, false );
            SolidStep( dt );
            // the record's end is the run's end
            if ( gReplayWorld::Shown() >= gReplayWorld::End() - 1e-3 )
                DropInEnd( "end" );
            break;
        }
        // gone without a crash of its own
        if ( d.phase == DropIn::Drive )
        {
            d.phase = DropIn::Dead;
            d.dead = 0;
        }
        // fall through
    case DropIn::Dead:
        Conclude( "crash", true );
        SolidStep( dt );
        d.dead += dt;
        if ( d.dead >= kLinger || gReplayWorld::Shown() >= gReplayWorld::End() - 1e-3 )
            DropInEnd( "crash" );
        break;
    }
}

// *** the judge (gReplayWhatIf.h)

namespace
{
gCycle const * JudgeCycle()
{
    return s_drop.on && s_drop.judge ? static_cast< gCycle const * >( static_cast< gCycle * >( s_drop.judge ) ) : nullptr;
}
}

bool gReplayWhatIf::IsJudge( gCycleMovement const & cycle )
{
    gCycle const * const j = JudgeCycle();
    return j && static_cast< gCycleMovement const * >( j ) == &cycle;
}

bool gReplayWhatIf::AsClient( gCycleMovement const & cycle )
{
    return s_drop.on && s_drop.judged && s_drop.cycle &&
        static_cast< gCycleMovement const * >( static_cast< gCycle * >( s_drop.cycle ) ) == &cycle;
}

bool gReplayWhatIf::JudgeLag( gCycleMovement const & cycle, REAL & lag )
{
    if ( !IsJudge( cycle ) )
        return false;
    lag = s_drop.lag;
    return true;
}

REAL gReplayWhatIf::ServerNow( gCycleMovement const & cycle, REAL currentTime )
{
    return IsJudge( cycle ) ? REAL( s_drop.judgeNow ) : currentTime;
}

REAL gReplayWhatIf::JudgeSimulateAhead()
{
    return s_judgeAhead;
}

REAL gReplayWhatIf::JudgeCredit()
{
    return s_judgeCredit.Credit();
}

REAL gReplayWhatIf::JudgeTakeCredit( REAL lag )
{
    return s_judgeCredit.TakeCredit( lag, s_drop.judgeNow );
}

void gReplayWhatIf::Send( gCycleMovement const & cycle )
{
    DropIn & d = s_drop;
    // (a dead judge hears nothing that counts; before the drive starts there is none)
    if ( !AsClient( cycle ) || !d.judge || d.judgeDead || d.phase != DropIn::Drive )
        return;
    gReplayWhatIfAccess::Sent s = gReplayWhatIfAccess::Copy( *d.cycle );
    s.messageID = d.nextId++;
    // the stamp model (REPLAY_DROPIN_JUDGE_STAMP): a turn after the rubber ran out carries the viewer's own run-out
    // plus a measured difference, never later than the turn itself
    if ( s_judgeStamp && ( d.cycle->RubberDepleteTime() > 0 || d.ownRunOut >= 0 ) )
    {
        if ( d.ownRunOut < 0 )
            d.ownRunOut = OwnRunOutNow( d, *d.cycle );
        s.gameTime = REAL( std::min( d.ownRunOut + d.stampOffset, s.made ) );
    }
    // (the server's clock: the viewer's less REPLAY_DROPIN_CLOCK; the stamps stay the viewer's)
    s.due = s.made + d.ping * .5 - s_judgeClock;
    d.sent.push_back( s );
}

bool gReplayWhatIf::WallFor( gCycle const & cycle, gPlayerWall const & wall, REAL alpha )
{
    gCycle const * const j = JudgeCycle();
    if ( !j || !s_drop.cycle )
        return true;
    gCycle const * const seen = s_drop.cycle;
    gCycle const * const owner = wall.Cycle();
    // the judge: the driven cycle's wall from before the judge's start is its own past wall (OwnWall), the rest it
    // lays itself. The part that was attached at the start is its last wall until it turns (gCycle::EdgeIsDangerous
    // skips a cycle's own currentWall and lastWall): else its side sensors meet that wall's end where it starts and
    // the wall acceleration (CYCLE_ACCEL) makes it faster than the driven cycle
    if ( &cycle == j && owner == seen )
    {
        if ( s_drop.judgeLastWall && wall.NetWall() == s_drop.judgeLastWall && j->GetTurns() == s_drop.judgeTurns )
            return false;
        return wall.Time( alpha ) < s_drop.judgeFrom;
    }
    if ( &cycle == seen && owner == j )
        return false;
    return true;
}

bool gReplayWhatIf::OwnWall( eGameObject const * cycle, gCycle const & owner )
{
    gCycle const * const j = JudgeCycle();
    return j && cycle && s_drop.cycle && static_cast< eGameObject const * >( j ) == cycle &&
        &owner == static_cast< gCycle const * >( static_cast< gCycle * >( s_drop.cycle ) );
}

std::string gReplayWhatIf::DropInStateJson()
{
    DropIn const & d = s_drop;
    if ( !d.on || !d.cycle )
        return "null";
    double const start = gReplayWorld::Start();
    gCycle const & c = *d.cycle;
    bool const alive = c.Alive() && d.phase != DropIn::Dead;
    std::string json = "{\"player\":" + ( d.player >= 0 ? std::to_string( d.player ) : std::string( "null" ) );
    json += ",\"mode\":\"running\"";
    json += std::string( ",\"alive\":" ) + ( alive ? "true" : "false" ) + ",\"lingering\":" + ( d.lingering ? "true" : "false" );
    json += ",\"t\":" + Num( c.LastTime() - start, 4 ) + ",\"from\":" + Num( d.from - start, 4 ) + ",\"countdown\":" + Num( d.phase == DropIn::Count ? d.count : 0, 2 );
    json += ",\"row\":" + RowJson( gReplayWhatIfAccess::State( c, 0, Cycle_Sample, 0 ), alive ? "sample" : "crash", start, d.result.startDistance );
    json += std::string( ",\"walls\":\"" ) + ( d.solid ? "solid" : "pass" ) + "\",\"felled\":[";
    for ( size_t i = 0; i < d.felled.size(); ++i )
        json += ( i ? "," : "" ) + std::to_string( d.felled[ i ] );
    json += "]";
    if ( d.judged )
        json += ",\"judge\":" + JudgeJson();
    return json + "}";
}

#endif // DEDICATED
