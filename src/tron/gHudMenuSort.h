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

#ifndef ArmageTron_HUD_MENU_SORT_H
#define ArmageTron_HUD_MENU_SORT_H

// The Esc menu's lanes and layout, for the menu the game draws (gHudMenu.cpp): the page's in-game menu on its home view
// (web/page/src/components/GameMenu.tsx and MenuRoom.tsx, src/menuRoom.ts, styles/first-minute.css .gm, .gm-panel, .lane,
// .gm-room, .rm-*, profile.css .sheet-x) in C++. The menu's state in, the lanes in the page's order (the arrows' order),
// then every rectangle, stroke and run of text in the window's pixels, placed as the browser places the page's menu: the
// room's players by team, in the fewest columns (3 at most) that fit the window's height, so a room of 8 teams and 32
// players fits at 1280 x 720 and the lanes never leave the screen. No game code and no GL, so it is tested alone
// (src/test/gHudMenuSort_test.cpp).

#include <functional>
#include <string>

//! the Polish letters the HUD's Akshar faces have beside Latin-1 (textures/tools/gen_hud_font.py EXTRA), in the order of
//! the bytes 0x80..0x8F that stand for them in the Esc menu's text: capital, then small
unsigned int const gMenuExtraLetters[16] = { 0x104, 0x105, 0x106, 0x107, 0x118, 0x119, 0x141, 0x142, 0x143, 0x144, 0x15A, 0x15B, 0x179, 0x17A, 0x17B, 0x17C };

//! a word of the page (UTF-8) as the Esc menu draws it: Latin-1, the Polish letters above as 0x80..0x8F, "?" for others
std::string gMenuWord( std::string const & utf8 );
#include <vector>

//! a player in the room, as the page's list shows them
struct gMenuPlayer
{
    int id;
    std::string name; // plain, Latin-1
    int r, g, b;      // the game's 0..15 colour
    int score;
    bool local, bot;
    //! the player's team: its place in the game's list of teams (-1: on no team), name (plain, Latin-1), 0..15 colour
    //! and score
    int team;
    std::string teamName;
    int tr, tg, tb;
    int teamScore;

    gMenuPlayer(): id( 0 ), r( 15 ), g( 15 ), b( 15 ), score( 0 ), local( false ), bot( false ), team( -1 ), tr( 15 ), tg( 15 ), tb( 15 ), teamScore( 0 ) {}

    bool operator==( gMenuPlayer const & o ) const;
};

//! what the menu shows: the lanes the page would have (its host_menu) and the players the game has
struct gMenuState
{
    bool local;            // a game on this computer (Training): no room name
    std::string room;      // the room's name, plain, Latin-1
    bool teams;            // TEAMS: a team game, the player on a team
    bool lineup;           // LINEUP: the room has the next round's lineup (gLineup.h)
    bool eventPage;        // EVENT PAGE: a tournament match watched
    bool invite;           // INVITE: the room has a link
    bool friends;          // FRIENDS: an account on a platform with friends
    bool clips;            // CLIPS: the clip viewer can open now (gClipViewer.h: no live cycle of the player)
    std::vector< gMenuPlayer > players;
    std::string notice;    // the invite's answer under the lanes ("" none), and the link under it
    std::string link;

    gMenuState(): local( false ), teams( false ), lineup( false ), eventPage( false ), invite( false ), friends( false ), clips( false ) {}

    bool operator==( gMenuState const & o ) const;
};

//! what a lane does
enum gMenuAct
{
    gMenuAct_Resume,
    gMenuAct_Teams,
    gMenuAct_Lineup,
    gMenuAct_EventPage,
    gMenuAct_Invite,
    gMenuAct_Friends,
    gMenuAct_Settings,
    gMenuAct_Leave,
    gMenuAct_Player,
    gMenuAct_Clips
};

struct gMenuLane
{
    gMenuAct act;
    int player; // gMenuAct_Player: the player's id

    bool operator==( gMenuLane const & o ) const { return act == o.act && player == o.player; }
};

//! a group of the room panel (menuRoom.ts roomGroups): a team with a head, or (not a team game) all players with none
struct gMenuGroup
{
    bool head;                   // false: not a team game, no head
    int team;                    // the team's place in the game's list, -1 on no team
    std::string name;
    int r, g, b;
    bool own;                    // the local player's team
    std::vector< size_t > players; // into the state's players, people by name, then bots
};

//! the room's groups: a team game (a team with two players or more) by team, the player's own team first, then the
//! game's order, the players on no team last; else one group with no head
std::vector< gMenuGroup > gMenuGroups( std::vector< gMenuPlayer > const & players );

//! the players in the page's order (the arrows'): the groups' players one after the other
std::vector< size_t > gMenuPlayerOrder( std::vector< gMenuPlayer > const & players );

//! every lane in the page's focus order: RESUME, TEAMS, CLIPS, EVENT PAGE, INVITE, FRIENDS, SETTINGS, LEAVE THE GAME,
//! then the players
std::vector< gMenuLane > gMenuLanes( gMenuState const & state );

//! the arrows (and Tab): the next lane up or down, round at the ends as the page's moveFocus goes
int gMenuMove( int selected, int count, bool up );

//! the page's words (the page sends them in its language, host_menu; else the language files' English)
struct gMenuWords
{
    std::string resume, teams, lineup, eventPage, invite, friends, settings, leave, players, training, you, bot, esc, yours, noTeam, clips;

    gMenuWords(): resume( "resume" ), teams( "teams" ), lineup( "lineup" ), eventPage( "event page" ), invite( "invite" ), friends( "friends" ), settings( "settings" ), leave( "leave the game" ), players( "players" ), training( "training" ), you( "you" ), bot( "bot" ), esc( "esc" ), yours( "your team" ), noTeam( "no team" ), clips( "clips" ) {}

    bool operator==( gMenuWords const & o ) const;
};

//! the faces: Akshar Regular and SemiBold (the page's --font-label at 400 and 600), Overpass Regular (--font-ui)
enum gMenuFace
{
    gMenuFace_Label,
    gMenuFace_LabelBold,
    gMenuFace_Ui
};

//! a run of text in one size and face, placed: its left end at x and its baseline; no letter past `clip`
struct gMenuText
{
    std::string text;
    float size, spacing;   // the font size in pixels, the letter spacing in ems
    gMenuFace face;
    bool tabular;          // every digit in the widest digit's place
    float x, baseline;
    int rgb;               // 0xRRGGBB
    float alpha;
    float clip;
    float clipTop, clipBottom; // a row of the scrolled list: its letters are cut at the list's box
};

struct gMenuRect
{
    float x, y, w, h;
    int rgb;
    float alpha;
};

//! a straight line `width` wide from (x0, y0) to (x1, y1), its ends square (the close cell's cross)
struct gMenuStroke
{
    float x0, y0, x1, y1, width;
    int rgb;
    float alpha;
};

//! where the mouse acts: a lane (`lane` into gMenuLanes), the way out (gMenuHit_Close), or a panel's ground
//! (gMenuHit_Panel: a press there does nothing)
enum
{
    gMenuHit_None = -3,
    gMenuHit_Panel = -2,
    gMenuHit_Close = -1
};
struct gMenuHit
{
    float x, y, w, h;
    int lane;
};

//! the whole menu in the window's pixels, the origin at its top left: the rects in order, the strokes, then the texts
struct gMenuLayout
{
    std::vector< gMenuRect > rects;
    std::vector< gMenuStroke > strokes;
    std::vector< gMenuText > texts;
    //! the lanes and the way out where the mouse finds them, then the panels
    std::vector< gMenuHit > hits;
    //! where the players' list stands now (its own scroll, kept from one layout to the next), how far it goes, and the
    //! box it shows in (the mouse wheel scrolls it there)
    float scroll, scrollMost;
    float listX, listY, listW, listH;
    //! the room's columns
    int columns;

    gMenuLayout(): scroll( 0 ), scrollMost( 0 ), listX( 0 ), listY( 0 ), listW( 0 ), listH( 0 ), columns( 0 ) {}
};

//! what is under the mouse at (x, y): a lane's index, gMenuHit_Close, gMenuHit_Panel, or gMenuHit_None (off the menu:
//! a press there resumes, as a press off the page's menu does)
int gMenuHitAt( gMenuLayout const & layout, float x, float y );

//! the scroll after the wheel: `notches` up (negative) or down, 100 pixels each as the browser scrolls a box
float gMenuWheel( gMenuLayout const & layout, float scroll, int notches );

//! Left and Right (GameMenu.tsx moveAcross): the lane nearest to `selected` in the next column or panel that way, at its
//! height; `selected` where there is none
int gMenuAcross( gMenuLayout const & layout, int selected, bool left );

//! the faces' ascent and descent as the browser takes them, in ems: Akshar's and Overpass'
struct gMenuFontMetrics
{
    float labelAscent, labelDescent, uiAscent, uiDescent;
};

//! a run's width in pixels (its `text`, `size`, `spacing`, `face` and `tabular`), letter spacing after every letter
typedef std::function< float( gMenuText const & ) > gMenuMeasure;

//! the menu laid out in a `width` x `height` window with the lane `selected` (into gMenuLanes) focused; `scroll` is the
//! players' list's scroll of the last layout (0 at the menu's open); `follow`: the list scrolls to the focused row (the
//! keys moved the focus; not after the wheel or the mouse)
gMenuLayout gMenuLay( gMenuState const & state, gMenuWords const & words, int selected, float scroll, float width, float height, gMenuFontMetrics const & font, gMenuMeasure const & measure, bool follow = true );

#endif
