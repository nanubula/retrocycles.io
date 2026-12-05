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

// The next round's lineup, the part both sides share; see gLineup.h.

#include "gLineup.h"

#include "ePlatform.h"
#include "nNetwork.h"

#include <algorithm>

namespace gLineup
{
bool operator==( Team const & a, Team const & b )
{
    return a.id == b.id && a.max == b.max && a.players == b.players;
}

bool operator==( Plan const & a, Plan const & b )
{
    return a.teams == b.teams && a.spectators == b.spectators;
}

namespace
{
unsigned short const WIRE_VERSION = 1;
unsigned short const FLAG_ON = 1;
unsigned short const FLAG_MANAGE = 2;

void PutList( std::vector< unsigned short > & words, std::vector< unsigned short > const & list )
{
    words.push_back( static_cast< unsigned short >( list.size() ) );
    words.insert( words.end(), list.begin(), list.end() );
}

//! reads a count and that many words at `at`; false past the end or over `most`
bool TakeList( unsigned short const * words, size_t count, size_t & at, size_t most, std::vector< unsigned short > & list )
{
    if ( at >= count )
        return false;
    size_t const n = words[ at++ ];
    if ( n > most || count - at < n )
        return false;
    list.assign( words + at, words + at + n );
    at += n;
    return true;
}

void JsonList( std::string & json, std::vector< unsigned short > const & list )
{
    json += "[";
    for ( size_t i = 0; i < list.size(); ++i )
    {
        if ( i )
            json += ",";
        json += std::to_string( list[ i ] );
    }
    json += "]";
}

std::vector< unsigned short > & ListOf( Plan & plan, int team )
{
    return team < 0 ? plan.spectators : plan.teams[ team ].players;
}

std::vector< unsigned short > const & ListOf( Plan const & plan, int team )
{
    return team < 0 ? plan.spectators : plan.teams[ team ].players;
}
}

void Encode( State const & state, std::vector< unsigned short > & words )
{
    words.clear();
    words.push_back( WIRE_VERSION );
    words.push_back( static_cast< unsigned short >( ( state.on ? FLAG_ON : 0 ) | ( state.canManage ? FLAG_MANAGE : 0 ) ) );
    words.push_back( static_cast< unsigned short >( state.revision & 0xffff ) );
    words.push_back( static_cast< unsigned short >( state.revision >> 16 ) );
    words.push_back( static_cast< unsigned short >( state.plan.teams.size() ) );
    for ( size_t i = 0; i < state.plan.teams.size(); ++i )
    {
        Team const & team = state.plan.teams[ i ];
        words.push_back( team.id );
        words.push_back( team.max );
        PutList( words, team.players );
    }
    PutList( words, state.plan.spectators );
    PutList( words, state.leaders );
}

bool Decode( unsigned short const * words, size_t count, State & state )
{
    State out;
    if ( count < 5 || words[ 0 ] != WIRE_VERSION )
        return false;
    out.on = ( words[ 1 ] & FLAG_ON ) != 0;
    out.canManage = ( words[ 1 ] & FLAG_MANAGE ) != 0;
    out.revision = static_cast< unsigned int >( words[ 2 ] ) | ( static_cast< unsigned int >( words[ 3 ] ) << 16 );
    size_t const teams = words[ 4 ];
    if ( teams > MAX_TEAMS )
        return false;
    size_t at = 5;
    for ( size_t i = 0; i < teams; ++i )
    {
        Team team;
        if ( count - at < 2 )
            return false;
        team.id = words[ at++ ];
        team.max = words[ at++ ];
        if ( !TakeList( words, count, at, MAX_TEAM_PLAYERS, team.players ) )
            return false;
        out.plan.teams.push_back( team );
    }
    if ( !TakeList( words, count, at, MAX_LIST, out.plan.spectators ) || !TakeList( words, count, at, MAX_LIST, out.leaders ) || at != count )
        return false;
    state = out;
    return true;
}

std::string Json( State const & state )
{
    std::string json = "{\"on\":";
    json += state.on ? "true" : "false";
    json += ",\"canManage\":";
    json += state.canManage ? "true" : "false";
    json += ",\"revision\":" + std::to_string( state.revision );
    json += ",\"teams\":[";
    for ( size_t i = 0; i < state.plan.teams.size(); ++i )
    {
        Team const & team = state.plan.teams[ i ];
        if ( i )
            json += ",";
        json += "{\"id\":" + std::to_string( team.id ) + ",\"max\":" + std::to_string( team.max ) + ",\"players\":";
        JsonList( json, team.players );
        json += "}";
    }
    json += "],\"spectators\":";
    JsonList( json, state.plan.spectators );
    json += ",\"leaders\":";
    JsonList( json, state.leaders );
    json += "}";
    return json;
}

bool Find( Plan const & plan, unsigned short player, int & team, int & place )
{
    for ( int t = -1; t < int( plan.teams.size() ); ++t )
    {
        std::vector< unsigned short > const & list = ListOf( plan, t );
        std::vector< unsigned short >::const_iterator const at = std::find( list.begin(), list.end(), player );
        if ( at != list.end() )
        {
            team = t;
            place = int( at - list.begin() );
            return true;
        }
    }
    return false;
}

Result Check( Plan const & plan, Move const & move, unsigned short actor, bool manage )
{
    int team = -1, place = -1;
    if ( !Find( plan, move.player, team, place ) )
        return Result_NoPlayer;
    if ( move.kind == Move::Swap )
    {
        int otherTeam = -1, otherPlace = -1;
        if ( !Find( plan, move.other, otherTeam, otherPlace ) )
            return Result_NoPlayer;
        if ( !manage && move.player != actor && move.other != actor )
            return Result_SelfOnly;
        // two spectators have no places to swap
        if ( move.player == move.other || ( team < 0 && otherTeam < 0 ) )
            return Result_NoChange;
        // a team player to the spectators, or a spectator into a team in their place: the leaders' move
        if ( !manage && ( team < 0 || otherTeam < 0 ) )
            return Result_SpectatorSwap;
        return Result_Ok;
    }
    if ( move.team < -1 || move.team >= int( plan.teams.size() ) )
        return Result_NoTeam;
    if ( !manage && move.player != actor )
        return Result_SelfOnly;
    if ( move.team < 0 )
        return team < 0 ? Result_NoChange : Result_Ok;
    Team const & to = plan.teams[ move.team ];
    if ( move.team == team )
    {
        int const last = int( to.players.size() ) - 1;
        int const want = move.place < 0 || move.place > last ? last : move.place;
        return want == place ? Result_NoChange : Result_Ok;
    }
    if ( to.max > 0 && to.players.size() >= to.max )
        return Result_Full;
    return Result_Ok;
}

Plan Apply( Plan const & plan, Move const & move )
{
    Plan out = plan;
    int team = -1, place = -1;
    if ( !Find( out, move.player, team, place ) )
        return out;
    if ( move.kind == Move::Swap )
    {
        int otherTeam = -1, otherPlace = -1;
        if ( !Find( out, move.other, otherTeam, otherPlace ) )
            return out;
        ListOf( out, team )[ place ] = move.other;
        ListOf( out, otherTeam )[ otherPlace ] = move.player;
        return out;
    }
    if ( move.team < -1 || move.team >= int( out.teams.size() ) )
        return out;
    std::vector< unsigned short > & from = ListOf( out, team );
    from.erase( from.begin() + place );
    std::vector< unsigned short > & to = ListOf( out, move.team );
    size_t const at = move.place < 0 || size_t( move.place ) > to.size() ? to.size() : size_t( move.place );
    to.insert( to.begin() + at, move.player );
    return out;
}

// ---- the message ----------------------------------------------------------------------------------

namespace
{
Callback * s_callback = 0;

void Receive( nMessage & m )
{
    // only a client takes it, from its server
    if ( sn_GetNetState() != nCLIENT || m.SenderID() != 0 )
        return;
    std::vector< unsigned short > words;
    while ( !m.End() && words.size() < 8 + MAX_TEAMS * ( 3 + MAX_TEAM_PLAYERS ) + 2 * ( 1 + MAX_LIST ) )
    {
        unsigned short word = 0;
        m.Read( word );
        words.push_back( word );
    }
    State state;
    if ( !m.End() || !Decode( words.data(), words.size(), state ) )
        return;
    if ( s_callback )
        s_callback( state );
}

nDescriptor s_descriptor( DESCRIPTOR, &Receive, "lineup_state" );
}

void SetCallback( Callback * callback )
{
    s_callback = callback;
}

bool Send( int user, State const & state )
{
    if ( sn_GetNetState() != nSERVER || !ePlatform::ClientHasCapability( user, CAPABILITY ) )
        return false;
    std::vector< unsigned short > words;
    Encode( state, words );
    nMessage * const m = new nMessage( s_descriptor );
    for ( size_t i = 0; i < words.size(); ++i )
        m->Write( words[ i ] );
    m->Send( user );
    return true;
}
}
