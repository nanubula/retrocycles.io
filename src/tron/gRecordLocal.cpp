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

#include <cctype>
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
// test runs: each finished round also as a file in this folder (`<unix time>-<serial>.rcgr`); never saved. Not in a
// desktop release: nothing there names a folder for the game to write
tString s_dir;
#if !defined(AA_SDL3) || defined(AA_DESKTOP_TEST_BUILD)
tSettingItem< tString > s_dirConf( "RECORD_LOCAL_DIR", s_dir );
#endif
// the local players' own views in a view file of each round; off by default, the page turns it on. Never saved
bool s_viewSetting = false;
tSettingItem< bool > s_viewConf( "RECORD_LOCAL_VIEW", s_viewSetting );

// The players' public auths (gRecord::Ev_Auths), from the host: entries "<network id>=<auth>" split by ";". The page takes
// them from the server's info (the server browser's query, through the platform), which lists only the logins the
// server shows to everyone, and leaves out a name two players have. Never saved, never set by a server.
class RecordAuthsConf: public tConfItemLine
{
public:
    RecordAuthsConf( char const * title, tString & s ): tConfItemBase( title ), tConfItemLine( title, s ) {}
    bool Save() override { return false; }
};
tString s_hostAuths;
RecordAuthsConf s_hostAuthsConf( "RECORD_AUTHS", s_hostAuths );
std::string s_hostAuthsRead;                          // the value the map below was read from
//! the host's list by id: the name of the player who had the id at the first poll after the list came, and the auth.
//! The list is by id only: an entry whose player left or took another name goes until the host sends a new list
std::map< uint16_t, std::pair< std::string, std::string > > s_authsOfHost;
std::set< std::string > s_authsShown;                 // every auth in the host's list
//! the server's login lines ("<name> has been logged in as <auth>."): the player's id, its name then and the auth. Written
//! only while the host's list holds that auth (a hidden login's line can come to the player and to administrators)
std::map< uint16_t, std::pair< std::string, std::string > > s_authsOfLines;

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
    char const * other = 0;     //!< a kind only one zone type of our servers has the colour of (ZoneKindOfColor)
};
std::map< gZone const *, std::pair< uint16_t, ZoneSeen > > s_zones;
std::map< gZone *, float > s_pendingZones;           // zones whose first sync came before their id, and its time
std::set< uint16_t > s_present;                      // the players at the last poll
float s_nextPoll = -1e9;
std::string s_map;
std::string s_loadedMapPath, s_loadedMap;           // the map file the client loaded last (MapLoaded); empty: too large
Sink s_sink = 0;

// what the server's text says (gRecordLocalText.h): the matchers from every bundled language, made at the first round
std::unique_ptr< TextMatcher > s_matcher;
std::set< uint16_t > s_saidWinners;                   // the teams the server's win lines named this round
std::map< uint16_t, int > s_teamStart;                // the teams' scores when the round came into play
std::map< uint16_t, std::pair< int, uint16_t > > s_playerStart;   // the players' scores and teams then
bool s_joined = false;                                // the recording began in the round's middle
bool s_dropped = false;                               // something was odd in this round: no recording until a new try
bool s_retried = false;                               // the round's one new try was made: a second drop is final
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

//! a map's path, without a download address
std::string MapPath( std::string map )
{
    size_t const paren = map.find( '(' );
    if ( paren != std::string::npos )
        map.resize( paren );
    while ( !map.empty() && ( map.back() == ' ' || map.back() == '\n' ) )
        map.pop_back();
    if ( map.find( '\n' ) != std::string::npos )
        map.clear();
    return map;
}

//! the map's path, without a download address
std::string MapName()
{
    auto const item = tConfItemBase::GetConfItemMap().find( tString( "MAP_FILE" ) );
    if ( item == tConfItemBase::GetConfItemMap().end() )
        return std::string();
    std::ostringstream value;
    item->second->WriteVal( value );
    return MapPath( value.str() );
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

//! drops the round: something was odd. The reason goes to stderr, so a player's report can be read from the log
void Drop( char const * why )
{
    if ( s_round )
    {
        std::fprintf( stderr, "RECORD_LOCAL: round %u dropped at %.1f s: %s%s\n", s_serial, se_GameTime(), why,
                      s_retried ? "" : " (recorded again from the next frame in play)" );
        std::fflush( stderr );
    }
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

//! an auth as the record keeps it: one word, not too long
bool AuthOk( std::string const & auth )
{
    if ( auth.empty() || auth.size() > gRecord::Limits::kMaxAuth )
        return false;
    for ( char c : auth )
        if ( std::isspace( static_cast< unsigned char >( c ) ) || c == ';' || c == '=' )
            return false;
    return true;
}

void ReadHostAuths()
{
    std::string const config( static_cast< char const * >( s_hostAuths ) );
    if ( config == s_hostAuthsRead )
        return;
    s_hostAuthsRead = config;
    s_authsOfHost.clear();
    s_authsShown.clear();
    size_t from = 0;
    while ( from < config.size() && s_authsOfHost.size() < 1000 )
    {
        size_t end = config.find( ';', from );
        if ( end == std::string::npos )
            end = config.size();
        std::string const entry = config.substr( from, end - from );
        from = end + 1;
        size_t const eq = entry.find( '=' );
        if ( eq == std::string::npos )
            continue;
        int const id = atoi( entry.substr( 0, eq ).c_str() );
        std::string const auth = entry.substr( eq + 1 );
        if ( id > 0 && id < 65536 && AuthOk( auth ) )
        {
            s_authsOfHost[ uint16_t( id ) ] = std::make_pair( std::string(), auth );
            s_authsShown.insert( auth );
        }
    }
}

//! the auths of the players there now: the host's, else a login line's whose auth the host's list holds
void PollAuths( float t, std::set< uint16_t > const & present )
{
    ReadHostAuths();
    std::set< std::string > const & shown = s_authsShown;
    std::map< uint16_t, std::string > now;
    for ( auto it = s_authsOfLines.begin(); it != s_authsOfLines.end(); )
    {
        // a line's player: the one with its id and its name then (an id can come to a new player)
        ePlayerNetID const * p = 0;
        for ( int i = 0; i < se_PlayerNetIDs.Len() && !p; ++i )
            if ( se_PlayerNetIDs( i ) && se_PlayerNetIDs( i )->ID() == it->first )
                p = se_PlayerNetIDs( i );
        if ( !p || StripColors( Text( p->GetName() ) ) != it->second.first )
        {
            it = s_authsOfLines.erase( it );
            continue;
        }
        if ( shown.count( it->second.second ) )
            now[ it->first ] = it->second.second;
        ++it;
    }
    for ( auto it = s_authsOfHost.begin(); it != s_authsOfHost.end(); )
    {
        ePlayerNetID const * p = 0;
        for ( int i = 0; i < se_PlayerNetIDs.Len() && !p; ++i )
            if ( se_PlayerNetIDs( i ) && se_PlayerNetIDs( i )->ID() == it->first )
                p = se_PlayerNetIDs( i );
        if ( !p )
        {
            // the player left: the id can come to a new player before the host's list changes
            if ( it->second.first.empty() )
                ++it;
            else
                it = s_authsOfHost.erase( it );
            continue;
        }
        std::string const name = StripColors( Text( p->GetName() ) );
        if ( it->second.first.empty() )
            it->second.first = name;
        if ( it->second.first != name )
        {
            it = s_authsOfHost.erase( it );
            continue;
        }
        if ( present.count( it->first ) )
            now[ it->first ] = it->second.second;
        ++it;
    }
    if ( !now.empty() )
        s_round->Auths( t, now );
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
    PollAuths( t, present );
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
    if ( !round.view.empty() )
    {
        std::ofstream v( ( Text( s_dir ) + name + ".view" ).c_str(), std::ios::binary );
        v.write( reinterpret_cast< char const * >( round.view.data() ), std::streamsize( round.view.size() ) );
    }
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
    // the views: a round without them is still a round
    if ( ok && !s_round->FinishView( round.view ) )
    {
        round.view.clear();
        std::fprintf( stderr, "RECORD_LOCAL: round %u: no view file\n", s_serial );
    }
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
    {
        std::fprintf( stderr, "RECORD_LOCAL: round %u dropped at its end: %s\n", s_serial, why.c_str() );
        std::fflush( stderr );
        return;
    }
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

//! the server's console and centre lines (nNetwork.h): who killed whom, who won, who logged in as what
void ServerText( tString const & text, bool center )
{
    // a login line counts between rounds too
    if ( !gRecordLocal::On() )
        return;
    bool const inRound = s_round && s_round->IsSetUp();
    HookTimer timer;
    try
    {
        LoadMatcher();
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
                if ( facts.kind == TextFacts::Kind_Login )
                {
                    uint16_t const player = PlayerNamed( facts.victim );
                    if ( player && AuthOk( facts.auth ) )
                        s_authsOfLines[ player ] = std::make_pair( facts.victim, facts.auth );
                }
                else if ( inRound && facts.kind == TextFacts::Kind_Winner )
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
                else if ( inRound )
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
        if ( inRound )
            Drop( "an error in the server text" );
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
            Drop( "past the limits" );
    }
    catch ( ... )
    {
        Drop( "an error in a cycle sync" );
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
        Drop( "an error in a wall" );
    }
}

namespace
{
//! a zone's state now, as synced at game time t, into the round
void RecordZone( gZone & zone, float t )
{
    HookTimer timer;
    try
    {
        gRecord::Zone z;
        gRecordLocalAccess::Zone( zone, z );
        z.id = zone.ID();
        z.t = t;
        // the client gets every zone as a plain zone: its kind from the colours the server gave it (gWinZone.cpp: a
        // fortress is black, grey or white or in its team's colour, a win zone is green, a death zone red; and the
        // types of our servers' line that have a colour of their own, ZoneKindOfColor)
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
        if ( !seen.other )
            seen.other = ZoneKindOfColor( z.r, z.g, z.b );
        z.effect = seen.neutral ? "fortress" : seen.green ? "win" : seen.red ? "death" : seen.other ? seen.other : "";
        if ( std::isfinite( z.t ) )
            s_round->Zone( z );
    }
    catch ( ... )
    {
        Drop( "an error in a zone sync" );
    }
}

//! the zones that came with their first sync since the last frame: recorded once they have their id
void PendingZones()
{
    for ( auto it = s_pendingZones.begin(); it != s_pendingZones.end(); )
    {
        if ( !it->first->ID() )
        {
            ++it;
            continue;
        }
        if ( s_round )
            RecordZone( *it->first, it->second );
        it = s_pendingZones.erase( it );
    }
}
}

void gRecordLocal::ZoneSynced( gZone & zone )
{
    // the record knows round zones only: a polygon (gShapePolygon) would come out as a circle
    if ( !zone.Round() )
        return;
    if ( !s_round )
        OpenJoined();
    if ( !s_round )
        return;
    // a new zone's first sync comes before the zone has its id (nNOInitialisator reads the sync, then registers the
    // object): the frame takes it. A zone that never changes has no other sync (a map's death and win zones)
    if ( !zone.ID() )
    {
        s_pendingZones[ &zone ] = se_GameTime();
        return;
    }
    RecordZone( zone, se_GameTime() );
}

void gRecordLocal::ZoneRemoved( gZone & zone )
{
    s_pendingZones.erase( &zone );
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
        Drop( "an error in a zone removal" );
    }
    s_zones.erase( it );
}

namespace
{
//! the round's setup is complete (PlayEntered); inPlay: the recording begins now, in a round that is in play
void Enter( bool inPlay )
{
    if ( !s_round )
        OpenJoined();
    if ( !s_round )
        return;
    // a second start without an end: the round is not one we can trust
    if ( s_round->IsSetUp() )
    {
        Drop( "a second start without an end" );
        return;
    }
    try
    {
        // zones that came in this frame: in the setup
        PendingZones();
        s_start = se_GameTime();
        // a join's first things came in before the round's countdown ended: the recording has the round from its start
        if ( s_joined && !inPlay && s_start < 0 )
            s_joined = false;
        s_map = MapName();
        if ( s_joined )
        {
            s_unixTime = int64_t( std::time( 0 ) );
            s_round->SetBegin( s_unixTime );
        }
        s_round->SetInfo( s_map, Settings() );
        if ( !s_map.empty() && s_map == s_loadedMapPath )
        {
            if ( s_loadedMap.empty() )
            {
                std::fprintf( stderr, "RECORD_LOCAL: round %u: the map file is larger than %d KB; the round names its path only\n",
                              s_serial, int( gRecord::Limits::kMaxMap >> 10 ) );
                std::fflush( stderr );
            }
            s_round->SetMapFile( s_loadedMap );
        }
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
        Drop( "an error at the start" );
    }
}
}

void gRecordLocal::PlayEntered()
{
    Enter( false );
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
    // a zone of the game left goes without a ~gZone hook once the setting is off
    s_pendingZones.clear();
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
    s_retried = false;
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
    PendingZones();
    // the setting turned on while a round runs; or the round was dropped: once in a round, a new recording from here, as
    // a join's (the clip key then has the seconds after the drop, not nothing until the next round)
    if ( inPlay && !s_round && ( !s_dropped || !s_retried ) )
    {
        bool const retry = s_dropped;
        if ( retry )
        {
            s_dropped = false;
            s_retried = true;
        }
        OpenJoined();
        if ( s_round )
            ZonesNow();
        Enter( true );
        if ( retry && s_round && s_round->IsSetUp() )
        {
            std::fprintf( stderr, "RECORD_LOCAL: round %u recorded from %.1f s, after a drop\n", s_serial, s_start );
            std::fflush( stderr );
        }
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
            Drop( "past the limits" );
    }
    catch ( ... )
    {
        Drop( "an error in a poll" );
    }
}

void gRecordLocal::Reset()
{
    LeftOrCut();
    s_authsOfLines.clear();
    s_dropped = false;
    s_retried = false;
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

bool gRecordLocal::ViewWanted()
{
    return s_active && s_viewSetting && s_round && s_round->IsSetUp();
}

void gRecordLocal::View( gRecord::View const & view )
{
    if ( ViewWanted() )
        s_round->View( view );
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

char const * gRecordLocal::NotRecordingWhy()
{
    if ( !s_active )
        return "off";
    if ( s_round && s_round->IsSetUp() )
        return 0;
    return s_dropped ? "dropped" : "between";
}

void gRecordLocal::SetSink( Sink sink )
{
    s_sink = sink;
}

void gRecordLocal::MapLoaded( std::string const & name, std::string const & bytes )
{
    s_loadedMapPath = MapPath( name );
    s_loadedMap = bytes.size() <= size_t( gRecord::Limits::kMaxMap ) ? bytes : std::string();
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
bool gRecordLocal::ViewWanted() { return false; }
void gRecordLocal::View( gRecord::View const & ) {}
void gRecordLocal::Flush() {}
int gRecordLocal::RecordingRound() { return -1; }
float gRecordLocal::RecordingSince() { return 0; }
int64_t gRecordLocal::RecordingUnix() { return 0; }
char const * gRecordLocal::NotRecordingWhy() { return "off"; }
void gRecordLocal::SetSink( Sink ) {}
void gRecordLocal::MapLoaded( std::string const &, std::string const & ) {}

#endif // DEDICATED
