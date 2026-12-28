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

#ifndef ArmageTron_GBROWSER_H
#define ArmageTron_GBROWSER_H

/* The session lifecycle behind the page's command API (gBrowserApi.cpp, web/wasm/aa_api.js,
   contract in web/wasm/API.md), host neutral: AA_PAGE_HOST is the browser client (glue:
   gBrowserWasm.cpp) and the SDL3 desktop client (glue: gBrowserDesktop.cpp). */

#ifdef AA_PAGE_HOST

#include "gBrowserQuality.h"

#include <map>
#include <string>
#include <vector>

class tOutput;

//! the page facing session state (API.md, "State machine")
enum gBrowserState
{
    gBrowser_Idle = 0,          //!< nothing running, connect() allowed
    gBrowser_Connecting = 1,    //!< DataChannel handshake or login
    gBrowser_Syncing = 2,       //!< logged in, syncing objects / waiting for the game
    gBrowser_Playing = 3,       //!< in the game loop
    gBrowser_Disconnected = 4,  //!< the last session ended (reason available), connect() allowed
    gBrowser_Fetching = 5,      //!< in the game, but the round's map is being downloaded
    gBrowser_Local = 6,         //!< the local game against the AI runs (standalone)
    gBrowser_Scene = 7,         //!< the attract scene runs (standalone, no players)
    gBrowser_Replay = 8         //!< a replay plays (standalone, gReplay.h)
};

/* called from main() after the display is up: registers the animation frame
   loop (emscripten_set_main_loop) in the idle state and, if the page's
   location fragment holds a "#ws://host:port/" URL, connects to it right
   away. Does not return. */
void gBrowserStart();

/* the command API. Connect fails (false) while a session is running or when
   the handshake cannot be started. Disconnect is a no-op when idle.
   iceConfig: "" or a JSON object {"iceServers": [...], "iceTransportPolicy":
   "relay"} for the browser's RTCPeerConnection (STUN/TURN servers the page got
   from its platform or configuration; web/wasm/API.md "ICE servers"). It holds
   TURN credentials and is never logged. */
bool gBrowserConnect( std::string const & signallingUrl, std::string const & iceConfig = std::string() );
void gBrowserDisconnect();

/* platform login (platform-contract/README.md): hands a login token to the
   running network session (connecting/syncing/playing); ePlatform sends it
   to the server once the connection is logged in, once. False without a
   session or with an empty token. The token is never logged; a token not
   sent when the session ends is dropped. */
bool gBrowserPlatformLogin( std::string const & token );

/* the local game: the desktop client's "Local Game" (standalone, AI opponents
   from aiplayers.cfg), driven frame by frame like a network session. Ends
   through gBrowserStopLocal() or gBrowserDisconnect(); the page state is then
   "disconnected" with reason "requested". */
bool gBrowserStartLocal();
void gBrowserStopLocal();

/* a replay: the round gReplay::Load took, played like the local game (the
   page state is "replay"). Ends through gReplay::Close() or gBrowserDisconnect(). */
bool gBrowserStartReplay();

/* the attract scene (gScene.cpp): standalone, no player, four scripted states.
   gBrowserScene(k) starts it and plays towards state k, gBrowserSceneStop()
   takes it down and returns to idle. */
bool gBrowserScene( int state );
void gBrowserSceneStop();

gBrowserState gBrowserGetState();
std::string const & gBrowserLastReason();   //!< why the last session ended
std::string const & gBrowserUrl();          //!< the signalling URL of the current/last session
//! the selected ICE candidate pair of the current/last network session as a JSON object
//! ({"local":"relay","remote":"host","protocol":"udp","relayProtocol":"tcp"}), "" if none yet
std::string const & gBrowserIceRoute();

//! stdout, "BROWSER: " prefix; the in-game console only with
//! BROWSER_CONSOLE_LOG 1 (tConsole::BrowserLog)
void gBrowserLog( std::string const & line );

//! tConsole's message callback with a page: a "message" event, no modal loop
bool gBrowserMessage( tOutput const & title, tOutput const & body, float timeout );

/* config persistence: the user's var/ directory is an IDBFS mount (set up by
   web/wasm/aa_api.js before the runtime starts). Restore seeds an empty mount
   with the browser defaults before the configuration is loaded, Save writes
   user.cfg and flushes the mount to IndexedDB. */
void gBrowserPersistRestore();
void gBrowserPersistSave();
//! once a frame in a game: gBrowserPersistSave after a menu was left and when the player's cycle is gone, if a setting
//! changed since the last save. A game that ends hard loses no setting changed in it before that
void gBrowserPersistInGame();
//! the settings gBrowserPersistSave writes to var/autoexec.cfg (tSettingItems the page edits,
//! not part of user.cfg), as "NAME value" lines; exportConfig appends them
std::string gBrowserSettingsText();
//! the item is one of gBrowserSettingsText's: kept across restarts, though not in user.cfg (the page shows it as saved)
bool gBrowserSettingKept( char const * name );

// gBrowserApi.cpp: hooks the loop calls
void gBrowserApiInit();                 //!< installs the console/chat/message hooks
void gBrowserApiReady();                //!< emits the "ready" event: queries may be called now; ends the chat of a page before
void gBrowserApiStateChanged();         //!< emits the "state" event
void gBrowserApiFrame();                //!< per frame: the round rhythm ("round" event), player list / vote change detection
bool gBrowserRoundInPlay();             //!< a round of the session is in play (the last "round" event said started)
void gBrowserApiRequest( char const * event ); //!< emits an event without data (a key asked for a page UI element)
void gBrowserApiScene( int state, bool transitioning ); //!< emits the "scene" event (gScene.cpp)
void gBrowserApiHandshake( char const * step ); //!< emits the "handshake" event: "signalling" / "ice" reached
class ePlayerNetID;
void gBrowserApiCycleDied( ePlayerNetID const * player ); //!< counts a death for the score table (gCycle.cpp)
int gBrowserApiDeaths( ePlayerNetID const * player );     //!< the deaths counted for a player (gHudScores.cpp)

// one frame of the session loop (gBrowser.cpp); the glue's loop calls it
void gBrowserFrame( gBrowserFrameKind kind );
//! a network session or the local game runs
bool gBrowserSessionRunning();

// what the host neutral part asks of its glue (gBrowserWasm.cpp, gBrowserDesktop.cpp)
void gBrowserHostEmit( char const * type, std::string const & json ); //!< an event to the page
double gBrowserHostNow();                                             //!< a clock in ms
void gBrowserHostFrameBegin( gBrowserFrameKind kind );                //!< after tAdvanceFrame()
void gBrowserHostFrameEnd();                                          //!< after the session's frame
void gBrowserHostPersist( std::string const & settings );             //!< keeps gBrowserSettingsText()

#ifdef __EMSCRIPTEN__
void gBrowserInstallInputWake();                                      //!< keys wake a frame (gBrowser.cpp)
#else
/* The desktop client (gBrowserDesktop.cpp). */

//! the part of the interface a player chooses CLASSIC or the page for (INTERFACE_*)
enum gInterfacePart
{
    gInterface_Menu,       //!< the Esc menu, and what it brings: login prompt, votes
    gInterface_Chat,       //!< the chat line, the console input, the lines over the game
    gInterface_Scores,     //!< the score table
    gInterface_Hud         //!< the gauges
};
//! true when the page runs and shows that part
bool gInterfaceIsPage( gInterfacePart part );
//! the classic menus' Interface menu (System Setup): classic or modern per part, the menus closed in games, updates
//! and crash reports, as the page's Interface tab
void gInterfaceClassicMenu();
//! true when the game draws the MODERN HUD itself (INTERFACE_HUD 2, gHudModern.cpp): no page part, no classic gauges
bool gInterfaceHudModern();
//! true when the game draws the chat lines at rest itself in the page's look (INTERFACE_CHAT 2, gHudChat.cpp): typing is
//! the classic chat line's, the page shows no chat during play
bool gInterfaceChatModern();
//! true when the game draws the score table itself in the page's look (INTERFACE_SCORES 2, gHudScores.cpp): the page
//! shows no table during play
bool gInterfaceScoresModern();
//! after the settings load: TEXT_OUT on, whatever user.cfg says. INTERFACE_CHAT decides whether the console lines
//! draw in a game (gBrowserDesktop.cpp sg_consoleLinesHidden); the attract scene, the replays and the menus still turn
//! TEXT_OUT off for a while
void gDesktopTextOutStart();
//! the name of the room the page joined last (its host_context), with its colour codes; "" when none
std::string gDesktopRoomName();

//! from main, instead of MainMenu(): the page over the game until the player quits. False when no
//! page can run (no WebView2 runtime, no page folder, Linux and macOS for now): the caller goes on
//! with the classic menus, and a notice says why.
bool gDesktopRun();
//! whether a page can run at all: the folder and the runtime are there (before any window work)
bool gDesktopPageAvailable();
//! the keys and the mouse are the page's now (the game window's focus moved on purpose)
bool gDesktopPageHasInput();
//! the page is there and listens (not closed for a classic game, not stopped): it answers a server's login question
bool gDesktopPageListens();
//! the game window got the system's keyboard focus (it came to the front, or the app started): while the keys are the
//! page's, the webview takes the focus again at the next frame
void gDesktopWindowFocused();
//! the game's own full screen message (a server's message of the day, uMenu::Message's loop) begins: the page goes
//! away for it, and hears of it (the `message` event: its connecting screen gives way). The next frame after the
//! message shows the page again where it should show
void gDesktopModalMessage();
//! the score table's hook goes with the part and with what the page asked for
void gBrowserApiApplyParts();
//! one call from the page: the name of an aa_* export and its arguments as text
void gBrowserApiCall( std::string const & name, std::vector< std::string > const & args, std::vector< bool > const & isNumber );
//! the mirror the page's desktop host keeps (web/page/src/aa/host/desktop.ts)
std::string gBrowserApiBootJson();
//! the page's key names with the game's numbers, [[code, sym], ...]: the boot's keys, and _keys after a layout change
std::string gBrowserApiKeysJson();
std::string gBrowserApiStateJson();
std::string gBrowserApiBindingsJson();
std::string gBrowserApiTeamsJson();
//! config items whose value changed since the last call, as a JSON array; "" when none
std::string gBrowserApiConfigChanges( std::string const & alsoName = std::string() );
//! what the page's in-game menu has now (its host_menu, sent while a game runs), for the menu the game draws (gHudMenu.h)
struct gDesktopMenu
{
    bool own;            // something only the page's own menu shows: a challenge to a duel, a server's move, the team choice
    bool teams, lineup, eventPage, friends;
    bool clips;          // the page offers CLIPS (a client with the clip viewer); the game says when (gClipViewer::Offered)
    std::string invite;  // the room's link, "" where there is none
    std::map< std::string, std::string > words; // the menu's words in the page's language, UTF-8

    gDesktopMenu(): own( false ), teams( false ), lineup( false ), eventPage( false ), friends( false ), clips( false ) {}
};
gDesktopMenu const & gDesktopMenuInfo();
//! the OS password store's entry of the device session (DESKTOP_SESSION_STORE in a test build), for the clip viewer
std::string gDesktopSessionStore();
//! the page shows over the running game now (a screen, a choice for the mouse, a page part of the HUD or the chat)
bool gDesktopPageOverGame();
//! the page holds a choice for the mouse over the game (the team panel at a join): the menu key is its, to put it away
bool gDesktopPageChoiceShown();
//! a lane of the game's menu that is the page's: "leave", "eventPage" (the page does them, the game is left), "settings",
//! "friends", "teams", "lineup", "player" (`player` its id): that part of the page opens with the keys. "clips" is the game's own:
//! the clip viewer (gClipViewer.h)
void gDesktopMenuAct( std::string const & act, int player );
//! the game's menu opens (true) or closes: the pointer shows while it is up, and is as the page's state says after
void gDesktopMenuCursor( bool menu );
#endif

#endif // AA_PAGE_HOST

#if defined( AA_GLES2 ) && !defined( __EMSCRIPTEN__ )

/* The native client built with --enable-gles: gNative.cpp. */

#include <string>

//! stdout, "NATIVE: " prefix
void gBrowserLog( std::string const & line );
//! from main, before the menus: installs the per frame look (and links gNative.cpp in)
void gNativeStart();

#endif

#endif // ArmageTron_GBROWSER_H
