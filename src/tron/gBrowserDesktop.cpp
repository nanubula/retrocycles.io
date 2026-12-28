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

/* The desktop client's glue for gBrowser.cpp and gBrowserApi.cpp: the same web/page build that
   runs in the browser runs in a webview over the game window (gPageHost.h). The calls and events of web/wasm/API.md go
   over the webview's messages as JSON; web/page/src/aa/host/desktop.ts is the other end, and it answers the page's
   queries from a mirror this file keeps up to date. Nothing blocks on the page.

   This file owns the loop that replaces MainMenu() while a page runs, which part of the interface is the page's
   (INTERFACE_*), who gets the keys and the mouse, whether the page is shown at all, and the fullscreen kind that
   follows from that. With every part classic the webview is closed while a game runs and comes back for a move or
   the end of the game: no processes and no memory for a page nobody sees. Measured with the
   same look in each cell, closed, hidden and no webview draw the same fps.

   It also holds the desktop sign-in: the loopback listener (gDesktopSignIn.h) and the device session
   in the OS password store. The page does the talking to the platform; a token is never logged. */

#include "gBrowser.h"

#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )

#include "gPageHost.h"
#ifdef __linux__
#include "gPageHostLinux.h"
#endif
#include "gDesktopSignIn.h"
#include "gDesktopHeld.h"
#include "gDesktopMessages.h"
#include "tCredentialStore.h"
#include "gGame.h"
#include "gHudMenu.h"
#include "gInterfacePart.h"
#include "gScene.h"
#include "gReplay.h"
#include "gVideoExport.h"
#include "gDesktopLink.h"
#include "gCrashReport.h"
#include "gClipViewer.h"
#include "gKeyLayout.h"
#include "gDesktopNet.h"
#include "gDesktopUpdate.h"
#include "gSettingsImport.h"
#include "cockpit/cCockpit.h"
#include "gLagLens.h"
#include "nNetwork.h"
#include "nServerInfo.h"
#include "nSocket.h"
#include "ePlayer.h"
#include "eTimer.h"
#include "gMenus.h"
#include "rScreen.h"
#include "rSDL.h"
#include "rSysdep.h"
#include "tConfiguration.h"
#include "tConsole.h"
#include "tDirectories.h"
#include "tSysTime.h"
#include "tToDo.h"
#include "tUtf8.h"
#include "uInput.h"
#include "uInputQueue.h"
#include "uKeyCodes.h"
#include "uMenu.h"
#include "rFont.h"
#include "rConsole.h"
#include "rRender.h"

#include "thirdparty/nlohmann/json.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <deque>
#ifdef __APPLE__
#include <memory>
#include <mutex>
#include <thread>
#endif
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// the player's choice per part. The menu: 1 the page's (drawn by the game in a game, gHudMenu.h), 0 classic. The chat,
// the score table and the HUD: 2 MODERN, drawn by the game in the page's look (gHudChat.cpp, gHudScores.cpp,
// gHudModern.cpp), the default, or 0 classic; the page's own over the game (1) is the browser's only, and loads as 2
// (gInterfacePart.h). No page shows over a game for them: a page over the game goes through the compositor, and every
// frame then waits about two screen refreshes. Classic package: classic.cfg sets them to 0
static int sg_interfaceMenu = 1, sg_interfaceChat = 2, sg_interfaceScores = 2, sg_interfaceHud = 2;
static tConfItem< int > sg_interfaceMenuConf( "INTERFACE_MENU", sg_interfaceMenu );
static gInterfacePartConf sg_interfaceChatConf( "INTERFACE_CHAT", sg_interfaceChat );
static gInterfacePartConf sg_interfaceScoresConf( "INTERFACE_SCORES", sg_interfaceScores );
static gInterfacePartConf sg_interfaceHudConf( "INTERFACE_HUD", sg_interfaceHud );

// the notice that no page can run, in full only once
static bool sg_pageNoticeShown = false;
static tConfItem< bool > sg_pageNoticeShownConf( "INTERFACE_PAGE_NOTICE", sg_pageNoticeShown );

#ifdef AA_DESKTOP_TEST_BUILD
// a test can load another page folder (a local build); by default data/page. Test builds only, like the two below
static tString sg_pageFolderSetting( "" );
static tSettingItem< tString > sg_pageFolderConf( "DESKTOP_PAGE_FOLDER", sg_pageFolderSetting );
#endif

// with every part classic the page stays loaded and hidden during a game (no measured fps cost, about 155 MB of memory, and
// a move answers at once). 1: the webview closes instead, and comes back on demand.
static bool sg_closePageInGame = false;
static tConfItem< bool > sg_closePageInGameConf( "DESKTOP_CLOSE_PAGE_IN_GAME", sg_closePageInGame );

// the name of the device session's entry in the OS password store
static char const * const sg_sessionStoreDefault = "Retrocycles device session";
#ifdef AA_DESKTOP_TEST_BUILD
// a test's own command instead of the player's default browser; it gets the URL
static tString sg_testBrowser( "" );
static tConfItemLine sg_testBrowserConf( "DESKTOP_TEST_BROWSER", sg_testBrowser );
// a test keeps its session in an entry of its own
static tString sg_sessionStoreName( sg_sessionStoreDefault );
static tSettingItem< tString > sg_sessionStoreNameConf( "DESKTOP_SESSION_STORE", sg_sessionStoreName );
// a test shows (1) or hides (0) the score table as the SCORE key does, with no key press (windowed pictures)
static void sg_testScores( std::istream & s )
{
    int show = 0;
    s >> show;
    se_UserShowScores( show != 0 );
}
static tConfItemFunc sg_testScoresConf( "DESKTOP_TEST_SCORES", &sg_testScores );
// a test opens the chat line or the console line with a text and the cursor in it, and closes it unsent after a
// while, with no key press (windowed pictures): "<seconds> <cursor> <text>"
static void sg_testLine( std::istream & s, bool console )
{
    double seconds = 0;
    int cursor = 0;
    s >> seconds >> cursor;
    std::string text;
    std::getline( s, text );
    if ( !text.empty() && text[0] == ' ' )
        text.erase( 0, 1 );
    while ( !text.empty() && ( text[ text.size() - 1 ] == '\r' || text[ text.size() - 1 ] == '\n' ) )
        text.erase( text.size() - 1 );
    if ( console )
        sg_TestConsoleLine( tString( text.c_str() ), cursor, seconds );
    else
        se_TestChatLine( tString( text.c_str() ), cursor, seconds );
}
static void sg_testChatLine( std::istream & s ) { sg_testLine( s, false ); }
static void sg_testConsoleLine( std::istream & s ) { sg_testLine( s, true ); }
static tConfItemFunc sg_testChatLineConf( "DESKTOP_TEST_CHAT_LINE", &sg_testChatLine );
static tConfItemFunc sg_testConsoleLineConf( "DESKTOP_TEST_CONSOLE_LINE", &sg_testConsoleLine );
// a test shows a chat line from another player of the game, as the room would: "team <text>" to that player's
// teammates, "whisper <text>" to the player at this keyboard, "sent <text>" a whisper of that player to the other
// (pictures of other players' lines in a local game)
static void sg_testChatFrom( std::istream & s )
{
    std::string kind;
    s >> kind;
    std::string text;
    std::getline( s, text );
    if ( !text.empty() && text[0] == ' ' )
        text.erase( 0, 1 );
    while ( !text.empty() && ( text[ text.size() - 1 ] == '\r' || text[ text.size() - 1 ] == '\n' ) )
        text.erase( text.size() - 1 );
    ePlayerNetID * me = NULL, * other = NULL;
    for ( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
    {
        ePlayerNetID * p = se_PlayerNetIDs( i );
        if ( p->Owner() == sn_myNetID && p->IsHuman() )
            me = me ? me : p;
        else
            other = other ? other : p;
    }
    if ( !other || !se_browserChatHook || ( kind != "team" && !me ) )
        return;
    ePlayerNetID * const from = kind == "sent" ? me : other;
    tColoredString line;
    line << *from << tColoredString::ColorString( 1, 1, .5 ) << " --> ";
    if ( kind == "whisper" )
        line << *me;
    else if ( kind == "sent" )
        line << *other;
    else
        line << tOutput( "$player_team_message" );
    line << tColoredString::ColorString( 1, 1, .5 ) << ": " << text.c_str();
    (*se_browserChatHook)( from, line );
}
static tConfItemFunc sg_testChatFromConf( "DESKTOP_TEST_CHAT_FROM", &sg_testChatFrom );
#endif

// frames per second out of a game for an idle window: it does not need more
static REAL const sg_idleFps = 60;

// the page's backdrop (the attract scene) moves: it runs at the display's refresh rate, as a game does on a
// high refresh monitor; 60 there looked choppy behind the menu
static REAL sg_SceneFps()
{
#if SDL_VERSION_ATLEAST( 3, 0, 0 )
    SDL_DisplayMode const * mode = SDL_GetCurrentDisplayMode( SDL_GetPrimaryDisplay() );
    if ( mode && mode->refresh_rate > sg_idleFps )
        return mode->refresh_rate;
#endif
    return sg_idleFps;
}

// with DESKTOP_CLOSE_PAGE_IN_GAME and every part classic the webview closes this long after the game started or the sheet closed: the page finishes
// what it does at a connect, and a player who reopens the menu at once does not wait
static double const sg_closeDelay = 2;
// how long the page may take to come back before the keys go to the game again
static double const sg_pageLoadSeconds = 15;
// a sign-in waits this long for the browser; the socket closes at the first valid answer
static double const sg_signInSeconds = 300;

namespace
{
enum gLoopRun { Run_None, Run_Page };

struct gDesktopState
{
    gLoopRun run = Run_None;
    bool pageReady = false;     // the page said it is there: it has its mirror
    bool pageWantsKeys = false; // the focus is in a page field or sheet (host/desktop.ts)
    double eagerUntil = -1;     // a key asked for a page element: the keys go there ahead of its answer
    bool visible = false;
    bool input = false;
    bool refocus = false;       // the window got the system's focus while the keys are the page's (gDesktopWindowFocused)
    double composeUntil = -1;   // the window got a dead key for the page: its letter comes to the window too (gDesktopTakeKey)
    bool pointer = false;       // the mouse to the page, the keys to the game
    // what the page holds over a running game without the keys (host_show): 0 nothing, 1 a screen (the login at a
    // join), 2 a choice for the mouse (the team bar)
    int pageShows = 0;
    bool exclusiveNow = false;
    int width = 0, height = 0;
    double nextTick = 0, nextConfig = 0, frameDue = 0, nextTeams = 0;
    bool fullscreenTold = false;
    // the classic server list: asked for (MasterAsk), being polled, the master's news due (fetchAt, -1 none); the master
    // is asked once a run and on REFRESH, the servers themselves each time. masterWanted 1: asked, 2: REFRESH, 3: the saved
    // list only (the page asks the platform's list meanwhile)
    int masterWanted = 0;
    // the platform's copy of the masters' list from the page (host_master_list), taken at the next frame
    std::vector< nServerInfo::ListedServer > masterList;
    bool masterListWanted = false;
    // P: one server asked again (host_master "ping host:port"); its answer is taken until then (-1: none)
    double masterPingUntil = -1;
    bool masterQuery = false, masterLoaded = false, masterFetched = false;
    bool masterFetching = false;    // the master server is asked, a step a frame (nServerInfo::GetFromMasterPoll)
    std::string masterNote;         // how the last ask failed, for the page: "", "noAnswer", "refused"
    int masterScene = 0;            // the attract scene that ran before, started again after it
    double nextMaster = 0, masterFetchAt = -1, masterQueryFrom = 0;
    std::string lastBindings, lastTeams;
    std::string lastCockpits; // the HUD files the page has (_cockpits)
    std::string lastDisplays; // the displays the page has (_displays)
    std::string lastKeys;     // the key names the page has (_boot, _keys)
    unsigned keymapChanges = 0; // sr_KeymapChanges when lastKeys was made
    std::string lastReplay = "null"; // the replay state the page has (_replay)
    double nextReplay = 0;
    std::deque< std::string > inbox;

    bool pageClosed = false;    // taken away for an all-classic game
    bool appReady = false;      // the page's screens listen (host_app_ready): events from here on arrive
    double appReadyBy = -1;     // a page that never says so counts as ready from here
    double closeAt = -1;
    double reopenedAt = -1;     // for the log: how long it took
    double wantOpenUntil = -1;  // an event waits for the page (a move)
    // what waits for the page: events and keys, in order
    std::deque< std::pair< std::string, std::string > > waiting;
    std::string context;        // what the page wants back when it reloads (host_context)
    gDesktopMenu menu;          // what the page's in-game menu has (host_menu)
    double menuBackAt = -1;     // the player stepped back out of what the game's menu opened (host_menu_back)
    std::string menuBackAct;
    int menuBackPlayer = 0;
    std::string dataFolder;

    bool lost = false;          // the page stopped by itself (gPageHost_Ended): classic until it is back
    int losses = 0;             // stops in a row, a few minutes apart at most
    double lostAt = -1;

    gDesktopSignInListener signIn;
    std::string session;        // the device session, as read from the store or just given
    bool sessionRead = false;
};
gDesktopState sg;
}

bool gDesktopPageHasInput()
{
    return sg.run == Run_Page && sg.input;
}

bool gDesktopPageListens()
{
    return sg.run == Run_Page && !sg.pageClosed && !sg.lost && sg.appReady;
}

void gDesktopWindowFocused()
{
    if ( sg.run == Run_Page && sg.input )
        sg.refocus = true;
}

gDesktopMenu const & gDesktopMenuInfo()
{
    return sg.menu;
}

// the classic menus' Interface menu, as the page's Interface tab. Items show last made first
void gInterfaceClassicMenu()
{
    uMenu menu( "$interface_menu_text" );

    uMenuItemSelection< int > crashReports( &menu, "$crash_reports_setting_text", "$crash_reports_setting_help", gCrashReportSetting() );
    crashReports.NewChoice( "$crash_reports_never_text", "$crash_reports_never_help", 2 );
    crashReports.NewChoice( "$crash_reports_always_text", "$crash_reports_always_help", 1 );
    crashReports.NewChoice( "$crash_reports_ask_text", "$crash_reports_ask_help", 0 );
    uMenuItemFunction updates( &menu, "$desktop_update_title", "$desktop_update_menu_help", &gDesktopUpdateClassicMenu );

    uMenuItemToggle closeMenus( &menu, "$interface_close_page_text", "$interface_close_page_help", sg_closePageInGame );

    // 0 classic; the menu's modern is 1, the other parts' 2 (gInterfacePart.h)
    struct Part
    {
        uMenuItemSelection< int > item;
        Part( uMenu & menu, char const * text, char const * help, int & value, int modern )
            : item( &menu, text, help, value )
        {
            item.NewChoice( "$interface_classic_text", "$interface_classic_help", 0 );
            item.NewChoice( "$interface_modern_text", "$interface_modern_help", modern );
        }
    };
    Part hud( menu, "$interface_hud_text", "$interface_hud_help", sg_interfaceHud, 2 );
    Part scores( menu, "$interface_scores_text", "$interface_scores_help", sg_interfaceScores, 2 );
    Part chat( menu, "$interface_chat_text", "$interface_chat_help", sg_interfaceChat, 2 );
    Part escMenu( menu, "$interface_esc_menu_text", "$interface_esc_menu_help", sg_interfaceMenu, 1 );

    menu.Enter();
}

bool gInterfaceIsPage( gInterfacePart part )
{
    if ( sg.run != Run_Page || sg.lost || gPageHostGetState() == gPageHost_Failed )
        return false;
    switch ( part )
    {
    case gInterface_Menu: return sg_interfaceMenu != 0;
    // the page's own chat, score table and HUD are the browser's only (gInterfacePart.h)
    case gInterface_Chat:
    case gInterface_Scores:
    case gInterface_Hud: return false;
    }
    return false;
}

bool gInterfaceHudModern()
{
    return sg_interfaceHud == 2;
}

bool gInterfaceChatModern()
{
    return sg_interfaceChat == 2;
}

bool gInterfaceScoresModern()
{
    return sg_interfaceScores == 2;
}

// the classic console's lines over a game: only the classic chat has them (INTERFACE_CHAT 0, or 1 with no page). The
// page's chat (1) and the game's lines in the page's look (2) show the chat themselves; the console line (the console
// key) and a console scrolled back still show the lines. TEXT_OUT is on from the start (gDesktopTextOutStart)
static bool sg_consoleLinesHidden()
{
    return se_PlayerNetIDs.Len() > 0 && !se_ConsoleLineOpen() && ( gInterfaceChatModern() || gInterfaceIsPage( gInterface_Chat ) );
}

namespace
{
struct gConsoleLinesHook
{
    gConsoleLinesHook() { rConsole::s_linesHidden = &sg_consoleLinesHidden; }
};
gConsoleLinesHook const sg_consoleLinesHook;
}

void gDesktopTextOutStart()
{
    sr_textOut = true;
}

std::string gDesktopRoomName()
{
    // the page's room entry (host_context, a ServerEntry), read again only when it changes
    static std::string context, name;
    if ( sg.context != context )
    {
        context = sg.context;
        name.clear();
        nlohmann::json const room = nlohmann::json::parse( context, nullptr, false );
        if ( room.is_object() && room.contains( "name" ) && room["name"].is_string() )
            name = room["name"].get< std::string >();
    }
    return name;
}

void gPageHostOnMessage( std::string const & text )
{
    sg.inbox.push_back( text );
}

// *******************************************************************************************
// events to the page
// *******************************************************************************************

static void Post( char const * type, std::string const & json )
{
    if ( !sg.pageReady && strcmp( type, "_boot" ) != 0 )
        return;
    gPageHostPost( std::string( type ) + "\n" + json );
}

// what the page asks for before its boot: its session is read first of all
static void PostNow( char const * type, std::string const & json )
{
    gPageHostPost( std::string( type ) + "\n" + json );
}

// *******************************************************************************************
// what waits for a closed page: rounds and clip marks
// *******************************************************************************************

// With the page closed in a game (DESKTOP_CLOSE_PAGE_IN_GAME) the rounds of the game's own recording (recordRound) and
// the clip key's marks wait here, in memory (gDesktopHeld.h): the last 8 rounds in 48 MB at most, the last 20 marks. The
// page asks for them once it listens (host_held): each round comes as _heldRound, then _heldMarks with the marks and the
// ids of every round that waits. The page keeps them as a recordRound and a live press (platform/heldGame.ts) and says
// what it took (host_held_taken); only that goes. A page that loads again gets what it did not take again, and knows
// the ids it took already. The browser has no closed page and none of this.
static gDesktopHeld sg_heldRounds( 8, 48u << 20 );
static gDesktopHeld sg_heldMarks( 20, 256u << 10 );
static bool sg_heldWanted = false; // the page that runs now asked for them

// what the page said of the game it can clip, with the clip key (host_clip_key): {serverId, server, room, device,
// seconds}; null while it said none. It stays when the page closes: a press then makes its mark from it
static nlohmann::json sg_clipGame;

// the last round that ended while it was recorded: a press in the first seconds of the next round means its end
// (clipsModel.ts clipLastRound)
struct gEndedRound
{
    bool have = false;
    long long unixTime = 0;
    double start = 0, end = 0, at = 0; // game times; at: the wall clock in ms
};
static gEndedRound sg_endedRound;

// the wall clock in ms, as the page's Date.now()
static double WallMs()
{
    return static_cast< double >( std::chrono::duration_cast< std::chrono::milliseconds >( std::chrono::system_clock::now().time_since_epoch() ).count() );
}

// a recordRound event on its way: the round's facts before its file ("bytes" comes after them, gBrowserApi.cpp
// RecordRound), and with no page to take it, it waits
static bool HoldRound( std::string const & json )
{
    size_t const bytes = json.find( ",\"bytes\":" );
    nlohmann::json const facts = nlohmann::json::parse( bytes == std::string::npos ? json : json.substr( 0, bytes ) + "}", nullptr, false );
    if ( !facts.is_object() )
        return false;
    long long const unixTime = facts.value( "unixTime", 0LL );
    bool const running = facts.value( "running", false );
    if ( facts.value( "ended", true ) && !running )
    {
        sg_endedRound.have = true;
        sg_endedRound.unixTime = unixTime;
        sg_endedRound.start = facts.value( "start", 0.0 );
        sg_endedRound.end = facts.value( "end", 0.0 );
        sg_endedRound.at = WallMs();
    }
    // the page takes it now, and nothing older waits that would come after it
    if ( sg.appReady && sg_heldRounds.Items().empty() )
        return false;
    // the same round again (more of one that still ran) takes the first one's place
    std::string const id = "r" + std::to_string( unixTime ) + "-" + std::to_string( facts.value( "serial", 0 ) );
    std::string const server = sg_clipGame.is_object() && sg_clipGame.contains( "server" ) && sg_clipGame["server"].is_string() ? sg_clipGame["server"].get< std::string >() : "";
    std::string const held = "{\"id\":" + nlohmann::json( id ).dump() + ",\"server\":" + nlohmann::json( server ).dump( -1, ' ', false, nlohmann::json::error_handler_t::replace ) + ",\"round\":" + json + "}";
    int const dropped = sg_heldRounds.Dropped();
    if ( !sg_heldRounds.Add( id, held ) )
        gBrowserLog( "round " + id + " not held: too big (" + std::to_string( json.size() ) + " bytes)" );
    else
        gBrowserLog( "round " + id + " held for the page (" + std::to_string( sg_heldRounds.Items().size() ) + " wait, " + std::to_string( sg_heldRounds.Bytes() >> 10 ) + " KB"
                     + ( sg_heldRounds.Dropped() > dropped ? ", the oldest dropped)" : ")" ) );
    return true;
}

// what waits, to the page that asked for it: the rounds first, then the marks with the ids of all
static void SendHeld()
{
    if ( !sg_heldWanted || !sg.appReady || !sg.pageReady )
        return;
    bool any = false;
    nlohmann::json rounds = nlohmann::json::array();
    for ( gDesktopHeld::Item & round : sg_heldRounds.Items() )
    {
        rounds.push_back( round.id );
        if ( round.sent )
            continue;
        Post( "_heldRound", round.json );
        round.sent = any = true;
    }
    nlohmann::json marks = nlohmann::json::array();
    for ( gDesktopHeld::Item & mark : sg_heldMarks.Items() )
    {
        nlohmann::json const m = nlohmann::json::parse( mark.json, nullptr, false );
        if ( m.is_object() )
            marks.push_back( m );
        any = any || !mark.sent;
        mark.sent = true;
    }
    if ( !any )
        return;
    gBrowserLog( "held for the page: " + std::to_string( rounds.size() ) + " rounds, " + std::to_string( marks.size() ) + " clip marks" );
    Post( "_heldMarks", nlohmann::json( { { "rounds", rounds }, { "marks", marks } } ).dump( -1, ' ', false, nlohmann::json::error_handler_t::replace ) );
}

// the page that runs now got nothing yet
static void HeldToNewPage()
{
    sg_heldWanted = false;
    sg_heldRounds.Unsent();
    sg_heldMarks.Unsent();
}

// the pointer shows only where there is something to click: the page with the keys or the mouse, and the game's own
// Esc menu (gHudMenu.h). Never over a game with nothing of that open, in a window too. Out of the window it is the system's
static bool sg_menuCursor = false;
static void ShowCursor()
{
    bool const show = ( sg.run == Run_Page && ( sg.input || sg.pointer ) ) || sg_menuCursor;
    // SDL changes nothing when it is so already; the check keeps SDL_ShowCursor from its other work (MOUSE_GRAB's
    // warps leave it a relative mode to end)
#if SDL_VERSION_ATLEAST(3,0,0)
    bool const shown = SDL_CursorVisible();
#else
    bool const shown = SDL_ShowCursor( SDL_QUERY ) == SDL_ENABLE;
#endif
    if ( show != shown )
        SDL_ShowCursor( show ? 1 : 0 );
}

void gDesktopMenuCursor( bool menu )
{
    sg_menuCursor = menu;
    ShowCursor();
}

static void SetInput( bool input )
{
    if ( input == sg.input )
        return;
    sg.input = input;
    gPageHostSetInput( input );
#ifndef __APPLE__
    // the keys the window still gets go to the page as what they typed (gDesktopTakeKey). Not on macOS: the system's
    // text input would make the game window's text field the first responder, and the webview takes the keys itself there
    sr_TextInputForPage( input );
#endif
    ShowCursor();
}

static void SetPointer( bool pointer )
{
    if ( pointer == sg.pointer )
        return;
    sg.pointer = pointer;
    gPageHostSetPointer( pointer );
    ShowCursor();
}

void gDesktopModalMessage()
{
    if ( sg.run != Run_Page )
        return;
    gBrowserHostEmit( "message", "{}" );
    // no frame of the page loop runs during the message: nothing of the page stands over it
    if ( sg.visible )
    {
        sg.visible = false;
        gBrowserLog( "page hidden for a full screen message" );
        gPageHostSetVisible( false );
    }
    SetInput( false );
    SetPointer( false );
}


// an event that opens a part of the page that takes the keys: the menu, the chat line, the Console, and what the game's
// own menu opens in the page (gDesktopMenuAct; not LEAVE THE GAME and EVENT PAGE, which leave the game)
static bool OpensKeys( std::string const & type, std::string const & json )
{
    if ( type == "menuOpen" || type == "chatOpen" || type == "consoleOpen" )
        return true;
    if ( type != "menuAct" )
        return false;
    nlohmann::json const act = nlohmann::json::parse( json, nullptr, false );
    return act.is_object() && act.contains( "act" ) && act["act"] != "leave" && act["act"] != "eventPage";
}

void gBrowserHostEmit( char const * type, std::string const & json )
{
    if ( sg.run != Run_Page )
        return;
    // a round of the game's own recording waits while there is no page to take it (it would be lost)
    if ( !strcmp( type, "recordRound" ) && HoldRound( json ) )
        return;
    // the page's element is on its way: its keys, from here on (the first key after Esc or the chat key). Moving the
    // focus takes the webview some 20 ms; gDesktopTakeKey carries what the window gets until then
    double const now = tRealSysTimeFloat();
    bool const opens = OpensKeys( type, json );
    if ( opens )
    {
        // a closed page takes longer: the keys wait with the event
        sg.eagerUntil = now + ( sg.appReady ? .6 : sg_pageLoadSeconds );
        SetInput( true );
    }
    // the page is away or on its way: what needs it waits for it, and ApplyInterface brings it back
    bool const move = !strcmp( type, "move" );
    if ( ( !sg.appReady || !sg.waiting.empty() ) && ( opens || move ) )
    {
        if ( move )
            sg.wantOpenUntil = now + sg_pageLoadSeconds;
        sg.waiting.emplace_back( type, json );
        return;
    }
    Post( type, json );
}

// the chat line drawn by the game (INTERFACE_CHAT 2) got text it cannot show (outside Latin-1: an input method's
// Chinese, Japanese or Korean, an emoji): the page's chat line takes over for this one line, with the text so far and the
// new text at the cursor (se_chatHandoverHook). The page shows its line over the game until it is sent or closed
static bool ChatHandover( tString const & typed, int cursor, std::string const & utf8 )
{
    if ( sg.run != Run_Page || sg.lost || gPageHostGetState() == gPageHost_Failed || !gInterfaceChatModern() )
        return false;
    auto const fromLatin1 = []( std::string const & latin1 ) {
        std::string out;
        for ( unsigned char const c : latin1 )
        {
            if ( c < 0x80 )
                out += char( c );
            else
            {
                out += char( 0xC0 | ( c >> 6 ) );
                out += char( 0x80 | ( c & 0x3F ) );
            }
        }
        return out;
    };
    std::string const text( static_cast< char const * >( typed ) );
    size_t const at = std::min( text.size(), size_t( std::max( 0, cursor ) ) );
    std::string const line = fromLatin1( text.substr( 0, at ) ) + utf8 + fromLatin1( text.substr( at ) );
    gBrowserLog( "chat line: text outside Latin-1, the page's line takes over" );
    gBrowserHostEmit( "chatOpen", nlohmann::json( { { "prefill", line }, { "handover", true } } ).dump( -1, ' ', false, nlohmann::json::error_handler_t::replace ) );
    return true;
}
namespace
{
struct gChatHandoverHook
{
    gChatHandoverHook() { se_chatHandoverHook = &ChatHandover; }
};
gChatHandoverHook const sg_chatHandoverHook;
}

void gDesktopMenuAct( std::string const & act, int player )
{
    if ( sg.run != Run_Page )
        return;
    gBrowserLog( "game menu: " + act );
    // CLIPS: the clip viewer over the game, the game's own (gClipViewer.h)
    if ( act == "clips" )
    {
        gClipViewer::Open();
        return;
    }
    // no page to leave through (it did not come back): the game leaves by itself
    if ( act == "leave" && !sg.appReady )
    {
        if ( gBrowserGetState() == gBrowser_Local )
            gBrowserStopLocal();
        else
            gBrowserDisconnect();
        return;
    }
    nlohmann::json event = { { "act", act } };
    if ( act == "player" )
        event["id"] = player;
    gBrowserHostEmit( "menuAct", event.dump() );
}

double gBrowserHostNow()
{
    return tRealSysTimeFloat() * 1000;
}

void gBrowserHostPersist( std::string const & settings )
{
    // the clip viewer never writes the player's settings
    if ( st_configReadOnly )
        return;
    // not autoexec.cfg: that one is the player's own on the desktop
    std::ofstream file;
    if ( tDirectories::Var().Open( file, "page_settings.cfg", std::ios::out, true ) )
        file << "# written by the page on every save: settings that are not part of user.cfg\n" << settings;
}

// the page's key names and the game's numbers with the player's layout, as the key events have them (gKeyLayout.h)
static int PageKeySym( char const * code )
{
#if SDL_VERSION_ATLEAST(3,0,0)
    return gKeyLayoutSymFromCode( code );
#else
    return su_KeySymFromCode( code ? code : "" );
#endif
}

static char const * PageKeyCode( int sym )
{
#if SDL_VERSION_ATLEAST(3,0,0)
    return gKeyLayoutCodeFromSym( sym );
#else
    return su_KeyCodeFromSym( sym );
#endif
}

// a key press the game window still gets while the keys are the page's (the focus is on its way): the page's,
// as the character the key typed with the player's layout (the system's text input is on meanwhile, sr_TextInputForPage):
// an accented letter of the layout, the one letter a dead key and the key after it make. The dead key itself goes nowhere,
// and the window keeps the focus until its letter came (ApplyInterface), so the two still make one letter
bool gDesktopTakeKey( SDL_Event const & event )
{
    if ( sg.run != Run_Page || !sg.input )
        return false;
    auto const send = []( std::string const & key, char const * code ) {
        sg.composeUntil = -1;
        std::string const json = nlohmann::json( { { "key", key }, { "code", code } } ).dump();
        if ( sg.appReady && sg.waiting.empty() )
            Post( "_key", json );
        else
            sg.waiting.emplace_back( "_key", json );
    };
#if SDL_VERSION_ATLEAST(3,0,0)
    // text outside Latin-1 (an input method's): a key for each character
    if ( event.type == SDL_EVENT_TEXT_INPUT )
    {
        std::string const text = sr_TextOf( event );
        for ( std::size_t at = 0; at < text.size(); )
        {
            std::uint32_t codePoint = 0;
            int const length = tUtf8Sequence( text, at, codePoint );
            // (a broken byte goes: the JSON takes UTF-8 only)
            unsigned char const byte = static_cast< unsigned char >( text[at] );
            if ( length > 0 || ( byte >= 32 && byte < 127 ) )
                send( text.substr( at, length > 0 ? length : 1 ), "" );
            at += length > 0 ? length : 1;
        }
        return true;
    }
#endif
    if ( event.type != SDL_KEYDOWN )
        return false;
    int const sym = event.key.keysym.sym;
    char const * code = PageKeyCode( sym );
    Uint16 const unicode = sr_KeysymUnicode( event.key.keysym );
    bool const command = ( event.key.keysym.mod & ( KMOD_CTRL | KMOD_LALT | KMOD_GUI ) ) != 0;
    if ( unicode == 0 && sr_TextInputNow() && !command && sym >= 32 && sym < 256 && sym != 127 )
    {
        // a key of the layout that typed nothing (yet): a dead key
        sg.composeUntil = tRealSysTimeFloat() + 2;
        return true;
    }
    std::string key;
    if ( unicode >= 32 && unicode < 127 )
        key = std::string( 1, static_cast< char >( unicode ) );
    else if ( unicode >= 160 && unicode < 256 )
        key = { static_cast< char >( 0xc0 | ( unicode >> 6 ) ), static_cast< char >( 0x80 | ( unicode & 0x3f ) ) };
    else if ( sym == 27 )
        key = "Escape";
    else if ( sym == 13 )
        key = "Enter";
    else if ( sym == 9 )
        key = "Tab";
    else if ( sym == 8 )
        key = "Backspace";
    else
        key = code;
    send( key, code );
    return true;
}

// The page's clip key (platform/liveClips.ts, host_clip_key): in a game the keys are the game window's, so the page
// never sees the key. Its press goes to the page here (_clip) before the bindings, as the browser's page takes it
// before the game: an instant chat on the same key does not go out. The page says the key while a game it can clip
// plays, and none after; its answer comes back as a line (host_clip_note).
static uKeyCombo sg_clipKey;
static std::string sg_clipKeyText; // as the page wrote it: read again when the layout changes
static bool sg_clipKeyDown = false;
static double sg_clipMarkAt = -1e9; // the wall clock of the last mark, in ms
static unsigned sg_clipMarks = 0;

// the key is named by its place ("Ctrl+Shift+KeyZ"): the number its press gives with the player's layout
static void SetClipKey( std::string const & text )
{
    uKeyCombo combo;
    su_KeyComboFromText( text.c_str(), combo, &PageKeySym );
    if ( combo.sym != sg_clipKey.sym )
        sg_clipKeyDown = false;
    sg_clipKey = combo;
    sg_clipKeyText = text;
}

// a press with no page: what the page reads at a press (_state: the game time, the recording, the names) and what it
// said of the game (sg_clipGame) wait as a mark, and the page turns it into a draft as it does a press
// (platform/heldGame.ts). Where it cannot be a clip at all, the line says so now
static void ClipMark()
{
    if ( !sg_clipGame.is_object() )
    {
        gBrowserLog( "clip key: no page, and it said nothing of the game" );
        con << tOutput( "$desktop_clip_no_page" );
        return;
    }
    nlohmann::json const state = nlohmann::json::parse( gBrowserApiStateJson(), nullptr, false );
    if ( !state.is_object() )
        return;
    std::string const st = state.value( "state", "" );
    bool const room = sg_clipGame.value( "room", false ), device = sg_clipGame.value( "device", false );
    // a pickup server: the platform keeps its pickup matches, and the page finds the mark's round there later
    bool const pickup = sg_clipGame.contains( "pickup" ) && sg_clipGame["pickup"].is_string();
    if ( st == "local" || !( room || device || pickup ) )
    {
        gBrowserLog( "clip key: no page, the game is not recorded" );
        con << tOutput( "$desktop_clip_not_recorded" );
        return;
    }
    if ( st != "playing" )
        return;
    double const now = WallMs();
    // the same moment pressed twice is one clip (App.tsx)
    if ( now - sg_clipMarkAt < 1500 )
        return;
    auto const number = []( nlohmann::json const & from, char const * key ) {
        return from.contains( key ) && from[key].is_number() ? from[key] : nlohmann::json();
    };
    nlohmann::json const recordSince = number( state, "recordSince" );
    bool const ended = sg_endedRound.have && now - sg_endedRound.at <= 12000;
    // only this device records, and no round now nor one that just ended: nothing to clip
    if ( !room && !pickup && recordSince.is_null() && !ended )
    {
        gBrowserLog( "clip key: no page, no round recorded now" );
        con << tOutput( "$desktop_clip_not_now" );
        return;
    }
    sg_clipMarkAt = now;
    // the local player, and the player the camera follows when that is another (clipsModel.ts pressNames): not while the
    // player's own death is in the clip's window (they were in it: the clip follows them, not their teammate or killer)
    nlohmann::json self, follow;
    nlohmann::json const deadFor = number( state, "deadFor" );
    double const seconds = sg_clipGame.value( "seconds", 0.0 );
    bool const diedInWindow = !deadFor.is_null() && deadFor.get< double >() < seconds;
    nlohmann::json const watching = diedInWindow ? nlohmann::json() : number( state, "watching" );
    if ( state.contains( "players" ) && state["players"].is_array() )
        for ( nlohmann::json const & p : state["players"] )
        {
            if ( !p.is_object() || !p.contains( "name" ) || !p["name"].is_string() )
                continue;
            bool const local = p.value( "local", false );
            if ( local && self.is_null() )
                self = p["name"];
            else if ( !local && !watching.is_null() && p.contains( "id" ) && p["id"] == watching )
                follow = p["name"];
        }
    std::string const id = "m" + std::to_string( static_cast< long long >( now ) ) + "-" + std::to_string( ++sg_clipMarks );
    nlohmann::json mark = {
        { "id", id },
        { "at", now },
        { "gameTime", number( state, "gametime" ) },
        { "recordSince", recordSince },
        { "recordUnix", number( state, "recordUnix" ) },
        { "recordWhy", state.contains( "recordWhy" ) && state["recordWhy"].is_string() ? state["recordWhy"] : nlohmann::json() },
        { "address", state.value( "url", "" ) },
        { "self", self },
        { "follow", follow },
        { "game", sg_clipGame },
    };
    if ( sg_endedRound.have )
        mark["ended"] = { { "unixTime", sg_endedRound.unixTime }, { "start", sg_endedRound.start }, { "end", sg_endedRound.end }, { "at", sg_endedRound.at } };
    sg_heldMarks.Add( id, mark.dump( -1, ' ', false, nlohmann::json::error_handler_t::replace ) );
    gBrowserLog( "clip key: no page, marked (" + std::to_string( sg_heldMarks.Items().size() ) + " wait)" );
    con << tOutput( "$desktop_clip_marked" );
}

bool gDesktopClipKey( SDL_Event const & event )
{
    if ( event.type == SDL_KEYUP && sg_clipKeyDown && event.key.keysym.sym == sg_clipKey.sym )
    {
        sg_clipKeyDown = false;
        return true;
    }
    if ( sg.run != Run_Page || sg.input || !sg_clipKey.sym || event.type != SDL_KEYDOWN || event.key.keysym.sym != sg_clipKey.sym )
        return false;
    int const mod = event.key.keysym.mod;
    if ( ( ( mod & KMOD_CTRL ) != 0 ) != sg_clipKey.ctrl || ( ( mod & KMOD_ALT ) != 0 ) != sg_clipKey.alt
         || ( ( mod & KMOD_SHIFT ) != 0 ) != sg_clipKey.shift || ( mod & KMOD_META ) )
        return false;
    sg_clipKeyDown = true;
    // the page was closed for an all-classic game (DESKTOP_CLOSE_PAGE_IN_GAME) or stopped: the game marks the press
    // itself, and the page makes the clip when it is back
    if ( !sg.appReady || sg.pageClosed )
    {
        ClipMark();
        return true;
    }
    gBrowserLog( "clip key" );
    // the page's copy of the state first: it gets none while it is hidden in a game (gBrowserHostFrameBegin), and the press
    // reads the game time and the recording from it
    Post( "_state", gBrowserApiStateJson() );
    Post( "_clip", "{}" );
    return true;
}

// *******************************************************************************************
// who sees and hears what
// *******************************************************************************************

static bool InGame()
{
    switch ( gBrowserGetState() )
    {
    case gBrowser_Syncing:
    case gBrowser_Playing:
    case gBrowser_Fetching:
    case gBrowser_Local:
        return true;
    default:
        return false;
    }
}

bool gDesktopPageChoiceShown()
{
    return sg.run == Run_Page && !sg.lost && !sg.pageClosed && sg.pageShows == 2;
}

bool gDesktopPageOverGame()
{
    return sg.run == Run_Page && !sg.lost && ( sg.visible || sg.pageShows > 0 );
}

static bool AllClassic()
{
    return !sg_interfaceMenu;
}

// a network game, and the player at this computer on no team now or next round, nor watching by choice (or not there
// yet, while the game syncs): the page may have to log in or offer the teams (App.tsx teamChoice), so it stays loaded
// and gets the game's state
static bool LocalTeamless( bool evenWatching = false )
{
    gBrowserState const state = gBrowserGetState();
    if ( sn_GetNetState() != nCLIENT || ( state != gBrowser_Syncing && state != gBrowser_Playing && state != gBrowser_Fetching ) )
        return false;
    for ( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
    {
        ePlayerNetID const * p = se_PlayerNetIDs( i );
        if ( p && p->Owner() == sn_myNetID && p->IsHuman() )
            return !p->CurrentTeam() && !p->NextTeam() && ( evenWatching || !p->IsSpectating() );
    }
    return state == gBrowser_Syncing;
}

// in a game with nobody at this computer on a team, now or next round. A player whose cycle is gone still has a team: the
// window must not change at each death and each new round
static bool OnlyWatching()
{
    if ( !InGame() )
        return false;
    for ( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
    {
        ePlayerNetID const * p = se_PlayerNetIDs( i );
        if ( p && p->Owner() == sn_myNetID && p->IsHuman() && ( p->CurrentTeam() || p->NextTeam() ) )
            return false;
    }
    return true;
}

// the server's "Waiting for real players..." in the center of the screen: it counts the players on teams, so a player
// who is on none yet reads that the server is empty. While the page has the login or the teams up, or the player is on
// no team (also while a full screen message makes everyone watch), the line does not show (the console line, "only spectators online", stays)
namespace
{
class gWaitPlayersFilter : public tConsoleFilter
{
    void DoFilterLine( tString & line ) override
    {
        if ( sg.run != Run_Page || line.Len() < 2 || !( sg.pageShows > 0 || LocalTeamless( true ) ) )
            return;
        auto const trim = []( tString const & from ) {
            std::string text( static_cast< char const * >( from ) );
            while ( !text.empty() && isspace( static_cast< unsigned char >( text.back() ) ) )
                text.pop_back();
            return text;
        };
        std::string const text = trim( tColoredString::RemoveColors( line ) );
        // the server's words are in its own language: the English ones too (language/english_base.txt)
        if ( text == trim( tString( tOutput( "$gamestate_wait_players" ) ) ) || text == "Waiting for real players..." )
            line = "";
    }
};
gWaitPlayersFilter sg_waitPlayersFilter;
}

// the webview goes with everything it holds: its processes end and the game loop has nothing to pay for
static void ForgetPage()
{
    gPageHostStop();
    sg.pageClosed = true;
    sg.pageReady = false;
    sg.appReady = false;
    sg.appReadyBy = -1;
    sg.pageWantsKeys = false;
    sg.visible = false;
    sg.input = false;
    sr_TextInputForPage( false );
    sg.pointer = false;
    sg.pageShows = 0;
    sg.closeAt = -1;
    sg.masterWanted = 0;
    sg.masterListWanted = false;
    sg.masterList.clear();
    sg.masterPingUntil = -1;
    sg.masterQuery = false;
    sg.masterFetchAt = -1;
    sg.waiting.clear();
    sg.inbox.clear();
    HeldToNewPage();
}

static void ClosePage()
{
    gBrowserLog( "page closed for an all-classic game" );
    ForgetPage();
    gBrowserApiApplyParts();
}

// a page that stops this often in a row stays away
static int const sg_maxLosses = 3;

// the webview stopped by itself (Linux: its helper died): the game goes on with the classic interface, and the page
// comes back when it is wanted: at once out of a game, for a move in one. After sg_maxLosses stops in a row it stays away
// for the rest of the run (the loop's end), and the line says so
static void PageLost()
{
    double const now = tRealSysTimeFloat();
    if ( sg.lostAt < 0 || now - sg.lostAt > 180 )
        sg.losses = 0;
    ++sg.losses;
    sg.lostAt = now;
    gBrowserLog( "page stopped: " + gPageHostError() + ", classic interface" );
    ForgetPage();
    sg.lost = true;
    gBrowserApiApplyParts();
    con << tOutput( sg.losses >= sg_maxLosses ? "$desktop_page_stopped_last" : "$desktop_page_stopped" );
}

static void ReopenPage( bool inGame );
static void MasterFetchEnd( nMasterFetchPlan::Result result );
static void TakeMasterList( std::string const & json );
static void PingMasterServer( std::string const & address );
static std::string PageFolder();

// the platform's address, as the page's platform.json names it (read once)
static std::string PlatformApiUrl()
{
    static bool read = false;
    static std::string url;
    if ( !read )
    {
        read = true;
        std::ifstream file( ( PageFolder() + "/platform.json" ).c_str() );
        nlohmann::json const platform = file.good() ? nlohmann::json::parse( file, nullptr, false ) : nlohmann::json();
        if ( platform.is_object() && platform.contains( "apiUrl" ) && platform["apiUrl"].is_string() )
            url = platform["apiUrl"].get< std::string >();
        while ( !url.empty() && url.back() == '/' )
            url.pop_back();
    }
    return url;
}

static void ApplyInterface()
{
    // the chat, menu and scores hooks follow the INTERFACE_ settings however they changed: the page, the classic System
    // Setup > Interface menu or the console
    gBrowserApiApplyParts();
    // the account's messages while the page is closed in a game: the game reads them itself, into the console
    gDesktopMessages::Want( sg.pageClosed && InGame() && sg.sessionRead, PlatformApiUrl(), sg.session );
    for ( std::string from, said; gDesktopMessages::Take( from, said ); )
        con << tOutput( "$desktop_message_from", from.c_str(), said.c_str() );
    double const now = tRealSysTimeFloat();
    bool const eager = now < sg.eagerUntil;
    bool const inGame = InGame();
    bool const sheet = sg.pageWantsKeys || eager;
    bool const wanted = now < sg.wantOpenUntil;

    // no page in a classic game unless it was asked for: then the window has no page at all. One that stopped by
    // itself comes back in a game only when asked
    // the page's own screen or choice over the game (host_show): shown, and with a choice the mouse is the page's
    bool const shows = !sg.lost && sg.pageShows > 0;
    bool const visible = !inGame || sheet || wanted || shows;
    bool const input = !inGame || sheet;
    bool const pointer = !input && shows && sg.pageShows == 2;

    // and if the player asked for it (DESKTOP_CLOSE_PAGE_IN_GAME), no webview either
    if ( sg.pageClosed )
    {
        if ( visible && !( sg.lost && sg.losses >= sg_maxLosses ) )
            ReopenPage( inGame );
    }
    else if ( !visible && inGame && sg_closePageInGame && AllClassic() && sg.appReady && sg.signIn.GetResult() != gDesktopSignInListener::Waiting
              && !LocalTeamless() )
    {
        if ( sg.closeAt < 0 )
            sg.closeAt = now + sg_closeDelay;
        else if ( now >= sg.closeAt )
            ClosePage();
    }
    else
        sg.closeAt = -1;
    // the page did not come in time: what waited for it goes
    if ( !sheet && !wanted && inGame && !sg.appReady )
        sg.waiting.clear();

    // the fullscreen kind follows: exclusive cannot show a page. The menu shows only when asked for (visible)
    bool const exclusive = !visible;
    if ( exclusive != sg.exclusiveNow )
    {
        sg.exclusiveNow = exclusive;
        sr_ScreenFullscreenKind( exclusive );
    }

    if ( currentScreensetting.fullscreen != sg.fullscreenTold )
    {
        sg.fullscreenTold = currentScreensetting.fullscreen;
        gPageHostSetFullscreen( sg.fullscreenTold );
    }

    gPageHostKeepSize( OnlyWatching() );
    if ( visible != sg.visible )
    {
        sg.visible = visible;
        gBrowserLog( visible ? "page shown" : "page hidden" );
        gPageHostSetVisible( visible );
        sg.nextTick = sg.nextConfig = 0;
    }
    if ( input != sg.input && currentScreensetting.fullscreen )
        gPageHostSetFullscreen( true );
    SetInput( input );
    // the window took the system's focus back (it came to the front, a key reached it): the keys are the page's, so its
    // webview takes the focus again. SetInput moves it only on a change, and the page's keys would go to the window
    // Not between a dead key and its letter (gDesktopTakeKey): the system makes the accented letter for the window that
    // has the focus, so the letter must come to the window too
    if ( sg.refocus && now >= sg.composeUntil )
    {
        sg.refocus = false;
        if ( sg.input && gPageHostGetState() == gPageHost_Up )
        {
            gBrowserLog( "the window had the focus: to the page again" );
            gPageHostSetInput( true );
        }
    }
    SetPointer( pointer );
    // each frame: a new display (rScreen.cpp shows the pointer in a window) or a page that went away kept another
    ShowCursor();
    // (a video draws at its own size meanwhile: the window keeps its own)
    if ( ( sr_screenWidth != sg.width || sr_screenHeight != sg.height ) && !gVideoExport::Running() )
    {
        sg.width = sr_screenWidth;
        sg.height = sr_screenHeight;
        gPageHostResize( sg.width, sg.height );
    }
}

// *******************************************************************************************
// the page's messages
// *******************************************************************************************

// FULLSCREEN, WINDOW_BORDERLESS or fullscreen's display or refresh rate came from the page: the window changes at the next frame
static bool sg_windowChanged = false;

static void ReopenPage( bool inGame )
{
    sg.pageClosed = false;
    sg.reopenedAt = tRealSysTimeFloat();
    gBrowserLog( "page coming back" );
    // in a classic game the console is where the player looks
    if ( inGame )
        con << tOutput( "$desktop_page_loading" );
    if ( !gPageHostStart( sr_window, PageFolder(), sg.dataFolder ) )
        gBrowserLog( "page did not come back" );
}

static void Boot()
{
    // masterList: the page may hand the classic list over (host_master_list)
    // masterPing: P asks one server of the list again (host_master "ping host:port")
    // clipViewer: the Esc menu may offer CLIPS (gClipViewer.h); viewer: this page is the clip viewer's
    PostNow( "_caps", std::string( "{\"sharedBuffers\":" ) + ( gPageHostSharedBuffers() ? "true" : "false" ) + ",\"masterList\":true,\"masterPing\":true" +
                          ",\"clipViewer\":" + ( gClipViewer::Supported() ? "true" : "false" ) + ",\"viewer\":" + ( gClipViewer::Viewer() ? "true" : "false" ) + "}" );
#if SDL_VERSION_ATLEAST( 3, 0, 0 )
    sg.keymapChanges = sr_KeymapChanges();
#endif
    sg.lastKeys = gBrowserApiKeysJson();
    Post( "_boot", gBrowserApiBootJson() );
    if ( !sg.context.empty() )
        PostNow( "_context", sg.context );
    sg.pageReady = true;
    sg.appReady = false;
    sg.appReadyBy = tRealSysTimeFloat() + 5;
    sg.lastBindings.clear();
    sg.lastTeams.clear();
    sg.lastCockpits.clear();
    sg.lastDisplays.clear();
    sg.lastReplay = "null";
    sg.nextReplay = 0;
    HeldToNewPage();
    gBrowserApiReady();
    gBrowserApiStateChanged();
    if ( sg.reopenedAt > 0 )
        gBrowserLog( "page boot after " + std::to_string( static_cast< int >( ( tRealSysTimeFloat() - sg.reopenedAt ) * 1000 ) ) + " ms" );
    else
        gBrowserLog( "page boot" );
}

static void PostNet();

// the page's screens listen
static void AppReady()
{
    sg.appReady = true;
    sg.appReadyBy = -1;
    PostNet();
    gBrowserApiApplyParts();
    gClipViewer::PageReady();
    if ( sg.lost )
    {
        gBrowserLog( "page back after it stopped" );
        sg.lost = false;
        gBrowserApiApplyParts();
    }
    if ( sg.reopenedAt > 0 )
    {
        gBrowserLog( "page ready after " + std::to_string( static_cast< int >( ( tRealSysTimeFloat() - sg.reopenedAt ) * 1000 ) ) + " ms" );
        sg.reopenedAt = -1;
    }
    else
        gBrowserLog( "page ready" );
}

// what waited goes to the page, in order. Not during a sync: the page has no menu for a game it does not see yet
static void FlushWaiting()
{
    if ( !sg.appReady || sg.waiting.empty() || gBrowserGetState() == gBrowser_Syncing )
        return;
    sg.wantOpenUntil = -1;
    while ( !sg.waiting.empty() )
    {
        std::pair< std::string, std::string > const event = sg.waiting.front();
        sg.waiting.pop_front();
        if ( OpensKeys( event.first, event.second ) )
            sg.eagerUntil = tRealSysTimeFloat() + .6;
        Post( event.first.c_str(), event.second );
    }
}

// *******************************************************************************************
// the device session and the sign-in
// *******************************************************************************************

static std::string SessionKey()
{
#ifdef AA_DESKTOP_TEST_BUILD
    // the clip viewer: the entry of the game that started it (gClipViewer.h)
    if ( gClipViewer::Viewer() )
        return gClipViewer::TestSessionStore().empty() ? std::string( "RetrocyclesTest/clip-viewer-none" ) : gClipViewer::TestSessionStore();
    return std::string( static_cast< char const * >( sg_sessionStoreName ) );
#else
    return std::string( sg_sessionStoreDefault );
#endif
}

#ifdef __APPLE__
/* macOS: the store's read runs on a thread of its own. A build signed ad hoc is a new program to the login keychain at each
   release, so an update's first read waits until the player answers the system's question (SecurityAgent's dialog, shown
   above the game). The game keeps running meanwhile; the page waits for "_session" as it always does. */
struct gSessionRead
{
    std::mutex lock;
    bool done = false, found = false;
    std::string token;
};
static std::shared_ptr< gSessionRead > sg_sessionReading;
static double sg_sessionReadStart = 0;
static bool sg_sessionReadSlow = false;
#endif

static void PostSession()
{
    PostNow( "_session", nlohmann::json( { { "token", sg.session } } ).dump() );
}

static void ReadSession()
{
    if ( sg.sessionRead )
    {
        PostSession();
        return;
    }
#ifdef __APPLE__
    if ( sg_sessionReading )
        return; // answered when the read ends
    std::shared_ptr< gSessionRead > const read = std::make_shared< gSessionRead >();
    sg_sessionReading = read;
    sg_sessionReadStart = tRealSysTimeFloat();
    sg_sessionReadSlow = false;
    std::string const key = SessionKey();
    std::thread( [read, key]() {
        std::string token;
        bool const found = tCredentialStore::Load( key, token );
        std::lock_guard< std::mutex > hold( read->lock );
        read->found = found;
        read->token = token;
        read->done = true;
    } ).detach();
#else
    sg.sessionRead = true;
    if ( !tCredentialStore::Load( SessionKey(), sg.session ) )
        sg.session.clear();
    PostSession();
#endif
}

// every frame: the end of a read of the store that runs on its own thread (macOS)
static void SessionReadFrame()
{
#ifdef __APPLE__
    if ( !sg_sessionReading )
        return;
    gSessionRead & read = *sg_sessionReading;
    {
        std::lock_guard< std::mutex > hold( read.lock );
        if ( !read.done )
        {
            if ( !sg_sessionReadSlow && tRealSysTimeFloat() - sg_sessionReadStart > 2 )
            {
                sg_sessionReadSlow = true;
                gBrowserLog( "device session: the keychain waits for the player (macOS asks whether this build may read the saved sign-in)" );
            }
            return;
        }
        // a sign-in or sign-out while the read waited is newer than what the store held
        if ( !sg.sessionRead )
        {
            sg.sessionRead = true;
            sg.session = read.found ? read.token : std::string();
        }
    }
    sg_sessionReading.reset();
    if ( sg_sessionReadSlow )
        gBrowserLog( "device session: the keychain answered" );
    PostSession();
#endif
}

std::string gDesktopSessionStore()
{
    return SessionKey();
}

//! gIntegrityClient.cpp: the registration's rate limit counts per account. Empty until the page has read the session, or if nobody signed in.
std::string gDesktopSessionToken()
{
    return sg.session;
}

static void KeepSession( std::string const & token )
{
    // no store on this system: good for this run only
    sg.session = token;
    sg.sessionRead = true;
    bool const stored = tCredentialStore::Save( SessionKey(), "device", token );
    gBrowserLog( stored ? "device session kept in the OS password store" : "no OS password store: signed in for this run only" );
}

static void ForgetSession()
{
    sg.session.clear();
    sg.sessionRead = true;
    tCredentialStore::Remove( SessionKey() );
    gBrowserLog( "device session forgotten" );
}

// the sign-in opens only the platform's or the site's own pages: the origins of apiUrl and siteUrl in the page's
// platform.json (the package's copy of desktop/win/platform.production.json)
static bool SignInUrlAllowed( std::string const & url )
{
    std::string const origin = gDesktopSignInOrigin( url );
    if ( origin.empty() )
        return false;
    std::ifstream file( ( PageFolder() + "/platform.json" ).c_str() );
    if ( !file.good() )
        return false;
    nlohmann::json const platform = nlohmann::json::parse( file, nullptr, false );
    if ( !platform.is_object() )
        return false;
    for ( char const * key : { "apiUrl", "siteUrl" } )
    {
        auto const found = platform.find( key );
        if ( found != platform.end() && found->is_string() )
        {
            std::string const allowed = gDesktopSignInOrigin( found->get< std::string >() );
            if ( !allowed.empty() && allowed == origin )
                return true;
        }
    }
    return false;
}

static void SignInStart( std::string const & state, std::string url )
{
    if ( !SignInUrlAllowed( url ) )
    {
        gBrowserLog( "sign-in: the address is not on the platform or the site; nothing opens" );
        PostNow( "_signin", "{\"phase\":\"failed\"}" );
        return;
    }
    if ( !sg.signIn.Start( state, sg_signInSeconds, tRealSysTimeFloat() ) )
    {
        PostNow( "_signin", "{\"phase\":\"failed\"}" );
        return;
    }
    int const port = sg.signIn.Port();
    size_t const at = url.find( "{port}" );
    if ( at != std::string::npos )
        url.replace( at, 6, std::to_string( port ) );
    if ( !SignInUrlAllowed( url ) )
    {
        sg.signIn.Stop();
        PostNow( "_signin", "{\"phase\":\"failed\"}" );
        return;
    }
    gBrowserLog( "sign-in: listening on the loopback port " + std::to_string( port ) );
#ifdef AA_DESKTOP_TEST_BUILD
    if ( sg_testBrowser.Len() > 1 )
        gBrowserLog( "sign-in: a test command stands in for the browser" );
    gPageHostOpenUrl( url, std::string( static_cast< char const * >( sg_testBrowser ) ) );
#else
    gPageHostOpenUrl( url, std::string() );
#endif
    PostNow( "_signin", nlohmann::json( { { "phase", "waiting" }, { "port", port } } ).dump() );
}

static void SignInFrame()
{
    if ( sg.signIn.GetResult() != gDesktopSignInListener::Waiting )
        return;
    sg.signIn.Poll( tRealSysTimeFloat() );
    switch ( sg.signIn.GetResult() )
    {
    case gDesktopSignInListener::GotCode:
        gBrowserLog( "sign-in: the browser came back" );
        PostNow( "_signin", nlohmann::json( { { "phase", "code" }, { "code", sg.signIn.Code() }, { "port", sg.signIn.Port() } } ).dump() );
        sg.signIn.Stop();
        break;
    case gDesktopSignInListener::Cancelled:
        gBrowserLog( "sign-in: stopped in the browser" );
        PostNow( "_signin", "{\"phase\":\"cancelled\"}" );
        sg.signIn.Stop();
        break;
    case gDesktopSignInListener::TimedOut:
        gBrowserLog( "sign-in: no answer in time" );
        PostNow( "_signin", "{\"phase\":\"timeout\"}" );
        sg.signIn.Stop();
        break;
    default:
        break;
    }
}

// after anything the page did: what it changed, as the game sees it now
static void PushChanges( std::string const & name )
{
    std::string const config = gBrowserApiConfigChanges( name );
    if ( !config.empty() )
        Post( "_config", config );
    std::string const bindings = gBrowserApiBindingsJson();
    if ( bindings != sg.lastBindings )
    {
        sg.lastBindings = bindings;
        Post( "_bindings", bindings );
    }
}

// *******************************************************************************************
// a replay's record file from the page (host/desktop.ts): a shared buffer, or base64
// *******************************************************************************************

extern "C" int aa_replay_load( uint8_t const * data, int size );
extern "C" int aa_replay_views( uint8_t const * data, int size );
extern "C" char const * aa_replay_info( uint8_t const * data, int size );

// the biggest record file the player reads (gReplayRound.h)
static size_t const sg_maxRecordBytes = 64u << 20;

static bool FromBase64( std::string const & text, std::string & out )
{
    out.clear();
    out.reserve( text.size() / 4 * 3 );
    unsigned int bits = 0;
    int have = 0;
    for ( char c : text )
    {
        int v;
        if ( c >= 'A' && c <= 'Z' ) v = c - 'A';
        else if ( c >= 'a' && c <= 'z' ) v = c - 'a' + 26;
        else if ( c >= '0' && c <= '9' ) v = c - '0' + 52;
        else if ( c == '+' ) v = 62;
        else if ( c == '/' ) v = 63;
        else if ( c == '=' ) break;
        else return false;
        bits = ( bits << 6 ) | unsigned( v );
        have += 6;
        if ( have >= 8 )
        {
            have -= 8;
            out += static_cast< char >( ( bits >> have ) & 0xff );
        }
    }
    return true;
}

static void ReplayBytes( int id, std::string const & kind, std::string const & bytes )
{
    uint8_t const * data = reinterpret_cast< uint8_t const * >( bytes.data() );
    if ( kind == "load" )
        aa_replay_load( data, int( bytes.size() ) );
    else if ( kind == "views" )
        aa_replay_views( data, int( bytes.size() ) );
    else if ( kind == "info" )
    {
        char const * info = bytes.empty() ? "null" : aa_replay_info( data, int( bytes.size() ) );
        Post( "_replayInfo", "{\"id\":" + std::to_string( id ) + ",\"info\":" + info + "}" );
    }
}

// the page's DOWNLOAD VIDEO: {w, h, fps, bitrate, from, seconds, mark: {x, y, w, h, rgba (base64)}}
static void VideoStart( std::string const & text )
{
    nlohmann::json const j = nlohmann::json::parse( text, nullptr, false );
    std::string error = "bad request";
    if ( j.is_object() )
    {
        gVideoJob job;
        job.width = j.value( "w", 0 );
        job.height = j.value( "h", 0 );
        job.fps = j.value( "fps", 60 );
        job.bitrate = j.value( "bitrate", 0 );
        job.from = j.value( "from", 0. );
        job.seconds = j.value( "seconds", 0. );
        bool ok = true;
        if ( j.contains( "mark" ) && j["mark"].is_object() )
        {
            nlohmann::json const & m = j["mark"];
            job.markX = m.value( "x", 0 );
            job.markY = m.value( "y", 0 );
            job.markWidth = m.value( "w", 0 );
            job.markHeight = m.value( "h", 0 );
            std::string bytes;
            ok = m.contains( "rgba" ) && m["rgba"].is_string() && FromBase64( m["rgba"].get< std::string >(), bytes );
            job.mark.assign( bytes.begin(), bytes.end() );
        }
        if ( ok && gVideoExport::Start( job, error ) )
            return;
    }
    gBrowserLog( "video not started: " + error );
    Post( "_video", nlohmann::json( { { "phase", "failed" }, { "why", error } } ).dump() );
}

// A bug report: the engine's recent lines (tRecentLines: no player's chat), the GPU and the
// release, asked when the player sends one (host_bug_info). Nothing leaves the game otherwise
static std::string BugInfoJson()
{
    nlohmann::json lines = nlohmann::json::array();
    for ( tRecentLines::Line const & l : tRecentLines::Engine().Lines() )
        lines.push_back( { { "t", l.at }, { "m", l.text } } );
    int const release = gDesktopUpdateRelease();
    nlohmann::json info = { { "lines", lines }, { "gpu", std::string( static_cast< char const * >( gl_renderer ) ) } };
    info["release"] = release > 0 ? nlohmann::json( "desktop." + std::to_string( release ) ) : nlohmann::json();
    // what caps the frames: the rate of the display the window is on, and the swap interval in use (VSYNC 1 leaves it to
    // the driver, whose own vsync SDL may not report)
    int interval = 0;
    bool const intervalKnown = sr_SwapIntervalNow( interval );
    info["screen"] = { { "refreshHz", sr_WindowRefreshRate() }, { "swapInterval", intervalKnown ? nlohmann::json( interval ) : nlohmann::json() } };
    return info.dump( -1, ' ', false, nlohmann::json::error_handler_t::replace );
}

static void Receive( std::string const & text )
{
    // arguments may hold a password or a login token: nothing here is ever logged
    nlohmann::json message = nlohmann::json::parse( text, nullptr, false );
    if ( !message.is_array() || message.empty() || !message[0].is_string() )
        return;
    std::string const name = message[0].get< std::string >();
    std::vector< std::string > args;
    std::vector< bool > isNumber;
    for ( size_t i = 1; i < message.size(); ++i )
    {
        nlohmann::json const & a = message[i];
        args.push_back( a.is_string() ? a.get< std::string >() : a.is_number_integer() ? std::to_string( a.get< long long >() ) : a.is_boolean() ? ( a.get< bool >() ? "1" : "0" ) : a.dump() );
        isNumber.push_back( !a.is_string() );
    }
    // the clip viewer plays replays only: no network game, no sign-in, no change to the session, the updates or the settings
    // the game keeps
    if ( gClipViewer::Viewer() && ( name == "host_session_set" || name == "host_session_clear" || name == "host_signin_start" ||
                                    name.compare( 0, 12, "host_update_" ) == 0 || name == "host_crash_answer" ||
                                    name.compare( 0, 12, "host_import_" ) == 0 || name.compare( 0, 11, "host_master" ) == 0 ||
                                    name == "aa_connect" || name.compare( 0, 8, "aa_start" ) == 0 || name == "aa_import_config" ) )
    {
        gBrowserLog( "clip viewer: " + name + " is not for the viewer" );
        if ( name == "host_signin_start" )
            PostNow( "_signin", "{\"phase\":\"failed\"}" );
        return;
    }
    if ( name == "host_ready" )
        Boot();
    else if ( name == "host_app_ready" )
    {
        if ( sg.reopenedAt <= 0 )
            gBrowserLog( "page ready" );
        AppReady();
    }
    else if ( name == "host_context" && !args.empty() )
        sg.context = args[0];
    else if ( name == "host_session_get" )
        ReadSession();
    else if ( name == "host_session_set" && !args.empty() )
        KeepSession( args[0] );
    else if ( name == "host_session_clear" )
        ForgetSession();
    else if ( name == "host_signin_start" && args.size() >= 2 )
        SignInStart( args[0], args[1] );
    else if ( name == "host_signin_cancel" )
        sg.signIn.Stop();
    else if ( name == "host_update_now" )
        gDesktopUpdateNow( args.empty() ? std::string() : args[0] );
    else if ( name == "host_update_rejoin_taken" )
        gDesktopUpdateRejoinTaken();
    else if ( name == "host_net_check" )
        gDesktopNet::CheckSoon();
    else if ( name == "host_cockpits_check" )
        cCockpitImportedRefresh();
    else if ( name == "host_bug_info" )
        PostNow( "_bugInfo", BugInfoJson() );
    else if ( name == "host_lag_ring" )
        PostNow( "_lagRing", gLagLens::Json() );
    else if ( name == "host_update_check" )
        gDesktopUpdateCheckNow();
    else if ( name == "host_update_seen" )
        gDesktopUpdateRollbackSeen();
    else if ( name == "host_crash_answer" && !args.empty() )
        gCrashReportAnswer( args[0] == "send" );
    else if ( name == "host_keys" )
    {
        sg.pageWantsKeys = !args.empty() && args[0] == "1";
        sg.eagerUntil = -1;
    }
    else if ( name == "host_menu" && !args.empty() )
    {
        // {own, teams, lineup, eventPage, friends, invite, words}: what the page's in-game menu has (App.tsx), for the game's
        nlohmann::json const m = nlohmann::json::parse( args[0], nullptr, false );
        gDesktopMenu menu;
        if ( m.is_object() )
        {
            menu.own = m.value( "own", false );
            menu.teams = m.value( "teams", false );
            menu.lineup = m.value( "lineup", false );
            menu.eventPage = m.value( "eventPage", false );
            menu.friends = m.value( "friends", false );
            menu.clips = m.value( "clips", false );
            if ( m.contains( "invite" ) && m["invite"].is_string() )
                menu.invite = m["invite"].get< std::string >();
            if ( m.contains( "words" ) && m["words"].is_object() )
                for ( auto const & w : m["words"].items() )
                    if ( w.value().is_string() )
                        menu.words[ w.key() ] = w.value().get< std::string >();
        }
        sg.menu = menu;
    }
    else if ( name == "host_menu_back" && !args.empty() )
    {
        // the player stepped back out of the part of the page the game's menu opened: that menu again, once the page
        // is away (the frame, after ApplyInterface)
        sg.menuBackAt = tRealSysTimeFloat();
        sg.menuBackAct = args[0];
        sg.menuBackPlayer = args.size() > 1 ? atoi( args[1].c_str() ) : 0;
    }
    else if ( name == "host_show" )
        sg.pageShows = args.empty() ? 0 : atoi( args[0].c_str() );
    // CLIPS in the page's own Esc menu; the viewer's BACK TO GAME and its auto close switch (gClipViewer.h)
    else if ( name == "host_clips" )
        gClipViewer::Open();
    else if ( name == "host_viewer_back" )
        gClipViewer::Back();
    else if ( name == "host_viewer_auto" && !args.empty() )
        gClipViewer::SetAutoClose( args[0] == "1" );
    else if ( name == "host_clip_key" )
    {
        // the clip key while a game the page can clip plays; none ("") the rest of the time (gDesktopClipKey)
        SetClipKey( args.empty() ? "" : args[0] );
        // and what it knows of the game for a press with no page (ClipMark): kept after the page closes
        sg_clipGame = sg_clipKey.sym && args.size() > 1 ? nlohmann::json::parse( args[1], nullptr, false ) : nlohmann::json();
        if ( !sg_clipGame.is_object() )
            sg_clipGame = nlohmann::json();
    }
    else if ( name == "host_held" )
        // the page listens for what waited while it was closed (SendHeld)
        sg_heldWanted = true;
    else if ( name == "host_held_taken" )
    {
        // the ids of the rounds and marks the page took: they go
        sg_heldRounds.Take( args );
        sg_heldMarks.Take( args );
    }
    else if ( name == "host_clip_note" && !args.empty() && !args[0].empty() )
        // what the clip key did, or why there is no clip: one line, as the page's note says it (ClipNote.tsx)
        con << tUtf8ToLatin1( args[0] ) << "\n";
    else if ( name == "host_log" )
        gBrowserLog( "page: " + ( args.empty() ? std::string() : args[0] ) );
    else if ( name == "host_key" && args.size() >= 2 )
    {
        // a key the page presses for the player (Training's pause): as if the keyboard had. Only a key the keymap has
        int const sym = atoi( args[0].c_str() );
        if ( sym > 0 && sym < SDLK_NEWLAST )
        {
            SDL_Event event;
            memset( &event, 0, sizeof( event ) );
            event.type = args[1] == "1" ? SDL_KEYDOWN : SDL_KEYUP;
            event.key.keysym.sym = sym;
#ifdef AA_SDL3
            // the page's key, not the keyboard's (rKeyOrigin.h: 2, other)
            event.key.origin = 2;
#endif
            su_HandleEvent( event, false );
        }
    }
    else if ( name == "host_master" && !args.empty() && args[0].compare( 0, 5, "ping " ) == 0 )
        PingMasterServer( args[0].substr( 5 ) );
    else if ( name == "host_master" )
        sg.masterWanted = args.empty() ? 1 : args[0] == "refresh" ? 2 : args[0] == "saved" ? 3 : 1;
    else if ( name == "host_master_list" && !args.empty() )
        TakeMasterList( args[0] );
    else if ( name == "host_quit" )
        uMenu::quickexit = uMenu::QuickExit_Total;
    // Settings > IMPORT: the old installs found (gSettingsImport.cpp), one imported, or the import undone at the next
    // start. The old folders are only read
    else if ( name == "host_import_list" )
    {
        nlohmann::json list = nlohmann::json::array();
        for ( gSettingsImportFound const & f : gSettingsImportFind() )
            list.push_back( { { "root", f.root }, { "version", f.version }, { "player", f.player }, { "date", f.date } } );
        Post( "_importList", nlohmann::json( { { "installs", list }, { "undo", gSettingsImportCanUndo() } } ).dump( -1, ' ', false, nlohmann::json::error_handler_t::replace ) );
    }
    else if ( name == "host_import_run" && !args.empty() )
    {
        // the attract scene holds the player's HUD, sky and floor switches while it runs and puts its copy back when it
        // stops: it stops for the import (the imported values are then the player's) and starts again
        int const scene = gSceneRunning() ? std::max( 1, gSceneState() ) : 0;
        if ( scene )
            gBrowserSceneStop();
        gSettingsImportCounts const c = gSettingsImportRun( args[0] );
        if ( scene )
            gBrowserScene( scene );
        PushChanges( "" );
        Post( "_importDone", nlohmann::json( { { "ok", c.ok }, { "version", c.version }, { "settings", c.settings }, { "keys", c.keys }, { "secrets", c.secrets }, { "machine", c.machine }, { "unknown", c.unknown }, { "copied", c.copied }, { "cockpits", c.cockpits }, { "moviepack", c.moviepack } } ).dump( -1, ' ', false, nlohmann::json::error_handler_t::replace ) );
    }
    else if ( name == "host_import_undo" )
    {
        gSettingsImportUndoAtNextStart();
        Post( "_importUndo", "{}" );
    }
    else if ( name == "host_buffer" && args.size() >= 2 )
    {
        // a buffer for the page to write a record file into; none: it sends base64
        int const id = atoi( args[0].c_str() );
        double const size = atof( args[1].c_str() );
        if ( size <= 0 || size > sg_maxRecordBytes || !gPageHostShareBuffer( id, size_t( size ) ) )
            Post( "_bufferFailed", "{\"id\":" + std::to_string( id ) + "}" );
    }
    else if ( name == "aa_replay_bytes" && args.size() >= 3 )
    {
        int const id = atoi( args[0].c_str() );
        std::string bytes;
        if ( gPageHostTakeBuffer( id, size_t( atof( args[2].c_str() ) ), bytes ) )
            ReplayBytes( id, args[1], bytes );
        else
            ReplayBytes( id, args[1], std::string() );
    }
    // a clip's video (gVideoExport.h, host/desktopVideo.ts)
    else if ( name == "host_video_probe" && !args.empty() )
        gVideoExport::Probe( args[0] );
    else if ( name == "host_video_start" && !args.empty() )
        VideoStart( args[0] );
    else if ( name == "host_video_cancel" )
        gVideoExport::Cancel();
    else if ( name == "host_video_save" && !args.empty() )
        gVideoExport::Save( args[0] );
    else if ( name == "aa_replay_b64" && args.size() >= 3 )
    {
        std::string bytes;
        if ( args[2].size() / 4 * 3 > sg_maxRecordBytes || !FromBase64( args[2], bytes ) )
            bytes.clear();
        ReplayBytes( atoi( args[0].c_str() ), args[1], bytes );
    }
    else
    {
        // what needs the network or the scene ends the master server's answer first
        if ( sg.masterFetching && ( name == "aa_connect" || name.compare( 0, 8, "aa_start" ) == 0 || name == "aa_scene" ) )
            MasterFetchEnd( nMasterFetchPlan::Result_Busy );
        gBrowserApiCall( name, args, isNumber );
        if ( name == "aa_set_config" || name == "aa_console" || name == "aa_set_binding" || name == "aa_unbind" || name == "aa_import_config" ||
             name == "aa_hold_config" || name == "aa_release_config" || name == "aa_restore_holds" )
        {
            if ( name == "aa_set_config" && args.size() > 0 )
            {
                std::string upper = args[0];
                for ( char & c : upper )
                    c = static_cast< char >( toupper( static_cast< unsigned char >( c ) ) );
                PushChanges( upper );
                if ( upper == "FULLSCREEN" || upper == "WINDOW_BORDERLESS" || upper == "ARMAGETRON_DISPLAY_INDEX" ||
                     upper == "ARMAGETRON_REFRESH_RATE" )
                    sg_windowChanged = true;
                if ( upper.compare( 0, 10, "INTERFACE_" ) == 0 )
                    gBrowserApiApplyParts();
            }
            else
                PushChanges( std::string() );
        }
    }
}

// *******************************************************************************************
// the classic server list (desktop players see every server again)
// *******************************************************************************************

static void JsonText( std::string & out, tString const & text )
{
    // the game's Latin-1 and colour codes as they are: the page's board draws them
    nlohmann::json const value = std::string( static_cast< char const * >( text ) );
    out += value.dump( -1, ' ', true, nlohmann::json::error_handler_t::replace );
}

static void PostMasterList( bool busy )
{
    std::string json = "{\"busy\":" + std::string( busy ? "true" : "false" );
    // the last ask of the master servers failed: the list is the one this client saved ("noAnswer", "refused")
    if ( !sg.masterNote.empty() )
        json += ",\"master\":\"" + sg.masterNote + "\"";
    json += ",\"servers\":[";
    bool first = true;
    for ( nServerInfo * run = nServerInfo::GetFirstServer(); run; run = run->Next() )
    {
        if ( !first )
            json += ",";
        first = false;
        json += "{\"name\":";
        JsonText( json, run->GetName() );
        json += ",\"host\":";
        JsonText( json, run->GetConnectionName() );
        json += ",\"port\":" + std::to_string( run->GetPort() );
        json += ",\"players\":" + std::to_string( run->Users() );
        json += ",\"maxPlayers\":" + std::to_string( run->MaxUsers() );
        json += ",\"ping\":" + std::to_string( static_cast< int >( run->Ping() * 1000 ) );
        json += ",\"reachable\":" + std::string( run->Reachable() ? "true" : "false" );
        json += ",\"release\":";
        JsonText( json, run->Release() );
        // CYCLE_RUBBER, from a server that sends it (ours: nServerInfo's settings digest extension)
        if ( run->Settings().rubber_ >= 0 )
            json += ",\"rubber\":" + nlohmann::json( static_cast< double >( run->Settings().rubber_ ) ).dump();
        // the IP address the poll reached (the master server may name it by host name, the board by IP address): resolved
        // already for a server that answered, so no lookup here
        if ( run->Reachable() )
        {
            json += ",\"ip\":";
            JsonText( json, run->GetAddress().GetAddress() );
        }
        // the players' names, as the server answered the game's own poll (one a line); not what the master server or no
        // answer leaves there (nServerInfo::SetFromMaster, "No Info")
        tString const & names = run->UserNames();
        if ( run->Users() > 0 && run->Reachable() && !names.StartsWith( "Sever polled" ) && !names.StartsWith( "No Info" ) )
        {
            json += ",\"names\":[";
            int count = 0;
            std::string const all( static_cast< char const * >( names ) );
            for ( std::size_t start = 0; start < all.size() && count < 64; )
            {
                std::size_t end = all.find( '\n', start );
                if ( end == std::string::npos )
                    end = all.size();
                if ( end > start )
                {
                    if ( count++ > 0 )
                        json += ",";
                    JsonText( json, tString( all.substr( start, end - start ).c_str() ) );
                }
                start = end + 1;
            }
            json += "]";
        }
        json += "}";
    }
    json += "]}";
    Post( "_master", json );
}

tString MasterFile( char const * suffix ); // nServerInfo.cpp: the master's list as this client saved it

// how long the page hears "busy" from a poll at most (the servers that answer do within a few seconds)
static double const sg_masterBusyFor = 8;

// the servers polled for their players and pings: no wait in the frame, a list to the page every half second
static void StartMasterQuery()
{
    sn_SetNetState( nSTANDALONE );
    nServerInfo::StartQueryAll( nServerInfo::QUERY_ALL );
    sg.masterQuery = true;
    sg.masterQueryFrom = tRealSysTimeFloat();
    sg.nextMaster = sg.masterQueryFrom + .5;
}

// the master server's answer ends: the list is kept, the scene comes back, the servers are polled. No master that
// answers, or one that refuses: the saved list stays, and the page hears why (no modal message: the page covers the
// engine's). Cut short (Result_Busy: a connect, the local game or the scene asked for meanwhile), it is asked again at the
// next request
static void MasterFetchEnd( nMasterFetchPlan::Result result )
{
    if ( !sg.masterFetching )
        return;
    sg.masterFetching = false;
    if ( result == nMasterFetchPlan::Result_Listed )
    {
        nServerInfo::GetFromMasterEnd();
        sg.masterNote.clear();
    }
    else
    {
        nServerInfo::GetFromMasterStop();
        if ( result != nMasterFetchPlan::Result_Busy )
        {
            sg.masterNote = result == nMasterFetchPlan::Result_Denied ? "refused" : "noAnswer";
            gBrowserLog( "master server: " + sg.masterNote + ", the saved list stays" );
        }
    }
    sn_pollSyncs = true;
    sn_SetNetState( nSTANDALONE );
    if ( result == nMasterFetchPlan::Result_Busy )
    {
        sg.masterFetched = false;
        gBrowserLog( "master server: cut short" );
        return;
    }
    if ( sg.masterScene > 0 )
        gBrowserScene( sg.masterScene );
    StartMasterQuery();
}

// the platform's copy of the masters' list, as the page fetched it (communityList.ts): [{host, port, name, players,
// maxPlayers, release}], UTF-8. Kept for the next frame (MasterFrame); a list that does not parse is dropped, and the page
// asks the master servers then
static void TakeMasterList( std::string const & json )
{
    nlohmann::json const list = nlohmann::json::parse( json, nullptr, false );
    sg.masterList.clear();
    if ( !list.is_array() )
        return;
    auto text = []( nlohmann::json const & o, char const * key ) {
        auto const at = o.find( key );
        return at != o.end() && at->is_string() ? tString( tUtf8ToLatin1( at->get< std::string >() ).c_str() ) : tString();
    };
    auto number = []( nlohmann::json const & o, char const * key ) {
        auto const at = o.find( key );
        return at != o.end() && at->is_number_integer() ? at->get< long long >() : 0LL;
    };
    for ( nlohmann::json const & s : list )
    {
        if ( !s.is_object() || sg.masterList.size() >= 2000 )
            continue;
        nServerInfo::ListedServer listed;
        listed.connectionName = text( s, "host" );
        long long const port = number( s, "port" );
        if ( listed.connectionName.Len() <= 1 || port < 1 || port > 65535 )
            continue;
        listed.port = static_cast< unsigned int >( port );
        listed.name = text( s, "name" );
        listed.release = text( s, "release" );
        listed.users = static_cast< int >( std::min( std::max( number( s, "players" ), 0LL ), 1000LL ) );
        listed.maxUsers = static_cast< int >( std::min( std::max( number( s, "maxPlayers" ), 0LL ), 1000LL ) );
        sg.masterList.push_back( listed );
    }
    sg.masterListWanted = !sg.masterList.empty();
}

// P on a row of the classic list (as gServerBrowser.cpp's P): that server asked again for its whole info (ping, players,
// name). The row keeps what it showed until the answer, which is taken for 3 s (a poll under way takes it anyway). Not
// while a master is asked, nor in a session
static void PingMasterServer( std::string const & address )
{
    std::size_t const colon = address.rfind( ':' );
    if ( colon == std::string::npos || colon == 0 || sg.masterFetching || gBrowserSessionRunning() )
        return;
    int const port = atoi( address.c_str() + colon + 1 );
    tString const host( tUtf8ToLatin1( address.substr( 0, colon ) ).c_str() );
    for ( nServerInfo * run = nServerInfo::GetFirstServer(); run; run = run->Next() )
        if ( static_cast< int >( run->GetPort() ) == port && run->GetConnectionName() == host )
        {
            sn_SetNetState( nSTANDALONE );
            run->SetQueryType( nServerInfo::QUERY_ALL );
            run->QueryServer();
            sg.masterPingUntil = tRealSysTimeFloat() + 3;
            return;
        }
}

// Out of a session only. The Server Browser asks (host_master): the list this client saved goes to the page at once, and
// the servers are polled from there. The master server is asked for what is new once a run and on REFRESH, when the
// Server Browser covers the attract scene, which it stops and starts again. The whole ask goes a step a frame (the
// lookup on a worker thread): the page keeps its mouse and keys. The connect waited in one frame before: the lookup, 5 s
// for each master that did not answer, and up to 40 s for each of the two syncs after a login
static void MasterFrame()
{
    if ( gBrowserSessionRunning() )
    {
        MasterFetchEnd( nMasterFetchPlan::Result_Busy );
        sg.masterQuery = false;
        sg.masterFetchAt = -1;
        return;
    }
    double const now = tRealSysTimeFloat();
    if ( sg.masterWanted )
    {
        bool const refresh = sg.masterWanted == 2, savedOnly = sg.masterWanted == 3;
        sg.masterWanted = 0;
        if ( !sg.masterLoaded )
        {
            sg.masterLoaded = true;
            if ( !nServerInfo::GetFirstServer() )
                nServerInfo::Load( tDirectories::Var(), MasterFile( "" ) );
        }
        bool const fetch = refresh || !sg.masterFetched;
        PostMasterList( true );
        // the saved list only: the page asks the platform's list meanwhile, then sends it (host_master_list) or asks again
        // a quiet ask (the page's poll every 10 s) does not start the poll again on one under way, nor during a master's answer
        bool const polling = sg.masterFetching || ( sg.masterQuery && now - sg.masterQueryFrom < sg_masterBusyFor );
        if ( !savedOnly && fetch )
            sg.masterFetchAt = now + .3;
        else if ( !savedOnly && !polling )
            StartMasterQuery();
    }
    // the platform's list: taken as a master's (saved, servers no longer listed go), then the servers are polled for this
    // player's ping and their counts. A master's answer under way goes on instead: its list is the master's own
    if ( sg.masterListWanted )
    {
        sg.masterListWanted = false;
        if ( !sg.masterFetching && sg.masterFetchAt < 0 )
        {
            sg.masterLoaded = true;
            nServerInfo::SetFromList( sg.masterList );
            sg.masterFetched = true;
            sg.masterNote.clear();
            gBrowserLog( "server list: " + std::to_string( sg.masterList.size() ) + " servers from the platform" );
            // the page's poll every 15 s: a poll under way goes on (the new servers come in the next)
            bool const polling = sg.masterQuery && now - sg.masterQueryFrom < sg_masterBusyFor;
            PostMasterList( !polling );
            if ( !polling )
                StartMasterQuery();
        }
        sg.masterList.clear();
    }
    if ( sg.masterFetchAt >= 0 && now >= sg.masterFetchAt && !sg.masterFetching )
    {
        sg.masterFetchAt = -1;
        sg.masterFetched = true;
        sg.masterScene = gSceneState();
        gBrowserSceneStop();
        sg.masterQuery = false;
        // sn_pollSyncs stays on: a sync from the master is answered at once, not with a wait in the frame
        sg.masterFetching = nServerInfo::GetFromMasterStart();
        if ( !sg.masterFetching )
        {
            sn_pollSyncs = true;
            sn_SetNetState( nSTANDALONE );
            if ( sg.masterScene > 0 )
                gBrowserScene( sg.masterScene );
            StartMasterQuery();
        }
    }
    if ( sg.masterFetching )
    {
        nMasterFetchPlan::Result const result = nServerInfo::GetFromMasterPoll();
        if ( result != nMasterFetchPlan::Result_Busy )
            MasterFetchEnd( result );
        else if ( now >= sg.nextMaster )
        {
            // the saved list at once, then what came so far: it grows while the answer comes in
            sg.nextMaster = now + .5;
            PostMasterList( true );
        }
        return;
    }
    if ( !sg.masterQuery )
    {
        // P's answer (PingMasterServer): taken a step a frame, the list to the page every half second
        if ( sg.masterPingUntil >= 0 )
        {
            sn_Receive();
            sn_SendPlanned();
            bool const done = now >= sg.masterPingUntil;
            if ( done || now >= sg.nextMaster )
            {
                sg.nextMaster = now + .5;
                PostMasterList( false );
            }
            if ( done )
                sg.masterPingUntil = -1;
        }
        return;
    }
    bool const more = nServerInfo::DoQueryAll( 16 );
    if ( now >= sg.nextMaster || !more )
    {
        sg.nextMaster = now + .5;
        // the page's "still coming in" ends with the servers that answer: the few that never do are asked again for a
        // while, and the list keeps coming, but the board is whole
        PostMasterList( more && now - sg.masterQueryFrom < sg_masterBusyFor );
    }
    if ( !more )
    {
        sg.masterQuery = false;
        sn_SetNetState( nSTANDALONE );
    }
}

// what the updater says, for the Settings tab and the notice in the menus. A number's look per frame; the page decides when it shows it.
static void UpdateStatusFrame()
{
    static unsigned last = 0;
    unsigned const version = gDesktopUpdateStatusVersion();
    if ( version != 0 && version != last && sg.appReady )
    {
        last = version;
        PostNow( "_update", gDesktopUpdateStatusJson() );
    }
}

// the connection (gDesktopNet.h): the page's offline state. At its ready, and at each change. No lookups during a network game.
static void PostNet()
{
    gDesktopNet::State const state = gDesktopNet::Current();
    PostNow( "_net", nlohmann::json( { { "online", state != gDesktopNet::State::Offline }, { "state", gDesktopNet::Name( state ) } } ).dump() );
}

static void NetFrame()
{
    static unsigned last = 0;
    gDesktopNet::SetInGame( sn_GetNetState() != nSTANDALONE );
    unsigned const version = gDesktopNet::Version();
    bool posted = false;
    if ( version != last && sg.appReady )
    {
        last = version;
        gBrowserLog( std::string( "connection: " ) + gDesktopNet::Name( gDesktopNet::Current() ) );
        PostNet();
        posted = true;
    }
    // the page asked (host_net_check) and the game looked: the answer, also when nothing changed
    static unsigned answered = 0;
    unsigned const now = gDesktopNet::Answered();
    if ( now != answered && sg.appReady )
    {
        answered = now;
        if ( !posted )
            PostNet();
    }
}

// the reports of earlier crashes that wait for the player's answer: the page asks once it listens, and hears when the answer came
static void CrashAskFrame()
{
    static int last = 0;
    int const count = gCrashReportAsk();
    if ( count != last && sg.appReady )
    {
        last = count;
        PostNow( "_crash", "{\"count\":" + std::to_string( count ) + "}" );
    }
}

// the 0.4 HUD files COCKPIT_FILE takes (cCockpit.h): those that come with the game, then those of the cockpit folder, with
// their titles. At the page's boot, and again when the folder has other files (an import copied some in, or the page
// asked for a new look at the folder: host_cockpits_check, as the Settings sheet opens)
static void CockpitsFrame()
{
    static std::vector< tString > folder;
    if ( !sg.pageReady || ( !sg.lastCockpits.empty() && folder == cCockpitImportedFileNames() ) )
        return;
    folder = cCockpitImportedFileNames();
    nlohmann::json files = nlohmann::json::array();
    std::vector< tString > const builtIn = cCockpitFileNames( false );
    for ( tString const & name : cCockpitFileNames() )
    {
        bool const own = std::find( builtIn.begin(), builtIn.end(), name ) != builtIn.end();
        files.push_back( { { "file", static_cast< char const * >( name ) }, { "title", static_cast< char const * >( cCockpitFileTitle( name ) ) }, { "builtIn", own } } );
    }
    // a file name or title that is not UTF-8 must not stop the list: bad bytes become U+FFFD
    std::string const json = nlohmann::json( { { "files", files } } ).dump( -1, ' ', false, nlohmann::json::error_handler_t::replace );
    if ( json == sg.lastCockpits )
        return;
    sg.lastCockpits = json;
    PostNow( "_cockpits", json );
}

// the displays for fullscreen (ARMAGETRON_DISPLAY_INDEX) with their refresh rates (ARMAGETRON_REFRESH_RATE). At the page's
// boot, and again when a display comes, goes or changes (looked at every 2 s)
static void DisplaysFrame()
{
#if SDL_VERSION_ATLEAST( 3, 0, 0 )
    static double nextLook = 0;
    double const now = tRealSysTimeFloat();
    if ( !sg.pageReady || ( !sg.lastDisplays.empty() && now < nextLook ) )
        return;
    nextLook = now + 2;
    nlohmann::json displays = nlohmann::json::array();
    for ( rDisplayInfo const & display : sr_Displays() )
        displays.push_back( { { "index", display.index }, { "name", display.name }, { "main", display.main }, { "window", display.window }, { "rate", display.rate }, { "rates", display.rates } } );
    // a display name SDL got wrong must not stop the list: bad bytes become U+FFFD
    std::string const json = nlohmann::json( { { "displays", displays } } ).dump( -1, ' ', false, nlohmann::json::error_handler_t::replace );
    if ( json == sg.lastDisplays )
        return;
    sg.lastDisplays = json;
    PostNow( "_displays", json );
#endif
}

// the player switched the keyboard layout: the page's key names (_keys, as the boot's keys) and the clip key follow it,
// so a key bound in Settings is still the key the game fires on
static void KeysFrame()
{
#if SDL_VERSION_ATLEAST( 3, 0, 0 )
    unsigned const changes = sr_KeymapChanges();
    if ( changes == sg.keymapChanges )
        return;
    sg.keymapChanges = changes;
    if ( !sg_clipKeyText.empty() )
        SetClipKey( sg_clipKeyText );
    if ( !sg.pageReady )
        return;
    std::string const json = gBrowserApiKeysJson();
    if ( json == sg.lastKeys )
        return;
    sg.lastKeys = json;
    gBrowserLog( "keyboard layout changed" );
    Post( "_keys", json );
#endif
}

// *******************************************************************************************
// the frame
// *******************************************************************************************

void gBrowserHostFrameBegin( gBrowserFrameKind )
{
    if ( gPageHostGetState() == gPageHost_Ended )
        PageLost();
    while ( !sg.inbox.empty() )
    {
        std::string const text = sg.inbox.front();
        sg.inbox.pop_front();
        Receive( text );
    }

    // the window as the page's settings want it: a game does its postponed work itself, the menus have no such
    // place, so here, before the frame
    if ( sg_windowChanged )
    {
        sg_windowChanged = false;
        if ( sg_BrowserConnectPhase() == 5 || sg_BrowserLocalRunning() )
            st_ToDo( sr_ReinitDisplay );
        else
            sr_ReinitDisplay();
    }

    // the game reads the events itself while it plays; otherwise the window's messages run here
    if ( !( sg_BrowserConnectPhase() == 5 || sg_BrowserLocalRunning() ) )
    {
        SDL_Event event;
        REAL time;
        uInputProcessGuard guard;
        while ( su_GetSDLInput( event, time ) )
        {
            // a key the window got while the keys are the page's (its webview did not have the focus): to the page, and
            // the focus to the webview for the next ones. Before, the key was lost, and only a click gave the page its keys
            if ( gDesktopTakeKey( event ) )
                sg.refocus = true;
        }
    }

    // minimized or hidden: no ping samples, a fresh clock sync on the return (eTimer.h se_ClientHidden), from the window's
    // flags once a frame; the window's events may not say the return (gArmagetron.cpp filter). Once per real return: it
    // does nothing while the state stays
    if ( sr_window && !gClipViewer::Viewer() )
        se_ClientHidden( ( SDL_GetWindowFlags( sr_window ) & ( SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN ) ) != 0 );

    gVideoExport::Frame();
    if ( sg.appReadyBy > 0 && tRealSysTimeFloat() > sg.appReadyBy )
        AppReady();
    // a retrocycles:// link (gDesktopLink.h): the window forward at once, the page to its path once it listens and no game
    // runs (a clip would end the game). An invite goes to the page during a game too: the page asks before it leaves it
    if ( gDesktopLinkTakeRaise() && sr_window )
    {
        if ( SDL_GetWindowFlags( sr_window ) & SDL_WINDOW_MINIMIZED )
            SDL_RestoreWindow( sr_window );
        SDL_RaiseWindow( sr_window );
    }
    std::string const & linked = gDesktopLinkPending();
    bool const invite = linked.compare( 0, 6, "/join/" ) == 0 || linked.compare( 0, 9, "/connect/" ) == 0;
    // (the clip viewer got the game's arguments, an --open among them: the game has that link)
    if ( !linked.empty() && !gClipViewer::Viewer() && sg.appReady && sg.pageReady && ( invite || !gBrowserSessionRunning() ) && !gVideoExport::Running() )
    {
        Post( "_route", nlohmann::json( { { "path", linked } } ).dump() );
        gDesktopLinkDone();
    }
    sr_WindowFrame();
    FlushWaiting();
    SendHeld();
    ApplyInterface();
    // the Esc menu again after a step back out of the page (host_menu_back): the one that is right now, as the
    // INGAME_MENU key would choose it, on the lane the player went from. Settings may have changed which one that is
    // (the chat or the HUD of the page keep the page over the game). The game's menu once the page gave the keys back
    // and went away: its loop runs no frame of this file, so nothing of the page may stay over it
    if ( sg.menuBackAt > 0 )
    {
        // (the classic menu chosen: the page's menu, which its key opened, as before)
        bool const pageMenu = !gInterfaceIsPage( gInterface_Menu ) || sg.pageShows > 0 || sg.menu.own;
        if ( !InGame() || tRealSysTimeFloat() > sg.menuBackAt + 2 )
            sg.menuBackAt = -1;
        else if ( pageMenu )
        {
            sg.menuBackAt = -1;
            se_UserShowScores( false );
            gBrowserHostEmit( "menuOpen", nlohmann::json( { { "back", sg.menuBackAct }, { "id", sg.menuBackPlayer } } ).dump() );
        }
        else if ( !sg.input && !sg.visible )
        {
            sg.menuBackAt = -1;
            gHudMenuBack( sg.menuBackAct, sg.menuBackPlayer );
        }
    }
    gClipViewer::Frame();
    MasterFrame();
    SignInFrame();
    SessionReadFrame();
    UpdateStatusFrame();
    NetFrame();
    CrashAskFrame();
    CockpitsFrame();
    DisplaysFrame();
    KeysFrame();

    double const now = tRealSysTimeFloat();
    bool const session = gBrowserSessionRunning();
    // the teams as they change, also while the page is hidden: the game's own Esc menu has TEAMS only when the page's
    // copy says it is a team game (App.tsx teamSwitch), and a player the server put on a team never shows the page
    if ( sg.pageReady && session && now >= sg.nextTeams )
    {
        sg.nextTeams = now + .5;
        std::string const teams = gBrowserApiTeamsJson();
        if ( teams != sg.lastTeams )
        {
            sg.lastTeams = teams;
            Post( "_teams", teams );
        }
    }

    // hidden: the game's state still goes to a page that may have to offer the teams
    if ( !sg.pageReady || ( !sg.visible && !LocalTeamless() ) )
        return;

    // the scene behind the menus too: the page's copy of the state (getState) has its frame rate, which Settings shows
    bool const scene = gBrowserGetState() == gBrowser_Scene;
    if ( ( session || scene ) && now >= sg.nextTick )
    {
        sg.nextTick = now + ( session ? .25 : .5 );
        Post( "_state", gBrowserApiStateJson() );
        // the scene's teams (none in a session: above, at its own pace)
        std::string const teams = gBrowserApiTeamsJson();
        if ( !session && teams != sg.lastTeams )
        {
            sg.lastTeams = teams;
            Post( "_teams", teams );
        }
    }
    // the replay's state for the page's mirror (replayState), up to 60 times a second while it changes
    if ( ( gReplay::Active() || sg.lastReplay != "null" ) && now >= sg.nextReplay )
    {
        sg.nextReplay = now + 1.0 / 60;
        std::string const replay = gReplay::StateJson();
        if ( replay != sg.lastReplay )
        {
            sg.lastReplay = replay;
            Post( "_replay", replay );
        }
    }
    if ( now >= sg.nextConfig )
    {
        sg.nextConfig = now + ( session ? 2 : 1 );
        std::string const config = gBrowserApiConfigChanges();
        if ( !config.empty() )
            Post( "_config", config );
    }
}

void gBrowserHostFrameEnd()
{
    // the clip viewer while hidden: twenty frames a second are enough to hear the game (its replay is paused)
    if ( gClipViewer::Idle() )
    {
        tDelay( 50000 );
        return;
    }
    gBrowserState const state = gBrowserGetState();
    bool const playing = state == gBrowser_Playing || state == gBrowser_Local || state == gBrowser_Fetching || state == gBrowser_Replay;
    if ( playing )
        return;
    // nothing drew a frame, or only the backdrop: keep the window alive at a modest rate
    if ( state != gBrowser_Scene )
    {
        rSysDep::ClearGL();
        // no game and no backdrop (after a game, a kick, before the scene): the swap draws none of a game's overlays,
        // neither the frame counter nor the console's lines and center message
        bool const fps = sr_FPSOut;
        bool const console = sr_con.autoDisplayAtSwap;
        sr_FPSOut = false;
        sr_con.autoDisplayAtSwap = false;
        // the page comes back from a classic game
        // a usual start takes less than a second: a black screen only. The text comes after 1.5 s, small and dim
        // in the center, so a slow start still shows that something happens.
        static double waitingSince = -1;
        if ( sg.appReady )
            waitingSince = -1;
        else
        {
            double const t = tRealSysTimeFloat();
            if ( waitingSince < 0 )
                waitingSince = t;
            if ( t - waitingSince > 1.5 )
            {
                sr_ResetRenderState( true );
                REAL const fade = t - waitingSince < 2 ? ( t - waitingSince - 1.5 ) * 2 : 1;
                Color( .55 * fade, .55 * fade, .55 * fade );
                tString line;
                line << tOutput( "$desktop_page_loading" );
                std::string text( line );
                while ( !text.empty() && ( text.back() == '\n' || text.back() == ' ' ) )
                    text.pop_back();
                DisplayTextAutoWidth( 0, -.02, text.c_str(), .045, 1 );
            }
        }
        rSysDep::SwapGL();
        sr_FPSOut = fps;
        sr_con.autoDisplayAtSwap = console;
    }
    double const now = tRealSysTimeFloat();
    if ( sg.frameDue > now )
        tDelay( static_cast< int >( ( sg.frameDue - now ) * 1000000 ) );
    sg.frameDue = tRealSysTimeFloat() + 1.0 / ( state == gBrowser_Scene ? sg_SceneFps() : sg_idleFps );
}

// *******************************************************************************************
// the loop
// *******************************************************************************************

static std::string PageFolder()
{
#ifdef AA_DESKTOP_TEST_BUILD
    if ( sg_pageFolderSetting.Len() > 1 )
        return std::string( static_cast< char const * >( sg_pageFolderSetting ) );
    tString const index = tDirectories::Data().GetReadPath( "page/index.html" );
    if ( index.Len() <= 1 )
        return std::string();
    std::string folder( static_cast< char const * >( index ) );
    return folder.substr( 0, folder.size() - std::string( "/index.html" ).size() );
#else
    // the page has the bridge to the game: only the install's own copy, never one in the user data folder
    std::string const folder = std::string( static_cast< char const * >( tDirectories::DataDir() ) ) + "/page";
    std::ifstream index( ( folder + "/index.html" ).c_str() );
    return index.good() ? folder : std::string();
#endif
}

static std::string sg_noPageReason;

bool gDesktopPageAvailable()
{
    std::string why;
    if ( !gPageHostAvailable( why ) )
    {
        sg_noPageReason = why;
        return false;
    }
    if ( PageFolder().empty() )
    {
        sg_noPageReason = "the page's folder is missing";
        return false;
    }
    return true;
}

// true: the page can run after all (Linux: the player installed WebKitGTK while the install screen was up)
static bool NoPageNotice()
{
    std::string why = sg_noPageReason.empty() ? gPageHostError() : sg_noPageReason;
    gBrowserLog( "no page: " + why + ", classic interface" );
    // the client without a webview at all has nothing to tell the player
    std::string other;
    if ( why == "no webview on this system" )
        return false;
#ifdef __linux__
    // the distro's WebKitGTK is missing: what to install, once in full (gPageInstallLinux.cpp)
    if ( gPageHostLinuxLibraryMissing() )
    {
        if ( sg_pageNoticeShown )
        {
            con << tOutput( "$desktop_page_install_line" );
            return false;
        }
        sg_pageNoticeShown = true;
        return gPageHostLinuxInstallScreen() && gDesktopPageAvailable();
    }
#endif
    if ( sg_pageNoticeShown )
    {
        con << tOutput( "$desktop_page_missing_line" );
        return false;
    }
    sg_pageNoticeShown = true;
    tOutput body;
    body.SetTemplateParameter( 1, why.c_str() );
#ifdef __linux__
    body << "$desktop_page_missing_text_linux";
#else
    body << "$desktop_page_missing_text";
#endif
    tConsole::Message( tOutput( "$desktop_page_missing_title" ), body, 15 );
    return false;
}

bool gDesktopRun()
{
    if ( !gDesktopPageAvailable() && !NoPageNotice() )
        return false;

    // welcome() does not run with a page: no first-run screens, but the Classic package's offer of old settings
    if ( st_ClassicFirstStart )
        gSettingsImportOffer();
    st_FirstUse = false;

    // nor its choice of keys: player 1 with no key to turn (a first start, or a start of a build without this) takes the
    // browser's template (browser_keys.cfg beside default.cfg), as the browser's first run does. A player's own map has turns
    {
        bool turns = false;
        for ( int sym = 0; sym < SDLK_NEWLAST && !turns; ++sym )
        {
            uBind * bind = keymap[sym];
            turns = bind && bind->act && bind->CheckPlayer( 1 )
                && ( bind->act->internalName == "CYCLE_TURN_LEFT" || bind->act->internalName == "CYCLE_TURN_RIGHT" );
        }
        if ( !turns )
        {
            tCurrentAccessLevel level( tAccessLevel_Owner, true );
            std::stringstream line( "INCLUDE browser_keys.cfg" );
            tConfItemBase::LoadLine( line );
            st_SaveConfig();
            gBrowserLog( "no turn keys: the browser's key template" );
        }
    }

    // the page's own settings (gBrowserSettingsText), kept apart from the player's autoexec.cfg
    {
        std::ifstream settings;
        if ( tDirectories::Var().Open( settings, "page_settings.cfg" ) )
        {
            tCurrentAccessLevel level( tAccessLevel_Owner, true );
            tConfItemBase::LoadAll( settings );
        }
    }

    // the first answer before the page loads: an offline start shows the offline state at once
    gDesktopNet::StartWatch();
    // the master servers' host names are looked up off the frame (the Server Browser's classic list)
    nServerInfo::masterLookUp = &gDesktopNet::LookUpIPv4;
    gBrowserLog( std::string( "connection at the start: " ) + gDesktopNet::Name( gDesktopNet::Current() ) );

    tString const data = tDirectories::Var().GetWritePath( "webview" );
    sg.dataFolder = std::string( static_cast< char const * >( data ) );
    if ( !gPageHostStart( sr_window, PageFolder(), sg.dataFolder ) )
    {
        NoPageNotice();
        return false;
    }

    sg.run = Run_Page;
    sn_pollSyncs = true;
    gBrowserApiInit();
    gVideoExport::SetSink( &Post );
    gClipViewer::SetSink( &Post );
    // the links are the game's: the clip viewer never takes them
    if ( !gClipViewer::Viewer() )
        gDesktopLinkListen();
    gBrowserLog( "page host starting, " + PageFolder() );
#ifdef AA_DESKTOP_TEST_BUILD
    if ( sg_testBrowser.Len() > 1 )
    {
        gBrowserLog( "test browser set: " + std::string( static_cast< char const * >( sg_testBrowser ) ) );
        // before any link in the page can open the player's own browser
        gPageHostOpenUrl( std::string(), std::string( static_cast< char const * >( sg_testBrowser ) ) );
    }
#endif

    while ( uMenu::quickexit != uMenu::QuickExit_Total )
    {
        // the runtime refused after all, or a page that stopped too often in a row: as if there were none. A page that
        // stopped during a game waits for its end, with the classic interface
        bool const failed = gPageHostGetState() == gPageHost_Failed;
        if ( ( failed || ( sg.lost && sg.losses >= sg_maxLosses ) ) && !( sg.lost && gBrowserSessionRunning() ) )
        {
            if ( sg.lost && !failed )
                sg_noPageReason = "it stopped " + std::to_string( sg.losses ) + " times";
            sg.lost = false;
            sg.losses = 0;
            sg.run = Run_None;
            sr_TextInputForPage( false );
            sn_pollSyncs = false;
            gBrowserApiApplyParts();
            tConsole::RegisterMessageCallback( &uMenu::Message );
            sr_ScreenFullscreenKind( true );
            // the classic game's pointer: hidden in fullscreen, shown in a window (rScreen.cpp)
            SDL_ShowCursor( currentScreensetting.fullscreen ? 0 : 1 );
            NoPageNotice();
            return false;
        }
        gBrowserFrame( gFrame_Display );
        // the classic Esc menu's "back to the menu" ended a session: the page is the menu now
        if ( !gBrowserSessionRunning() )
        {
            uMenu::exitToMain = false;
            if ( uMenu::quickexit == uMenu::QuickExit_Game )
                uMenu::quickexit = uMenu::QuickExit_Off;
        }
    }

    // the player quits: leave the room properly and the frame loop's tail runs
    if ( gBrowserSessionRunning() )
    {
        uMenu::quickexit = uMenu::QuickExit_Off;
        gBrowserDisconnect();
        for ( int i = 0; i < 10 && gBrowserSessionRunning(); ++i )
            gBrowserFrame( gFrame_Display );
        uMenu::quickexit = uMenu::QuickExit_Total;
    }
    gVideoExport::Cancel();
    gClipViewer::Stop();
    gBrowserSceneStop();
    gBrowserPersistSave();
    sg.signIn.Stop();
    gPageHostStop();
    sg.run = Run_None;
    sr_TextInputForPage( false );
    sn_pollSyncs = false;
    return true;
}

// the shared buffers and the Save dialog are WebView2's host's (gPageHostWin32.cpp); the other hosts take base64
#if !( defined( WIN32 ) && defined( AA_WEBVIEW2 ) )
bool gPageHostSharedBuffers()
{
    return false;
}

bool gPageHostShareBuffer( int, size_t )
{
    return false;
}

bool gPageHostTakeBuffer( int, size_t, std::string & )
{
    return false;
}

// no video writer there yet either (gVideoEncoder.h): nothing to save
bool gPageHostSaveFile( std::string const &, std::string & )
{
    return false;
}

bool gPageHostMoveFile( std::string const & from, std::string const & to )
{
    return std::rename( from.c_str(), to.c_str() ) == 0;
}
#endif

#endif
