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

/* The game feed drawn by the game: see gHudFeed.h. Every measure is the page's (styles/hud.css .feed*, the desktop
   window's rules) in its unit `hu`. A line is sorted once, when it comes (gHudFeedSort.cpp); the drawing is one
   display list, made again only when the lines shown change or one of them steps in its fade. */

#include "gHudFeed.h"
// config.h: DEDICATED
#include "defs.h"

#ifndef DEDICATED

#include "gHudFeedSort.h"
#include "gHudChat.h"
#include "gHudChatSort.h"
#include "gHudDraw.h"
#include "gHudModern.h"
#include "rConsole.h"
#include "rDisplayList.h"
#include "rRender.h"
#include "rGL.h"
#include "rScreen.h"
#include "tSysTime.h"
#include "tUtf8.h"
#include "ePlayer.h"
#include "eShownNames.h"
#include "eTeam.h"
#include "eTimer.h"
#include "nNetwork.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <deque>

namespace
{
using namespace gHudDraw;

// GameFeed.tsx: FEED_MS, FADE_MS, FEED_MAX
double const FEED_SECONDS = 8, FADE_SECONDS = .4;
size_t const FEED_MAX = 5;
// the lines kept: more than are shown, so a victim's line still finds its kill
size_t const FEED_KEEP = 8;
// the fade's steps; the drawing is made again at each
int const FADE_STEPS = 10;

// the page's colours (styles/faces.css, hud.css .feed*, chat.css .chat-points)
int const LINE = 0xdde3eb, LINE_ALLY = 0xff8a8e, INK = 0xf2f4f7, INK_REST = 0xb3bfcf;

bool sg_killFeed = true;
tConfItem< bool > sg_killFeedConf( "HUD_KILL_FEED", sg_killFeed );
// with the classic HUD (the 0.2.9 HUD or a 0.4 HUD): off by default, so the classic HUD stays as it was
bool sg_killFeedClassic = false;
tConfItem< bool > sg_killFeedClassicConf( "HUD_KILL_FEED_CLASSIC", sg_killFeedClassic );

//! the feed is drawn: with the MODERN HUD while HUD_KILL_FEED is on, with the classic HUD while HUD_KILL_FEED_CLASSIC is
//! on. The desktop client only: the browser's page draws its own feed
bool FeedActive()
{
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
    return gHudModernActive() ? sg_killFeed : sg_killFeedClassic;
#else
    return false;
#endif
}

std::vector< gFeedEvent > sg_feed;
// the plain text of the chat lines just heard: their console copies are no events (useChat.ts "pending")
std::deque< std::string > sg_chat;
// the feed was last drawn then: it is up while it is drawn
double sg_drawnAt = -100;

std::string Trimmed( std::string const & text )
{
    size_t begin = 0, end = text.size();
    while ( begin < end && std::isspace( static_cast< unsigned char >( text[begin] ) ) )
        ++begin;
    while ( end > begin && std::isspace( static_cast< unsigned char >( text[end - 1] ) ) )
        --end;
    return text.substr( begin, end - begin );
}

bool FeedUp()
{
    double const now = tRealSysTimeFloat();
    return now - sg_drawnAt < 1 && now >= sg_drawnAt;
}

//! a console line as it comes (rConsole::s_quietLine): into the feed when it is an event, and to the game's chat lines
//! (gHudChat.cpp) when they are chosen; true keeps it off the console at rest: an event while the feed is up, and with
//! the game's chat lines every line (they show what the page's would)
bool ConsoleLine( tString const & line )
{
    bool const feed = FeedActive(), chat = gHudChatActive();
    if ( !feed && !chat )
        return false;
    std::string const raw( static_cast< char const * >( line ) );
    std::string const text = Trimmed( gFeedStripCodes( raw ) );
    if ( text.empty() )
        return chat;
    std::deque< std::string >::iterator const copy = std::find( sg_chat.begin(), sg_chat.end(), text );
    if ( copy != sg_chat.end() )
    {
        sg_chat.erase( copy );
        return chat;
    }
    // a direct message the room prints is a whisper, never an event (its words could read like one)
    gChatLine direct;
    gFeedEvent event;
    bool const isEvent = !gChatSortDirect( raw, 0, direct ) && gFeedSort( raw, tRealSysTimeFloat(), event );
    if ( isEvent && feed )
        gFeedAppend( sg_feed, event, FEED_KEEP );
    if ( chat )
    {
        gHudChatConsole( raw, isEvent ? &event : NULL );
        return true;
    }
    return isEvent && feed && FeedUp();
}

//! the classic console's chat lines (CHAT_ONLY_WHEN_TYPING): also a direct message the room prints, and a sty+ct room's
//! copy of the player's own /msg. Each console line comes here once: a direct message to the player is the one /r
//! answers (ePlayer.cpp se_ChatReply)
bool DirectLine( tString const & line )
{
    std::string const raw( static_cast< char const * >( line ) );
    gChatLine direct;
    if ( gChatSortDirect( raw, 0, direct ) )
    {
        if ( !direct.local )
            se_NoteDirectMessage( direct.name );
        return true;
    }
    return gChatSortEcho( raw, gHudChatLocalNames(), 0, direct );
}

struct Hook
{
    Hook()
    {
        rConsole::s_quietLine = &ConsoleLine;
        rConsole::s_chatLine = &DirectLine;
    }
};
Hook const sg_hook;

// ---- the sides (web/page/src/components/hudSides.ts) ---------------------------------------------------------------

struct Sides
{
    eTeam * mine; // the local player's team, NULL while spectating

    Sides(): mine( NULL )
    {
        // the player at this keyboard: local and not an AI
        for ( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
        {
            ePlayerNetID * p = se_PlayerNetIDs( i );
            if ( p->Owner() == sn_myNetID && p->IsHuman() && p->CurrentTeam() )
            {
                mine = p->CurrentTeam();
                break;
            }
        }
    }

    static ePlayerNetID * ByName( std::string const & name )
    {
        for ( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
            if ( name == static_cast< char const * >( se_PlayerNetIDs( i )->GetName() ) )
                return se_PlayerNetIDs( i );
        return NULL;
    }

    static eTeam * TeamByName( std::string const & name )
    {
        for ( int i = 0; i < eTeam::teams.Len(); ++i )
            if ( name == static_cast< char const * >( eTeam::teams( i )->Name() ) )
                return eTeam::teams( i );
        return NULL;
    }

    static int TeamColour( eTeam const * team )
    {
        return ( gFeedChannel15( team->R() ) << 16 ) | ( gFeedChannel15( team->G() ) << 8 ) | gFeedChannel15( team->B() );
    }

    //! the colour the rider's cycle is drawn in: in a team their own blended with the team's
    static int Colour( ePlayerNetID const * p )
    {
        return gHudDrawColour( p );
    }

    enum Down { Down_None, Down_Me, Down_Ally, Down_Enemy };

    //! the side that lost a rider in the line: the player at this keyboard, the player's own team, another, or none
    Down DownSide( gFeedEvent const & event ) const
    {
        std::string const & name = event.Victim();
        ePlayerNetID * p = name.empty() ? NULL : ByName( name );
        if ( !p )
            return Down_None;
        if ( p->Owner() == sn_myNetID && p->IsHuman() )
            return Down_Me;
        if ( !mine )
            return Down_None;
        return p->CurrentTeam() == mine ? Down_Ally : Down_Enemy;
    }
};

// ---- the drawing ---------------------------------------------------------------------------------------------------

//! a flex item of a line: runs of text in their colours
struct Item
{
    struct Piece
    {
        std::string text; // Latin-1
        int colour;
        REAL margin;      // before it (the points' margin-left)
        bool medium;      // the page's weight 500, else 600
    };
    std::vector< Piece > pieces;

    void Add( std::string const & gameText, int colour, bool medium, REAL margin = 0 )
    {
        Piece const piece = { tUtf8ToLatin1( gameText ), colour, margin, medium };
        pieces.push_back( piece );
    }

    Text Run( size_t k, REAL size ) const
    {
        Text run( pieces[k].text, size, .02f );
        if ( pieces[k].medium )
            run.narrow = MEDIUM;
        return run;
    }
};

//! what the feed shows now: the lines and their fade steps, and the window. The drawing is made again when it changes
struct Shown
{
    int ids[FEED_MAX], fades[FEED_MAX];
    size_t count;
    int width, height;
    bool fps;
    int names; // se_ShownNamesRevision

    bool operator==( Shown const & o ) const
    {
        if ( count != o.count || width != o.width || height != o.height || fps != o.fps || names != o.names )
            return false;
        for ( size_t i = 0; i < count; ++i )
            if ( ids[i] != o.ids[i] || fades[i] != o.fades[i] )
                return false;
        return true;
    }
};

//! the points as the page writes them after a name or at the line's end: a space and the signed figure
void AddPoints( Item & item, int points, bool ally, REAL hu, bool lead )
{
    // a loss a step quieter: weight 500 (chat.css .chat-points.is-loss)
    int const colour = ally ? LINE_ALLY : points < 0 ? INK_REST : INK;
    // a true minus, as the page writes it
    std::string figure = gFeedPointsText( points );
    if ( points < 0 )
        figure[0] = MINUS;
    item.Add( ( lead ? " " : "" ) + figure, colour, points < 0, 4 * hu );
}

void Draw( Shown const & shown, gFeedEvent const * const * events )
{
    Canvas const canvas = { REAL( shown.width ), REAL( shown.height ) };
    REAL const W = canvas.width, H = canvas.height;
    REAL const hu = Hu( W, H, FEED_HU );
    // the right edge: the page's --u (faces.css :root), clear of the frame rate in the corner with it on
    REAL const u = std::max( REAL( .8 ), std::min( REAL( 1.25 ), .000651f * W ) );
    REAL right = .05f * W - 20 * u;
    if ( shown.fps )
        right = std::max( right, .01f * W + .055f * H );
    REAL const edge = std::floor( W - right + .5f );
    REAL const maxWidth = std::min( 620 * hu, .42f * W );
    REAL const gap = 6 * hu, pad = 3;
    REAL const lineHeight = ( HUD_ASCENT + HUD_DESCENT ) / REAL( HUD_EM ), base = HUD_ASCENT / REAL( HUD_EM );
    Sides const sides;

    TextPass text;
    text.outline = true;
    glDisable( GL_TEXTURE_2D );
    glEnable( GL_BLEND );
    glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );

    // lower than the corner (the deaths were missed up there);
    // clear of the score bug at the top and the rail and the alive count at the foot
    REAL y = std::floor( .12f * H + .5f );
    for ( size_t l = 0; l < shown.count; ++l )
    {
        gFeedEvent const & e = *events[l];
        REAL const alpha = 1 - shown.fades[l] / REAL( FADE_STEPS );
        Sides::Down const down = sides.DownSide( e );
        // a teammate's death in red words; the player's own is a plain line: they know it
        bool const ally = down == Sides::Down_Ally;
        bool named = false;
        for ( size_t i = 0; i < e.parts.size(); ++i )
            named = named || e.parts[i].name;
        int const lineColour = ally ? LINE_ALLY : named ? LINE : INK_REST;
        // 22 and 18 took too much of the view, 19 and 16 were too small
        REAL const size = ( named ? 21 : 17 ) * hu, minHeight = ( named ? 29 : 25 ) * hu;

        // the items, as GameFeed.tsx lays them out: each part, the points
        std::vector< Item > items;
        bool const both = e.hasVictimPoints;
        int first = -1, last = -1;
        for ( size_t i = 0; i < e.parts.size(); ++i )
            if ( e.parts[i].name )
            {
                if ( first < 0 )
                    first = int( i );
                last = int( i );
            }
        for ( size_t i = 0; i < e.parts.size(); ++i )
        {
            gFeedPart const & part = e.parts[i];
            Item item;
            if ( part.name )
            {
                ePlayerNetID const * p = Sides::ByName( part.text );
                eTeam const * team = p ? NULL : Sides::TeamByName( part.text );
                // the name as it shows (eShownNames.h); the colours by the name the room uses
                std::string nick;
                bool const other = se_ShownNick( part.text, nick );
                if ( p )
                    item.Add( other ? nick : part.text, gFeedReadable( Sides::Colour( p ) ), false );
                else if ( team )
                    item.Add( std::string( static_cast< char const * >( tColoredString::RemoveColors( se_ShownTeamName( team ) ) ) ), gFeedReadable( Sides::TeamColour( team ) ), false );
                else if ( other )
                    item.Add( nick, part.runs.empty() || part.runs[0].colour < 0 ? INK : gFeedReadable( part.runs[0].colour ), false );
                else
                    for ( size_t r = 0; r < part.runs.size(); ++r )
                        item.Add( part.runs[r].text, part.runs[r].colour < 0 ? INK : gFeedReadable( part.runs[r].colour ), false );
            }
            else
                // the blanks at an item's ends collapse, as a browser's do
                item.Add( Trimmed( part.text ), lineColour, false );
            if ( both && int( i ) == first && e.hasPoints )
                AddPoints( item, e.points, ally, hu, true );
            if ( both && int( i ) == last && last != first )
                AddPoints( item, e.victimPoints, ally, hu, true );
            items.push_back( item );
        }
        if ( !both && e.hasPoints )
        {
            Item points;
            AddPoints( points, e.points, ally, hu, false );
            items.push_back( points );
        }

        // the widths
        std::vector< REAL > widths( items.size(), 0 );
        REAL content = 0;
        for ( size_t i = 0; i < items.size(); ++i )
        {
            for ( size_t k = 0; k < items[i].pieces.size(); ++k )
                widths[i] += items[i].pieces[k].margin + items[i].Run( k, size ).Width();
            content += widths[i] + ( i ? gap : 0 );
        }
        REAL const width = std::floor( std::min( content + 2 * pad, maxWidth ) + .5f );
        REAL const height = std::floor( std::max( minHeight, size * lineHeight ) + .5f );
        REAL const left = edge - width;

        // no bar behind the words: they carry a dark outline

        REAL const baseline = y + ( height - size * lineHeight ) * .5f + size * base;
        REAL const clip = left + width;
        REAL x = left + pad;
        for ( size_t i = 0; i < items.size() && x < clip; ++i )
        {
            REAL px = x;
            for ( size_t k = 0; k < items[i].pieces.size(); ++k )
            {
                Item::Piece const & piece = items[i].pieces[k];
                Text const run = items[i].Run( k, size );
                px += piece.margin;
                text.Add( run, px, baseline, Hex( piece.colour, alpha ), clip );
                px += run.Width();
            }
            x += widths[i] + gap;
        }

        y += height + 2 * hu;
    }

    text.Draw( canvas, hu );
    glColor4f( 1, 1, 1, 1 );
}

Shown sg_shown;
}

int gHudDrawColour( ePlayerNetID const * p )
{
    REAL c[3];
    p->Color( c[0], c[1], c[2] );
    int rgb = 0;
    // a colour over 15 may pass 1
    for ( int i = 0; i < 3; ++i )
        rgb = rgb * 256 + int( std::max( REAL( 0 ), std::min( REAL( 1 ), c[i] ) ) * 255 + .5f );
    return rgb;
}

bool gHudFeedOn()
{
    return sg_killFeed;
}

bool gHudFeedActive()
{
    return FeedActive();
}

bool gHudFeedUp()
{
    return FeedActive() && FeedUp();
}

void gHudFeedChat( tString const & line )
{
    if ( !FeedActive() && !gHudChatActive() )
        return;
    sg_chat.push_back( Trimmed( gFeedStripCodes( std::string( static_cast< char const * >( line ) ) ) ) );
    if ( sg_chat.size() > 8 )
        sg_chat.pop_front();
}

void gHudFeedClear()
{
    // the lines are drawn while the timer is synced, and the backdrop's is too: left over, they showed behind the
    // menu after a game, blurred by the backdrop's depth of field, for their 8 seconds
    sg_feed.clear();
    sg_chat.clear();
    sg_drawnAt = -100;
}

void gHudFeedDraw( int width, int height )
{
    if ( width <= 0 || height <= 0 || !sr_glOut || !FeedActive() )
        return;
    if ( !( se_mainGameTimer && se_mainGameTimer->IsSynced() ) )
        return;
    double const now = tRealSysTimeFloat();
    sg_drawnAt = now;

    // the lines shown: the newest first, at most FEED_MAX of those that came in the last FEED_SECONDS
    Shown shown;
    gFeedEvent const * events[FEED_MAX];
    shown.count = 0;
    shown.width = width;
    shown.height = height;
    // the MODERN HUD's frame rate in the corner; the classic HUD's stands above the feed
    shown.fps = sr_FPSOut && gHudModernActive();
    shown.names = se_ShownNamesRevision();
    for ( size_t i = sg_feed.size(); i > 0 && shown.count < FEED_MAX; --i )
    {
        gFeedEvent const & e = sg_feed[i - 1];
        double const age = now - e.at;
        if ( age >= FEED_SECONDS || age < 0 )
            continue;
        double const fade = std::max( 0.0, age - ( FEED_SECONDS - FADE_SECONDS ) ) / FADE_SECONDS;
        events[shown.count] = &e;
        shown.ids[shown.count] = e.id;
        shown.fades[shown.count] = std::min( FADE_STEPS - 1, int( fade * FADE_STEPS ) );
        ++shown.count;
    }
    if ( !shown.count )
        return;
    static rDisplayList list;
    if ( !( shown == sg_shown ) )
    {
        sg_shown = shown;
        list.Clear();
    }
    if ( !list.Call() )
    {
        rDisplayListFiller filler( list );
        Draw( shown, events );
    }
}

#else

bool gHudFeedOn() { return false; }
bool gHudFeedActive() { return false; }
bool gHudFeedUp() { return false; }
void gHudFeedChat( tString const & ) {}
void gHudFeedClear() {}
void gHudFeedDraw( int, int ) {}

#endif
