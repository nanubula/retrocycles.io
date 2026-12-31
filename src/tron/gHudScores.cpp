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

/* The score table drawn by the game: see gHudScores.h. The players are read four times a second while the table
   shows; the order and the layout are gHudScoresSort.cpp's, and the drawing is one display list, made again only when
   what the table shows or the window changes. */

#include "gHudScores.h"
// config.h: DEDICATED
#include "defs.h"

#if !defined( DEDICATED ) && defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )

#include "gHudScoresSort.h"
#include "gHudDraw.h"
#include "gHudFeed.h"
#include "gReplay.h"
#include "gBrowser.h"
#include "ePlayer.h"
#include "eShownNames.h"
#include "eTeam.h"
#include "eTimer.h"
#include "eNetGameObject.h"
#include "nNetwork.h"
#include "rDisplayList.h"
#include "rRender.h"
#include "rGL.h"
#include "rScreen.h"
#include "tLocale.h"
#include "tSysTime.h"

namespace
{
using namespace gHudDraw;

// how often the players are read while the table shows
double const SAMPLE_SECONDS = .25;
// Akshar's x height in ems: the sorted head's square stands on its middle
REAL const X_HEIGHT = .5f;

//! a word of the language files, without the line's end
std::string Word( char const * key )
{
    tString line;
    line << tOutput( key );
    std::string word( line );
    while ( !word.empty() && ( word[ word.size() - 1 ] == '\n' || word[ word.size() - 1 ] == ' ' ) )
        word.erase( word.size() - 1 );
    return word;
}

gScoreWords Words()
{
    gScoreWords words;
    words.match = Word( "$hud_modern_scores_match" );
    words.player = Word( "$hud_modern_scores_player" );
    words.score = Word( "$hud_modern_scores_score" );
    words.deaths = Word( "$hud_modern_scores_deaths" );
    words.ping = Word( "$hud_modern_scores_ping" );
    words.you = Word( "$hud_modern_scores_you" );
    words.bot = Word( "$hud_modern_scores_bot" );
    words.onePlayer = Word( "$hud_modern_scores_one_player" );
    words.players = Word( "$hud_modern_scores_players" );
    return words;
}

//! what the table shows now, as PlayerJson reads it for the page
void Read( gScoreTable & table )
{
    table.room = gScoreLatin1( gScoreStripColours( gDesktopRoomName() ) );
    table.players.clear();
    for ( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
    {
        ePlayerNetID * p = se_PlayerNetIDs(i);
        gScoreEntry entry;
        entry.id = p->ID();
        entry.name = std::string( static_cast< char const * >( se_ShownName( p ) ) );
        entry.r = p->r;
        entry.g = p->g;
        entry.b = p->b;
        entry.drawRgb = gHudDrawColour( p );
        entry.score = p->Score();
        eTeam const * team = p->CurrentTeam();
        entry.hasTeam = team != NULL;
        if ( team )
        {
            entry.teamId = team->ID();
            entry.teamName = gScoreStripColours( std::string( static_cast< char const * >( se_ShownTeamName( team ) ) ) );
            entry.teamR = team->R();
            entry.teamG = team->G();
            entry.teamB = team->B();
            entry.teamScore = team->Score();
            entry.teamMax = gScoreTeamMax( team->MaxPlayers(), team->NumPlayers(), gReplay::On() );
        }
        entry.deaths = gBrowserApiDeaths( p );
        entry.ping = static_cast< int >( p->ping * 1000 );
        entry.local = p->Owner() == sn_myNetID && p->IsHuman();
        entry.bot = !p->IsHuman();
        eNetGameObject * object = p->Object();
        entry.alive = object && object->Alive();
        // not in the game: spectating, or on no team now and none for the next round (a pickup room's players wait so
        // until they are picked); the page's watching() (hudSides.ts)
        entry.spectating = p->IsSpectating() || ( !team && !p->NextTeam() );
        table.players.push_back( entry );
    }
}

float Measure( gScoreText const & t )
{
    Text run( t.text, t.size, t.spacing, t.tabular );
    run.face = t.bold ? LABEL : LABEL_REGULAR;
    return float( run.Width() );
}

void Draw( gScoreLayout const & layout, int width, int height )
{
    Canvas const canvas = { REAL( width ), REAL( height ) };
    glDisable( GL_TEXTURE_2D );
    glEnable( GL_BLEND );
    glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    BeginQuads();
    for ( size_t i = 0; i < layout.rects.size(); ++i )
    {
        gScoreRect const & r = layout.rects[i];
        canvas.Rect( r.x, r.y, r.w, r.h, Hex( r.rgb, r.alpha ) );
    }
    RenderEnd();

    // the page's table has no text shadow
    TextPass text;
    text.shadow = false;
    for ( size_t i = 0; i < layout.texts.size(); ++i )
    {
        gScoreText const & t = layout.texts[i];
        Text run( t.text, t.size, t.spacing, t.tabular );
        run.face = t.bold ? LABEL : LABEL_REGULAR;
        text.Add( run, t.x, t.baseline, Hex( t.rgb, t.alpha ), t.clip );
    }
    text.Draw( canvas, gScoreUnit( REAL( width ) ) );
    glColor4f( 1, 1, 1, 1 );
}

struct Shown
{
    gScoreTable table;
    int width, height;
    double readAt;
    gScoreLayout layout;

    Shown(): width( 0 ), height( 0 ), readAt( -1 ) {}
};

Shown sg_shown;

//! the classic table steps aside while this one is chosen (ePlayer.cpp DisplayScores)
struct Hook
{
    Hook() { se_scoresDrawnHook = &gHudScoresActive; }
};
Hook sg_hook;
}

bool gHudScoresActive()
{
    return gInterfaceScoresModern();
}

bool gHudScoresShown()
{
    return gHudScoresActive() && se_ScoresShown() && se_mainGameTimer;
}

void gHudScoresDraw( int width, int height )
{
    if ( width <= 0 || height <= 0 || !sr_glOut || !gHudScoresShown() )
        return;
    // a page sheet over the game hides it, as the page's table steps aside for it
    if ( gDesktopPageHasInput() )
        return;

    static rDisplayList list;
    double const now = tRealSysTimeFloat();
    bool changed = width != sg_shown.width || height != sg_shown.height;
    if ( changed || now >= sg_shown.readAt + SAMPLE_SECONDS || now < sg_shown.readAt )
    {
        gScoreTable table;
        Read( table );
        sg_shown.readAt = now;
        if ( !( table == sg_shown.table ) )
        {
            sg_shown.table.players.swap( table.players );
            sg_shown.table.room.swap( table.room );
            changed = true;
        }
    }
    if ( changed )
    {
        sg_shown.width = width;
        sg_shown.height = height;
        // the words are read when the table is laid out: the language may have changed since
        gScoreFontMetrics const font = { Ascent( LABEL_REGULAR ), Descent( LABEL_REGULAR ), X_HEIGHT };
        sg_shown.layout = gScoreLay( sg_shown.table, Words(), REAL( width ), REAL( height ), font, &Measure );
        list.Clear();
    }
    if ( !list.Call() )
    {
        rDisplayListFiller filler( list );
        Draw( sg_shown.layout, width, height );
    }
}

#else

bool gHudScoresActive() { return false; }
bool gHudScoresShown() { return false; }
void gHudScoresDraw( int, int ) {}

#endif
