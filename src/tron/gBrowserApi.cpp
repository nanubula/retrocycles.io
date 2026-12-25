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

/* The command/query API the page uses instead of the menus. Plain
   C exports (EMSCRIPTEN_KEEPALIVE, called through cwrap from
   web/wasm/aa_api.js in the browser, through gBrowserApiCall from the webview's
   messages on the desktop) and one event sink (gBrowserHostEmit). Contract:
   web/wasm/API.md.

   Conventions: every query returns a JSON document in a static buffer that is
   valid until the next call (cwrap copies it at once); commands return 1 on
   success, 0 on failure and say why through an "error" event. Strings cross
   the boundary as UTF-8; the game's own strings are Latin-1 (its font has 256
   glyphs), so bytes above 0x7f are written as \u00xx escapes and UTF-8 input
   is folded to Latin-1 where the game reads it. Host neutral: the browser
   client and the desktop client (AA_PAGE_HOST). */

#include "gBrowser.h"

#ifdef AA_PAGE_HOST

#include "gGame.h"
#include "gScene.h"
#include "gReplay.h"
#include "gReplayWhatIf.h"
#include "gHudScoresSort.h"
#include "gRecordLocal.h"
#include "gViewReport.h"
#include "gCycle.h"
#include "gRouteGuide.h"
#include "gLineup.h"
#include "gLagLens.h"
#include "gHudFeed.h"
#include "gHudChat.h"
#include "eCamera.h"
#include "ePlayer.h"
#include "ePlatform.h"
#include "eTeam.h"
#include "eSound.h"
#include "eTimer.h"
#include "eVoter.h"
#include "nAuthentication.h"
#include "nNetwork.h"
#include "rSDL.h"
#include "tConfiguration.h"
#include "tConsole.h"
#include "tDirectories.h"
#include "tResourceManager.h"
#include "tLocale.h"
#include "tString.h"
#include "tSysTime.h"
#include "uInput.h"

#include "uKeyCodes.h"
#include "gKeyLayout.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#else
#define EMSCRIPTEN_KEEPALIVE
#endif

// the page's key names and the game's numbers: the desktop client's follow the player's layout as its key events do
// (gKeyLayout.h), the browser's are the US table on both sides
#if !defined( __EMSCRIPTEN__ ) && defined( AA_SDL3 )
#define PAGE_KEY_SYM( code ) gKeyLayoutSymFromCode( code )
#define PAGE_KEY_CODE( sym ) gKeyLayoutCodeFromSym( sym )
#else
#define PAGE_KEY_SYM( code ) su_KeySymFromCode( code )
#define PAGE_KEY_CODE( sym ) su_KeyCodeFromSym( sym )
#endif

#include <algorithm>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

namespace
{

// --- JSON helpers --------------------------------------------------------------------------

std::string JsonString( char const * text )
{
    std::string out = "\"";
    for ( unsigned char const * c = reinterpret_cast< unsigned char const * >( text ); *c; ++c )
    {
        switch ( *c )
        {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if ( *c < 0x20 || *c >= 0x80 )
            {
                // control characters and the game's Latin-1 upper half
                char buffer[8];
                snprintf( buffer, sizeof( buffer ), "\\u%04x", static_cast< unsigned int >( *c ) );
                out += buffer;
            }
            else
                out += static_cast< char >( *c );
        }
    }
    out += "\"";
    return out;
}

std::string JsonString( std::string const & text )
{
    return JsonString( text.c_str() );
}

std::string JsonString( tString const & text )
{
    return JsonString( static_cast< char const * >( text ) );
}

std::string JsonBool( bool b )
{
    return b ? "true" : "false";
}

//! items the page never reads: PASSWORD writes the saved, scrambled server passwords
static bool HiddenFromPage( char const * name )
{
    return name && strcmp( name, "PASSWORD" ) == 0;
}

//! a held item's saved text (tConfItemBase::Hold, the value user.cfg keeps): ",\"saved\":..." or nothing
static std::string SavedJson( tString const & name )
{
    std::string held;
    return tConfItemBase::HeldText( name, held ) ? ",\"saved\":" + JsonString( held ) : std::string();
}

//! UTF-8 from the page -> the game's Latin-1 (other characters become '?')
tString FromUtf8( char const * text )
{
    tString out;
    unsigned char const * c = reinterpret_cast< unsigned char const * >( text );
    while ( *c )
    {
        unsigned int code = *c;
        int extra = 0;
        if ( code >= 0xf0 ) { code &= 0x07; extra = 3; }
        else if ( code >= 0xe0 ) { code &= 0x0f; extra = 2; }
        else if ( code >= 0xc0 ) { code &= 0x1f; extra = 1; }
        ++c;
        for ( int i = 0; i < extra && *c; ++i, ++c )
            code = ( code << 6 ) | ( *c & 0x3f );
        if ( code < 0x100 )
            out << static_cast< char >( code );
        else
            out << '?';
    }
    return out;
}

//! the query results live here until the next query
std::string & Result()
{
    static std::string result;
    return result;
}

char const * Return( std::string const & json )
{
    Result() = json;
    return Result().c_str();
}

void Emit( char const * type, std::string const & json )
{
    gBrowserHostEmit( type, json );
}

void EmitError( std::string const & what )
{
    Emit( "error", "{\"text\":" + JsonString( what ) + "}" );
}

// --- state ---------------------------------------------------------------------------------

char const * StateName( gBrowserState state )
{
    switch ( state )
    {
    case gBrowser_Idle: return "idle";
    case gBrowser_Connecting: return "connecting";
    case gBrowser_Syncing: return "syncing";
    case gBrowser_Playing: return "playing";
    case gBrowser_Disconnected: return "disconnected";
    case gBrowser_Fetching: return "fetching";
    case gBrowser_Local: return "local";
    case gBrowser_Scene: return "scene";
    case gBrowser_Replay: return "replay";
    }
    return "idle";
}

// the deaths this client saw per player (gBrowserApiCycleDied), for the score table: the server
// sends no count, but every death comes to a client as its cycle's sync. By the player object, not
// its id (a local game's are all 0); a player who left is dropped (PlayersJson). Cleared when the
// session ends, and when the scores went back to 0 (a new match: the client is not told of one)
std::map< ePlayerNetID const *, int > sg_deaths;
// points on the board since the deaths were last cleared
bool sg_scoresSeen = false;

std::string PlayerJson( ePlayerNetID const * p )
{
    std::string json = "{";
    json += "\"id\":" + std::to_string( p->ID() );
    json += ",\"name\":" + JsonString( p->GetName() );
    json += ",\"coloredName\":" + JsonString( p->GetColoredName() );
    json += ",\"color\":[" + std::to_string( p->r ) + "," + std::to_string( p->g ) + "," + std::to_string( p->b ) + "]";
    // the colour its cycle is drawn in, 0..255: in a team the player's own blended with the team's
    int const draw = gHudDrawColour( p );
    json += ",\"drawColor\":[" + std::to_string( draw >> 16 ) + "," + std::to_string( ( draw >> 8 ) & 255 ) + "," + std::to_string( draw & 255 ) + "]";
    json += ",\"score\":" + std::to_string( p->Score() );
    eTeam const * team = p->CurrentTeam();
    json += ",\"team\":" + ( team ? JsonString( team->Name() ) : std::string( "null" ) );
    json += ",\"teamId\":" + ( team ? std::to_string( team->ID() ) : std::string( "null" ) );
    eTeam const * next = p->NextTeam();
    json += ",\"nextTeamId\":" + ( next ? std::to_string( next->ID() ) : std::string( "null" ) );
    // the team's own score (in Fortress also round wins and the zone), not the sum of its players'
    json += ",\"teamScore\":" + ( team ? std::to_string( team->Score() ) : std::string( "null" ) );
    std::map< ePlayerNetID const *, int >::const_iterator deaths = sg_deaths.find( p );
    json += ",\"deaths\":" + std::to_string( deaths == sg_deaths.end() ? 0 : deaths->second );
    json += ",\"ping\":" + std::to_string( static_cast< int >( p->ping * 1000 ) );
    json += ",\"local\":" + JsonBool( p->Owner() == sn_myNetID && p->IsHuman() );
    // an AI player (gAIPlayer has its own network class, so clients know it too)
    json += ",\"bot\":" + JsonBool( !p->IsHuman() );
    // riding now (the score table's Alive column): false while dead, waiting to respawn, or spectating
    eNetGameObject * object = p->Object();
    json += ",\"alive\":" + JsonBool( object && object->Alive() );
    json += ",\"spectating\":" + JsonBool( p->IsSpectating() );
    json += ",\"suspended\":" + JsonBool( const_cast< ePlayerNetID * >( p )->IsSuspended() );
    json += ",\"chatting\":" + JsonBool( p->IsChatting() );
    json += ",\"active\":" + JsonBool( p->IsActive() );
    json += "}";
    return json;
}

std::string PlayersJson()
{
    for ( std::map< ePlayerNetID const *, int >::iterator i = sg_deaths.begin(); i != sg_deaths.end(); )
    {
        ePlayerNetID const * p = i->first;
        bool here = false;
        for ( int j = 0; j < se_PlayerNetIDs.Len() && !here; ++j )
            here = se_PlayerNetIDs(j) == p;
        if ( here )
            ++i;
        else
            sg_deaths.erase( i++ );
    }
    std::string json = "[";
    for ( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
    {
        if ( i )
            json += ",";
        json += PlayerJson( se_PlayerNetIDs(i) );
    }
    json += "]";
    return json;
}

// the cycle the first local player's camera follows (its own, or the one it watches while dead or
// spectating), as the HUD's gauges read it: speed in m/s, the rubber it used and the most it may
// use (CYCLE_RUBBER), the rubber malus (extra use from grinding, 0 without), the brake reservoir
// (1 full, 0 empty) and whether it brakes; null without one
std::string CycleJson()
{
    ePlayer * config = ePlayer::PlayerConfig( 0 );
    if ( !config )
        return "null";
    gCycle const * cycle = NULL;
    if ( config->cam )
        cycle = dynamic_cast< gCycle const * >( config->cam->Center() );
    eNetGameObject const * own = config->netPlayer ? config->netPlayer->Object() : NULL;
    if ( !cycle )
        cycle = dynamic_cast< gCycle const * >( own );
    if ( !cycle )
        return "null";
    std::string json = "{";
    json += "\"own\":" + JsonBool( own && own == cycle );
    json += ",\"alive\":" + JsonBool( cycle->Alive() );
    json += ",\"speed\":" + std::to_string( cycle->Speed() );
    json += ",\"rubber\":" + std::to_string( cycle->GetRubber() );
    json += ",\"rubberMax\":" + std::to_string( sg_rubberCycle );
    json += ",\"rubberMalus\":" + std::to_string( cycle->GetRubberMalus() );
    json += ",\"brake\":" + std::to_string( cycle->GetBrakingReservoir() );
    json += ",\"braking\":" + JsonBool( cycle->GetBraking() != 0 );
    REAL respawnIn = 0;
    json += ",\"respawnIn\":" + ( sg_RespawnIn( config->netPlayer, respawnIn ) ? std::to_string( respawnIn ) : std::string( "null" ) );
    json += "}";
    return json;
}

std::string StateJson()
{
    gBrowserState const state = gBrowserGetState();
    std::string json = "{";
    json += "\"state\":" + JsonString( StateName( state ) );
    json += ",\"reason\":" + JsonString( gBrowserLastReason() );
    json += ",\"url\":" + JsonString( gBrowserUrl() );
    // since when the client records the round (RECORD_LOCAL), a game time, and its recordRound event's unixTime; null:
    // it records none now
    bool const recording = gRecordLocal::On() && gRecordLocal::RecordingRound() >= 0;
    json += ",\"recordSince\":" + ( recording ? std::to_string( gRecordLocal::RecordingSince() ) : std::string( "null" ) );
    json += ",\"recordUnix\":" + ( recording ? std::to_string( gRecordLocal::RecordingUnix() ) : std::string( "null" ) );
    // why none is, for the clip key's note: "off", "between" (rounds), "dropped"; null while one is
    char const * const notRecording = recording ? 0 : gRecordLocal::NotRecordingWhy();
    json += ",\"recordWhy\":" + ( notRecording ? JsonString( notRecording ) : std::string( "null" ) );
    // the player whose cycle the first local player's camera follows while it is not their own (spectating, or dead):
    // the clip key's FOLLOW; null else
    {
        ePlayer * config = ePlayer::PlayerConfig( 0 );
        gCycle const * cycle = config && config->cam ? dynamic_cast< gCycle const * >( config->cam->Center() ) : NULL;
        eNetGameObject const * own = config && config->netPlayer ? config->netPlayer->Object() : NULL;
        ePlayerNetID const * watched = cycle && cycle != own ? cycle->Player() : NULL;
        json += ",\"watching\":" + ( watched ? std::to_string( watched->ID() ) : std::string( "null" ) );
        // how long ago (game seconds) that player's own cycle died, null while it lives or with none: a clip pressed
        // soon after a death still follows the player who pressed (clipsModel.ts pressNames). A dead cycle is no longer
        // moved, so its last time is its death's
        bool const dead = own && !own->Alive();
        json += ",\"deadFor\":" + ( dead ? std::to_string( std::max( 0.0, double( se_GameTime() - own->LastTime() ) ) ) : std::string( "null" ) );
    }
    // the selected candidate pair, JSON.stringify'd by the transport glue from the browser's stats
    json += ",\"ice\":" + ( gBrowserIceRoute().empty() ? std::string( "null" ) : gBrowserIceRoute() );
#ifdef __EMSCRIPTEN__
    json += ",\"resource\":" + ( state == gBrowser_Fetching ? JsonString( tResourceManager::BrowserPrefetchFile() ) : std::string( "null" ) );
#else
    json += ",\"resource\":null"; // the desktop client fetches a map inside the frame
#endif
    json += ",\"netstate\":" + std::to_string( static_cast< int >( sn_GetNetState() ) );
    bool const client = sn_GetNetState() == nCLIENT;
    json += ",\"ping\":" + ( client ? std::to_string( static_cast< int >( sn_Connections[0].ping.GetPing() * 1000 ) ) : std::string( "null" ) );
    if ( se_mainGameTimer )
    {
        json += ",\"gametime\":" + std::to_string( se_GameTime() );
        json += ",\"fps\":" + std::to_string( static_cast< int >( se_mainGameTimer->FPS() ) );
        json += ",\"synced\":" + JsonBool( se_mainGameTimer->IsSynced() );
    }
    else
    {
        json += ",\"gametime\":null,\"fps\":null,\"synced\":false";
    }
    // the seconds until a respawn game's held first cycle comes (sg_JoinIn), null when none is due
    ePlayer * config = ePlayer::PlayerConfig( 0 );
    REAL joinIn = 0;
    json += ",\"joinIn\":" + ( config && sg_JoinIn( config->netPlayer, joinIn ) ? std::to_string( joinIn ) : std::string( "null" ) );
    json += ",\"authPending\":" + JsonBool( nAuthentication::PasswordRequestPending() );
    json += ",\"sceneState\":" + std::to_string( gSceneState() );
    json += ",\"sceneTransitioning\":" + JsonBool( gSceneTransitioning() );
    json += ",\"players\":" + PlayersJson();
    json += "}";
    return json;
}

// --- votes ---------------------------------------------------------------------------------

void VoteVisitor( int id, tString const & description, tString const & details, void * context )
{
    std::string & json = *static_cast< std::string * >( context );
    if ( json.size() > 1 )
        json += ",";
    json += "{\"id\":" + std::to_string( id ) + ",\"description\":" + JsonString( description )
          + ",\"details\":" + JsonString( details ) + "}";
}

std::string VotesJson()
{
    std::string json = "[";
    if ( sn_GetNetState() == nCLIENT )
        se_BrowserVisitVotes( &VoteVisitor, &json );
    json += "]";
    return json;
}

// --- hooks ---------------------------------------------------------------------------------

void ConsoleLine( tString const & line )
{
    Emit( "console", "{\"line\":" + JsonString( line ) + ",\"text\":" + JsonString( tColoredString::RemoveColors( line ) ) + "}" );
}

void ChatLine( ePlayerNetID * p, tString const & line )
{
    // the console's copies of this chat line: a bug report keeps none of its words (tRecentLines)
    tRecentLines::Engine().NoteChat( std::string( static_cast< char const * >( line ) ) );
    // the line as the console shows it ("name: text\n" with colors); the name
    // is separate so the page can format it its own way
    std::string trimmed( static_cast< char const * >( line ) );
    while ( !trimmed.empty() && trimmed[trimmed.size()-1] == '\n' )
        trimmed.erase( trimmed.size()-1 );
    std::string json = "{\"line\":" + JsonString( trimmed ) + ",\"text\":" + JsonString( tColoredString::RemoveColors( trimmed.c_str() ) );
    if ( p )
        json += ",\"playerId\":" + std::to_string( p->ID() ) + ",\"name\":" + JsonString( p->GetName() ) + ",\"local\":" + JsonBool( p->Owner() == sn_myNetID && p->IsHuman() );
    else
        json += ",\"playerId\":null,\"name\":null,\"local\":false";
    // the round the client records now (gRecordLocal.h), so the page keeps the line with it
    if ( gRecordLocal::On() )
    {
        int const round = gRecordLocal::RecordingRound();
        json += ",\"gameTime\":" + std::to_string( se_GameTime() ) + ",\"recordRound\":" + ( round >= 0 ? std::to_string( round ) : std::string( "null" ) );
    }
    json += "}";
    Emit( "chat", json );
    // the game's own feed leaves the console copy of a chat line alone, as the page does
    gHudFeedChat( tString( trimmed.c_str() ) );
    // and the game's own chat lines (INTERFACE_CHAT 2) show it
    gHudChatSay( p, tString( trimmed.c_str() ) );
}

// a round the client recorded (gRecordLocal.h): its record file, base64, and what the page lists it by
std::string Base64( std::vector< uint8_t > const & bytes )
{
    static char const digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve( ( bytes.size() + 2 ) / 3 * 4 );
    for ( size_t i = 0; i < bytes.size(); i += 3 )
    {
        uint32_t n = uint32_t( bytes[i] ) << 16;
        if ( i + 1 < bytes.size() )
            n |= uint32_t( bytes[ i + 1 ] ) << 8;
        if ( i + 2 < bytes.size() )
            n |= bytes[ i + 2 ];
        out += digits[ ( n >> 18 ) & 63 ];
        out += digits[ ( n >> 12 ) & 63 ];
        out += i + 1 < bytes.size() ? digits[ ( n >> 6 ) & 63 ] : '=';
        out += i + 2 < bytes.size() ? digits[ n & 63 ] : '=';
    }
    return out;
}

void RecordRound( gRecordLocal::Finished const & r )
{
    std::string json = "{\"serial\":" + std::to_string( r.serial ) + ",\"unixTime\":" + std::to_string( r.unixTime );
    json += ",\"map\":" + JsonString( r.map ) + ",\"server\":\"\",\"address\":" + JsonString( gBrowserUrl() );
    json += ",\"self\":{\"id\":" + ( r.haveSelf ? std::to_string( r.selfId ) : std::string( "null" ) );
    json += ",\"name\":" + JsonString( r.selfName ) + ",\"score\":" + ( r.haveSelf ? std::to_string( r.selfScore ) : std::string( "null" ) );
    json += ",\"team\":" + ( r.selfTeam.empty() ? std::string( "null" ) : JsonString( r.selfTeam ) );
    json += ",\"spectating\":" + JsonBool( r.spectating ) + "}";
    json += ",\"start\":" + std::to_string( r.start ) + ",\"end\":" + std::to_string( r.end );
    json += ",\"joined\":" + JsonBool( r.joined ) + ",\"ended\":" + JsonBool( r.ended ) + ",\"running\":" + JsonBool( r.running );
    json += ",\"winner\":" + ( r.winner.empty() ? std::string( "null" ) : JsonString( r.winner ) );
    json += ",\"players\":" + std::to_string( r.players ) + ",\"bytes\":\"" + Base64( r.bytes ) + "\"";
    // the round's view file (RECORD_LOCAL_VIEW 1), only when it has views
    if ( !r.view.empty() )
        json += ",\"view\":\"" + Base64( r.view ) + "\"";
    json += "}";
    Emit( "recordRound", json );
}

void ChatOpen( tString const & prefill )
{
    Emit( "chatOpen", "{\"prefill\":" + JsonString( prefill ) + "}" );
}

// the server asked for a password (ePlayer.cpp's PasswordCallback deferred
// the answer): the page shows its login form. No password crosses here.
void AuthRequest( tString const & username, tString const & message, tString const & method, bool failed )
{
    gBrowserLog( "login request for user " + std::string( username ) + ( failed ? " (last attempt failed)" : "" ) );
    int const store = ePlayer::BrowserAuthStore();
    Emit( "authRequest", "{\"username\":" + JsonString( username ) + ",\"serverMessage\":" + JsonString( tColoredString::RemoveColors( message ) )
        + ",\"method\":" + JsonString( method ) + ",\"failed\":" + JsonBool( failed )
        // the player typed /login a moment ago (any chat or the Console, ePlayer.cpp): the form opens on the password
        + ",\"asked\":" + JsonBool( se_loginTypedAt >= 0 && tSysTimeFloat() - se_loginTypedAt < 60 )
        // the desktop client's OS password store: can it keep this login, and does it keep one (authStored() answers)
        + ",\"canRemember\":" + JsonBool( store >= 0 ) + ",\"stored\":" + JsonBool( store > 0 ) + "}" );
}

bool Message( tOutput const & title, tOutput const & body, REAL timeout )
{
    tString t( title ), b( body );
    Emit( "message", "{\"title\":" + JsonString( tColoredString::RemoveColors( t ) ) + ",\"body\":" + JsonString( tColoredString::RemoveColors( b ) )
        + ",\"timeout\":" + std::to_string( timeout ) + "}" );
    return gBrowserMessage( title, body, timeout );
}

//! the local player's network object, NULL when not in a game
ePlayerNetID * LocalPlayer()
{
    // the configured first player's object is the authoritative answer; the
    // scan below is the fallback while it is being (re)created
    ePlayer * config = ePlayer::PlayerConfig( 0 );
    if ( config && bool( config->netPlayer ) && config->netPlayer->Owner() == sn_myNetID )
        return config->netPlayer;
    for ( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
    {
        ePlayerNetID * p = se_PlayerNetIDs(i);
        if ( p->Owner() == sn_myNetID && p->pID >= 0 )
            return p;
    }
    return NULL;
}

// --- change detection ----------------------------------------------------------------------

std::string sg_lastPlayers, sg_lastVotes;
double sg_nextCheck = 0;

// the `round` event: whether the last round event said a round is in play
bool sg_roundInPlay = false;

#ifndef __EMSCRIPTEN__
// the `firstTurn` event (the desktop client): the local player's first turn in a network game, once per session. The page
// is hidden while the game runs, so it never sees the turn key (App.tsx first_turn). A turn is the own cycle's winding
// number changed since the cycle was first seen alive; a new round forgets the cycle
gCycle const * sg_turnCycle = NULL;
int sg_turnWinding = 0;
bool sg_turnSent = false;

void FirstTurnFrame()
{
    if ( sg_BrowserConnectPhase() != 5 )
    {
        sg_turnCycle = NULL;
        sg_turnSent = false;
        return;
    }
    if ( sg_turnSent )
        return;
    ePlayerNetID * player = LocalPlayer();
    gCycle const * cycle = player ? dynamic_cast< gCycle const * >( player->Object() ) : NULL;
    if ( !cycle || !cycle->Alive() )
    {
        sg_turnCycle = NULL;
        return;
    }
    if ( cycle != sg_turnCycle )
    {
        sg_turnCycle = cycle;
        sg_turnWinding = cycle->WindingNumber();
        return;
    }
    if ( cycle->WindingNumber() == sg_turnWinding )
        return;
    sg_turnSent = true;
    Emit( "firstTurn", "{}" );
}
#endif

// no player in the game and no team has a point: a match starts, or nobody scored yet. A player out of the game (spectating,
// or on no team: a pickup's waiting players) may keep the points of an earlier match
bool NoScores()
{
    for ( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
    {
        ePlayerNetID const * p = se_PlayerNetIDs(i);
        if ( p->Score() != 0 && !p->IsSpectating() && p->CurrentTeam() )
            return false;
    }
    for ( int i = 0; i < eTeam::teams.Len(); ++i )
        if ( eTeam::teams(i)->Score() != 0 )
            return false;
    return true;
}

// every frame: the game's entries into and exits from play (queued by gGame::SetState, so a
// standalone game that sets up the next round within one frame is not missed) become
// `round` events while the session runs, one per transition, alternating; a session that
// ends drops what is queued and ends silently
void RoundFrame()
{
    bool const session = sg_BrowserConnectPhase() == 5 || sg_BrowserLocalRunning();
    if ( !session )
    {
        sg_BrowserClearRoundEvents();
        sg_roundInPlay = false;
        sg_deaths.clear();
        sg_scoresSeen = false;
        // the game feed the desktop client draws (gHudFeed.cpp): the session's lines go with it
        gHudFeedClear();
        return;
    }
    // the deaths start again when the scores went back to 0: a new match. Every frame, not at a round's start: the reset
    // can come after the new match's first round started, and then the deaths were never cleared (a pickup room)
    if ( !NoScores() )
        sg_scoresSeen = true;
    else if ( sg_scoresSeen )
    {
        sg_deaths.clear();
        sg_scoresSeen = false;
    }
    bool started = false;
    while ( sg_BrowserTakeRoundEvent( started ) )
    {
        if ( started == sg_roundInPlay )
            continue;
        sg_roundInPlay = started;
#ifndef __EMSCRIPTEN__
        if ( started )
            sg_turnCycle = NULL;
#endif
        Emit( "round", started ? "{\"state\":\"started\"}" : "{\"state\":\"ended\"}" );
    }
}

}

// *******************************************************************************************
// hooks the loop calls (gBrowser.cpp)
// *******************************************************************************************

// the server moves this client to another room (contract section 3, "Moving players"): the
// page leaves and follows; the client itself does nothing else
static void MoveNotice( ePlatformMoveNotice const & notice )
{
    Emit( "move", "{\"moveId\":" + JsonString( notice.moveId ) + ",\"serverId\":" + JsonString( notice.serverId )
        + ",\"name\":" + JsonString( notice.name ) + ",\"signalUrl\":" + JsonString( notice.signalUrl )
        + ",\"reason\":" + JsonString( notice.reason ) + "}" );
}

// the next round's lineup: the page's LINEUP view. The room sends it on every
// change; a new connection has none until its room sends one
static bool sg_lineupOn = false;

static void LineupState( gLineup::State const & state )
{
    sg_lineupOn = state.on;
    Emit( "lineup", gLineup::Json( state ) );
}

static void LineupLoginLogout()
{
    if ( nCallbackLoginLogout::User() != 0 || !sg_lineupOn )
        return;
    sg_lineupOn = false;
    Emit( "lineup", gLineup::Json( gLineup::State() ) );
}
static nCallbackLoginLogout sg_lineupLoginLogout( &LineupLoginLogout );

// the console's scroll keys (MESS_UP/MESS_DOWN/MESS_END) page through the page's chat lines
static void ChatScroll( int dir )
{
    Emit( "chatScroll", std::string( "{\"dir\":" ) + ( dir < 0 ? "\"up\"" : dir > 0 ? "\"down\"" : "\"end\"" ) + "}" );
}

// a key bound to CONTROL_n was pressed: the page runs the player's control
static void Control( int n )
{
    Emit( "control", "{\"n\":" + std::to_string( n ) + "}" );
}

void gBrowserApiInit()
{
    tConsole::RegisterLineCallback( &ConsoleLine );
    se_browserControlHook = &Control;
    tConsole::RegisterMessageCallback( &Message );
    se_browserChatHook = &ChatLine;
    // a bug report's lines: the copy of a private message this computer's player sent is a chat line (tRecentLines)
    tRecentLines::Engine().SetOwnNames( &gHudChatLocalNames );
    gRecordLocal::SetSink( &RecordRound );
#ifdef __EMSCRIPTEN__
    se_browserChatOpenHook = &ChatOpen;
    se_browserAuthHook = &AuthRequest;
    su_browserMessScrollHook = &ChatScroll;
#else
    gBrowserApiApplyParts();
#endif

    // the page follows moves and the client shows route guides (message 383, gRouteGuide):
    // every server hears so once per connection (message 381)
    ePlatform::SetMoveCallback( &MoveNotice );
    ePlatform::SetRouteGuideCallback( &gRouteGuide::OnRouteGuide );
    gLineup::SetCallback( &LineupState );
#ifdef __EMSCRIPTEN__
    std::string const capabilities = std::string( ePLATFORM_CAPABILITY_MOVE ) + " " + ePLATFORM_CAPABILITY_ROUTE + " " + gVIEW_CAPABILITY + " " + gVIEW_INPUT_CAPABILITY + " " + gLineup::CAPABILITY;
#else
    // the desktop client: UTF-8 chat too, and it says what it is
    std::string const capabilities = std::string( ePLATFORM_CAPABILITY_UTF8 ) + " " + ePLATFORM_CAPABILITY_MOVE + " " + ePLATFORM_CAPABILITY_ROUTE + " " + ePLATFORM_CAPABILITY_DESKTOP + " " +
                                     gVIEW_CAPABILITY + " " + gVIEW_INPUT_CAPABILITY + " " + gLineup::CAPABILITY;
#endif
    ePlatform::SetClientCapabilities( tString( capabilities.c_str() ) );
}

// the page's chat panel is open (aa_set_chatting)
static bool sg_pageChatting = false;

void gBrowserApiReady()
{
    // a new page has no chat panel open: a page that went away with its panel open must not leave the chat flag on
    if ( sg_pageChatting )
    {
        sg_pageChatting = false;
        se_ChatState( ePlayerNetID::ChatFlags_Chat, false );
    }
    Emit( "ready", "{}" );
}

void gBrowserApiRequest( char const * event )
{
    Emit( event, "{}" );
}

void gBrowserApiStateChanged()
{
    Emit( "state", StateJson() );
}

// the attract scene reached a state, or started playing towards one
void gBrowserApiScene( int state, bool transitioning )
{
    Emit( "scene", "{\"state\":" + std::to_string( state ) + ",\"transitioning\":" + JsonBool( transitioning ) + "}" );
}

// a network session's handshake reached a step: "signalling" (the server answered over the
// signalling socket) or "ice" (the data channel is open); the page times its connect stages
// with these
void gBrowserApiHandshake( char const * step )
{
    Emit( "handshake", "{\"step\":" + JsonString( step ) + "}" );
}

// a cycle died (gCycle.cpp: the server's sync of it on a client, Kill() in a local game)
void gBrowserApiCycleDied( ePlayerNetID const * player )
{
    if ( player )
        ++sg_deaths[ player ];
}

int gBrowserApiDeaths( ePlayerNetID const * player )
{
    std::map< ePlayerNetID const *, int >::const_iterator deaths = sg_deaths.find( player );
    return deaths == sg_deaths.end() ? 0 : deaths->second;
}

bool gBrowserRoundInPlay()
{
    return sg_roundInPlay;
}

void gBrowserApiFrame()
{
    RoundFrame();
#ifndef __EMSCRIPTEN__
    FirstTurnFrame();
#endif
    sg_ReadyFrame();

    double const now = tRealSysTimeFloat();
    if ( now < sg_nextCheck )
        return;
    sg_nextCheck = now + 0.5;

    std::string players = PlayersJson();
    if ( players != sg_lastPlayers )
    {
        sg_lastPlayers = players;
        Emit( "players", "{\"players\":" + players + "}" );
    }

    std::string votes = VotesJson();
    if ( votes != sg_lastVotes )
    {
        sg_lastVotes = votes;
        Emit( "votes", "{\"votes\":" + votes + "}" );
    }
}

// *******************************************************************************************
// the exports (API.md)
// *******************************************************************************************

extern "C"
{

// ice: "" / NULL or {"iceServers": [...], "iceTransportPolicy": "relay"} (aa_api.js checks the shape)
EMSCRIPTEN_KEEPALIVE int aa_connect( char const * url, char const * ice )
{
    if ( gBrowserConnect( url ? url : "", ice ? ice : "" ) )
        return 1;
    EmitError( "connect: refused (a session is running, no URL, or the handshake could not start)" );
    return 0;
}

EMSCRIPTEN_KEEPALIVE void aa_disconnect()
{
    gBrowserDisconnect();
}

// the desktop client's "Local Game": standalone, AI opponents from aiplayers.cfg
EMSCRIPTEN_KEEPALIVE int aa_start_local()
{
    if ( gBrowserStartLocal() )
        return 1;
    EmitError( "startLocal: refused (a session is running)" );
    return 0;
}

EMSCRIPTEN_KEEPALIVE void aa_stop_local()
{
    gBrowserStopLocal();
}

// the attract scene: 1..4, played forward or backward one state at a time
EMSCRIPTEN_KEEPALIVE int aa_scene( int state )
{
    if ( gBrowserScene( state ) )
        return 1;
    EmitError( "scene: refused (a session is running, the state is out of range 1-5, or the map failed to load)" );
    return 0;
}

EMSCRIPTEN_KEEPALIVE void aa_scene_stop()
{
    gBrowserSceneStop();
}

// replays (gReplay.h, API.md "Replays"): one round of a game record at a time
EMSCRIPTEN_KEEPALIVE int aa_replay_load( uint8_t const * data, int size )
{
    std::string error;
    if ( size <= 0 || !gReplay::Load( data, size_t( size ), error ) )
    {
        EmitError( "replayLoad: " + ( size <= 0 ? std::string( "empty file" ) : error ) );
        return 0;
    }
    // the first round starts the replay
    if ( gReplay::StartWanted() && !gBrowserStartReplay() )
    {
        gReplay::Close();
        EmitError( "replayLoad: refused (a session is running)" );
        return 0;
    }
    return 1;
}

// a round's view file: the players' own views the page may show, for "mode": "player" of replayView
EMSCRIPTEN_KEEPALIVE int aa_replay_views( uint8_t const * data, int size )
{
    std::string error;
    if ( size <= 0 || !gReplay::LoadViews( data, size_t( size ), error ) )
    {
        EmitError( "replayViews: " + ( size <= 0 ? std::string( "empty file" ) : error ) );
        return 0;
    }
    return 1;
}

EMSCRIPTEN_KEEPALIVE void aa_replay_play()
{
    gReplay::Play();
}

EMSCRIPTEN_KEEPALIVE void aa_replay_pause()
{
    gReplay::Pause();
}

EMSCRIPTEN_KEEPALIVE void aa_replay_seek( double t )
{
    gReplay::Seek( t );
}

EMSCRIPTEN_KEEPALIVE void aa_replay_speed( double x )
{
    if ( gReplayWhatIf::DropInOn() && x != 1 )
    {
        EmitError( "replaySpeed: refused (a drop in runs at speed 1)" );
        return;
    }
    gReplay::Speed( x );
}

EMSCRIPTEN_KEEPALIVE void aa_replay_step( double seconds )
{
    gReplay::Step( seconds );
}

EMSCRIPTEN_KEEPALIVE char const * aa_replay_state()
{
    return Return( gReplay::StateJson() );
}

EMSCRIPTEN_KEEPALIVE int aa_replay_follow( int playerId )
{
    return gReplay::Follow( playerId ) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE int aa_replay_camera( char const * what )
{
    return gReplay::Camera( what ? what : "" ) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE void aa_replay_close()
{
    gReplay::Close();
}

// the round being recorded as it is now, as a recordRound event (running true); it goes on
EMSCRIPTEN_KEEPALIVE void aa_record_flush()
{
    gRecordLocal::Flush();
}

// a round held ready in a slot for a cut to it (gReplay.h Prepare, API.md "A round held ready"); t: the round time a
// cut goes to if it names none. size 0: the slot is emptied
EMSCRIPTEN_KEEPALIVE int aa_replay_prepare( uint8_t const * data, int size, int slot, double t )
{
    std::string error;
    if ( !gReplay::Prepare( size > 0 ? data : 0, size > 0 ? size_t( size ) : 0, slot, t, error ) )
    {
        EmitError( "replayPrepare: " + error );
        return 0;
    }
    return 1;
}

// the cut to the round held in a slot, at round time t (NaN: the time aa_replay_prepare was given)
EMSCRIPTEN_KEEPALIVE int aa_replay_swap( int slot, double t )
{
    std::string error;
    if ( !gReplay::Swap( slot, t, error ) )
    {
        EmitError( "replaySwap: " + error );
        return 0;
    }
    return 1;
}

// a drop in (API.md "Drop in"): the viewer drives a cycle of the replay. The request as JSON
EMSCRIPTEN_KEEPALIVE int aa_replay_dropin( char const * request )
{
    std::string error;
    if ( gReplayWhatIf::DropInStart( request ? request : "", error ) )
        return 1;
    EmitError( "replayDropIn: " + error );
    return 0;
}

// ends the drop in: its result as JSON (the dropInEnd event has it too), "null" without one
EMSCRIPTEN_KEEPALIVE char const * aa_replay_dropin_end()
{
    return Return( gReplayWhatIf::DropInEnd( "ended" ) );
}

// a round file's summary, read on its own: the replay is not touched
EMSCRIPTEN_KEEPALIVE char const * aa_replay_info( uint8_t const * data, int size )
{
    return Return( size > 0 ? gReplay::InfoJson( data, size_t( size ) ) : std::string( "null" ) );
}

EMSCRIPTEN_KEEPALIVE int aa_replay_view( char const * spec )
{
    return gReplay::View( spec ? spec : "" ) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE void aa_replay_fly( int hasMove, double forward, double right, double up, double yaw, double pitch, int fast )
{
    gReplay::Fly( hasMove != 0, forward, right, up, yaw, pitch, fast );
}

// a glance key of the viewer went down (down 1) or up (0): 0 forward, 1 back, 2 right, 3 left (API.md "replayGlance")
EMSCRIPTEN_KEEPALIVE int aa_replay_glance( int key, int down )
{
    return gReplay::Glance( key, down != 0 ) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE char const * aa_get_state()
{
    return Return( StateJson() );
}

EMSCRIPTEN_KEEPALIVE char const * aa_get_players()
{
    return Return( PlayersJson() );
}

EMSCRIPTEN_KEEPALIVE char const * aa_get_cycle()
{
    return Return( CycleJson() );
}

// the lag lens (gLagLens.h): the own cycle's last 30 s now and the snapshots kept (API.md getLagRing)
EMSCRIPTEN_KEEPALIVE char const * aa_get_lag_ring()
{
    return Return( gLagLens::Json() );
}

// turns the first local player's cycle `count` times (1 a single turn, 2 a double: two turns the
// cycle queues as it would two quick presses), left for dir < 0, right otherwise, exactly as its
// turn keys do whatever they are bound to (ePlayer::Act: nothing during chat, before the round or
// without a living cycle); the page's touch buttons. Returns how many turns were taken
EMSCRIPTEN_KEEPALIVE int aa_turn( int dir, int count )
{
    ePlayer * config = ePlayer::PlayerConfig( 0 );
    if ( !config )
        return 0;
    uActionPlayer * action = dir < 0 ? &eGameObject::se_turnLeft : &eGameObject::se_turnRight;
    int taken = 0;
    for ( int i = 0; i < count && i < 2; ++i )
        if ( config->Act( action, 1 ) )
            ++taken;
    return taken;
}

// holds (on) or lets go of (off) the first local player's brake, as its brake key's press and
// release do (ePlayer::Act); the page's touch brake. Returns whether the cycle took it
EMSCRIPTEN_KEEPALIVE int aa_brake( int on )
{
    ePlayer * config = ePlayer::PlayerConfig( 0 );
    if ( !config )
        return 0;
    return config->Act( &gCycle::s_brake, on ? 1 : 0 ) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE int aa_chat( char const * text )
{
    ePlayerNetID * me = LocalPlayer();
    if ( !me || sn_GetNetState() != nCLIENT )
    {
        EmitError( "chat: not in a game" );
        return 0;
    }
    // UTF-8 as typed in a room that carries it (setChatUtf8), else folded to Latin-1
    tString say = se_chatWritesUtf8 ? tString( text ? text : "" ) : FromUtf8( text ? text : "" );
    if ( say.Len() <= 1 )
        return 0;
    me->Chat( say );
    return 1;
}

// the page says whether the room carries UTF-8 chat (an official room): chat() then
// sends what was typed as UTF-8, so Korean, Chinese and Japanese get through; off, it is folded
// to Latin-1 (characters above U+00FF become '?') as every 0.2.9 server expects
EMSCRIPTEN_KEEPALIVE void aa_set_chat_utf8( int on )
{
    se_chatWritesUtf8 = on != 0;
}

// the page draws the score table: the canvas one is no longer drawn, and every show or hide
// (the SCORE key, a round's end, a new round) is a "scores" event instead
static void ScoresShown( bool show )
{
    Emit( "scores", "{\"show\":" + JsonBool( show ) + "}" );
}

static bool sg_pageScoresAsked = false;

EMSCRIPTEN_KEEPALIVE void aa_set_page_scores( int on )
{
    sg_pageScoresAsked = on != 0;
#ifdef __EMSCRIPTEN__
    se_browserScoresHook = on ? &ScoresShown : NULL;
#else
    gBrowserApiApplyParts();
#endif
}

EMSCRIPTEN_KEEPALIVE void aa_set_chatting( int chatting )
{
    // what the native chat line does while open: the other players see it
    sg_pageChatting = chatting != 0;
    se_ChatState( ePlayerNetID::ChatFlags_Chat, chatting != 0 );
}

EMSCRIPTEN_KEEPALIVE int aa_console( char const * line )
{
    if ( !line || !*line )
        return 0;
    // like "/console" in the chat line: owner level, one or more lines
    tCurrentAccessLevel level( tAccessLevel_Owner, true );
    tString text = FromUtf8( line );
    std::stringstream s( static_cast< char const * >( text ) );
    tConfItemBase::LoadAll( s );
    if ( sn_GetNetState() == nCLIENT )
        ePlayerNetID::Update();
    return 1;
}

EMSCRIPTEN_KEEPALIVE char const * aa_get_config( char const * name )
{
    tString key( name ? name : "" );
    tToUpper( key );
    tConfItemBase::tConfItemMap const & map = tConfItemBase::GetConfItemMap();
    tConfItemBase::tConfItemMap::const_iterator found = map.find( key );
    if ( found == map.end() || HiddenFromPage( key ) )
        return Return( "null" );

    tConfItemBase * item = found->second;
    std::ostringstream value;
    item->WriteVal( value );
    std::string json = "{\"name\":" + JsonString( key ) + ",\"value\":" + JsonString( value.str() );
    json += ",\"savable\":" + JsonBool( ( item->Save() && item->CanSave() ) || gBrowserSettingKept( key ) );
    json += ",\"writable\":" + JsonBool( item->Writable() );
    json += ",\"requiredLevel\":" + JsonString( tCurrentAccessLevel::GetName( item->GetRequiredLevel() ) );
    json += SavedJson( key );
    json += "}";
    return Return( json );
}

EMSCRIPTEN_KEEPALIVE int aa_set_config( char const * name, char const * value )
{
    tString key( name ? name : "" );
    tToUpper( key );
    tConfItemBase::tConfItemMap const & map = tConfItemBase::GetConfItemMap();
    if ( map.find( key ) == map.end() )
    {
        EmitError( "setConfig: unknown item " + std::string( key ) );
        return 0;
    }
    // the sound device settings: the native sound menu reopens the device when
    // it closes (se_SoundMenu); without the same here a change from the page
    // only took effect at the next start
    bool const sound = key == "SOUND_QUALITY" || key == "SOUND_CHANNELS";
    tConfItemBase * item = map.find( key )->second;
    std::ostringstream before;
    item->WriteVal( before );
    tCurrentAccessLevel level( tAccessLevel_Owner, true );
    tString line( key );
    line << " " << FromUtf8( value ? value : "" ) << "\n";
    std::stringstream s( static_cast< char const * >( line ) );
    // the page's own settings (its sheets, the replay's look, the home menu's background) are no news for the console:
    // "X changed from a to b" lines stayed on the game's console overlay into the next game
    bool const printChange = tConfItemBase::printChange;
    tConfItemBase::printChange = false;
    tConfItemBase::LoadLine( s );
    tConfItemBase::printChange = printChange;
    std::ostringstream after;
    item->WriteVal( after );
    bool const changed = after.str() != before.str();
    if ( sound && changed )
    {
        se_SoundExit();
        se_SoundInit();
    }
    // what the player menu does on exit: name/color changes go out now, not at
    // the next round. Only for a change, and only in the game: during the login or
    // the sync (a page handler of a state event) it re-entered the login, which then
    // froze the page until the server timed the player out; the game's start sends
    // the players anyway
    gBrowserState const state = gBrowserGetState();
    if ( changed && sn_GetNetState() == nCLIENT && ( state == gBrowser_Playing || state == gBrowser_Fetching ) )
        ePlayerNetID::Update();
    return 1;
}

EMSCRIPTEN_KEEPALIVE char const * aa_list_config( char const * prefix )
{
    tString key( prefix ? prefix : "" );
    tToUpper( key );
    std::string json = "[";
    bool first = true;
    tConfItemBase::tConfItemMap const & map = tConfItemBase::GetConfItemMap();
    for ( tConfItemBase::tConfItemMap::const_iterator i = map.begin(); i != map.end(); ++i )
    {
        if ( key.Len() > 1 && strncmp( i->first, key, key.Len()-1 ) != 0 )
            continue;
        tConfItemBase * item = i->second;
        if ( !item->CanSave() || HiddenFromPage( i->first ) )
            continue; // commands (tConfItemFunc), not values; the stored passwords
        std::ostringstream value;
#ifndef __EMSCRIPTEN__
        // the desktop page's mirror starts from this list: the player's own values, not the attract scene's overrides,
        // as gBrowserApiConfigChanges tells them later (the mirror is the page's exportConfig, and the account sync's)
        int own = 0;
        if ( gSceneOwnLook( i->first, own ) )
            value << own;
        else
#endif
            item->WriteVal( value );
        if ( !first )
            json += ",";
        first = false;
        json += "{\"name\":" + JsonString( i->first ) + ",\"value\":" + JsonString( value.str() )
              + ",\"savable\":" + JsonBool( item->Save() || gBrowserSettingKept( i->first ) ) + ",\"writable\":" + JsonBool( item->Writable() ) + SavedJson( i->first ) + "}";
    }
    json += "]";
    return Return( json );
}

EMSCRIPTEN_KEEPALIVE void aa_save_config()
{
    gBrowserPersistSave();
}

// who holds: "profile" a settings profile, kept through a game start; anything else the page's own
static tConfItemBase::Holder PageHolder( char const * kind )
{
    return kind && std::string( kind ) == "profile" ? tConfItemBase::Hold_Profile : tConfItemBase::Hold_Page;
}

// the holds as API.md describes them: 2 = holds of any order keep the saved value, releaseConfig(name, kind, true)
// restores, getConfig tells `saved`, restoreHolds(kind)
EMSCRIPTEN_KEEPALIVE int aa_hold_version()
{
    return 2;
}

// a value the page sets for a while (a replay's HUD and look): user.cfg keeps the value it has now until
// aa_release_config, or until a game starts (gBrowserConnect, gBrowserStartLocal put it back then). Plain setConfig
// calls change the value meanwhile, the saved one stays. A profile's hold (kind "profile") outlasts a game start
EMSCRIPTEN_KEEPALIVE int aa_hold_config( char const * name, char const * kind )
{
    tString key( name ? name : "" );
    tToUpper( key );
    if ( HiddenFromPage( key ) )
        return 0;
    return tConfItemBase::Hold( key, PageHolder( kind ) ) ? 1 : 0;
}

// restore: the value from before the hold goes back live (only if no hold came after this one: else that one gets it)
EMSCRIPTEN_KEEPALIVE void aa_release_config( char const * name, char const * kind, int restore )
{
    if ( restore )
        tConfItemBase::Restore( tString( name ? name : "" ), PageHolder( kind ) );
    else
        tConfItemBase::Release( tString( name ? name : "" ), PageHolder( kind ) );
}

// every hold of one kind ends, its values back (the desktop page that loads again while the game ran on: its profile's
// holds from before)
EMSCRIPTEN_KEEPALIVE void aa_restore_holds( char const * kind )
{
    tConfItemBase::RestoreHeld( PageHolder( kind ) );
}

static char const * BrowserKeyName( int sym )
{
#ifdef __EMSCRIPTEN__
    return SDL_GetKeyName( static_cast< SDLKey >( sym ) );
#else
    return PAGE_KEY_CODE( sym );
#endif
}

EMSCRIPTEN_KEEPALIVE char const * aa_get_bindings()
{
    std::string json = "[";
    bool first = true;
    for ( int sym = 0; sym < SDLK_NEWLAST; ++sym )
    {
        uBind * bind = keymap[sym];
        if ( !bind || !bind->act )
            continue;
        int player = -1;
        for ( int p = 0; p <= uMAX_PLAYERS; ++p )
            if ( bind->CheckPlayer( p ) )
            {
                player = p;
                break;
            }
        if ( !first )
            json += ",";
        first = false;
        json += "{\"keysym\":" + std::to_string( sym ) + ",\"keyName\":" + JsonString( sym < SDLK_LAST ? BrowserKeyName( sym ) : "mouse" )
              + ",\"action\":" + JsonString( bind->act->internalName ) + ",\"player\":" + std::to_string( player ) + "}";
    }
    json += "]";
    return Return( json );
}

namespace
{
void ActionVisitor( uAction * action, void * context )
{
    std::string & json = *static_cast< std::string * >( context );
    char const * kind = "global";
    if ( dynamic_cast< uActionPlayer * >( action ) )
        kind = "player";
    else if ( dynamic_cast< uActionCamera * >( action ) )
        kind = "camera";
    if ( json.size() > 1 )
        json += ",";
    json += "{\"name\":" + JsonString( action->internalName ) + ",\"kind\":" + JsonString( kind )
          + ",\"description\":" + JsonString( tString( action->description ) ) + ",\"help\":" + JsonString( tString( action->helpText ) )
          + ",\"analog\":" + JsonBool( action->type == uAction::uINPUT_ANALOG ) + "}";
}
}

EMSCRIPTEN_KEEPALIVE char const * aa_get_actions()
{
    std::string json = "[";
    su_BrowserVisitActions( &ActionVisitor, &json );
    json += "]";
    return Return( json );
}

EMSCRIPTEN_KEEPALIVE int aa_set_binding( char const * actionName, int player, int sym )
{
    uAction * action = uAction::Find( actionName ? actionName : "" );
    if ( !action )
    {
        EmitError( "setBinding: unknown action " + std::string( actionName ? actionName : "" ) );
        return 0;
    }
    if ( sym <= 0 || sym >= SDLK_NEWLAST || player < 0 || player > uMAX_PLAYERS )
    {
        EmitError( "setBinding: key or player out of range" );
        return 0;
    }
    // what the KEYBOARD config line does
    keymap[sym] = NULL;
    keymap[sym] = uBindPlayer::NewBind( action, player );
    return 1;
}

EMSCRIPTEN_KEEPALIVE int aa_unbind( int sym )
{
    if ( sym < 0 || sym >= SDLK_NEWLAST )
        return 0;
    keymap[sym] = NULL;
    return 1;
}

EMSCRIPTEN_KEEPALIVE int aa_keysym_from_code( char const * code )
{
    return PAGE_KEY_SYM( code ? code : "" );
}

EMSCRIPTEN_KEEPALIVE char const * aa_code_from_keysym( int sym )
{
    return Return( PAGE_KEY_CODE( sym ) );
}

EMSCRIPTEN_KEEPALIVE char const * aa_get_votes()
{
    return Return( VotesJson() );
}

EMSCRIPTEN_KEEPALIVE int aa_vote( int id, int accept )
{
    if ( sn_GetNetState() != nCLIENT || !se_BrowserVote( id, accept != 0 ) )
    {
        EmitError( "vote: no such vote " + std::to_string( id ) );
        return 0;
    }
    return 1;
}

// --- teams (what gTeam.cpp's team menu does) ---------------------------------------------

EMSCRIPTEN_KEEPALIVE char const * aa_get_teams()
{
    ePlayerNetID const * me = LocalPlayer();
    std::string json = "[";
    for ( int i = 0; i < eTeam::teams.Len(); ++i )
    {
        eTeam * team = eTeam::teams(i);
        if ( i )
            json += ",";
        json += "{\"id\":" + std::to_string( team->ID() );
        json += ",\"name\":" + JsonString( team->Name() );
        json += ",\"coloredName\":" + JsonString( team->GetColoredName() );
        json += ",\"color\":[" + std::to_string( team->R() ) + "," + std::to_string( team->G() ) + "," + std::to_string( team->B() ) + "]";
        json += ",\"players\":" + std::to_string( team->NumPlayers() );
        json += ",\"humans\":" + std::to_string( team->NumHumanPlayers() );
        // in a replay the players the team has (gScoreTeamMax: the record's teams are local ones)
        json += ",\"maxPlayers\":" + std::to_string( gScoreTeamMax( team->MaxPlayers(), team->NumPlayers(), gReplay::On() ) );
        json += ",\"locked\":" + JsonBool( team->IsLocked() );
        json += ",\"joinable\":" + JsonBool( me && team != me->NextTeam() && team->PlayerMayJoin( me ) );
        json += ",\"current\":" + JsonBool( me && me->CurrentTeam() == team );
        json += ",\"next\":" + JsonBool( me && me->NextTeam() == team );
        json += "}";
    }
    json += "]";
    return Return( json );
}

// the local player's spectator switch (gTeam.cpp SetSpectator / TOGGLE_SPECTATOR)
EMSCRIPTEN_KEEPALIVE int aa_set_spectating( int spectate )
{
    ePlayer * config = ePlayer::PlayerConfig( 0 );
    if ( !config )
        return 0;
    bool const want = spectate != 0;
    if ( config->spectate != want )
    {
        config->spectate = want;
        con << tOutput( want ? "$player_toggle_spectator_on" : "$player_toggle_spectator_off", config->name );
        if ( sn_GetNetState() == nCLIENT )
            ePlayerNetID::Update();
    }
    return 1;
}

EMSCRIPTEN_KEEPALIVE int aa_join_team( int id )
{
    ePlayerNetID * me = LocalPlayer();
    if ( !me || sn_GetNetState() != nCLIENT )
    {
        EmitError( "joinTeam: not in a game" );
        return 0;
    }
    eTeam * team = NULL;
    for ( int i = 0; i < eTeam::teams.Len(); ++i )
        if ( eTeam::teams(i)->ID() == id )
            team = eTeam::teams(i);
    if ( !team )
    {
        EmitError( "joinTeam: no team with id " + std::to_string( id ) );
        return 0;
    }
    aa_set_spectating( 0 );
    me->SetTeamWish( team );
    return 1;
}

EMSCRIPTEN_KEEPALIVE int aa_create_team()
{
    ePlayerNetID * me = LocalPlayer();
    if ( !me || sn_GetNetState() != nCLIENT )
    {
        EmitError( "createTeam: not in a game" );
        return 0;
    }
    aa_set_spectating( 0 );
    me->CreateNewTeamWish();
    return 1;
}

// --- authentication -------------------------------------------------------------------

// the native in-game menu's "Login" item: ePlayer::LogIn() with the ID (user@authority, "@" alone or user@ for the
// server's local accounts), else USER_1. The server gets an AuthWanted message, no chat line: a stock server runs a
// typed /login through its chat spam protection, this one not. The ID is for this login only: USER_1 goes to every
// server at each connect (SendAuthNames) and into user.cfg, and stays as it was
EMSCRIPTEN_KEEPALIVE int aa_login( char const * globalId )
{
    ePlayer * config = ePlayer::PlayerConfig( 0 );
    if ( !config || sn_GetNetState() != nCLIENT || !bool( config->netPlayer ) )
    {
        EmitError( "login: not in a game" );
        return 0;
    }
    // a server older than 0.2.8 has no logins: the client would send nothing
    static nVersionFeature authentication( 15 );
    if ( !authentication.Supported( 0 ) )
    {
        EmitError( "login: the server has no logins" );
        return 0;
    }
    // nor while the server's password request waits for its answer: a stock server keeps each AuthWanted that comes
    // during a login and asks again once it is through
    if ( nAuthentication::PasswordRequestPending() )
    {
        EmitError( "login: a login is waiting for its password" );
        return 0;
    }
    tString const kept = config->globalID;
    if ( globalId && *globalId )
        config->globalID = FromUtf8( globalId );
    ePlayer::LogIn();
    config->globalID = kept;
    gBrowserLog( "login wanted for " + std::string( globalId && *globalId ? globalId : "USER_1" ) );
    return 1;
}

// answers the pending password request. The password is folded to Latin-1,
// handed to the scrambler and wiped; it is never logged or emitted.
EMSCRIPTEN_KEEPALIVE int aa_auth( char const * username, char const * password )
{
    if ( !nAuthentication::PasswordRequestPending() )
    {
        EmitError( "auth: no login request pending" );
        return 0;
    }
    tString user = FromUtf8( username ? username : "" );
    if ( user.Len() <= 1 )
        user = nAuthentication::PendingPasswordUsername();
    tString secret = FromUtf8( password ? password : "" );
    bool const ok = ePlayer::BrowserAuthAnswer( user, secret, false );
    for ( int i = secret.Len()-2; i >= 0; --i )
        secret(i) = 'a';
    gBrowserLog( "login answer sent for user " + std::string( user ) );
    return ok ? 1 : 0;
}

// aa_auth, and the desktop client's OS password store: keep 1 saves the scrambled password there ("Remember on this
// computer"), 0 removes an older entry. Without a store (the browser) it is aa_auth.
EMSCRIPTEN_KEEPALIVE int aa_auth_keep( char const * username, char const * password, int keep )
{
    if ( !nAuthentication::PasswordRequestPending() )
    {
        EmitError( "auth: no login request pending" );
        return 0;
    }
    tString user = FromUtf8( username ? username : "" );
    if ( user.Len() <= 1 )
        user = nAuthentication::PendingPasswordUsername();
    tString secret = FromUtf8( password ? password : "" );
    bool const ok = ePlayer::BrowserAuthAnswer( user, secret, false, keep > 0 ? 1 : 0 );
    for ( int i = secret.Len()-2; i >= 0; --i )
        secret(i) = 'a';
    gBrowserLog( "login answer sent for user " + std::string( user ) + ( keep > 0 ? " (kept in the OS store)" : "" ) );
    return ok ? 1 : 0;
}

// answers the pending request with the password the OS store keeps for it (the authRequest's `stored`); 0 if none
EMSCRIPTEN_KEEPALIVE int aa_auth_stored()
{
    bool const ok = ePlayer::BrowserAuthAnswerStored();
    gBrowserLog( ok ? "login answer sent from the OS store" : "auth: no kept password for this request" );
    return ok ? 1 : 0;
}

// Delete Passwords: the logins kept for this run and those in the OS store
EMSCRIPTEN_KEEPALIVE int aa_forget_logins()
{
    se_DeletePasswords();
    gBrowserLog( "kept logins deleted" );
    return 1;
}

EMSCRIPTEN_KEEPALIVE int aa_auth_cancel()
{
    if ( !nAuthentication::PasswordRequestPending() )
        return 0;
    ePlayer::BrowserAuthAnswer( nAuthentication::PendingPasswordUsername(), tString(), true );
    gBrowserLog( "login request cancelled" );
    return 1;
}

// --- platform login ---------------------------------------------------------------------

// a platform login token (platform-contract/README.md) for the running network
// session: sent to the server once the connection is logged in. Never logged
// or emitted; the page fetches a fresh one per connection.
EMSCRIPTEN_KEEPALIVE int aa_platform_login( char const * token )
{
    if ( !token || !*token )
    {
        EmitError( "platformLogin: no token" );
        return 0;
    }
    if ( !gBrowserPlatformLogin( token ) )
    {
        EmitError( "platformLogin: no network session" );
        return 0;
    }
    return 1;
}

// --- configuration export/import --------------------------------------------------------

// the text of user.cfg as the game saves it (everything savable, KEYBOARD
// lines included), minus the PASSWORD lines (stored password hashes)
EMSCRIPTEN_KEEPALIVE char const * aa_export_config()
{
    // the player's values, not the attract scene's overrides (gBrowserPersistSave)
    gSceneSuspendLook();
    st_SaveConfig();
    std::string const pageSettings = gBrowserSettingsText();
    gSceneResumeLook();
    std::string text;
    tString const path = tDirectories::Var().GetReadPath( "user.cfg" );
    if ( path.Len() > 1 )
    {
        std::ifstream in( static_cast< char const * >( path ) );
        std::string line;
        while ( std::getline( in, line ) )
        {
            std::string::size_type const start = line.find_first_not_of( " \t" );
            if ( start != std::string::npos && line.compare( start, 8, "PASSWORD" ) == 0
                 && ( line.size() == start + 8 || line[start+8] == ' ' || line[start+8] == '\t' ) )
                continue;
            text += line;
            text += "\n";
        }
    }
    // the var/autoexec.cfg settings (custom camera; not in user.cfg)
    text += pageSettings;
    return Return( text );
}

// applies configuration text line by line (like console()) and saves
EMSCRIPTEN_KEEPALIVE int aa_import_config( char const * text )
{
    if ( !text || !*text )
        return 0;
    if ( !aa_console( text ) )
        return 0;
    gBrowserPersistSave();
    return 1;
}

}

#ifndef __EMSCRIPTEN__
// *******************************************************************************************
// the desktop client: the same calls as messages, the page's mirror
// *******************************************************************************************

void gBrowserApiApplyParts()
{
    se_browserChatOpenHook = gInterfaceIsPage( gInterface_Chat ) ? &ChatOpen : NULL;
    // the chat drawn by the game pages its own lines; only the classic chat scrolls the classic console
    su_browserMessScrollHook = gInterfaceIsPage( gInterface_Chat ) ? &ChatScroll : gInterfaceChatModern() ? &gHudChatScroll : NULL;
    // a server's login question: the page's prompt whenever the page is there, also under the classic Esc menu: at
    // a join the page stays open and logs in by itself, and the classic login menu takes no mouse and has no one-time
    // password. The classic menu asks while the page is closed
    se_browserAuthHook = gInterfaceIsPage( gInterface_Menu ) || gDesktopPageListens() ? &AuthRequest : NULL;
    se_browserScoresHook = sg_pageScoresAsked && gInterfaceIsPage( gInterface_Scores ) ? &ScoresShown : NULL;
}

std::string gBrowserApiStateJson()
{
    return StateJson();
}

std::string gBrowserApiBindingsJson()
{
    return aa_get_bindings();
}

std::string gBrowserApiTeamsJson()
{
    return aa_get_teams();
}

// the last value told to the page, per config item
static std::map< std::string, std::string > sg_mirroredConfig;

std::string gBrowserApiConfigChanges( std::string const & alsoName )
{
    std::string json;
    tConfItemBase::tConfItemMap const & map = tConfItemBase::GetConfItemMap();
    for ( tConfItemBase::tConfItemMap::const_iterator i = map.begin(); i != map.end(); ++i )
    {
        tConfItemBase * item = i->second;
        if ( !item->CanSave() || HiddenFromPage( i->first ) )
            continue;
        std::ostringstream value;
        std::string const name( static_cast< char const * >( i->first ) );
        // the home screen's scene switches the HUD, the sky and the floor for its backdrop: the page (Settings, a
        // user.cfg copy) gets the player's own values, as user.cfg does (aa_export_config)
        int own = 0;
        if ( gSceneOwnLook( name.c_str(), own ) )
            value << own;
        else
            item->WriteVal( value );
        std::string & last = sg_mirroredConfig[ name ];
        std::string const now = value.str();
        // a hold's start or end is a change too: the mirror's export follows the saved text
        std::string const saved = SavedJson( i->first );
        if ( last == now + saved && name != alsoName )
            continue;
        last = now + saved;
        json += json.empty() ? "[" : ",";
        json += "{\"name\":" + JsonString( name ) + ",\"value\":" + JsonString( now )
              + ",\"savable\":" + JsonBool( item->Save() || gBrowserSettingKept( name.c_str() ) ) + ",\"writable\":" + JsonBool( item->Writable() ) + saved + "}";
    }
    if ( !json.empty() )
        json += "]";
    return json;
}

std::string gBrowserApiKeysJson()
{
#if !defined( __EMSCRIPTEN__ ) && defined( AA_SDL3 )
    return gKeyLayoutKeysJson();
#else
    std::string keys = "[";
    for ( int sym = 1; sym < SDLK_LAST; ++sym )
    {
        char const * code = su_KeyCodeFromSym( sym );
        if ( !code || !*code )
            continue;
        if ( keys.size() > 1 )
            keys += ",";
        keys += "[" + JsonString( code ) + "," + std::to_string( sym ) + "]";
    }
    keys += "]";
    return keys;
#endif
}

std::string gBrowserApiBootJson()
{
    gBrowserApiConfigChanges(); // the baseline for later changes
    std::string const keys = gBrowserApiKeysJson();
    std::string json = "{\"state\":" + StateJson();
    json += ",\"config\":" + std::string( aa_list_config( "" ) );
    json += ",\"bindings\":" + std::string( aa_get_bindings() );
    json += ",\"actions\":" + std::string( aa_get_actions() );
    json += ",\"keys\":" + keys;
    json += ",\"votes\":" + VotesJson();
    json += ",\"holdVersion\":" + std::to_string( aa_hold_version() );
    json += "}";
    return json;
}

void gBrowserApiCall( std::string const & name, std::vector< std::string > const & a, std::vector< bool > const & )
{
    auto s = [&]( size_t i ) { return i < a.size() ? a[i].c_str() : ""; };
    auto n = [&]( size_t i ) { return i < a.size() ? atoi( a[i].c_str() ) : 0; };
    auto d = [&]( size_t i ) { return i < a.size() ? atof( a[i].c_str() ) : 0.; };
    if ( name == "aa_connect" ) aa_connect( s(0), s(1) );
    else if ( name == "aa_disconnect" ) aa_disconnect();
    else if ( name == "aa_start_local" ) aa_start_local();
    else if ( name == "aa_stop_local" ) aa_stop_local();
    else if ( name == "aa_scene" ) aa_scene( n(0) );
    else if ( name == "aa_scene_stop" ) aa_scene_stop();
    else if ( name == "aa_turn" ) aa_turn( n(0), n(1) );
    else if ( name == "aa_brake" ) aa_brake( n(0) );
    else if ( name == "aa_chat" ) aa_chat( s(0) );
    else if ( name == "aa_set_chatting" ) aa_set_chatting( n(0) );
    else if ( name == "aa_set_chat_utf8" ) aa_set_chat_utf8( n(0) );
    else if ( name == "aa_set_page_scores" ) aa_set_page_scores( n(0) );
    else if ( name == "aa_console" ) aa_console( s(0) );
    else if ( name == "aa_set_config" ) aa_set_config( s(0), s(1) );
    else if ( name == "aa_save_config" ) aa_save_config();
    else if ( name == "aa_hold_config" ) aa_hold_config( s(0), s(1) );
    else if ( name == "aa_release_config" ) aa_release_config( s(0), s(1), n(2) );
    else if ( name == "aa_restore_holds" ) aa_restore_holds( s(0) );
    else if ( name == "aa_set_binding" ) aa_set_binding( s(0), n(1), n(2) );
    else if ( name == "aa_unbind" ) aa_unbind( n(0) );
    else if ( name == "aa_vote" ) aa_vote( n(0), n(1) );
    else if ( name == "aa_join_team" ) aa_join_team( n(0) );
    else if ( name == "aa_create_team" ) aa_create_team();
    else if ( name == "aa_set_spectating" ) aa_set_spectating( n(0) );
    else if ( name == "aa_login" ) aa_login( s(0) );
    else if ( name == "aa_auth" ) aa_auth( s(0), s(1) );
    else if ( name == "aa_auth_cancel" ) aa_auth_cancel();
    else if ( name == "aa_auth_keep" ) aa_auth_keep( s(0), s(1), n(2) );
    else if ( name == "aa_auth_stored" ) aa_auth_stored();
    else if ( name == "aa_forget_logins" ) aa_forget_logins();
    else if ( name == "aa_platform_login" ) aa_platform_login( s(0) );
    else if ( name == "aa_import_config" ) aa_import_config( s(0) );
    // replays: the record's bytes come apart (gBrowserDesktop.cpp), the state goes to the page's mirror there too
    else if ( name == "aa_replay_play" ) aa_replay_play();
    else if ( name == "aa_replay_pause" ) aa_replay_pause();
    else if ( name == "aa_replay_seek" ) aa_replay_seek( d(0) );
    else if ( name == "aa_replay_speed" ) aa_replay_speed( d(0) );
    else if ( name == "aa_replay_step" ) aa_replay_step( d(0) );
    else if ( name == "aa_replay_follow" ) aa_replay_follow( n(0) );
    else if ( name == "aa_replay_camera" ) aa_replay_camera( s(0) );
    else if ( name == "aa_replay_close" ) aa_replay_close();
    else if ( name == "aa_replay_view" ) aa_replay_view( s(0) );
    else if ( name == "aa_replay_fly" ) aa_replay_fly( n(0), d(1), d(2), d(3), d(4), d(5), n(6) );
    else if ( name == "aa_replay_glance" ) aa_replay_glance( n(0), n(1) );
    // the round being recorded as it is now: a recordRound event, as in the browser
    else if ( name == "aa_record_flush" ) aa_record_flush();
}
#endif

#endif // AA_PAGE_HOST
