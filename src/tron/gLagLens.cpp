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

// The lag lens on the client: the game's side of the ring (gLagLens.h).

#include "gLagLens.h"
#include "gLagLensRing.h"

#ifndef DEDICATED

#include "gBrowser.h"
#include "gCycle.h"
#include "ePlayer.h"
#include "eTimer.h"
#include "nNetwork.h"
#include "tConsole.h"
#include "tLocale.h"
#include "tSysTime.h"
#include "uInput.h"

#include <chrono>
#include <cmath>
#include <limits>

namespace
{
gLagLens::Ring & TheRing()
{
    static gLagLens::Ring ring;
    return ring;
}

gLagLens::Pace sg_pace;
float sg_frameMax = 0;          // the longest frame since the last frame sample (s)
int const kRounds = 4;
std::vector< std::pair< int64_t, double > > sg_rounds;
int const kSaved = 2;
std::string sg_saved[ kSaved ]; // oldest first
int sg_savedCount = 0;

float const kNone = std::numeric_limits< float >::quiet_NaN();

int64_t UnixMs()
{
    return std::chrono::duration_cast< std::chrono::milliseconds >( std::chrono::system_clock::now().time_since_epoch() ).count();
}

ePlayerNetID * OwnPlayer()
{
    ePlayer * config = ePlayer::PlayerConfig( 0 );
    return config ? config->netPlayer : nullptr;
}

gCycle const * OwnCycle()
{
    ePlayerNetID * player = OwnPlayer();
    return player ? dynamic_cast< gCycle const * >( player->Object() ) : nullptr;
}

bool InNetworkGame()
{
    return sn_GetNetState() == nCLIENT;
}

std::string Snapshot( char const * why )
{
    gLagLens::Header header;
    header.unixMs = UnixMs();
    header.sys = tSysTimeFloat();
    header.why = why;
    header.gameTime = se_mainGameTimer ? se_GameTime() : 0;
    header.client = sn_myNetID;
    ePlayerNetID * player = OwnPlayer();
    header.player = player ? int( player->ID() ) : 0;
    header.rubberMax = sg_rubberCycle;
    header.rounds = sg_rounds;
    return TheRing().Json( header );
}
}

void gLagLens::Frame()
{
    if ( !InNetworkGame() )
        return;
    double const sys = tSysTimeFloat();
    if ( se_mainGameTimer && se_mainGameTimer->FrameTime() > sg_frameMax )
        sg_frameMax = se_mainGameTimer->FrameTime();
    if ( !sg_pace.Due( sys ) )
        return;
    Sample & s = TheRing().Add( Kind_Frame, sys, se_mainGameTimer ? se_GameTime() : kNone );
    gCycle const * cycle = OwnCycle();
    if ( cycle && cycle->Alive() )
    {
        s.v[ 0 ] = cycle->GetRubber();
        s.v[ 1 ] = cycle->GetRubberSpent();
        s.v[ 2 ] = cycle->Speed();
    }
    s.v[ 3 ] = sg_frameMax * 1000;
    s.v[ 4 ] = sn_Connections[ 0 ].ping.GetPing() * 1000;
    if ( se_mainGameTimer )
        s.v[ 5 ] = se_mainGameTimer->GetDiag().smoothedOffset;
    sg_frameMax = 0;
}

void gLagLens::RoundStarted()
{
    if ( !InNetworkGame() )
        return;
    if ( int( sg_rounds.size() ) >= kRounds )
        sg_rounds.erase( sg_rounds.begin() );
    sg_rounds.push_back( std::make_pair( UnixMs(), se_mainGameTimer ? double( se_GameTime() ) : 0.0 ) );
}

void gLagLens::Synced( float clientTime, float rubberBefore, float syncTime, float syncRubber, float spent, bool dies )
{
    double const sys = tSysTimeFloat();
    Sample & s = TheRing().Add( dies ? Kind_Death : Kind_Sync, sys, clientTime );
    s.v[ 0 ] = syncTime;
    s.v[ 1 ] = rubberBefore;
    s.v[ 2 ] = syncRubber;
    if ( dies )
    {
        s.v[ 3 ] = spent;
        if ( UnforeseenDeath( rubberBefore, sg_rubberCycle, TheRing().SpentIn( sys, 1, spent ) ) )
            Save( "death" );
    }
    else
        s.v[ 5 ] = spent;
}

void gLagLens::Corrected( float size, float rubberAfter )
{
    // the sync of this frame (the resimulation runs at the next timestep: allow a little)
    Sample * s = TheRing().Newest( Kind_Sync, tSysTimeFloat() - .5 );
    if ( !s )
        return;
    s->v[ 3 ] = rubberAfter;
    s->v[ 4 ] = std::isfinite( s->v[ 4 ] ) ? s->v[ 4 ] + size : size;
}

void gLagLens::DestinationSent( float stamp, bool braking, float spent )
{
    Sample & s = TheRing().Add( Kind_Turn, tSysTimeFloat(), se_mainGameTimer ? se_GameTime() : kNone );
    s.v[ 0 ] = stamp;
    s.v[ 1 ] = braking ? 1 : 0;
    s.v[ 2 ] = spent;
}

void gLagLens::Save( char const * why )
{
    if ( !InNetworkGame() )
        return;
    std::string snapshot = Snapshot( why );
    if ( sg_savedCount == kSaved )
    {
        for ( int i = 1; i < kSaved; ++i )
            sg_saved[ i - 1 ].swap( sg_saved[ i ] );
        --sg_savedCount;
    }
    sg_saved[ sg_savedCount++ ].swap( snapshot );
    if ( std::string( why ) == "key" )
        con << tOutput( "$lag_snapshot_saved" );
#ifdef AA_PAGE_HOST
    gBrowserHostEmit( "lagSnapshot", std::string( "{\"why\":\"" ) + why + "\",\"at\":" + std::to_string( static_cast< long long >( UnixMs() ) ) + "}" );
#endif
}

std::string gLagLens::Json()
{
    std::string json = "{\"now\":" + Snapshot( "now" ) + ",\"saved\":[";
    for ( int i = 0; i < sg_savedCount; ++i )
        json += ( i ? "," : "" ) + sg_saved[ i ];
    return json + "]}";
}

// "that felt wrong": a snapshot on the player's key (unbound by default)
static uActionGlobal sg_lagSnapshot( "LAG_SNAPSHOT" );
static bool sg_LagSnapshotFunc( REAL x )
{
    if ( x > 0 )
        gLagLens::Save( "key" );
    return true;
}
static uActionGlobalFunc sg_lagSnapshotAction( &sg_lagSnapshot, &sg_LagSnapshotFunc, true );

#else

void gLagLens::Frame() {}
void gLagLens::RoundStarted() {}
void gLagLens::Synced( float, float, float, float, float, bool ) {}
void gLagLens::Corrected( float, float ) {}
void gLagLens::DestinationSent( float, bool, float ) {}
void gLagLens::Save( char const * ) {}
std::string gLagLens::Json() { return "{\"now\":null,\"saved\":[]}"; }

#endif
