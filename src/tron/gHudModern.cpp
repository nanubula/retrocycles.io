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

/* The MODERN HUD drawn by the game: see gHudModern.h. Every measure is the page's (styles/hud.css, the desktop
   window's rules), in its unit `hu`: one pixel in a 1280x720 view, growing with the view to 1.6. The text is Akshar
   SemiBold from one texture of all its characters (textures/hud_font.png, textures/tools/gen_hud_font.py), drawn
   with gHudDraw.h, as the game feed is (gHudFeed.cpp). The values are read every 50 ms, as the page reads them, and
   the drawing between two readings is one display list. */

#include "gHudModern.h"
// config.h: DEDICATED
#include "defs.h"

#ifndef DEDICATED

#include "gHudDraw.h"
#include "rRender.h"
#include "rDisplayList.h"
#include "rGL.h"
#include "rSDL.h"
#include "rScreen.h"
#include "tConfiguration.h"
#include "tLocale.h"
#include "tSysTime.h"
#include "ePlayer.h"
#include "eTeam.h"
#include "eCamera.h"
#include "eTimer.h"
#include "gCycle.h"
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
#include "gBrowser.h"
#endif

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
using namespace gHudDraw;

bool sg_rubberGlow = true;
tConfItem< bool > sg_rubberGlowConf( "HUD_RUBBER_GLOW", sg_rubberGlow );
bool sg_aliveCount = false;
tConfItem< bool > sg_aliveCountConf( "HUD_ALIVE_COUNT", sg_aliveCount );

// the page's colours (styles/faces.css)
Colour const INK = Rgb( 0xf2, 0xf4, 0xf7 ), INK_REST = Rgb( 0xb3, 0xbf, 0xcf );
Colour const OK = Rgb( 0x3e, 0xe0, 0x7a ), WARN = Rgb( 0xff, 0xb5, 0x47 ), DANGER = Rgb( 0xff, 0x5a, 0x5f );
Colour const TRACK = Rgb( 142, 156, 176, .22f ), TRACK_EDGE = Rgb( 4, 6, 9, .6f ), TICK = Rgb( 4, 6, 9, .55f );
Colour const HAIRLINE = Rgb( 142, 156, 176, .3f );
// the alive count's sides: the player's team in blue, the enemies in red, whatever the teams' colours
Colour const SIDE_TEAM = Rgb( 0x4d, 0x9d, 0xff ), SIDE_ENEMIES = Rgb( 0xff, 0x5a, 0x5f );

// ---- a blend of two colours as the browser's color-mix(in oklab) makes it ------------------------------------------

REAL Linear( REAL v )
{
    return v <= .04045f ? v / 12.92f : std::pow( ( v + .055f ) / 1.055f, 2.4f );
}
REAL Gamma( REAL v )
{
    v = std::max( REAL( 0 ), std::min( REAL( 1 ), v ) );
    return v <= .0031308f ? v * 12.92f : 1.055f * std::pow( v, 1 / 2.4f ) - .055f;
}
void ToOklab( Colour const & c, REAL lab[3] )
{
    REAL const r = Linear( c.r ), g = Linear( c.g ), b = Linear( c.b );
    REAL const l = std::cbrt( .4122214708f * r + .5363325363f * g + .0514459929f * b );
    REAL const m = std::cbrt( .2119034982f * r + .6806995451f * g + .1073969566f * b );
    REAL const s = std::cbrt( .0883024619f * r + .2817188376f * g + .6299787005f * b );
    lab[0] = .2104542553f * l + .7936177850f * m - .0040720468f * s;
    lab[1] = 1.9779984951f * l - 2.4285922050f * m + .4505937099f * s;
    lab[2] = .0259040371f * l + .7827717662f * m - .8086757660f * s;
}
//! `share` of a, the rest of b
Colour Mix( Colour const & a, Colour const & b, REAL share )
{
    REAL la[3], lb[3], lab[3];
    ToOklab( a, la );
    ToOklab( b, lb );
    for ( int i = 0; i < 3; ++i )
        lab[i] = la[i] * share + lb[i] * ( 1 - share );
    REAL const l = std::pow( lab[0] + .3963377774f * lab[1] + .2158037573f * lab[2], 3 );
    REAL const m = std::pow( lab[0] - .1055613458f * lab[1] - .0638541728f * lab[2], 3 );
    REAL const s = std::pow( lab[0] - .0894841775f * lab[1] - 1.2914855480f * lab[2], 3 );
    Colour const c = { Gamma( 4.0767416621f * l - 3.3077115913f * m + .2309699292f * s ),
                       Gamma( -1.2684380046f * l + 2.6097574011f * m - .3413193965f * s ),
                       Gamma( -.0041960863f * l - .7034186147f * m + 1.7076147010f * s ), 1 };
    return c;
}

std::string Word( char const * key )
{
    tString line;
    line << tOutput( key );
    std::string word( line );
    while ( !word.empty() && ( word[ word.size() - 1 ] == '\n' || word[ word.size() - 1 ] == ' ' ) )
        word.erase( word.size() - 1 );
    for ( size_t i = 0; i < word.size(); ++i )
        word[i] = static_cast< char >( std::toupper( static_cast< unsigned char >( word[i] ) ) );
    return word;
}

//! a count of units as the rail says it: whole, else one decimal
std::string Units( REAL v )
{
    char text[32];
    if ( std::fabs( v - std::floor( v + .5f ) ) < .05f )
        snprintf( text, sizeof( text ), "%d", int( std::floor( v + .5f ) ) );
    else
        snprintf( text, sizeof( text ), "%.1f", v );
    return text;
}
std::string Whole( REAL v )
{
    char text[32];
    snprintf( text, sizeof( text ), "%d", int( std::floor( v + .5f ) ) );
    return text;
}

REAL Clamp01( REAL v )
{
    return v != v ? 0 : std::max( REAL( 0 ), std::min( REAL( 1 ), v ) );
}

// ---- what the HUD shows --------------------------------------------------------------------------------------------

struct Values
{
    bool cycle;             // the watched cycle is alive
    REAL speed, rubber, rubberMax, brake;
    bool braking;
    bool alive;             // the alive count shows
    int team, enemies;
    bool glow;              // the setting
    int width, height;

    bool operator!=( Values const & o ) const
    {
        return cycle != o.cycle || speed != o.speed || rubber != o.rubber || rubberMax != o.rubberMax || brake != o.brake
            || braking != o.braking || alive != o.alive || team != o.team || enemies != o.enemies
            || glow != o.glow || width != o.width || height != o.height;
    }
};

Values Read( ePlayer * player, int width, int height )
{
    Values v;
    v.cycle = false;
    v.speed = v.rubber = v.rubberMax = v.brake = 0;
    v.braking = false;
    v.alive = false;
    v.team = v.enemies = 0;
    v.glow = sg_rubberGlow;
    v.width = width;
    v.height = height;

    // the cycle the camera follows: the player's own, or the one watched after a death
    gCycle * cycle = player->cam ? dynamic_cast< gCycle * >( player->cam->Center() ) : NULL;
    ePlayerNetID * me = player->netPlayer;
    if ( !cycle && me )
        cycle = dynamic_cast< gCycle * >( me->Object() );
    if ( cycle && cycle->Alive() )
    {
        v.cycle = true;
        // the figures change at most as the page's do: whole m/s, half percents of the rubber and of the brake
        v.speed = std::floor( cycle->Speed() + .5f );
        v.rubberMax = sg_rubberCycle > 0 ? sg_rubberCycle : 0;
        v.rubber = cycle->GetRubber();
        if ( v.rubberMax > 0 )
            v.rubber = std::floor( v.rubber / v.rubberMax * 200 + .5f ) / 200 * v.rubberMax;
        v.brake = std::floor( Clamp01( cycle->GetBrakingReservoir() ) * 200 + .5f ) / 200;
        v.braking = cycle->GetBraking() != 0;
    }

    // the riders still alive on the player's team (the player too) and on the others; none while the player has no team
    eTeam * mine = me ? me->CurrentTeam() : NULL;
    if ( sg_aliveCount && mine )
    {
        v.alive = true;
        for ( int i = se_PlayerNetIDs.Len() - 1; i >= 0; --i )
        {
            ePlayerNetID * p = se_PlayerNetIDs( i );
            if ( !p->Object() || !p->Object()->Alive() || !p->CurrentTeam() )
                continue;
            if ( p->CurrentTeam() == mine )
                ++v.team;
            else
                ++v.enemies;
        }
    }
    return v;
}

//! the rail's cells for the server's CYCLE_RUBBER: one a unit up to ten, then cells of 5, 10, 25... units with a tick
//! inside every unit (every fifth of the cell above 10-unit cells); a fractional last unit is a narrower cell
struct Cell
{
    REAL start, size;
};
REAL RubberCells( REAL max, std::vector< Cell > & cells )
{
    cells.clear();
    if ( !( max > 0 ) )
    {
        for ( int i = 0; i < 10; ++i )
        {
            Cell const c = { i / 10.f, .1f };
            cells.push_back( c );
        }
        return 0;
    }
    REAL const steps[] = { 1, 5, 10, 25, 50, 100, 250, 500, 1000 };
    REAL step = std::ceil( max / 10 );
    for ( size_t i = 0; i < sizeof( steps ) / sizeof( steps[0] ); ++i )
        if ( std::ceil( max / steps[i] - 1e-6f ) <= 10 )
        {
            step = steps[i];
            break;
        }
    for ( REAL start = 0; start < max - 1e-6f; start += step )
    {
        Cell const c = { start, std::min( step, max - start ) };
        cells.push_back( c );
    }
    return step == 1 ? 0 : step <= 10 ? 1 : step / 5;
}

//! a track: its ground with a dark edge round it
void Track( Canvas const & canvas, REAL x, REAL y, REAL w, REAL h )
{
    canvas.Rect( x - 1, y - 1, w + 2, h + 2, TRACK_EDGE );
    canvas.Rect( x, y, w, h, TRACK );
}

void Draw( Values const & v )
{
    Canvas canvas = { REAL( v.width ), REAL( v.height ) };
    REAL const hu = Hu( v.width, v.height );
    TextPass text;
    // a line of figures is as high as its font size, and its baseline is this share of it down (Akshar's metrics
    // centred in the line); a label's line is the font's own height
    REAL const figureBase = ( 1 - ( HUD_ASCENT + HUD_DESCENT ) / REAL( HUD_EM ) ) * .5f + HUD_ASCENT / REAL( HUD_EM );
    REAL const labelLine = ( HUD_ASCENT + HUD_DESCENT ) / REAL( HUD_EM ), labelBase = HUD_ASCENT / REAL( HUD_EM );

    glDisable( GL_TEXTURE_2D );
    glEnable( GL_BLEND );
    glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    BeginQuads();

    if ( v.cycle )
    {
        REAL const used = v.rubberMax > 0 ? Clamp01( v.rubber / v.rubberMax ) : 0;
        REAL const left = 1 - used;
        bool const danger = used >= .8f;
        REAL const leftUnits = left * v.rubberMax;

        // the screen's edges: nothing under half the rubber used, then warming to the full glow at the end
        REAL const heat = std::max( REAL( 0 ), ( used - .5f ) / .5f );
        if ( v.glow && heat > 0 )
        {
            Colour edge = danger ? Rgb( 255, 90, 95 ) : Rgb( 255, 181, 71 );
            edge.a = .15f + .4f * heat;
            Colour none = edge;
            none.a = 0;
            REAL const d = std::floor( 40 + 60 * heat + .5f ) + std::floor( 4 + 20 * heat + .5f );
            REAL const w = canvas.width, h = canvas.height;
            canvas.Fade( 0, 0, w, 0, w - d, d, d, d, edge, none );
            canvas.Fade( 0, h, w, h, w - d, h - d, d, h - d, edge, none );
            canvas.Fade( 0, 0, 0, h, d, h - d, d, d, edge, none );
            canvas.Fade( w, 0, w, h, w - d, h - d, w - d, d, edge, none );
        }

        // the rail: [label] [track] [figure] | [speed], the rubber's line over the brake's
        bool const brakeLow = !v.braking && v.brake < .15f;
        Text const rubberKey( Word( "$hud_modern_rubber" ), 12 * hu, .16f );
        Text const brakeKey( Word( v.braking ? "$hud_modern_braking" : brakeLow ? "$hud_modern_empty" : "$hud_modern_brake" ), 12 * hu, .16f );
        Text const rubberFigure( v.rubberMax > 0 ? Units( leftUnits ) : Whole( left * 100 ), 24 * hu, 0, true );
        Text const rubberSmall( v.rubberMax > 0 ? "/ " + Units( v.rubberMax ) : std::string( "%" ), 13 * hu, 0, true );
        Text const brakeFigure( Whole( v.brake * 100 ), 20 * hu, 0, true ), brakeSmall( "%", 13 * hu );
        Text const speedFigure( Whole( v.speed ), 30 * hu, 0, true ), speedUnit( Word( "$hud_modern_speed_unit" ), 11 * hu, .08f );

        REAL const railW = 420 * hu, gap = 12 * hu, rowGap = 10 * hu;
        REAL const row1 = 24 * hu, row2 = 20 * hu;
        REAL const railH = row1 + rowGap + row2;
        REAL const railY = canvas.height - 26 * hu - railH;
        // the label column holds the longest of the words that can stand in it, so the tracks do not move when the
        // brake's word changes
        REAL keyW = std::max( 64 * hu, rubberKey.Width() );
        {
            char const * const words[] = { "$hud_modern_brake", "$hud_modern_braking", "$hud_modern_empty" };
            for ( int i = 0; i < 3; ++i )
                keyW = std::max( keyW, Text( Word( words[i] ), 12 * hu, .16f ).Width() );
        }
        // the figure column: the widest figure it can hold
        REAL const figureW = std::max( Text( v.rubberMax > 0 ? Units( v.rubberMax ) : std::string( "100" ), 24 * hu, 0, true ).Width() + 2 + rubberSmall.Width(),
                                       std::max( 48 * hu, Text( "100", 20 * hu, 0, true ).Width() + 2 + brakeSmall.Width() ) );
        REAL const speedW = std::max( 64 * hu, std::max( speedFigure.Width(), speedUnit.Width() ) ) + 14 * hu;
        // the two tracks stand in the view's middle: the labels left of them and the figures right of
        // them take what they need, so the rail as a whole is a little right of the middle
        REAL const trackW = railW - keyW - figureW - speedW - 3 * gap;
        REAL const trackX = std::floor( ( canvas.width - trackW ) * .5f + .5f );
        REAL const railX = trackX - gap - keyW;
        REAL const figureRight = trackX + trackW + gap + figureW;
        REAL const speedX = figureRight + gap;

        // the rubber's line
        REAL const mid1 = railY + row1 * .5f;
        text.Add( rubberKey, railX, mid1 - 12 * hu * labelLine * .5f + 12 * hu * labelBase, danger ? DANGER : INK_REST );
        {
            std::vector< Cell > cells;
            REAL const minor = RubberCells( v.rubberMax, cells );
            REAL const cellH = 16 * hu, cellGap = 3 * hu, cellY = mid1 - cellH * .5f;
            REAL total = 0;
            for ( size_t i = 0; i < cells.size(); ++i )
                total += cells[i].size;
            REAL const room = trackW - cellGap * ( cells.size() - 1 );
            Colour const fill = left >= .5f ? Mix( OK, WARN, std::floor( ( left - .5f ) / .5f * 100 + .5f ) / 100 )
                                            : Mix( WARN, DANGER, std::floor( left / .5f * 100 + .5f ) / 100 );
            REAL x = trackX;
            for ( size_t i = 0; i < cells.size(); ++i )
            {
                REAL const w = room * cells[i].size / total;
                Track( canvas, x, cellY, w, cellH );
                REAL const share = Clamp01( v.rubberMax > 0 ? ( leftUnits - cells[i].start ) / cells[i].size : left * 10 - i );
                canvas.Rect( x, cellY, w * share, cellH, fill );
                int const ticks = minor > 0 ? int( std::ceil( cells[i].size / minor - 1e-6f ) ) - 1 : 0;
                for ( int t = 0; t < ticks; ++t )
                    canvas.Rect( x + w * ( t + 1 ) * minor / cells[i].size - .5f, cellY, 1, cellH, TICK );
                x += w + cellGap;
            }
        }
        {
            REAL const base = railY + ( row1 - 24 * hu ) * .5f + 24 * hu * figureBase;
            REAL const x = figureRight - rubberSmall.Width();
            text.Add( rubberSmall, x, base, INK_REST );
            text.Add( rubberFigure, x - 2 - rubberFigure.Width(), base, danger ? DANGER : INK );
        }

        // the brake's line
        REAL const top2 = railY + row1 + rowGap, mid2 = top2 + row2 * .5f;
        Colour const brakeColour = v.braking ? INK : brakeLow ? WARN : INK_REST;
        text.Add( brakeKey, railX, mid2 - 12 * hu * labelLine * .5f + 12 * hu * labelBase, brakeColour );
        Track( canvas, trackX, mid2 - 5 * hu, trackW, 10 * hu );
        canvas.Rect( trackX, mid2 - 5 * hu, trackW * v.brake, 10 * hu, brakeColour );
        {
            REAL const base = top2 + 20 * hu * figureBase;
            REAL const x = figureRight - brakeSmall.Width();
            text.Add( brakeSmall, x, base, INK_REST );
            text.Add( brakeFigure, x - 2 - brakeFigure.Width(), base, brakeLow ? WARN : INK );
        }

        // the speed: its figure over its unit, right of a hairline
        canvas.Rect( speedX, railY, 1, railH, HAIRLINE );
        {
            REAL const unitLine = 11 * hu * labelLine, block = 30 * hu + 4 * hu + unitLine;
            REAL const top = railY + ( railH - block ) * .5f, right = speedX + speedW;
            text.Add( speedFigure, right - speedFigure.Width(), top + 30 * hu * figureBase, INK );
            text.Add( speedUnit, right - speedUnit.Width(), top + 30 * hu + 4 * hu + 11 * hu * labelBase, INK_REST );
        }
    }

    // the alive count, at the bottom right: the figure of each side over its word
    if ( v.alive )
    {
        Text const teamKey( Word( "$hud_modern_team" ), 12 * hu, .16f ), enemyKey( Word( "$hud_modern_enemies" ), 12 * hu, .16f );
        Text const teamFigure( Whole( v.team ), 40 * hu, 0, true ), enemyFigure( Whole( v.enemies ), 40 * hu, 0, true );
        REAL const sideGap = 22 * hu, keyLine = 12 * hu * labelLine;
        REAL const enemyW = std::max( 60 * hu, std::max( enemyKey.Width(), enemyFigure.Width() ) );
        REAL const teamW = std::max( 60 * hu, std::max( teamKey.Width(), teamFigure.Width() ) );
        REAL const bottom = canvas.height - 22 * hu, top = bottom - keyLine - 5 * hu - 40 * hu;
        REAL const enemyX = canvas.width - 22 * hu - enemyW, teamX = enemyX - sideGap - teamW;
        text.Add( teamFigure, teamX + ( teamW - teamFigure.Width() ) * .5f, top + 40 * hu * figureBase, SIDE_TEAM );
        text.Add( teamKey, teamX + ( teamW - teamKey.Width() ) * .5f, bottom - keyLine + 12 * hu * labelBase, INK_REST );
        text.Add( enemyFigure, enemyX + ( enemyW - enemyFigure.Width() ) * .5f, top + 40 * hu * figureBase, SIDE_ENEMIES );
        text.Add( enemyKey, enemyX + ( enemyW - enemyKey.Width() ) * .5f, bottom - keyLine + 12 * hu * labelBase, INK_REST );
    }

    RenderEnd();
    text.Draw( canvas, hu );
    glColor4f( 1, 1, 1, 1 );
}

// one per local player's view
struct View
{
    Values values;
    double readAt;
    rDisplayList list;

    View(): values(), readAt( -1 ) {}
};
}

bool gHudModernActive()
{
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
    return gInterfaceHudModern();
#else
    return false;
#endif
}

void gHudModernDraw( ePlayer * player, int width, int height )
{
    if ( !player || width <= 0 || height <= 0 || !sr_glOut )
        return;
    if ( !( se_mainGameTimer && se_mainGameTimer->IsSynced() ) )
        return;
    static View views[ MAX_PLAYERS ];
    View & view = views[ player->ID() ];
    double const now = tRealSysTimeFloat();
    if ( view.readAt < 0 || now - view.readAt >= .05 || now < view.readAt )
    {
        view.readAt = now;
        Values const values = Read( player, width, height );
        if ( values != view.values )
        {
            view.values = values;
            view.list.Clear();
        }
    }
    if ( !view.values.cycle && !view.values.alive )
        return;
    if ( !view.list.Call() )
    {
        rDisplayListFiller filler( view.list );
        Draw( view.values );
    }
}

#else

bool gHudModernActive() { return false; }
void gHudModernDraw( ePlayer *, int, int ) {}

#endif
