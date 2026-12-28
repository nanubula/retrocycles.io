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

#include "gBrowser.h"
#include "gBrowserQuality.h"

#ifdef AA_PAGE_HOST

#include "gGame.h"
#include "gScene.h"
#include "gReplay.h"
#include "ePlatform.h"
#include "ePlayer.h"
#include "eTimer.h"
#include "nAuthentication.h"
#include "nNetObject.h"
#include "nNetwork.h"
#include "nServerInfo.h"
#include "nSocket.h"
#include "nTransport.h"
#ifdef __EMSCRIPTEN__
#include "nTransportRtcJs.h"
#endif
#include "rRender.h"
#ifdef AA_GLES2
#include "rGLES2.h"
#endif
#include "gLook.h"
#include "rScreen.h"
#include "rSDL.h"
#include "rSysdep.h"
#include "rTexture.h"
#include "tConfiguration.h"
#include "tConsole.h"
#include "tDirectories.h"
#include "tException.h"
#include "tLocale.h"
#include "tSysTime.h"
#include "uMenu.h"
#ifdef AA_SDL3
#include "gCrashReport.h"
#endif

#include <cctype>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <sys/stat.h>
#ifdef AA_SDL3
#include "gDesktopUpdate.h"
#endif

//! seconds to wait for the DataChannel to open
static REAL const sg_browserHandshakeSeconds = 20;

// gGame.cpp
void sg_Receive();

#ifdef __EMSCRIPTEN__
void gBrowserLog( std::string const & line )
{
    tConsole::BrowserLog( line );
}
#endif

namespace
{

void BrowserLog( std::string const & line )
{
    gBrowserLog( line );
}

//! host part of a ws:// URL
std::string BrowserHost( std::string const & url )
{
    std::string rest = url;

    size_t const scheme = rest.find( "://" );
    if ( scheme != std::string::npos )
        rest = rest.substr( scheme + 3 );

    size_t const end = rest.find_first_of( ":/" );
    if ( end != std::string::npos )
        rest = rest.substr( 0, end );

    return rest;
}

//! a URL query value with its %XX bytes decoded
static std::string BrowserPercentDecode( std::string const & text )
{
    static std::string const hex = "0123456789abcdef";
    std::string out;
    for ( size_t i = 0; i < text.size(); ++i )
    {
        if ( text[i] == '%' && i + 2 < text.size() )
        {
            size_t const high = hex.find( static_cast< char >( tolower( text[i + 1] ) ) );
            size_t const low = hex.find( static_cast< char >( tolower( text[i + 2] ) ) );
            if ( high != std::string::npos && low != std::string::npos )
            {
                out += static_cast< char >( high * 16 + low );
                i += 2;
                continue;
            }
        }
        out += text[i];
    }
    return out;
}

//! "host:port" of a ws(s):// URL, the port from the URL or the scheme's
//! default: what the login's pharming check compares with SERVER_DNS. Through
//! the Direct Connect gateway it is the server the gateway leads to, named by
//! the URL's `to`, not the gateway: the server knows only its own address
std::string BrowserHostAndPort( std::string const & url )
{
    static std::string const gateway = "/v1/direct/signal?";
    size_t const through = url.find( gateway );
    if ( through != std::string::npos )
    {
        std::string query = "&" + url.substr( through + gateway.size() );
        size_t const fragment = query.find( '#' );
        if ( fragment != std::string::npos )
            query = query.substr( 0, fragment );
        size_t const to = query.find( "&to=" );
        if ( to != std::string::npos )
        {
            std::string const value = BrowserPercentDecode( query.substr( to + 4, query.find( '&', to + 4 ) - ( to + 4 ) ) );
            if ( !value.empty() )
                return BrowserHostAndPort( "ws://" + value );
        }
    }

    std::string rest = url;
    std::string port = rest.compare( 0, 6, "wss://" ) == 0 ? "443" : "80";

    size_t const scheme = rest.find( "://" );
    if ( scheme != std::string::npos )
        rest = rest.substr( scheme + 3 );

    size_t const end = rest.find_first_of( "/?#" );
    if ( end != std::string::npos )
        rest = rest.substr( 0, end );

    size_t const colon = rest.rfind( ':' );
    size_t const bracket = rest.find( ']' );
    if ( colon != std::string::npos && ( bracket == std::string::npos || colon > bracket ) )
    {
        port = rest.substr( colon + 1 );
        rest = rest.substr( 0, colon );
    }

    return rest + ":" + port;
}

//! dotted quad in network byte order, 127.0.0.1 for anything else. The server
//! only sees the virtual address; the IP is what its log will print.
unsigned int BrowserIPv4( std::string const & host )
{
    unsigned int bytes[4] = {0, 0, 0, 0};
    size_t pos = 0;

    for ( int i = 0; i < 4; ++i )
    {
        size_t const start = pos;
        unsigned int value = 0;
        while ( pos < host.size() && host[pos] >= '0' && host[pos] <= '9' )
            value = value * 10 + static_cast< unsigned int >( host[pos++] - '0' );

        if ( pos == start || value > 255 )
            return htonl( 0x7f000001 );

        bytes[i] = value;

        if ( i < 3 )
        {
            if ( pos >= host.size() || host[pos] != '.' )
                return htonl( 0x7f000001 );
            ++pos;
        }
    }

    if ( pos != host.size() )
        return htonl( 0x7f000001 );

    return htonl( ( bytes[0] << 24 ) | ( bytes[1] << 16 ) | ( bytes[2] << 8 ) | bytes[3] );
}

#ifdef __EMSCRIPTEN__
//! server info carrying the transport's virtual address instead of a DNS name
class gBrowserServerInfo : public nServerInfoBase
{
public:
    gBrowserServerInfo( std::string const & host, nAddress const & address )
    {
        SetConnectionName( tString( host.c_str() ) );
        SetPort( address.GetPort() );
        SetAddress( address );
    }
};
#else
//! server info of the desktop client: a name and a UDP port, the address resolved on demand
class gBrowserServerInfo : public nServerInfoBase
{
public:
    gBrowserServerInfo( std::string const & host, unsigned int port )
    {
        SetConnectionName( tString( host.c_str() ) );
        SetPort( port );
    }
};

/* Where the desktop client plays what the page calls a signalling URL: over UDP. "udp://host:port" or
   "host:port" as it stands; "ws://host:port/" is the game port before the signalling port (WEBRTC_SIGNAL_PORT's
   default). A wss:// URL, a path or a query (a private room's ticket) says nothing about UDP: false. */
bool BrowserUdpTarget( std::string url, std::string & host, unsigned int & port )
{
    int adjust = 0;
    if ( url.compare( 0, 6, "udp://" ) == 0 )
        url = url.substr( 6 );
    else if ( url.compare( 0, 5, "ws://" ) == 0 )
    {
        url = url.substr( 5 );
        if ( !url.empty() && url[url.size()-1] == '/' )
            url.erase( url.size()-1 );
        adjust = -1;
    }
    else if ( url.find( "://" ) != std::string::npos )
        return false;
    if ( url.find_first_of( "/?#" ) != std::string::npos )
        return false;
    std::string::size_type const colon = url.rfind( ':' );
    if ( colon == std::string::npos || colon == 0 || colon + 1 >= url.size() )
        return false;
    int const value = atoi( url.c_str() + colon + 1 ) + adjust;
    if ( value <= 0 || value > 65535 )
        return false;
    host = url.substr( 0, colon );
    port = static_cast< unsigned int >( value );
    return true;
}
#endif

/* The frame settings (BROWSER_MSAA, the selective bloom BROWSER_BLOOM*) moved to gLook.cpp,
   shared with the native client; the frame applies them with gLookFrame(). */

/* The event driven main loop. main() hands over to gBrowserStart(), which
   registers gBrowserFrame() as the animation frame callback and never returns
   (gBrowserWasm.cpp; the desktop client's loop is gBrowserDesktop.cpp);
   every wait of the old blocking path is a state here or in
   sg_BrowserConnectPoll (gGame.cpp), polled once per frame. Packets are read
   as they arrive (BrowserNetworkWake, from the DataChannel's onmessage), not
   only at the next frame. A session ends in BrowserEnd(): one
   "BROWSER: disconnected <reason>" line, cleanup, back to idle; the page may
   then connect again. */

enum gBrowserLoopState
{
    Loop_Idle,          // no session; connect() starts one
    Loop_Handshake,     // waiting for the DataChannel to open
    Loop_Connecting,    // login, sync, game: sg_BrowserConnectPoll
    Loop_Local,         // the local game against the AI: sg_BrowserLocalPoll
    Loop_Scene          // the attract scene: gSceneFrame (gScene.cpp)
};

struct gBrowserLoop
{
    gBrowserLoopState state = Loop_Idle;
    bool ended = false;             // a session ran and ended (state Disconnected)
    bool loopRegistered = false;
    std::string url;
    std::string host;
    std::string reason;
    std::string route;              // the selected ICE candidate pair (JSON) of the current/last session
    int progress = 0;               // handshake steps reported to the page (the transport's GetProgress())
#ifdef __EMSCRIPTEN__
    nTransportRtcJs * transport = NULL;
#endif
    gBrowserServerInfo * server = NULL;
    nTimeAbsolute handshakeTimeout = 0;
};

gBrowserLoop sg_loop;

gBrowserState BrowserPublicState()
{
    gBrowserLoop const & loop = sg_loop;
    switch ( loop.state )
    {
    case Loop_Handshake:
        return gBrowser_Connecting;
    case Loop_Connecting:
        switch ( sg_BrowserConnectPhase() )
        {
        case 0: // idle: the poll has not run yet or the tail ran
        case 1: // login
            return gBrowser_Connecting;
        case 5: // game
            return sg_BrowserFetching() ? gBrowser_Fetching : gBrowser_Playing;
        default: // syncs, waiting for the game object
            return gBrowser_Syncing;
        }
    case Loop_Local:
        return gReplay::Active() ? gBrowser_Replay : gBrowser_Local;
    case Loop_Scene:
        return gBrowser_Scene;
    case Loop_Idle:
    default:
        return loop.ended ? gBrowser_Disconnected : gBrowser_Idle;
    }
}

//! the page facing state, tracked so transitions inside gGame.cpp's state
//! machine (login -> sync -> game) produce events too
gBrowserState sg_lastPublicState = gBrowser_Idle;
void BrowserNotifyState()
{
    gBrowserState const now = BrowserPublicState();
    if ( now == sg_lastPublicState )
        return;
    sg_lastPublicState = now;
    gBrowserApiStateChanged();
}

#ifdef __EMSCRIPTEN__
//! "relay" out of {"local":"relay",...}: the value of a flat JSON string member, "" if absent
std::string BrowserJsonMember( std::string const & json, char const * name )
{
    std::string const key = std::string( "\"" ) + name + "\":\"";
    std::string::size_type begin = json.find( key );
    if ( begin == std::string::npos )
        return std::string();
    begin += key.size();
    std::string::size_type const end = json.find( '"', begin );
    return end == std::string::npos ? std::string() : json.substr( begin, end - begin );
}

/* the selected candidate pair, once the browser's stats have it (a few ms after the
   channel opened): kept for the state object's "ice" field and logged when it is
   first known or changes */
void BrowserPollRoute()
{
    gBrowserLoop & loop = sg_loop;
    if ( !loop.transport )
        return;
    std::string const & route = loop.transport->GetRoute();
    if ( route.empty() || route == loop.route )
        return;
    loop.route = route;
    std::string const relay = BrowserJsonMember( route, "relayProtocol" );
    BrowserLog( "ice route local=" + BrowserJsonMember( route, "local" ) + ( relay.empty() ? std::string() : "/" + relay )
                + " remote=" + BrowserJsonMember( route, "remote" ) + " protocol=" + BrowserJsonMember( route, "protocol" ) + "." );
}

/* the handshake steps the transport reached since the last frame, as "handshake" events
   (signalling answered, then the data channel open), each once and in order */
void BrowserPollProgress()
{
    gBrowserLoop & loop = sg_loop;
    if ( !loop.transport )
        return;
    int const progress = loop.transport->GetProgress();
    while ( loop.progress < progress )
    {
        ++loop.progress;
        gBrowserApiHandshake( loop.progress == 1 ? "signalling" : "ice" );
    }
}

#endif

void BrowserEnd( std::string const & reason )
{
    gBrowserLoop & loop = sg_loop;
    if ( loop.state != Loop_Handshake && loop.state != Loop_Connecting )
        return;

#ifdef __EMSCRIPTEN__
    BrowserPollRoute();
#endif

    // an exception may have left gGame.cpp's state machine running: run its
    // tail now (sn_SetNetState(nSTANDALONE), object cleanup)
    if ( sg_BrowserConnectPhase() != 0 )
    {
        try
        {
            sg_BrowserDisconnect();
            tString ignored;
            sg_BrowserConnectPoll( ignored );
        }
        catch ( ... )
        {
        }
    }

    loop.state = Loop_Idle;
    loop.ended = true;
    loop.reason = reason;

    // a login form the page still shows answers nothing any more
    nAuthentication::CancelPasswordRequest();

    // a platform login token that did not go out belongs to this session only
    ePlatform::SendLoginToken( tString() );

    BrowserLog( "disconnected " + reason );
    BrowserLog( "connection ended." );

    // the server's last center message ("Waiting for real players...") belongs to the game: not over what comes next
    con.CenterDisplay( tString(), 0 );

    delete loop.server;
    loop.server = NULL;
#ifdef __EMSCRIPTEN__
    if ( loop.transport )
    {
        loop.transport->SetDeliverCallback( NULL );
        nTransport::Unregister( loop.transport );
        loop.transport->Close();
        delete loop.transport;
        loop.transport = NULL;
    }
#endif

    // what main() does after the menus return, minus the display teardown:
    // the page keeps the canvas and may connect again
    for ( int i = se_PlayerNetIDs.Len()-1; i>=0; --i )
        se_PlayerNetIDs(i)->RemoveFromGame();
    nNetObject::ClearAll();
    gBrowserPersistSave();

    BrowserNotifyState();
}

/* the local game's end: no transport and no network objects to tear down, but
   the same "a session ran and ended" result the page sees after a disconnect */
void BrowserEndLocal( std::string const & reason )
{
    gBrowserLoop & loop = sg_loop;
    if ( loop.state != Loop_Local )
        return;

    loop.state = Loop_Idle;
    loop.ended = true;
    loop.reason = reason;

    BrowserLog( "local game ended " + reason );
    con.CenterDisplay( tString(), 0 );

    for ( int i = se_PlayerNetIDs.Len()-1; i>=0; --i )
        se_PlayerNetIDs(i)->RemoveFromGame();
    nNetObject::ClearAll();
    gBrowserPersistSave();

    BrowserNotifyState();
}

//! ends whatever runs (network session, local game or scene)
void BrowserEndAny( std::string const & reason )
{
    switch ( sg_loop.state )
    {
    case Loop_Local:
        BrowserEndLocal( reason );
        break;
    case Loop_Scene:
        BrowserLog( "scene: " + reason );
        gBrowserSceneStop();
        break;
    default:
        BrowserEnd( reason );
        break;
    }
}

}

//! one frame: an animation frame in the browser, a turn of the main loop on the desktop
void gBrowserFrame( gBrowserFrameKind kind )
{
    gBrowserLoop & loop = sg_loop;

    static double lastEnd = 0;
    double const start = gBrowserHostNow();
    if ( lastEnd > 0 && start - lastEnd > 1000 )
        BrowserLog( "frame gap " + std::to_string( start - lastEnd ) + " ms" );
    struct EndStamp { double & lastEnd; double start; ~EndStamp() { lastEnd = gBrowserHostNow(); if ( lastEnd - start > 200 ) BrowserLog( "slow frame " + std::to_string( lastEnd - start ) + " ms" ); } } endStamp{ lastEnd, start };

    try
    {
        tAdvanceFrame();
        gBrowserHostFrameBegin( kind );

        switch ( loop.state )
        {
        case Loop_Idle:
            break;

        case Loop_Handshake:
#ifdef __EMSCRIPTEN__
            BrowserPollProgress();
            if ( loop.transport->GetState() == nTransportRtcJs::Rtc_Open )
            {
                BrowserLog( "data channel open, connecting." );
                loop.server = new gBrowserServerInfo( loop.host, loop.transport->GetServerAddress() );
                loop.state = Loop_Connecting;
                sg_BrowserConnectBegin( loop.server );
            }
            else if ( loop.transport->GetState() != nTransportRtcJs::Rtc_Connecting || tSysTimeFloat() > loop.handshakeTimeout )
            {
                BrowserEnd( "data channel did not open (state " + std::to_string( static_cast< int >( loop.transport->GetState() ) ) + ")" );
            }
#endif
            break;

        case Loop_Connecting:
            {
#ifdef __EMSCRIPTEN__
                // cheap (a short string copy); a pair that changes later is logged again
                BrowserPollRoute();
#endif
                tString reason;
                if ( sg_BrowserConnectPoll( reason ) )
                    BrowserEnd( std::string( reason ) );
            }
            break;

        case Loop_Local:
            {
                tString reason;
                if ( sg_BrowserLocalPoll( reason ) )
                    BrowserEndLocal( std::string( reason ) );
            }
            break;

        case Loop_Scene:
            gSceneFrame();
            break;
        }

        if ( loop.state == Loop_Connecting || loop.state == Loop_Local )
            gBrowserPersistInGame();

        gBrowserApiFrame();
        BrowserNotifyState();
        gBrowserHostFrameEnd();
    }
    catch ( tException const & e )
    {
        BrowserEndAny( std::string( "exception " ) + std::string( e.GetName() ) + ": " + std::string( e.GetDescription() ) );
    }
    catch ( ... )
    {
#ifdef AA_SDL3
        // a report as from main()'s last catch; the session ends and the game goes on
        gCrashReportCaught( nullptr, false );
#endif
        BrowserEndAny( "unknown exception" );
    }
}

namespace
{
bool FileExists( std::string const & path )
{
    struct stat st;
    return stat( path.c_str(), &st ) == 0;
}
}

#ifdef __EMSCRIPTEN__
/* Runs inside the DataChannel's onmessage task, between two frames: read the
   packet now and send what it triggers (acks above all), so the round trip
   the server sees is the link's and not the link plus a frame. */
void BrowserNetworkWake()
{
    if ( sg_loop.state != Loop_Connecting )
        return;

    try
    {
        tAdvanceFrame();
        sg_Receive();
        sn_SendPlanned();
    }
    catch ( tException const & e )
    {
        BrowserLog( std::string( "wake exception " ) + std::string( e.GetName() ) );
    }
}

/* Runs inside the DOM key event: a frame right now, so the turn the key
   triggers is simulated and sent at once instead of at the next animation
   frame (up to 16 ms later). Keys are rare, the extra frame is cheap. */
void BrowserInputWake()
{
    if ( sg_loop.state == Loop_Connecting || sg_loop.state == Loop_Local )
    {
        gBrowserFrame( gFrame_Input );
    }
}

void gBrowserInstallInputWake()
{
    sdlshim_SetInputCallback( &BrowserInputWake );
}

#endif

// *******************************************************************************************
// the public session API
// *******************************************************************************************

#ifdef __EMSCRIPTEN__
/* "ICE servers: 3 URLs (turn 2, turns 1, stun 0), policy relay" for the log: counted
   from the JSON text, whose "urls" values are the only strings that start with a
   scheme; usernames and credentials are never printed */
std::string BrowserDescribeIce( std::string const & ice )
{
    if ( ice.empty() )
        return "no ICE servers";
    if ( ice.find( "\"transport\":\"websocket\"" ) != std::string::npos )
        return "game packets over the signalling WebSocket";
    auto count = [&]( char const * prefix ) {
        int n = 0;
        for ( std::string::size_type at = ice.find( prefix ); at != std::string::npos; at = ice.find( prefix, at + 1 ) )
            ++n;
        return n;
    };
    int const turn = count( "\"turn:" ), turns = count( "\"turns:" ), stun = count( "\"stun:" ) + count( "\"stuns:" );
    bool const relay = ice.find( "\"iceTransportPolicy\":\"relay\"" ) != std::string::npos;
    return "ICE servers: " + std::to_string( turn + turns + stun ) + " URLs (turn " + std::to_string( turn ) + ", turns "
           + std::to_string( turns ) + ", stun " + std::to_string( stun ) + "), policy " + ( relay ? "relay" : "all" );
}
#endif

bool gBrowserConnect( std::string const & url, std::string const & iceConfig )
{
    gBrowserLoop & loop = sg_loop;

    // the attract scene is a backdrop, not a session: connecting replaces it
    if ( loop.state == Loop_Scene )
        gBrowserSceneStop();

    if ( loop.state != Loop_Idle )
    {
        BrowserLog( "connect refused, a session is running." );
        return false;
    }
    if ( url.empty() )
    {
        BrowserLog( "connect refused, no URL." );
        return false;
    }
    // what the page set for a while (a replay's HUD and look, API.md holdConfig) never reaches a game: a page that went
    // away during a replay, or that did not put a value back, left the game without its HUD
    tConfItemBase::RestoreHeld( tConfItemBase::Hold_Page );

    loop.url = url;
    loop.host = BrowserHost( url );
    loop.reason.clear();
    loop.route.clear();
    loop.progress = 0;
    loop.ended = false;

#ifndef __EMSCRIPTEN__
    // UDP: nothing to wait for before the login (the handshake state is the browser's)
    std::string host;
    unsigned int port = 0;
    if ( !BrowserUdpTarget( url, host, port ) )
    {
        BrowserLog( "connect refused, no UDP address in " + url + "." );
        loop.ended = true;
        loop.reason = "no UDP address";
        BrowserNotifyState();
        return false;
    }
    (void)iceConfig;
    loop.host = host;
    BrowserLog( "connecting to " + host + ":" + std::to_string( port ) + " over UDP." );
#ifdef AA_SDL3
    // "update and restart" after a refusal comes back here
    gDesktopUpdateNoteServer( host, int( port ) );
#endif
    loop.server = new gBrowserServerInfo( host, port );
    loop.state = Loop_Connecting;
    sg_BrowserConnectBegin( loop.server );
    gBrowserApiHandshake( "signalling" );
    gBrowserApiHandshake( "ice" );
    BrowserNotifyState();
    return true;
#else
    BrowserLog( "signalling " + loop.url + ", server host " + loop.host + ", " + BrowserDescribeIce( iceConfig ) + "." );

    loop.transport = new nTransportRtcJs;
    if ( !loop.transport->TryOpen( loop.url, BrowserIPv4( loop.host ), iceConfig ) )
    {
        BrowserLog( "FAIL, could not start the handshake." );
        delete loop.transport;
        loop.transport = NULL;
        loop.ended = true;
        loop.reason = "handshake not started";
        BrowserNotifyState();
        return false;
    }

    nTransport::Register( loop.transport );
    loop.transport->SetDeliverCallback( &BrowserNetworkWake );
    nAuthentication::SetClientServerAddress( tString( BrowserHostAndPort( loop.url ).c_str() ) );
    loop.handshakeTimeout = tSysTimeFloat() + sg_browserHandshakeSeconds;
    loop.state = Loop_Handshake;

    BrowserNotifyState();
    return true;
#endif
}

bool gBrowserPlatformLogin( std::string const & token )
{
    gBrowserLoop const & loop = sg_loop;
    if ( loop.state != Loop_Handshake && loop.state != Loop_Connecting )
    {
        BrowserLog( "platform login refused, no network session." );
        return false;
    }
    if ( token.empty() )
        return false;

    // queued; ePlatform::Drain (sg_Receive) sends it once the login is through
    ePlatform::SendLoginToken( tString( token.c_str() ) );
    BrowserLog( "platform login token queued." );
    return true;
}

void gBrowserDisconnect()
{
    gBrowserLoop & loop = sg_loop;
    switch ( loop.state )
    {
    case Loop_Idle:
        return;
    case Loop_Handshake:
        BrowserEnd( "requested" );
        return;
    case Loop_Connecting:
        // the state machine ends on its next poll; BrowserEnd runs from the frame
        sg_BrowserDisconnect();
        return;
    case Loop_Local:
        // same: sg_BrowserLocalPoll runs the tail next frame
        sg_BrowserLocalStop();
        return;
    case Loop_Scene:
        gBrowserSceneStop();
        return;
    }
}

// *******************************************************************************************
// the local game (gGame.cpp's sg_BrowserLocal*) and the attract scene (gScene.cpp)
// *******************************************************************************************

static bool BrowserStartLocal( bool replay )
{
    gBrowserLoop & loop = sg_loop;

    // the scene is a backdrop, not a session: starting a game replaces it
    if ( loop.state == Loop_Scene )
        gBrowserSceneStop();

    char const * const what = replay ? "replay" : "local game";
    if ( loop.state != Loop_Idle )
    {
        BrowserLog( std::string( what ) + " refused, a session is running." );
        return false;
    }

    if ( !replay )
        tConfItemBase::RestoreHeld( tConfItemBase::Hold_Page ); // as gBrowserConnect
    if ( !sg_BrowserLocalBegin( replay ) )
    {
        BrowserLog( std::string( what ) + " refused, the game state machine is busy." );
        return false;
    }

    loop.url.clear();
    loop.reason.clear();
    loop.route.clear();
    loop.ended = false;
    loop.state = Loop_Local;

    BrowserLog( std::string( what ) + " started." );
    BrowserNotifyState();
    return true;
}

bool gBrowserStartLocal()
{
    return BrowserStartLocal( false );
}

bool gBrowserStartReplay()
{
    return BrowserStartLocal( true );
}

void gBrowserStopLocal()
{
    if ( sg_loop.state != Loop_Local )
        return;
    sg_BrowserLocalStop();
}

bool gBrowserScene( int state )
{
    gBrowserLoop & loop = sg_loop;

    if ( loop.state == Loop_Scene )
        return gSceneStart( state );

    if ( loop.state != Loop_Idle )
    {
        BrowserLog( "scene refused, a session is running." );
        return false;
    }

    if ( !gSceneStart( state ) )
        return false;

    // the last session's end was told when it came (`disconnected`); a backdrop after it is a new start. Kept, a later
    // stop of the scene (the desktop client's master list fetch) said `disconnected` again, and the page closed the
    // Server Browser it had just opened as if a game had ended
    loop.ended = false;
    loop.state = Loop_Scene;
    BrowserNotifyState();
    return true;
}

void gBrowserSceneStop()
{
    if ( sg_loop.state != Loop_Scene )
        return;
    gSceneStop();
    sg_loop.state = Loop_Idle;
    BrowserNotifyState();
}

bool gBrowserSessionRunning()
{
    return sg_loop.state == Loop_Connecting || sg_loop.state == Loop_Local;
}

gBrowserState gBrowserGetState()
{
    return BrowserPublicState();
}

std::string const & gBrowserLastReason()
{
    return sg_loop.reason;
}

std::string const & gBrowserUrl()
{
    return sg_loop.url;
}

std::string const & gBrowserIceRoute()
{
    return sg_loop.route;
}

bool gBrowserMessage( tOutput const & title, tOutput const & body, float timeout )
{
    // gBrowserApi.cpp emits the event; here only the log line
    tString t( title ), b( body );
    BrowserLog( "message " + std::string( tColoredString::RemoveColors( t ) ) );
    con << title << ":\n" << body << "\n";
    return true;
}

// *******************************************************************************************
// config persistence
// *******************************************************************************************

#ifdef __EMSCRIPTEN__
void gBrowserPersistRestore()
{
    // the console text over the game view is on by default; natively the
    // first-use menus set it (sr_LoadDefaultConfig), which the browser skips.
    // user.cfg's TEXT_OUT (the page's "hide game log" button) overrides it.
    sr_textOut = true;

    // the var/ directory is the IDBFS mount (aa_api.js); an empty one is the
    // first run: seed it with the browser defaults so they load as user.cfg
    tString const userCfg = tDirectories::Var().GetWritePath( "user.cfg" );
    if ( userCfg.Len() <= 1 || FileExists( static_cast< char const * >( userCfg ) ) )
        return;

    tString const defaults = tDirectories::Config().GetReadPath( "browser_user.cfg" );
    if ( defaults.Len() <= 1 )
        return;

    std::ifstream in( static_cast< char const * >( defaults ), std::ios::binary );
    std::ofstream out( static_cast< char const * >( userCfg ), std::ios::binary );
    out << in.rdbuf();
    std::cout << "BROWSER: first run, user.cfg seeded from " << defaults << "\n";
}
#endif

// tSettingItems (settings_*.cfg values, the custom camera among them) are not
// part of user.cfg (Save() false); natively the user puts them into
// var/autoexec.cfg by hand. The browser page edits these, so they are written
// there on every save (loaded after user.cfg at startup, same IDBFS mount).
static char const * sg_browserSettingNames[] =
{
    "CAMERA_CUSTOM_BACK", "CAMERA_CUSTOM_RISE", "CAMERA_CUSTOM_PITCH",
    "CAMERA_CUSTOM_TURN_SPEED", "CAMERA_CUSTOM_BACK_FROMSPEED", "CAMERA_CUSTOM_RISE_FROMSPEED",
    "CAMERA_CUSTOM_ZOOM", "CAMERA_CUSTOM_TURN_SPEED_180",
    // the glance and the internal camera (the Settings sheet's CAMERA tab)
    "CAMERA_GLANCE_BACK", "CAMERA_GLANCE_RISE", "CAMERA_GLANCE_PITCH",
    "CAMERA_GLANCE_BACK_FROMSPEED", "CAMERA_GLANCE_RISE_FROMSPEED",
    "CAMERA_IN_TURN_SPEED",
    // how zones are drawn (gWinZone.cpp; the Settings sheet's GRAPHICS tab)
    "ZONE_ALPHA", "ZONE_ALPHA_TOGGLE", "ZONE_SEGMENTS", "ZONE_SEG_LENGTH", "ZONE_HEIGHT",
    // the attract scene (gScene.cpp): the page tunes these too
    "SCENE_CAMERA_X", "SCENE_CAMERA_Y", "SCENE_CAMERA_Z", "SCENE_CAMERA_PITCH",
    "SCENE_CAMERA_DIR", "SCENE_CAMERA_FOV", "SCENE_TRANSITION_TIME",
    "SCENE_WALLS_LENGTH", "SCENE_ARENA_SIZE", "SCENE_RIM", "SCENE_FLOOR_DETAIL",
    "SCENE_REPLAY", "SCENE_REPLAY_X", "SCENE_REPLAY_Y", "SCENE_REPLAY_SPEED", "SCENE_REPLAY_ZONE_HEIGHT",
    "SCENE_REPLAY_CAMERA_X", "SCENE_REPLAY_CAMERA_Y", "SCENE_REPLAY_CAMERA_Z",
    "SCENE_REPLAY_CAMERA_PITCH", "SCENE_REPLAY_CAMERA_DIR", "SCENE_REPLAY_CAMERA_FOV",
    "SCENE_REPLAY_CAMERA_MODE", "SCENE_REPLAY_CAMERA_ORBIT", "SCENE_REPLAY_CAMERA_SHOT",
    // the display (sdl_shim.cpp, rGLES2.cpp)
    "BROWSER_MSAA", "BROWSER_BLOOM", "BROWSER_BLOOM_INTENSITY",
    // the quality tiers (gBrowserQuality.cpp)
    "BROWSER_QUALITY", "BROWSER_RENDER_SCALE", "BROWSER_QUALITY_LEVEL",
    // a tier's own, the player's while the quality is Custom (after the tier lines: a fixed
    // tier writes it again on its first frame, Custom keeps it). All of gBrowserQuality.cpp's
    // tier values that user.cfg does not keep: without them a restart in Custom (a change of one
    // of them, the page's CLASSIC look) went back to the game's defaults, with the cycle lighting on
    "TRAIL_GLASS",
    "BROWSER_BLOOM_WIDE", "BROWSER_BLOOM_SPILL", "BROWSER_WALL_GLOW", "CYCLE_LIGHTING",
    "WALL_STYLE", "WALL_EMIT", "WALL_CONTACT_GLOW", "WALL_CONTACT_HEIGHT",
    "FLOOR_REFLECT", "FLOOR_REFLECT_SPREAD", "FLOOR_REFLECT_FADE",
    "STADIUM_CONE_WALLS", "STADIUM_GAME_LIGHTS", "NATIVE_FRAME_DIRECT",
    0
};

std::string gBrowserSettingsText()
{
    std::string text;
    tConfItemBase::tConfItemMap const & map = tConfItemBase::GetConfItemMap();
    for ( char const ** name = sg_browserSettingNames; *name; ++name )
    {
        tConfItemBase::tConfItemMap::const_iterator found = map.find( tString( *name ) );
        if ( found == map.end() )
            continue;
        // a value held for a while (a clip video's BROWSER_QUALITY 3, tConfItemBase::Hold): the player's own
        std::string held;
        std::ostringstream value;
        if ( tConfItemBase::HeldText( found->first, held ) )
            value << held;
        else
            found->second->WriteVal( value );
        text += *name;
        text += " ";
        text += value.str();
        text += "\n";
    }
    return text;
}

bool gBrowserSettingKept( char const * name )
{
    for ( char const ** kept = sg_browserSettingNames; name && *kept; ++kept )
        if ( strcmp( *kept, name ) == 0 )
            return true;
    return false;
}

namespace
{
//! what gBrowserPersistSave writes: user.cfg and the page's settings
std::string SettingsNow()
{
    std::ostringstream s;
    tConfItemBase::SaveAll( s );
    return s.str() + gBrowserSettingsText();
}

std::string sg_settingsSaved; //!< SettingsNow at the last look, "" before the first
}

void gBrowserPersistInGame()
{
    // a replay plays with its record's settings
    if ( gReplay::On() )
        return;

    static int menusLeft = 0;
    static bool wasAlive = false;

    ePlayer * player = ePlayer::PlayerConfig( 0 );
    eNetGameObject const * own = player && player->netPlayer ? player->netPlayer->Object() : NULL;
    bool const alive = own && own->Alive();
    bool const died = wasAlive && !alive;
    wasAlive = alive;

    int const left = uMenu::MenusLeft();
    bool const menuLeft = left != menusLeft && !uMenu::MenuActive();
    if ( !uMenu::MenuActive() )
        menusLeft = left;

    if ( ( !menuLeft && !died ) || SettingsNow() == sg_settingsSaved )
        return;
    gBrowserPersistSave();
}

void gBrowserPersistSave()
{
    // the attract scene forces TEXT_OUT, SHOW_HUD, the sky and the overlays off
    // while it is the backdrop; user.cfg gets the player's values, not those
    // (FLOOR_REFLECT among the page's own settings is one of those)
    gSceneSuspendLook();
    st_SaveConfig();
    sg_settingsSaved = SettingsNow();
    std::string const settings = gBrowserSettingsText();
    gSceneResumeLook();

    gBrowserHostPersist( settings );
}

#endif // AA_PAGE_HOST
