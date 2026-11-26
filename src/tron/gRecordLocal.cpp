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

// The client's own recording of its games; see gRecordLocal.h.

#include "gRecordLocal.h"
#include "gRecordLocalRound.h"
#include "gRecordLocalText.h"

#include "gCycle.h"
#include "gWall.h"
#include "gWinZone.h"
#include "ePlayer.h"
#include "eTeam.h"
#include "eTimer.h"
#include "eGrid.h"
#include "nConfig.h"
#include "nNetwork.h"
#include "tConfiguration.h"
#include "tDirectories.h"
#include "tSysTime.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>

#ifndef DEDICATED

using namespace gRecordLocal;

//! reads the state of cycles, walls and zones for the recording
struct gRecordLocalAccess
{
    static Sync LastSync( gCycle const & c, bool alive )
    {
        Sync s;
        auto const & m = c.lastSyncMessage_;
        s.t = m.time;
        s.pos = Vec( m.pos.x, m.pos.y );
        s.dir = Vec( m.dir.x, m.dir.y );
        s.speed = m.speed;
        s.distance = m.distance;
        s.rubber = m.rubber;
        s.malus = m.rubberMalus;
        s.reservoir = m.brakingReservoir;
        s.braking = m.braking ? 1 : 0;
        s.turns = m.turns;
        s.lastTurn = Vec( m.lastTurn.x, m.lastTurn.y );
        s.alive = alive;
        return s;
    }
    static bool FirstSync( gCycle const & c )
    {
        // the sync before it is the default one
        return c.previousSyncMessage_.time <= -9999;
    }
    static bool Wall( gNetPlayerWall const & w, gCycle *& cycle, WallStart & start )
    {
        if ( w.preliminary || !w.cycle_ )
            return false;
        cycle = w.cycle_;
        start.t = w.tBeg;
        start.pos = Vec( w.beg.x, w.beg.y );
        start.dir = Vec( w.dir.x, w.dir.y );
        start.distance = w.dbegin;
        return true;
    }
    static void Zone( gZone const & z, gRecord::Zone & out )
    {
        out.r = z.color_.r;
        out.g = z.color_.g;
        out.b = z.color_.b;
        out.referenceTime = z.referenceTime_;
        out.posOffset[0] = z.posx_.GetOffset();
        out.posOffset[1] = z.posy_.GetOffset();
        out.posSlope[0] = z.posx_.GetSlope();
        out.posSlope[1] = z.posy_.GetSlope();
        out.radiusOffset = z.radius_.GetOffset();
        out.radiusSlope = z.radius_.GetSlope();
        out.rotationOffset = z.rotationSpeed_.GetOffset();
        out.rotationSlope = z.rotationSpeed_.GetSlope();
        out.createTime = z.createTime_;
    }
};

bool gRecordLocal::s_active = false;

namespace
{
// the player's choice; the page sets it. Never saved (a tSettingItem), never set by a server (not a network setting)
bool s_setting = false;
tSettingItem< bool > s_settingConf( "RECORD_LOCAL", s_setting );
// test runs: each finished round also as a file in this folder (`<unix time>-<serial>.rcgr`); never saved
tString s_dir;
tSettingItem< tString > s_dirConf( "RECORD_LOCAL_DIR", s_dir );

std::unique_ptr< RoundBuilder > s_round;
uint32_t s_serial = 0;
int64_t s_unixTime = 0;
float s_start = 0;
eGrid * s_grid = 0;
LifeIndex s_lifeOf;                                  // the cycles of the round, by their life in the builder
std::map< int, uint16_t > s_playerOfLife;
struct ZoneSeen
{
    bool neutral = false, green = false, red = false;
};
std::map< gZone const *, std::pair< uint16_t, ZoneSeen > > s_zones;
std::set< uint16_t > s_present;                      // the players at the last poll
float s_nextPoll = -1e9;
std::string s_map;
Sink s_sink = 0;

// what the server's text says (gRecordLocalText.h): the matchers from every bundled language, made at the first round
std::unique_ptr< TextMatcher > s_matcher;
std::set< uint16_t > s_saidWinners;                   // the teams the server's win lines named this round
std::map< uint16_t, int > s_teamStart;                // the teams' scores when the round came into play
std::map< uint16_t, std::pair< int, uint16_t > > s_playerStart;   // the players' scores and teams then
bool s_joined = false;                                // the recording began in the round's middle
bool s_dropped = false;                               // something was odd in this round: no second try in it
Finished s_last;                                      // the local player and the time at the last poll (a round that is left)
constexpr float kMinLeft = 2;                         // seconds: less of a round joined or left is not kept
char const * const s_languageFiles[] = { "english_base.txt", "deutsch.txt", "french.txt", "spanish.txt", "polish.txt",
                                         "polish_transliterated.txt", "portugese.txt", "british.txt", "american.txt", "new.txt" };

// the time the hooks took in this round, for the test runs' line
double s_hookSeconds = 0;
int s_hookCalls = 0;
struct HookTimer
{
    double const began = tRealSysTimeFloat();
    ~HookTimer()
    {
        s_hookSeconds += tRealSysTimeFloat() - began;
        ++s_hookCalls;
    }
};

std::string Settings()
{
    std::string out;
    for ( auto const & item : tConfItemBase::GetConfItemMap() )
    {
        if ( !dynamic_cast< nConfItemBase * >( item.second ) )
            continue;
        std::string const name( static_cast< char const * >( item.first ) );
        if ( !SettingAllowed( name ) )
            continue;
        std::ostringstream value;
        item.second->WriteVal( value );
        std::string const v = value.str();
        if ( v.find( '\n' ) != std::string::npos || v.size() > 1000 )
            continue;
        out += name + " " + v + "\n";
    }
    return out;
}

std::string Text( tString const & s )
{
    return std::string( static_cast< char const * >( s ) );
}

//! the map's path, without a download address
std::string MapName()
{
    auto const item = tConfItemBase::GetConfItemMap().find( tString( "MAP_FILE" ) );
    if ( item == tConfItemBase::GetConfItemMap().end() )
        return std::string();
    std::ostringstream value;
    item->second->WriteVal( value );
    std::string map = value.str();
    size_t const paren = map.find( '(' );
    if ( paren != std::string::npos )
        map.resize( paren );
    while ( !map.empty() && ( map.back() == ' ' || map.back() == '\n' ) )
        map.pop_back();
    if ( map.find( '\n' ) != std::string::npos )
        map.clear();
    return map;
}

void Close()
{
    s_round.reset();
    s_lifeOf.Clear();
    s_playerOfLife.clear();
    s_zones.clear();
    s_present.clear();
    s_saidWinners.clear();
    s_teamStart.clear();
    s_playerStart.clear();
    s_grid = 0;
    s_joined = false;
    s_last = Finished();
}

void LoadMatcher()
{
    if ( s_matcher )
        return;
    s_matcher.reset( new TextMatcher );
    for ( char const * file : s_languageFiles )
    {
        std::ifstream in;
        if ( !tDirectories::Data().Open( in, tString( ( std::string( "language/" ) + file ).c_str() ) ) )
            continue;
        std::stringstream text;
        text << in.rdbuf();
        s_matcher->AddLanguage( text.str() );
    }
}

void Open()
{
    Close();
    LoadMatcher();
    s_round.reset( new RoundBuilder( ++s_serial, int64_t( std::time( 0 ) ) ) );
    s_hookSeconds = 0;
    s_hookCalls = 0;
    s_unixTime = int64_t( std::time( 0 ) );
    s_nextPoll = -1e9;
}

//! drops the round: something was odd
void Drop()
{
    Close();
    s_dropped = true;
}

//! the first things of a game came in (a join): the recording begins
void OpenJoined()
{
    if ( s_round || s_dropped )
        return;
    Open();
    s_joined = true;
}

gRecord::Team TeamOf( eTeam const & t )
{
    gRecord::Team out;
    out.id = t.ID();
    out.r = uint8_t( t.R() );
    out.g = uint8_t( t.G() );
    out.b = uint8_t( t.B() );
    out.score = t.Score();
    out.name = Text( t.Name() );
    return out;
}

gRecord::Player PlayerOf( ePlayerNetID const & p )
{
    gRecord::Player out;
    out.id = p.ID();
    eTeam const * team = p.CurrentTeam();
    out.team = team ? team->ID() : 0;
    out.r = uint8_t( p.r );
    out.g = uint8_t( p.g );
    out.b = uint8_t( p.b );
    out.score = p.Score();
    // with colours (gRecord::Player::name), as a room's record has it: the replay shows them, its matches remove them
    out.name = Text( p.GetColoredName() );
    return out;
}

//! the teams and players as they are now; who left
void Poll( float t )
{
    for ( int i = 0; i < eTeam::teams.Len(); ++i )
        if ( eTeam::teams( i ) && eTeam::teams( i )->ID() )
            s_round->Team( t, TeamOf( *eTeam::teams( i ) ) );
    std::set< uint16_t > present;
    for ( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
    {
        ePlayerNetID * p = se_PlayerNetIDs( i );
        if ( !p || !p->ID() )
            continue;
        eTeam const * team = p->CurrentTeam();
        if ( team && team->ID() )
            s_round->Team( t, TeamOf( *team ) );
        s_round->Player( t, PlayerOf( *p ) );
        present.insert( p->ID() );
    }
    for ( uint16_t id : s_present )
        if ( !present.count( id ) )
            s_round->PlayerGone( t, id );
    s_present.swap( present );

    s_last.end = t;
    ePlayer * config = ePlayer::PlayerConfig( 0 );
    ePlayerNetID * self = config ? static_cast< ePlayerNetID * >( config->netPlayer ) : 0;
    if ( self )
    {
        s_last.haveSelf = true;
        s_last.selfId = self->ID();
        s_last.selfName = Text( self->GetName() );
        s_last.selfScore = self->Score();
        s_last.selfTeam = self->CurrentTeam() ? Text( self->CurrentTeam()->Name() ) : std::string();
        s_last.spectating = self->IsSpectating() || !self->CurrentTeam();
    }
}

int TurnDir( Vec const & from, Vec const & to, void * )
{
    if ( !s_grid )
        return from.x * to.y - from.y * to.x < 0 ? 1 : -1;
    int wn = s_grid->DirectionWinding( eCoord( from.x, from.y ) );
    s_grid->Turn( wn, 1 );
    eCoord const right = s_grid->GetDirection( wn );
    eCoord const want( to.x, to.y );
    return ( right - want ).NormSquared() < ( right + want ).NormSquared() ? 1 : -1;
}

void WriteFile( Finished const & round )
{
    if ( s_dir.Len() <= 1 )
        return;
    char name[ 64 ];
    std::snprintf( name, sizeof( name ), "/%lld-%u.rcgr", static_cast< long long >( round.unixTime ), round.serial );
    std::ofstream f( ( Text( s_dir ) + name ).c_str(), std::ios::binary );
    f.write( reinterpret_cast< char const * >( round.bytes.data() ), std::streamsize( round.bytes.size() ) );
}

enum FinishKind
{
    Finish_End,         //!< the round's end
    Finish_Left,        //!< the game is being left: nothing of it may be read now, only what the last poll saw
    Finish_Running      //!< the round goes on
};

void Finish( FinishKind kind )
{
    if ( !s_round || !s_round->IsSetUp() )
        return;
    if ( kind != Finish_Left )
        Poll( se_GameTime() );
    float const now = s_last.end;
    if ( ( kind != Finish_End || s_joined ) && !( now - s_start >= kMinLeft ) )
        return;

    Finished round = s_last;
    round.joined = s_joined;
    round.ended = kind == Finish_End;
    round.running = kind == Finish_Running;
    round.serial = s_serial;
    round.unixTime = s_unixTime;
    round.map = s_map;
    round.start = s_start;
    round.end = now;

    // the winner, as the server says it: first a team's score that grew by more than its players' scores did (the
    // round's award goes to the team), then the server's win lines; else none
    uint16_t winner = 0;
    char const * winnerFrom = "none";
    if ( kind == Finish_End )
    {
        std::map< uint16_t, int > rest;
        for ( int i = 0; i < eTeam::teams.Len(); ++i )
        {
            eTeam const * team = eTeam::teams( i );
            if ( team && team->ID() && s_teamStart.count( team->ID() ) )
                rest[ team->ID() ] = team->Score() - s_teamStart[ team->ID() ];
        }
        for ( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
        {
            ePlayerNetID const * p = se_PlayerNetIDs( i );
            auto const start = p ? s_playerStart.find( p->ID() ) : s_playerStart.end();
            if ( start == s_playerStart.end() || !p->CurrentTeam() || p->CurrentTeam()->ID() != start->second.second )
                continue;
            auto const team = rest.find( start->second.second );
            if ( team != rest.end() )
                team->second -= p->Score() - start->second.first;
        }
        int awarded = 0;
        for ( auto const & r : rest )
            if ( r.second > 0 )
            {
                ++awarded;
                winner = r.first;
            }
        if ( awarded == 1 )
            winnerFrom = "score";
        else
        {
            winner = 0;
            if ( s_saidWinners.size() == 1 )
            {
                winner = *s_saidWinners.begin();
                winnerFrom = "text";
            }
        }
        for ( int i = 0; i < eTeam::teams.Len() && winner; ++i )
            if ( eTeam::teams( i ) && eTeam::teams( i )->ID() == winner )
                round.winner = Text( eTeam::teams( i )->Name() );
    }

    std::set< uint16_t > riders;
    for ( auto const & l : s_playerOfLife )
        riders.insert( l.second );
    round.players = int( riders.size() );

    std::string why;
    BuildStats stats;
    double const began = tRealSysTimeFloat();
    bool const ok = s_round->Finish( now, winner, round.bytes, why, &TurnDir, 0, &stats );
    // for the test runs: stdout, never the players' console
    std::printf( "RECORD_LOCAL: round %u%s%s ", s_serial, s_joined ? " joined" : "", kind == Finish_Left ? " left" : kind == Finish_Running ? " running" : "" );
    if ( !ok )
        std::printf( "dropped: %s\n", why.c_str() );
    else
        std::printf( "%d bytes, %.1f s, %d lives, %d samples, %d corners (%d walls, %d syncs, %d lost), %d deaths (%d named), winner %d from %s, file %d us, hooks %d us in %d calls\n",
                     int( round.bytes.size() ), now - s_start, stats.lives, stats.samples, stats.corners, stats.cornersFromWalls,
                     stats.cornersFromSyncs, stats.lostCorners, stats.deaths, stats.credited, winner, winnerFrom,
                     int( ( tRealSysTimeFloat() - began ) * 1e6 ), int( s_hookSeconds * 1e6 ), s_hookCalls );
    std::fflush( stdout );
    if ( !ok )
        return;
    if ( s_sink )
        s_sink( round );
    WriteFile( round );
}
}

namespace
{
//! the id of the one player with this name (colours removed); 0: none or more than one
uint16_t PlayerNamed( std::string const & name )
{
    uint16_t id = 0;
    for ( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
        if ( se_PlayerNetIDs( i ) && StripColors( Text( se_PlayerNetIDs( i )->GetName() ) ) == name )
        {
            if ( id )
                return 0;
            id = se_PlayerNetIDs( i )->ID();
        }
    return id;
}

//! the server's console and centre lines (nNetwork.h): who killed whom, who won
void ServerText( tString const & text, bool center )
{
    if ( !gRecordLocal::On() || !s_round || !s_round->IsSetUp() || !s_matcher )
        return;
    HookTimer timer;
    try
    {
        std::vector< std::string > players, teams;
        for ( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
            if ( se_PlayerNetIDs( i ) )
                players.push_back( StripColors( Text( se_PlayerNetIDs( i )->GetName() ) ) );
        for ( int i = 0; i < eTeam::teams.Len(); ++i )
            if ( eTeam::teams( i ) )
                teams.push_back( StripColors( Text( eTeam::teams( i )->Name() ) ) );
        float const t = se_GameTime();
        std::string const all = Text( text );
        size_t at = 0;
        while ( at < all.size() )
        {
            size_t end = all.find( '\n', at );
            if ( end == std::string::npos )
                end = all.size();
            TextFacts facts;
            if ( s_matcher->Match( all.substr( at, end - at ), players, teams, facts ) )
            {
                if ( facts.kind == TextFacts::Kind_Winner )
                {
                    // a team's name, else a one-player team's player
                    uint16_t team = 0;
                    int named = 0;
                    for ( int i = 0; i < eTeam::teams.Len(); ++i )
                        if ( eTeam::teams( i ) && StripColors( Text( eTeam::teams( i )->Name() ) ) == facts.winner )
                        {
                            team = eTeam::teams( i )->ID();
                            ++named;
                        }
                    if ( named != 1 )
                    {
                        team = 0;
                        uint16_t const player = PlayerNamed( facts.winner );
                        for ( int i = 0; i < se_PlayerNetIDs.Len() && player; ++i )
                            if ( se_PlayerNetIDs( i ) && se_PlayerNetIDs( i )->ID() == player && se_PlayerNetIDs( i )->CurrentTeam() )
                                team = se_PlayerNetIDs( i )->CurrentTeam()->ID();
                    }
                    if ( team )
                        s_saidWinners.insert( team );
                }
                else
                {
                    uint16_t const victim = PlayerNamed( facts.victim );
                    uint16_t const killer = facts.killer.empty() ? 0 : PlayerNamed( facts.killer );
                    uint8_t const cause = facts.kind == TextFacts::Kind_Frag ? gRecord::Death_Frag
                                        : facts.kind == TextFacts::Kind_Teamkill ? gRecord::Death_Teamkill
                                        : facts.kind == TextFacts::Kind_Suicide ? gRecord::Death_Suicide
                                        : facts.kind == TextFacts::Kind_Zone ? gRecord::Death_Zone : gRecord::Death_Other;
                    if ( victim )
                        s_round->Credit( t, victim, killer, cause );
                }
            }
            at = end + 1;
        }
    }
    catch ( ... )
    {
        Drop();
    }
}

bool s_textHookSet = ( sn_serverTextHook = &ServerText, true );
}

void gRecordLocal::CycleSynced( gCycle & cycle, bool alive )
{
    if ( !s_round )
        OpenJoined();
    if ( !s_round )
        return;
    HookTimer timer;
    try
    {
        int life = s_lifeOf.Find( &cycle );
        if ( life < 0 )
        {
            // only cycles that begin while the round is recorded: one of the round before has had syncs already. In a
            // round joined in its middle also those that ride then
            ePlayerNetID * player = cycle.Player();
            if ( !player || !player->ID() || !( s_joined ? alive : gRecordLocalAccess::FirstSync( cycle ) ) )
                return;
            float const t = se_GameTime();
            if ( !s_round->HasPlayer( player->ID() ) )
            {
                eTeam const * team = player->CurrentTeam();
                if ( team && team->ID() )
                    s_round->Team( t, TeamOf( *team ) );
                s_round->Player( t, PlayerOf( *player ) );
                s_present.insert( player->ID() );
            }
            life = s_round->NewLife( player->ID(), s_joined );
            if ( life < 0 )
                return;
            s_lifeOf.Add( &cycle, life );
            // the walls that came before the cycle's first sync here
            if ( s_joined )
                for ( tList< gNetPlayerWall > * walls : { &sg_netPlayerWalls, &sg_netPlayerWallsGridded } )
                    for ( int i = 0; i < walls->Len(); ++i )
                    {
                        gCycle * owner = 0;
                        WallStart start;
                        if ( ( *walls )( i ) && gRecordLocalAccess::Wall( *( *walls )( i ), owner, start ) && owner == &cycle )
                            s_round->LifeWall( life, start );
                    }
            s_playerOfLife[ life ] = player->ID();
            if ( !s_grid )
                s_grid = cycle.Grid();
        }
        s_round->LifeSync( life, gRecordLocalAccess::LastSync( cycle, alive ) );
        if ( !s_round->Ok() )
            Drop();
    }
    catch ( ... )
    {
        Drop();
    }
}

void gRecordLocal::CycleGone( gCycle const & cycle )
{
    // the recording began between two rounds: a cycle of the old one
    if ( s_joined && s_round && !s_round->IsSetUp() )
        s_round->DropLife( s_lifeOf.Find( &cycle ) );
    s_lifeOf.Gone( &cycle );
}

void gRecordLocal::WallCreated( gNetPlayerWall & wall )
{
    // a wall from before its cycle's first sync here: CycleSynced takes it
    if ( !s_round )
        return;
    HookTimer timer;
    gCycle * cycle = 0;
    WallStart start;
    if ( !gRecordLocalAccess::Wall( wall, cycle, start ) )
        return;
    int const life = s_lifeOf.Find( cycle );
    if ( life < 0 )
        return;
    try
    {
        s_round->LifeWall( life, start );
    }
    catch ( ... )
    {
        Drop();
    }
}

void gRecordLocal::ZoneSynced( gZone & zone )
{
    if ( !s_round )
        OpenJoined();
    if ( !s_round || !zone.ID() )
        return;
    HookTimer timer;
    try
    {
        gRecord::Zone z;
        gRecordLocalAccess::Zone( zone, z );
        z.id = zone.ID();
        z.t = se_GameTime();
        // the client gets every zone as a plain zone: its kind from the colours the server gave it (gWinZone.cpp: a
        // fortress is black, grey or white or in its team's colour, a win zone is green, a death zone red)
        ZoneSeen & seen = s_zones[ &zone ].second;
        s_zones[ &zone ].first = z.id;
        bool const grey = z.r == z.g && z.g == z.b && ( z.r == 0 || std::fabs( z.r - .5f ) < 1e-3f );
        seen.neutral = seen.neutral || grey;
        // a team's colour: a base that belongs to the team from the start
        for ( int i = 0; i < eTeam::teams.Len() && !seen.neutral; ++i )
        {
            eTeam const * team = eTeam::teams( i );
            if ( team && std::fabs( z.r - team->R() / 15.f ) < .02f && std::fabs( z.g - team->G() / 15.f ) < .02f &&
                 std::fabs( z.b - team->B() / 15.f ) < .02f )
                seen.neutral = true;
        }
        seen.green = seen.green || ( z.r == 0 && z.g == 1 && z.b == 0 );
        seen.red = seen.red || ( z.r == 1 && z.g == 0 && z.b == 0 );
        z.effect = seen.neutral ? "fortress" : seen.green ? "win" : seen.red ? "death" : "";
        if ( std::isfinite( z.t ) )
            s_round->Zone( z );
    }
    catch ( ... )
    {
        Drop();
    }
}

void gRecordLocal::ZoneRemoved( gZone & zone )
{
    if ( !s_round )
        return;
    HookTimer timer;
    auto it = s_zones.find( &zone );
    if ( it == s_zones.end() )
        return;
    try
    {
        s_round->ZoneGone( se_GameTime(), it->second.first );
    }
    catch ( ... )
    {
        Drop();
    }
    s_zones.erase( it );
}

void gRecordLocal::PlayEntered()
{
    if ( !s_round )
        OpenJoined();
    if ( !s_round )
        return;
    // a second start without an end: the round is not one we can trust
    if ( s_round->IsSetUp() )
    {
        Drop();
        return;
    }
    try
    {
        s_start = se_GameTime();
        s_map = MapName();
        if ( s_joined )
        {
            s_unixTime = int64_t( std::time( 0 ) );
            s_round->SetBegin( s_unixTime );
        }
        s_round->SetInfo( s_map, Settings() );
        Poll( s_start );
        s_round->SetupDone( s_start, s_joined );
        for ( int i = 0; i < eTeam::teams.Len(); ++i )
            if ( eTeam::teams( i ) && eTeam::teams( i )->ID() )
                s_teamStart[ eTeam::teams( i )->ID() ] = eTeam::teams( i )->Score();
        for ( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
            if ( se_PlayerNetIDs( i ) && se_PlayerNetIDs( i )->CurrentTeam() )
                s_playerStart[ se_PlayerNetIDs( i )->ID() ] = std::make_pair( se_PlayerNetIDs( i )->Score(), se_PlayerNetIDs( i )->CurrentTeam()->ID() );
    }
    catch ( ... )
    {
        Drop();
    }
}

namespace
{
//! the game is being left, or the connection is gone: the round up to the last poll
void LeftOrCut()
{
    if ( s_round )
    {
        try
        {
            Finish( Finish_Left );
        }
        catch ( ... )
        {
        }
    }
    Close();
}

//! the zones that stand when the recording begins in a running round (a join gets them as syncs; the setting turned on
//! in play does not)
void ZonesNow()
{
    eGrid * grid = eGrid::CurrentGrid();
    if ( !grid )
        return;
    for ( int i = 0; i < grid->GameObjects().Len(); ++i )
        if ( gZone * zone = dynamic_cast< gZone * >( grid->GameObjects()( i ) ) )
            if ( !s_zones.count( zone ) )
                gRecordLocal::ZoneSynced( *zone );
}
}

void gRecordLocal::PlayLeft( bool leaving )
{
    s_dropped = false;
    if ( !s_active )
    {
        Close();
        return;
    }
    if ( leaving )
        LeftOrCut();
    else if ( s_round )
    {
        try
        {
            Finish( Finish_End );
        }
        catch ( ... )
        {
        }
    }
    Close();
    // the next round is recorded from its start
    if ( !leaving )
    {
        try
        {
            Open();
        }
        catch ( ... )
        {
            Close();
        }
    }
}

void gRecordLocal::Frame( bool inPlay )
{
    s_active = s_setting && sn_GetNetState() == nCLIENT;
    if ( !s_active )
    {
        LeftOrCut();
        return;
    }
    // the setting turned on while a round runs
    if ( inPlay && !s_round && !s_dropped )
    {
        OpenJoined();
        if ( s_round )
            ZonesNow();
        PlayEntered();
    }
    if ( !s_round || !s_round->IsSetUp() )
        return;
    HookTimer timer;
    float const t = se_GameTime();
    if ( t < s_nextPoll && t > s_nextPoll - 10 )
        return;
    s_nextPoll = t + .25f;
    try
    {
        Poll( t );
        if ( !s_round->Ok() )
            Drop();
    }
    catch ( ... )
    {
        Drop();
    }
}

void gRecordLocal::Reset()
{
    LeftOrCut();
    s_dropped = false;
}

void gRecordLocal::Flush()
{
    if ( !s_active || !s_round )
        return;
    try
    {
        Finish( Finish_Running );
    }
    catch ( ... )
    {
    }
}

int gRecordLocal::RecordingRound()
{
    return s_round && s_round->IsSetUp() ? int( s_serial ) : -1;
}

int64_t gRecordLocal::RecordingUnix()
{
    return s_unixTime;
}

float gRecordLocal::RecordingSince()
{
    return s_start;
}

void gRecordLocal::SetSink( Sink sink )
{
    s_sink = sink;
}

#else

// the dedicated server records nothing of its own here
bool gRecordLocal::s_active = false;
void gRecordLocal::CycleSynced( gCycle &, bool ) {}
void gRecordLocal::CycleGone( gCycle const & ) {}
void gRecordLocal::WallCreated( gNetPlayerWall & ) {}
void gRecordLocal::ZoneSynced( gZone & ) {}
void gRecordLocal::ZoneRemoved( gZone & ) {}
void gRecordLocal::PlayEntered() {}
void gRecordLocal::PlayLeft( bool ) {}
void gRecordLocal::Frame( bool ) {}
void gRecordLocal::Reset() {}
void gRecordLocal::Flush() {}
int gRecordLocal::RecordingRound() { return -1; }
float gRecordLocal::RecordingSince() { return 0; }
int64_t gRecordLocal::RecordingUnix() { return 0; }
void gRecordLocal::SetSink( Sink ) {}

#endif // DEDICATED
