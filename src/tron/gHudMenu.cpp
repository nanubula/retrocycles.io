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

/* The Esc menu drawn by the game: see gHudMenu.h. The loop is the classic menu's (uMenu::Enter, as the chat line's):
   one item that takes the keys; the game's frame runs behind it, and the item draws the menu over it once the frame is
   done, HUD and all (the frame's tasks run before the menu, not at the swap). Not in the HUD's pass: between rounds the HUD is not drawn, and the menu went away with it while
   it still had the keys. The players and the page's lanes are read four times a second while it shows; the lanes and
   the layout are gHudMenuSort.cpp's, and the drawing is one display list, made again only when what the menu shows,
   the focus or the window changes. */

#include "gHudMenu.h"
// config.h: DEDICATED
#include "defs.h"

#if !defined( DEDICATED ) && defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )

#include "gHudMenuSort.h"
#include "gHudScoresSort.h"
#include "gHudDraw.h"
#include "gBrowser.h"
#include "gClipViewer.h"
#include "ePlayer.h"
#include "eShownNames.h"
#include "eTeam.h"
#include "nNetwork.h"
#include "rDisplayList.h"
#include "rRender.h"
#include "rGL.h"
#include "rSDL.h"
#include "rScreen.h"
#include "rViewport.h"
#include "tLocale.h"
#include "tSysTime.h"
#include "uInput.h"
#include "uMenu.h"
#include "eTimer.h"
#include "tToDo.h"

#include <algorithm>
#include <cmath>
#include <iostream>

namespace
{
using namespace gHudDraw;

// how often the players and the page's lanes are read while the menu shows
double const SAMPLE_SECONDS = .25;

// Enter and Space act only this long after the menu opened: a key typed for the sheet that just closed (Settings,
// a player's card) never acts here, on LEAVE THE GAME least of all
double const SETTLE_SECONDS = .15;

//! a word of the language files, without the line's end
std::string LanguageWord( char const * key )
{
    tString line;
    line << tOutput( key );
    std::string word( line );
    while ( !word.empty() && ( word[ word.size() - 1 ] == '\n' || word[ word.size() - 1 ] == ' ' ) )
        word.erase( word.size() - 1 );
    return word;
}

//! the page's word (its language), else the language files'
std::string Word( gDesktopMenu const & page, char const * name, char const * key )
{
    std::map< std::string, std::string >::const_iterator const found = page.words.find( name );
    if ( found != page.words.end() && !found->second.empty() )
        return gMenuWord( found->second );
    return LanguageWord( key );
}

gMenuWords Words( gDesktopMenu const & page )
{
    gMenuWords words;
    words.resume = Word( page, "resume", "$hud_modern_menu_resume" );
    words.teams = Word( page, "teams", "$hud_modern_menu_teams" );
    words.lineup = Word( page, "lineup", "$hud_modern_menu_lineup" );
    words.eventPage = Word( page, "eventPage", "$hud_modern_menu_event_page" );
    words.invite = Word( page, "invite", "$hud_modern_menu_invite" );
    words.friends = Word( page, "friends", "$hud_modern_menu_friends" );
    words.settings = Word( page, "settings", "$hud_modern_menu_settings" );
    words.leave = Word( page, "leave", "$hud_modern_menu_leave" );
    words.players = Word( page, "players", "$hud_modern_menu_players" );
    words.training = Word( page, "training", "$hud_modern_menu_training" );
    words.you = Word( page, "you", "$hud_modern_scores_you" );
    words.bot = Word( page, "bot", "$hud_modern_scores_bot" );
    words.esc = Word( page, "esc", "$hud_modern_menu_esc" );
    words.yours = Word( page, "yours", "$hud_modern_menu_your_team" );
    words.noTeam = Word( page, "noTeam", "$hud_modern_menu_no_team" );
    words.clips = Word( page, "clips", "$hud_modern_menu_clips" );
    return words;
}

//! what the menu shows now: the page's lanes, the room and its players
void Read( gMenuState & state )
{
    gDesktopMenu const & page = gDesktopMenuInfo();
    state.local = sn_GetNetState() == nSTANDALONE;
    state.room = gScoreLatin1( gScoreStripColours( gDesktopRoomName() ) );
    state.teams = page.teams;
    state.lineup = page.lineup;
    state.eventPage = page.eventPage;
    state.invite = !page.invite.empty();
    state.friends = page.friends;
    // the page says the client has it, the game says when: dead, watching or between rounds (gClipViewer.h)
    state.clips = page.clips && gClipViewer::Offered();
    state.players.clear();
    for ( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
    {
        ePlayerNetID * p = se_PlayerNetIDs(i);
        gMenuPlayer entry;
        entry.id = p->ID();
        entry.name = gScoreStripColours( std::string( static_cast< char const * >( se_ShownName( p ) ) ) );
        entry.r = p->r;
        entry.g = p->g;
        entry.b = p->b;
        entry.score = p->Score();
        entry.local = p->Owner() == sn_myNetID && p->IsHuman();
        entry.bot = !p->IsHuman();
        // the team: its place in the game's list (the page's order), its name, colour and score
        eTeam * team = p->CurrentTeam();
        for ( int t = 0; team && t < eTeam::teams.Len(); ++t )
            if ( eTeam::teams(t) == team )
            {
                entry.team = t;
                entry.teamName = gScoreStripColours( std::string( static_cast< char const * >( se_ShownTeamName( team ) ) ) ); // Latin-1, as the names
                entry.tr = team->R();
                entry.tg = team->G();
                entry.tb = team->B();
                entry.teamScore = team->Score();
            }
        state.players.push_back( entry );
    }
}

float Measure( gMenuText const & t )
{
    Text run( t.text, t.size, t.spacing, t.tabular );
    run.face = t.face == gMenuFace_LabelBold ? LABEL : t.face == gMenuFace_Ui ? UI : LABEL_REGULAR;
    return float( run.Width() );
}

void Draw( gMenuLayout const & layout, int width, int height )
{
    Canvas const canvas = { REAL( width ), REAL( height ) };
    glDisable( GL_TEXTURE_2D );
    glEnable( GL_BLEND );
    glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    BeginQuads();
    for ( size_t i = 0; i < layout.rects.size(); ++i )
    {
        gMenuRect const & r = layout.rects[i];
        canvas.Rect( r.x, r.y, r.w, r.h, Hex( r.rgb, r.alpha ) );
    }
    // the strokes: a quad along each line, half its width to each side
    for ( size_t i = 0; i < layout.strokes.size(); ++i )
    {
        gMenuStroke const & s = layout.strokes[i];
        REAL const dx = s.x1 - s.x0, dy = s.y1 - s.y0;
        REAL const length = sqrtf( dx * dx + dy * dy );
        if ( length <= 0 )
            continue;
        REAL const nx = -dy / length * s.width * .5f, ny = dx / length * s.width * .5f;
        Colour const c = Hex( s.rgb, s.alpha );
        canvas.Fade( s.x0 + nx, s.y0 + ny, s.x1 + nx, s.y1 + ny, s.x1 - nx, s.y1 - ny, s.x0 - nx, s.y0 - ny, c, c );
    }
    RenderEnd();

    // the page's menu has no text shadow
    TextPass text;
    text.shadow = false;
    for ( size_t i = 0; i < layout.texts.size(); ++i )
    {
        gMenuText const & t = layout.texts[i];
        Text run( t.text, t.size, t.spacing, t.tabular );
        run.face = t.face == gMenuFace_LabelBold ? LABEL : t.face == gMenuFace_Ui ? UI : LABEL_REGULAR;
        run.cutTop = t.clipTop;
        run.cutBottom = t.clipBottom;
        text.Add( run, t.x, t.baseline, Hex( t.rgb, t.alpha ), t.clip );
    }
    text.Draw( canvas, gScoreUnit( REAL( width ) ) );
    glColor4f( 1, 1, 1, 1 );
}

struct Shown
{
    bool open;
    gMenuState state;
    gMenuWords words;
    std::vector< gMenuLane > lanes;
    int selected;
    float scroll;
    int width, height;
    double readAt;
    gMenuLayout layout;
    bool changed;
    // what the menu left for: a lane of the page's, done once the loop has ended
    std::string act;
    int actPlayer;
    // the lane to focus at the next open (host_menu_back)
    gMenuLane want;
    bool wantSet;
    // the list scrolls to the focused row (the keys moved it); not after the wheel or the mouse
    bool follow;
    // what was under the mouse when its button went down (a click acts where it went down and up)
    int press;
    // when it opened (SETTLE_SECONDS)
    double openedAt;

    Shown(): open( false ), selected( 0 ), scroll( 0 ), width( 0 ), height( 0 ), readAt( -1 ), changed( true ), actPlayer( 0 ), wantSet( false ), follow( true ), press( gMenuHit_None ), openedAt( -1 )
    {
        want.act = gMenuAct_Resume;
        want.player = 0;
    }
};

Shown sg_menu;

//! the players and the page's lanes again; the focus stays on its lane where it can
void Sample()
{
    gMenuState state;
    Read( state );
    state.notice = sg_menu.state.notice;
    state.link = sg_menu.state.link;
    gMenuWords const words = Words( gDesktopMenuInfo() );
    sg_menu.readAt = tRealSysTimeFloat();
    if ( state == sg_menu.state && words == sg_menu.words )
        return;
    gMenuLane const focused = sg_menu.selected >= 0 && sg_menu.selected < int( sg_menu.lanes.size() ) ? sg_menu.lanes[ sg_menu.selected ] : gMenuLane();
    sg_menu.state = state;
    sg_menu.words = words;
    sg_menu.lanes = gMenuLanes( state );
    std::vector< gMenuLane >::const_iterator const at = std::find( sg_menu.lanes.begin(), sg_menu.lanes.end(), focused );
    // a player who left: the focus goes back to RESUME
    sg_menu.selected = at == sg_menu.lanes.end() ? 0 : int( at - sg_menu.lanes.begin() );
    sg_menu.changed = true;
}

//! INVITE: the room's link to the clipboard, and the answer under the lanes, as the page's copy gives it
void Invite()
{
    gDesktopMenu const & page = gDesktopMenuInfo();
    if ( page.invite.empty() )
        return;
#if SDL_VERSION_ATLEAST(3,0,0)
    bool const copied = SDL_SetClipboardText( page.invite.c_str() );
#else
    bool const copied = SDL_SetClipboardText( page.invite.c_str() ) == 0;
#endif
    sg_menu.state.notice = copied ? Word( page, "inviteCopied", "$hud_modern_menu_invite_copied" ) : Word( page, "inviteShown", "$hud_modern_menu_invite_shown" );
    sg_menu.state.link = gScoreLatin1( page.invite );
    sg_menu.changed = true;
}

//! the key is the menu key (INGAME_MENU), whatever the player bound it to
bool MenuKey( int sym )
{
    if ( sym <= 0 || sym >= SDLK_NEWLAST || !keymap[sym] || !keymap[sym]->act )
        return false;
    return keymap[sym]->act->internalName == "INGAME_MENU";
}

//! the one item of the classic menu loop: it takes the keys and lets the game's frame draw
class Item: public uMenuItem
{
public:
    Item( uMenu * menu ): uMenuItem( menu, tOutput() ) {}

    // the game's frame behind it, no dark band, then the menu over all of it, as the page's menu stands over the game:
    // the HUD (the frame's tasks, else drawn at the swap) first
    virtual void RenderBackground()
    {
        uMenu::GenericBackground( -1 );
        rPerFrameTask::DoPerFrameTasksNow();
        sr_ResetRenderState( true );
        rViewport::s_viewportFullscreen.Select();
        gHudMenuDraw( sr_screenWidth, sr_screenHeight );
        sr_ResetRenderState( true );
    }
    virtual void Render( REAL, REAL, REAL, bool ) {}
    virtual bool DisplayHelp( bool, REAL, REAL ) { return false; }

    virtual bool Event( SDL_Event & e )
    {
        if ( e.type == SDL_MOUSEMOTION || e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP )
        {
            Mouse( e );
            return true;
        }
        if ( e.type != SDL_KEYDOWN )
            return false;
        int const sym = e.key.keysym.sym;
        int const count = int( sg_menu.lanes.size() );
        switch ( sym )
        {
        case SDLK_UP:
        case SDLK_DOWN:
            sg_menu.selected = gMenuMove( sg_menu.selected, count, sym == SDLK_UP );
            sg_menu.follow = sg_menu.changed = true;
            return true;
        case SDLK_TAB:
            sg_menu.selected = gMenuMove( sg_menu.selected, count, ( e.key.keysym.mod & KMOD_SHIFT ) != 0 );
            sg_menu.follow = sg_menu.changed = true;
            return true;
        case SDLK_LEFT:
        case SDLK_RIGHT:
            // the next column or panel that way (the room's columns, the lanes)
            sg_menu.selected = gMenuAcross( sg_menu.layout, sg_menu.selected, sym == SDLK_LEFT );
            sg_menu.follow = sg_menu.changed = true;
            return true;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
        case SDLK_SPACE:
            if ( tRealSysTimeFloat() >= sg_menu.openedAt + SETTLE_SECONDS )
                Act();
            return true;
        case SDLK_ESCAPE:
            MyMenu()->Exit();
            return true;
        default:
            break;
        }
        if ( MenuKey( sym ) )
        {
            MyMenu()->Exit();
            return true;
        }
        // the keys that work in every menu (the screenshot, the full screen); the game's own keys wait, as they do while
        // the page's menu has the focus
        if ( uActionGlobal::IsBreakingGlobalBind( sym ) )
            return su_HandleEvent( e, true );
        return true;
    }

private:
    //! the page's pointer: hovering a lane focuses it, a click acts (a player's row: their card), a click on the way out
    //! or off the menu resumes, the wheel scrolls the players' list under it. All in the window's pixels, as drawn
    //! a point of the window's pixels (as the events give it) in the layout's, which has the size the game draws in:
    //! the same but where the window and the drawing differ in size (in a full screen, the window can have the display's
    //! size while the game draws at another)
    static void Point( int ex, int ey, REAL & x, REAL & y )
    {
        x = REAL( ex );
        y = REAL( ey );
        int w = 0, h = 0;
        if ( sr_window )
            SDL_GL_GetDrawableSize( sr_window, &w, &h );
        if ( w <= 0 || h <= 0 || sg_menu.width <= 0 || sg_menu.height <= 0 )
            return;
        if ( w == sg_menu.width && h == sg_menu.height )
            return;
        static bool told = false;
        if ( !told )
        {
            told = true;
            std::cerr << "Esc menu: the window is " << w << "x" << h << " pixels, the game draws at " << sg_menu.width << "x" << sg_menu.height << "; the pointer is scaled\n";
        }
        x = x * sg_menu.width / w;
        y = y * sg_menu.height / h;
    }

    void Mouse( SDL_Event const & e )
    {
        gMenuLayout const & layout = sg_menu.layout;
        if ( e.type == SDL_MOUSEMOTION )
        {
            REAL mx, my;
            Point( e.motion.x, e.motion.y, mx, my );
            int const hit = gMenuHitAt( layout, mx, my );
            if ( hit >= 0 && hit != sg_menu.selected && hit < int( sg_menu.lanes.size() ) )
            {
                sg_menu.selected = hit;
                sg_menu.follow = false;
                sg_menu.changed = true;
            }
            return;
        }
        REAL x, y;
        Point( e.button.x, e.button.y, x, y );
        int const button = e.button.button;
        // the wheel: SDL 1.2's buttons 4 (up) and 5 (down), each notch a press and a release
        if ( button == 4 || button == 5 )
        {
            if ( e.type == SDL_MOUSEBUTTONDOWN && x >= layout.listX && x < layout.listX + layout.listW && y >= layout.listY && y < layout.listY + layout.listH )
            {
                sg_menu.scroll = gMenuWheel( layout, sg_menu.scroll, button == 4 ? -1 : 1 );
                sg_menu.follow = false;
                sg_menu.changed = true;
            }
            return;
        }
        if ( button != 1 )
            return;
        int const hit = gMenuHitAt( layout, x, y );
        if ( e.type == SDL_MOUSEBUTTONDOWN )
        {
            sg_menu.press = hit;
            return;
        }
        int const press = sg_menu.press;
        sg_menu.press = gMenuHit_None;
        if ( hit != press )
            return;
        if ( hit >= 0 && hit < int( sg_menu.lanes.size() ) )
        {
            sg_menu.selected = hit;
            sg_menu.changed = true;
            Act();
        }
        else if ( hit == gMenuHit_Close || hit == gMenuHit_None )
            MyMenu()->Exit();
    }

    void Act()
    {
        if ( sg_menu.selected < 0 || sg_menu.selected >= int( sg_menu.lanes.size() ) )
            return;
        gMenuLane const lane = sg_menu.lanes[ sg_menu.selected ];
        switch ( lane.act )
        {
        case gMenuAct_Resume: break;
        case gMenuAct_Invite: Invite(); return;
        case gMenuAct_Teams: sg_menu.act = "teams"; break;
        case gMenuAct_Lineup: sg_menu.act = "lineup"; break;
        case gMenuAct_EventPage: sg_menu.act = "eventPage"; break;
        case gMenuAct_Friends: sg_menu.act = "friends"; break;
        case gMenuAct_Settings: sg_menu.act = "settings"; break;
        case gMenuAct_Leave: sg_menu.act = "leave"; break;
        case gMenuAct_Player: sg_menu.act = "player"; break;
        case gMenuAct_Clips: sg_menu.act = "clips"; break;
        }
        sg_menu.actPlayer = lane.player;
        MyMenu()->Exit();
    }

    uMenu * MyMenu() { return menu; }
};

//! the menu's end, also when its loop throws
struct Cleanup
{
    ~Cleanup()
    {
        sg_menu.open = false;
        se_ChatState( ePlayerNetID::ChatFlags_Menu, false );
        // the pointer as the game had it (hidden in a full screen game)
        gDesktopMenuCursor( false );
    }
};
}

bool gHudMenuWanted()
{
    return gInterfaceIsPage( gInterface_Menu ) && !gDesktopPageOverGame() && !gDesktopMenuInfo().own;
}

bool gHudMenuShown()
{
    return sg_menu.open;
}

void gHudMenuBack( std::string const & act, int player )
{
    gMenuLane want = { gMenuAct_Resume, 0 };
    if ( act == "teams" )
        want.act = gMenuAct_Teams;
    else if ( act == "lineup" )
        want.act = gMenuAct_Lineup;
    else if ( act == "friends" )
        want.act = gMenuAct_Friends;
    else if ( act == "settings" )
        want.act = gMenuAct_Settings;
    else if ( act == "player" )
    {
        want.act = gMenuAct_Player;
        want.player = player;
    }
    sg_menu.want = want;
    sg_menu.wantSet = true;
    st_ToDo( &gHudMenuOpen );
}

void gHudMenuOpen()
{
    if ( sg_menu.open || !se_mainGameTimer )
        return;
    // the page's menu opens on RESUME, with no answer from before; the score table goes away with it
    se_UserShowScores( false );
    sg_menu.state = gMenuState();
    sg_menu.lanes.clear();
    sg_menu.selected = 0;
    sg_menu.scroll = 0;
    sg_menu.follow = true;
    sg_menu.press = gMenuHit_None;
    sg_menu.act.clear();
    Sample();
    if ( sg_menu.wantSet )
    {
        std::vector< gMenuLane >::const_iterator const at = std::find( sg_menu.lanes.begin(), sg_menu.lanes.end(), sg_menu.want );
        if ( at != sg_menu.lanes.end() )
            sg_menu.selected = int( at - sg_menu.lanes.begin() );
        sg_menu.wantSet = false;
    }
    sg_menu.changed = true;
    sg_menu.openedAt = tRealSysTimeFloat();
    gBrowserLog( "game menu open" );

    {
        Cleanup cleanup;
        sg_menu.open = true;
        // the other players see that this one is in the menu, as with the classic menu
        se_ChatState( ePlayerNetID::ChatFlags_Menu, true );
        // the pointer, as over the page's menu (MOUSE_GRAB lets it go meanwhile: gArmagetron.cpp)
        gDesktopMenuCursor( true );
        uMenu menu( "", false );
        Item item( &menu );
        menu.Enter();
    }
    gBrowserLog( "game menu closed" );

    std::string const act = sg_menu.act;
    sg_menu.act.clear();
    if ( !act.empty() )
        gDesktopMenuAct( act, sg_menu.actPlayer );
}

void gHudMenuDraw( int width, int height )
{
    if ( width <= 0 || height <= 0 || !sr_glOut || !sg_menu.open )
        return;

    static rDisplayList list;
    double const now = tRealSysTimeFloat();
    if ( now >= sg_menu.readAt + SAMPLE_SECONDS || now < sg_menu.readAt )
        Sample();
    if ( sg_menu.changed || width != sg_menu.width || height != sg_menu.height )
    {
        sg_menu.changed = false;
        sg_menu.width = width;
        sg_menu.height = height;
        gMenuFontMetrics const font = { Ascent( LABEL_REGULAR ), Descent( LABEL_REGULAR ), Ascent( UI ), Descent( UI ) };
        sg_menu.layout = gMenuLay( sg_menu.state, sg_menu.words, sg_menu.selected, sg_menu.scroll, REAL( width ), REAL( height ), font, &Measure, sg_menu.follow );
        sg_menu.scroll = sg_menu.layout.scroll;
        list.Clear();
    }
    if ( !list.Call() )
    {
        rDisplayListFiller filler( list );
        Draw( sg_menu.layout, width, height );
    }
}

#else

bool gHudMenuWanted() { return false; }
void gHudMenuOpen() {}
void gHudMenuBack( std::string const &, int ) {}
bool gHudMenuShown() { return false; }
void gHudMenuDraw( int, int ) {}

#endif
