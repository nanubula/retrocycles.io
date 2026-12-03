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

#include "gMatchPause.h"

#include "ePlayer.h"
#include "eTeam.h"
#include "eTimer.h"
#include "eGrid.h"
#include "gArena.h"
#include "gCycle.h"
#include "gGame.h"
#include "gSpawn.h"
#include "nNetwork.h"
#include "tConsole.h"
#include "tConfiguration.h"
#include "tException.h"
#include "tSafePTR.h"
#include "tString.h"
#include "tSysTime.h"

#include <map>
#include <set>
#include <vector>
#include <cstring>

// Settings. A ready check before each match (in the countdown of its first round), the
// players each team needs before a ready check can pass (0: no minimum), and the seconds
// counted down after a ready check passes in the middle of a round.
static bool sg_readyCheckNewMatch = false;
static tSettingItem< bool > sg_readyCheckNewMatchConf( "READY_CHECK_NEW_MATCH", sg_readyCheckNewMatch );
static int sg_readyCheckMinTeamPlayers = 0;
static tSettingItem< int > sg_readyCheckMinTeamPlayersConf( "READY_CHECK_MIN_TEAM_PLAYERS", sg_readyCheckMinTeamPlayers );
static REAL sg_readyCheckCountdown = 3;
static tSettingItem< REAL > sg_readyCheckCountdownConf( "READY_CHECK_COUNTDOWN", sg_readyCheckCountdown );

// ladder log events, so the platform can follow a held match
static eLadderLogWriter sg_matchPausedWriter( "MATCH_PAUSED", true );           // <gametime> <reason...>
static eLadderLogWriter sg_matchResumedWriter( "MATCH_RESUMED", true );         // <gametime> <seconds held>
static eLadderLogWriter sg_readyCheckStartedWriter( "READY_CHECK_STARTED", true ); // <pause|new_match|command> <gametime>
static eLadderLogWriter sg_readyCheckStateWriter( "READY_CHECK_STATE", true );  // <ready> <players> <waiting player...>
static eLadderLogWriter sg_readyCheckDoneWriter( "READY_CHECK_DONE", true );    // <all_ready|forced>
static eLadderLogWriter sg_playerReadyWriter( "PLAYER_READY", true );           // <player>
static eLadderLogWriter sg_playerNotReadyWriter( "PLAYER_NOT_READY", true );    // <player>

enum gMatchHold
{
    gHOLD_NONE,      // play runs
    gHOLD_PAUSED,    // MATCH_PAUSE: held until MATCH_RESUME or MATCH_FORCE_START
    gHOLD_READY,     // ready check: held until every player is ready
    gHOLD_COUNTDOWN  // everybody is ready: a few seconds, then play goes on
};

static gMatchHold sg_hold = gHOLD_NONE;
static bool sg_holdForNewMatch = false;  // the check is READY_CHECK_NEW_MATCH's: it ends with its round
static REAL sg_holdAt = -1E30;           // the game time to hold at (the countdown of a new round)
static bool sg_timerHeld = false;        // the MATCH bit of the game timer is set
static double sg_heldSince = 0;          // system time the timer was held at
static double sg_countdownEnd = 0;       // system time the countdown ends
static double sg_nextMessage = 0;        // system time of the next centre message
static bool sg_newMatchPending = false;  // the round that just started needs a ready check
static std::set< unsigned short > sg_ready; // net IDs of the players that said /ready
static tString sg_lastState;             // the last READY_CHECK_STATE line, to log changes only

// players whose clients left while the match was held. They keep their place (team, cycle, score):
// a drop in a pause must not cost the team a cycle before the organizer decides. They leave for real
// when play goes on, or the same account comes back and takes the place over (sg_HandBack).
static std::vector< tControlledPTR< ePlayerNetID > > sg_leavers;
// the address each leaver had (for players without a login, a held place goes back only there)
static std::map< ePlayerNetID const *, tString > sg_leaverAddresses;

static tString sg_AddressOf( ePlayerNetID const * p )
{
    if ( !p || p->Owner() <= 0 )
        return tString();
    return nMachine::GetMachine( p->Owner() ).GetIP();
}
static bool sg_droppingLeavers = false;  // sg_DropLeavers runs: a removal is no new leaver

bool sg_MatchHeld()
{
    return sg_timerHeld;
}

static bool sg_IsLeaver( ePlayerNetID const * p )
{
    for ( size_t i = 0; i < sg_leavers.size(); ++i )
        if ( sg_leavers[i] == p )
            return true;
    return false;
}

static bool sg_InGame( ePlayerNetID const * p )
{
    for ( int i = se_PlayerNetIDs.Len() - 1; i >= 0; --i )
        if ( se_PlayerNetIDs(i) == p )
            return true;
    return false;
}

// the held places of the players who did not come back: they leave now, as at a drop during play
static void sg_DropLeavers()
{
    std::vector< tControlledPTR< ePlayerNetID > > leavers;
    leavers.swap( sg_leavers );
    sg_leaverAddresses.clear();
    sg_droppingLeavers = true;
    for ( size_t i = 0; i < leavers.size(); ++i )
        if ( leavers[i] && sg_InGame( leavers[i] ) )
            leavers[i]->RemoveFromGame();
    sg_droppingLeavers = false;
}

bool sg_MatchPauseKeepLeaver( ePlayerNetID * p )
{
    if ( !p || sn_GetNetState() != nSERVER || sg_droppingLeavers )
        return false;
    if ( sg_IsLeaver( p ) )
        return true;
    if ( !sg_timerHeld || !p->IsHuman() || !p->CurrentTeam() || !sg_InGame( p ) )
        return false;

    sg_leavers.push_back( p );
    sg_leaverAddresses[ p ] = sg_AddressOf( p );
    sg_ready.erase( p->ID() );
    sg_nextMessage = 0;

    tColoredString message;
    message << *p << tColoredString::ColorString( 1, 1, .5 ) << " left. The place waits until play goes on or the player comes back.\n";
    sn_ConsoleOut( message );
    return true;
}

bool sg_MatchPauseSamePerson( bool authenticated, tString const & id, tString const & name, tString const & address,
                              bool leaverAuthenticated, tString const & leaverId, tString const & leaverName,
                              tString const & leaverAddress )
{
    if ( authenticated || leaverAuthenticated )
        return authenticated && leaverAuthenticated && id == leaverId;
    return ePlayerNetID::FilterName( name ) == ePlayerNetID::FilterName( leaverName ) && address == leaverAddress;
}

// the same person: the same account for logged-in players (the login done, not asked for), else
// the same name asked for (the server renames a newcomer whose name the held place still has) from
// the address the leaver had
static bool sg_SameAccount( ePlayerNetID const * a, ePlayerNetID const * leaver )
{
    bool authenticated = false, leaverAuthenticated = false;
    tString id, leaverId;
#ifdef KRAWALL_SERVER
    authenticated = a->IsAuthenticated();
    leaverAuthenticated = leaver->IsAuthenticated();
    id = a->GetRawAuthenticatedName();
    leaverId = leaver->GetRawAuthenticatedName();
#endif
    auto const known = sg_leaverAddresses.find( leaver );
    tString const leaverAddress = known == sg_leaverAddresses.end() ? sg_AddressOf( leaver ) : known->second;
    return sg_MatchPauseSamePerson( authenticated, id, a->GetNameFromClient(), sg_AddressOf( a ), leaverAuthenticated, leaverId,
                                    leaver->GetNameFromClient(), leaverAddress );
}

// a leaver's account is back: the new player takes the
// place over: the team, the score, and a cycle where the old one is held (the old one goes, with no kill)
static void sg_HandBack()
{
    for ( size_t i = 0; i < sg_leavers.size(); ++i )
    {
        tControlledPTR< ePlayerNetID > leaver = sg_leavers[i];
        if ( !leaver )
            continue;
        ePlayerNetID * back = NULL;
        for ( int j = se_PlayerNetIDs.Len() - 1; j >= 0 && !back; --j )
        {
            ePlayerNetID * p = se_PlayerNetIDs(j);
            if ( p != leaver && p->IsHuman() && !sg_IsLeaver( p ) && sg_SameAccount( p, leaver ) )
                back = p;
        }
        if ( !back )
            continue;

        sg_leavers.erase( sg_leavers.begin() + i );
        sg_leaverAddresses.erase( leaver );
        --i;

        // a team goes when its last player leaves: hold it for the newcomer
        tJUST_CONTROLLED_PTR< eTeam > team( leaver->CurrentTeam() );
        int const score = leaver->Score();
        gCycle * cycle = dynamic_cast< gCycle * >( leaver->Object() );
        bool const alive = cycle && cycle->Alive();
        eCoord pos, dir;
        REAL speed = 0, rubber = 0, brakes = 1;
        if ( alive )
        {
            pos = cycle->Position();
            dir = cycle->Direction();
            // the held cycle goes on as it was, not as a new one at base speed
            speed = cycle->verletSpeed_;
            rubber = cycle->GetRubber();
            brakes = cycle->GetBrakingReservoir();
        }

        if ( sg_InGame( leaver ) )
            leaver->RemoveFromGame();
        // the name the held place had (before the team, which takes its name from it)
        back->UpdateName();
        // (a cycle of its own, from a join in a round's countdown, gives way to the held one)
        if ( alive && back->Object() )
            back->ControlObject( NULL );
        if ( team && back->CurrentTeam() != team )
        {
            back->SetTeamForce( team );
            back->UpdateTeamForce();
        }
        back->SetScore( score );
        back->RequestSync();

        eGrid * grid = eGrid::CurrentGrid();
        if ( alive && grid && back->CurrentTeam() == team && !back->Object() )
        {
            gCycle * replacement = new gCycle( grid, pos, dir, back );
            replacement->verletSpeed_ = speed;
            replacement->SetRubber( rubber );
            replacement->SetBrakingReservoir( brakes );
            back->ControlObject( replacement );
            replacement->RequestSync();
        }

        tColoredString message;
        message << *back << tColoredString::ColorString( 1, 1, .5 ) << " is back and takes the place.\n";
        sn_ConsoleOut( message );
        sg_nextMessage = 0;
    }
}

// a team wish made while a round waits in its countdown (the team menu with AUTO_TEAM 0, a switch)
// counts at once, as at the round's start: nothing has happened yet, and
// the engine would otherwise keep the wish until the next round, which the held one never reaches
static void sg_ApplyTeamWishes( REAL gameTime )
{
    if ( gameTime >= 0 )
        return;
    for ( int i = se_PlayerNetIDs.Len() - 1; i >= 0; --i )
    {
        ePlayerNetID * p = se_PlayerNetIDs(i);
        // a join or a switch of a human; a wish to leave (no team) waits for the round's end, as before
        if ( !p->IsHuman() || !p->NextTeam() || p->NextTeam() == p->CurrentTeam() || sg_IsLeaver( p ) )
            continue;
        // (a team that may not take the player now: the wish waits, as before)
        if ( !p->NextTeam()->PlayerMayJoin( p ) )
            continue;
        // a cycle of the old team goes; the new team's spawn gives a new one (sg_SpawnLateJoiners)
        if ( p->Object() )
            p->ControlObject( NULL );
        p->UpdateTeam();
    }
}

// a player who joins a team while a round waits in its countdown gets a cycle, as at the round's start
static void sg_SpawnLateJoiners( REAL gameTime )
{
    eGrid * grid = eGrid::CurrentGrid();
    if ( gameTime >= 0 || !grid )
        return;
    for ( int i = se_PlayerNetIDs.Len() - 1; i >= 0; --i )
    {
        ePlayerNetID * p = se_PlayerNetIDs(i);
        eTeam * team = p->CurrentTeam();
        if ( !team || !p->IsActive() || p->IsSpectating() || sg_IsLeaver( p ) || p->Object() )
            continue;

        gSpawnPoint * spawn = team->SpawnPoint();
        if ( !spawn )
        {
            // (an arena with no spawn point throws: no grid of a game, nothing to spawn on)
            try
            {
                spawn = Arena.LeastDangerousSpawnPoint();
            }
            catch ( tGenericException const & )
            {
                return;
            }
            team->SetSpawnPoint( spawn );
        }
        if ( !spawn )
            continue;
        eCoord pos, dir;
        spawn->Spawn( pos, dir );
        gCycle * cycle = new gCycle( grid, pos, dir, p );
        p->ControlObject( cycle );
    }
}

static REAL sg_GameTimeNow()
{
    return se_GameTime();
}

// a player the ready check waits for: a human in the game or on the way into a team
static bool sg_CountsForReady( ePlayerNetID const * p )
{
    return p && p->IsHuman() && !p->IsSpectating() && ( p->CurrentTeam() || p->NextTeam() );
}

static void sg_HoldTimer()
{
    if ( !sg_timerHeld )
    {
        sg_timerHeld = true;
        sg_heldSince = tSysTimeFloat();
        ePlayerNetID::GridPosLadderLog(); // where everybody is held (PLAYER_GRIDPOS, if enabled)
    }
    // every frame: game code may set the timer speed itself (round winner, speedup finish)
    se_PauseGameTimer( true, eTIMER_PAUSE_MATCH );
}

static void sg_ReleaseTimer()
{
    if ( !sg_timerHeld )
        return;
    sg_DropLeavers();
    sg_timerHeld = false;
    se_PauseGameTimer( false, eTIMER_PAUSE_MATCH );

    // the time limit of the match does not count the held time
    double const held = tSysTimeFloat() - sg_heldSince;
    sg_ShiftMatchClock( held );

    sg_matchResumedWriter << sg_GameTimeNow() << held;
    sg_matchResumedWriter.write();
    ePlayerNetID::GridPosLadderLog();
}

static void sg_StartReadyCheck( char const * cause )
{
    sg_hold = gHOLD_READY;
    sg_holdForNewMatch = strcmp( cause, "new_match" ) == 0;
    sg_ready.clear();
    sg_lastState = "";
    sg_nextMessage = 0;

    sg_readyCheckStartedWriter << cause << sg_GameTimeNow();
    sg_readyCheckStartedWriter.write();

    sn_ConsoleOut( "0xffff7fReady check: type 0xffffff/ready0xffff7f when you are ready to play.\n" );
}

// the countdown runs because the organizer started play (MATCH_FORCE_START): a player's
// /unready does not stop it
static bool sg_countdownForced = false;
// the number the countdown last showed: each number shows once
static int sg_countdownShown = -1;

static void sg_StartCountdown( bool forced )
{
    sg_countdownShown = -1;
    sg_readyCheckDoneWriter << ( forced ? "forced" : "all_ready" );
    sg_readyCheckDoneWriter.write();

    sg_hold = gHOLD_COUNTDOWN;
    sg_countdownForced = forced;
    // before the round starts, the round's own countdown follows at once
    REAL const countdown = sg_GameTimeNow() < 0 ? 0 : sg_readyCheckCountdown;
    sg_countdownEnd = tSysTimeFloat() + countdown;
    sg_nextMessage = 0;

    sn_ConsoleOut( forced ? "0xffff7fThe organizer started play.\n" : "0xffff7fEverybody is ready.\n" );
}

//! counts the players for the ready check and writes the centre messages
static bool sg_ReadyCheckPasses( bool sendMessages )
{
    int players = 0, ready = 0;
    tString waiting, waitingLog;
    int waitingShown = 0;
    for ( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
    {
        ePlayerNetID * p = se_PlayerNetIDs(i);
        if ( !sg_CountsForReady( p ) )
            continue;
        ++players;
        bool const left = sg_IsLeaver( p );
        if ( !left && sg_ready.count( p->ID() ) )
        {
            ++ready;
            continue;
        }
        // a player who left is never ready: the organizer waits for the return, or forces the start
        waitingLog << " " << p->GetLogName();
        if ( waitingShown < 6 )
        {
            if ( waitingShown > 0 )
                waiting << ", ";
            waiting << p->GetName();
            if ( left )
                waiting << " (left)";
        }
        ++waitingShown;
    }
    if ( waitingShown > 6 )
        waiting << " and " << ( waitingShown - 6 ) << " more";

    // each team needs its minimum of players
    tString shortTeams;
    if ( sg_readyCheckMinTeamPlayers > 0 )
    {
        for ( int i = 0; i < eTeam::teams.Len(); ++i )
        {
            eTeam * t = eTeam::teams(i);
            if ( t && t->IsHuman() && t->NumHumanPlayers() < sg_readyCheckMinTeamPlayers )
            {
                shortTeams << ( shortTeams.Len() > 1 ? ", " : "" ) << t->Name() << " has "
                           << t->NumHumanPlayers() << " of " << sg_readyCheckMinTeamPlayers;
            }
        }
    }

    tString state;
    state << ready << " " << players << waitingLog;
    if ( state != sg_lastState )
    {
        sg_lastState = state;
        sg_readyCheckStateWriter << state;
        sg_readyCheckStateWriter.write();
    }

    bool const passes = players > 0 && ready >= players && shortTeams.Len() <= 1;

    if ( sendMessages && !passes )
    {
        tString common;
        common << "Ready " << ready << "/" << players;
        if ( waiting.Len() > 1 )
            common << "  Waiting for " << waiting;
        if ( shortTeams.Len() > 1 )
            common << "  Players: " << shortTeams;

        // each client: its own hint first while one of its players is not ready
        for ( int c = 1; c <= MAXCLIENTS; ++c )
        {
            if ( sn_Connections[c].socket == NULL )
                continue;
            bool notReady = false;
            for ( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
            {
                ePlayerNetID * p = se_PlayerNetIDs(i);
                if ( p->Owner() == c && sg_CountsForReady( p ) && !sg_ready.count( p->ID() ) )
                    notReady = true;
            }
            tString message;
            if ( notReady )
                message << "Type /ready  ";
            message << common;
            sn_CenterMessage( message, c );
        }
    }

    return passes;
}

void sg_MatchPauseTimestep( REAL gameTime )
{
    if ( sn_GetNetState() != nSERVER )
        return;

    // a new match's ready check waits for the countdown to reach the hold time
    if ( sg_newMatchPending && gameTime >= sg_holdAt )
    {
        sg_newMatchPending = false;
        if ( sg_hold == gHOLD_NONE )
            sg_StartReadyCheck( "new_match" );
    }

    if ( sg_hold == gHOLD_NONE )
    {
        sg_ReleaseTimer();
        return;
    }

    if ( gameTime < sg_holdAt )
        return; // a held match went into a new round: let its countdown reach the grid first

    sg_HoldTimer();
    sg_HandBack();
    sg_ApplyTeamWishes( gameTime );
    sg_SpawnLateJoiners( gameTime );

    double const now = tSysTimeFloat();
    bool const sendMessages = now >= sg_nextMessage;
    if ( sendMessages )
        sg_nextMessage = now + 2;

    switch ( sg_hold )
    {
    case gHOLD_PAUSED:
        if ( sendMessages )
            sn_CenterMessage( "Match paused" );
        break;
    case gHOLD_READY:
        if ( sg_ReadyCheckPasses( sendMessages ) )
            sg_StartCountdown( false );
        break;
    case gHOLD_COUNTDOWN:
        if ( now >= sg_countdownEnd )
        {
            sg_hold = gHOLD_NONE;
            sg_holdAt = -1E30;
            sg_ReleaseTimer();
        }
        else
        {
            int const left = int( sg_countdownEnd - now ) + 1;
            if ( left != sg_countdownShown )
            {
                sg_countdownShown = left;
                tString message;
                message << left;
                sn_CenterMessage( message );
            }
        }
        break;
    default:
        break;
    }
}

// an AI plays in a team: a player alone gets an AI team against them (TEAMS_MIN, often set by the map).
// That is not the organized match: while an AI plays, nobody else gets a team before the round ends,
// so a ready check would wait for ever. The match starts again when the next player comes.
static bool sg_AIInTeams()
{
    for ( int i = se_PlayerNetIDs.Len() - 1; i >= 0; --i )
        if ( !se_PlayerNetIDs(i)->IsHuman() && se_PlayerNetIDs(i)->CurrentTeam() )
            return true;
    return false;
}

void sg_MatchPauseRoundStarted( bool newMatch, REAL holdAt )
{
    if ( sn_GetNetState() != nSERVER )
        return;

    // the held places of the last round end with it
    sg_DropLeavers();

    // a new match's check belongs to its round: when a round starts again (a player came, and the
    // match starts again with an AI or without), the new round decides anew. A check that went on
    // would hold a round it can never pass. An organizer's pause or READY_CHECK carries over.
    if ( sg_holdForNewMatch && ( sg_hold == gHOLD_READY || sg_hold == gHOLD_COUNTDOWN ) )
    {
        sg_hold = gHOLD_NONE;
        sg_holdAt = -1E30;
    }
    sg_holdForNewMatch = false;

    // a new round resets the timer to the countdown; hold it again where the grid shows
    if ( sg_timerHeld )
    {
        sg_timerHeld = false;
        se_PauseGameTimer( false, eTIMER_PAUSE_MATCH );
    }
    if ( sg_hold != gHOLD_NONE || ( newMatch && sg_readyCheckNewMatch ) )
        sg_holdAt = holdAt;
    sg_newMatchPending = newMatch && sg_readyCheckNewMatch && !sg_AIInTeams();
}

void sg_MatchPauseEnd()
{
    if ( sn_GetNetState() != nSERVER || ( sg_hold == gHOLD_NONE && !sg_timerHeld ) )
        return;
    if ( sg_hold == gHOLD_PAUSED || sg_hold == gHOLD_READY )
    {
        sg_readyCheckDoneWriter << "forced";
        sg_readyCheckDoneWriter.write();
    }
    sg_hold = gHOLD_NONE;
    sg_holdForNewMatch = false;
    sg_newMatchPending = false;
    sg_holdAt = -1E30;
    sg_ReleaseTimer();
}

bool sg_MatchPauseChat( ePlayerNetID * p, tString const & command )
{
    bool const ready = command == "/ready";
    if ( !ready && command != "/unready" && command != "/notready" )
        return false;

    if ( sg_hold != gHOLD_READY && sg_hold != gHOLD_COUNTDOWN )
    {
        sn_ConsoleOut( "No ready check is running.\n", p->Owner() );
        return true;
    }
    if ( !sg_CountsForReady( p ) )
    {
        sn_ConsoleOut( "Only players in the match take part in the ready check.\n", p->Owner() );
        return true;
    }

    bool const was = sg_ready.count( p->ID() ) > 0;
    if ( ready && !was )
    {
        sg_ready.insert( p->ID() );
        sg_playerReadyWriter << p->GetLogName();
        sg_playerReadyWriter.write();
    }
    else if ( !ready && was )
    {
        sg_ready.erase( p->ID() );
        sg_playerNotReadyWriter << p->GetLogName();
        sg_playerNotReadyWriter.write();

        // the countdown stops for a player who is not ready after all, unless the organizer started play
        if ( sg_hold == gHOLD_COUNTDOWN && !sg_countdownForced )
            sg_hold = gHOLD_READY;
        else if ( sg_hold == gHOLD_COUNTDOWN )
            sn_ConsoleOut( "The organizer started play: the countdown goes on.\n", p->Owner() );
    }
    sg_nextMessage = 0;
    return true;
}

// *************************************************************
// console commands
// *************************************************************

static bool sg_MatchPauseNeedsServer()
{
    if ( sn_GetNetState() == nSERVER )
        return false;
    con << "This command works on a server only.\n";
    return true;
}

// MATCH_PAUSE [reason]: hold the game now, in the middle of a round or between rounds
static void sg_MatchPauseCommand( std::istream & s )
{
    tString reason;
    reason.ReadLine( s );
    if ( sg_MatchPauseNeedsServer() )
        return;
    if ( sg_hold == gHOLD_PAUSED )
        return;

    sg_hold = gHOLD_PAUSED;
    sg_newMatchPending = false;
    sg_nextMessage = 0;

    sg_matchPausedWriter << sg_GameTimeNow() << reason;
    sg_matchPausedWriter.write();

    tString message( "0xffff7fThe organizer paused the match" );
    if ( reason.Len() > 1 )
        message << ": " << reason;
    message << ".\n";
    sn_ConsoleOut( message );
}

// MATCH_RESUME: a paused match goes on after a ready check
static void sg_MatchResumeCommand( std::istream & )
{
    if ( sg_MatchPauseNeedsServer() )
        return;
    if ( sg_hold != gHOLD_PAUSED )
    {
        con << "The match is not paused.\n";
        return;
    }
    sg_StartReadyCheck( "pause" );
}

// READY_CHECK: hold the game and run a ready check (a paused match: same as MATCH_RESUME)
static void sg_ReadyCheckCommand( std::istream & )
{
    if ( sg_MatchPauseNeedsServer() )
        return;
    if ( sg_hold == gHOLD_READY || sg_hold == gHOLD_COUNTDOWN )
        return;
    bool const paused = sg_hold == gHOLD_PAUSED;
    sg_newMatchPending = false;
    sg_StartReadyCheck( paused ? "pause" : "command" );
}

// MATCH_FORCE_START: the organizer ends a pause or a ready check without waiting
static void sg_MatchForceStartCommand( std::istream & )
{
    if ( sg_MatchPauseNeedsServer() )
        return;
    sg_newMatchPending = false;
    if ( sg_hold == gHOLD_PAUSED || sg_hold == gHOLD_READY )
        sg_StartCountdown( true );
}

static tConfItemFunc sg_matchPauseConf( "MATCH_PAUSE", &sg_MatchPauseCommand );
static tConfItemFunc sg_matchResumeConf( "MATCH_RESUME", &sg_MatchResumeCommand );
static tConfItemFunc sg_readyCheckConf( "READY_CHECK", &sg_ReadyCheckCommand );
static tConfItemFunc sg_matchForceStartConf( "MATCH_FORCE_START", &sg_MatchForceStartCommand );
static tAccessLevelSetter sg_matchPauseConfLevel( sg_matchPauseConf, tAccessLevel_Moderator );
static tAccessLevelSetter sg_matchResumeConfLevel( sg_matchResumeConf, tAccessLevel_Moderator );
static tAccessLevelSetter sg_readyCheckConfLevel( sg_readyCheckConf, tAccessLevel_Moderator );
static tAccessLevelSetter sg_matchForceStartConfLevel( sg_matchForceStartConf, tAccessLevel_Moderator );
