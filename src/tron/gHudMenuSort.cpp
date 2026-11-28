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

/* The Esc menu's lanes and layout: see gHudMenuSort.h. The lanes are GameMenu.tsx's home view; every measure is
   styles/first-minute.css' (.gm, .gm-panel, .gm-actions, .gm-players, .gm-head, .lane, .lane.prow, .gm-notice and its
   two media queries for small windows) and profile.css' .sheet-x, in the page's unit `u`, with the browser's rules where
   they matter: a face's ascent and descent rounded to whole pixels, text at line-height 1 centred on its lane. */

#include "gHudMenuSort.h"
#include "gHudScoresSort.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

bool gMenuPlayer::operator==( gMenuPlayer const & o ) const
{
    return id == o.id && name == o.name && r == o.r && g == o.g && b == o.b && score == o.score && local == o.local && bot == o.bot;
}

bool gMenuState::operator==( gMenuState const & o ) const
{
    return local == o.local && room == o.room && teams == o.teams && eventPage == o.eventPage && invite == o.invite && friends == o.friends &&
           players == o.players && notice == o.notice && link == o.link;
}

bool gMenuWords::operator==( gMenuWords const & o ) const
{
    return resume == o.resume && teams == o.teams && eventPage == o.eventPage && invite == o.invite && friends == o.friends && settings == o.settings &&
           leave == o.leave && players == o.players && training == o.training && you == o.you && bot == o.bot && esc == o.esc;
}

std::vector< size_t > gMenuPlayerOrder( std::vector< gMenuPlayer > const & players )
{
    std::vector< size_t > order;
    for ( size_t i = 0; i < players.size(); ++i )
        order.push_back( i );
    struct ByName
    {
        std::vector< gMenuPlayer > const & players;
        bool operator()( size_t a, size_t b ) const
        {
            if ( players[a].bot != players[b].bot )
                return !players[a].bot;
            return gScoreNameBefore( players[a].name, players[b].name );
        }
    };
    ByName const byName = { players };
    std::stable_sort( order.begin(), order.end(), byName );
    return order;
}

std::vector< gMenuLane > gMenuLanes( gMenuState const & state )
{
    std::vector< gMenuLane > lanes;
    gMenuLane lane = { gMenuAct_Resume, 0 };
    lanes.push_back( lane );
    if ( state.teams )
    {
        lane.act = gMenuAct_Teams;
        lanes.push_back( lane );
    }
    if ( state.eventPage )
    {
        lane.act = gMenuAct_EventPage;
        lanes.push_back( lane );
    }
    if ( state.invite )
    {
        lane.act = gMenuAct_Invite;
        lanes.push_back( lane );
    }
    if ( state.friends )
    {
        lane.act = gMenuAct_Friends;
        lanes.push_back( lane );
    }
    lane.act = gMenuAct_Settings;
    lanes.push_back( lane );
    lane.act = gMenuAct_Leave;
    lanes.push_back( lane );
    std::vector< size_t > const order = gMenuPlayerOrder( state.players );
    for ( size_t i = 0; i < order.size(); ++i )
    {
        gMenuLane const player = { gMenuAct_Player, state.players[ order[i] ].id };
        lanes.push_back( player );
    }
    return lanes;
}

int gMenuMove( int selected, int count, bool up )
{
    if ( count <= 0 )
        return 0;
    if ( selected < 0 || selected >= count )
        return up ? count - 1 : 0;
    return ( selected + ( up ? -1 : 1 ) + count ) % count;
}

namespace
{
// faces.css: --ink, --ink-rest, --ink-quiet; --hairline and --cell-line are this colour at .3 and .38
int const INK = 0xf2f4f7, INK_REST = 0xb3bfcf, INK_QUIET = 0x8995a6, LINE = 0x8e9cb0;
// .gm-panel's ground, .lane:focus's, .sheet-x's
int const GROUND = 0x080b10, FOCUS = 0x040609;

std::string Number( int n )
{
    char text[16];
    snprintf( text, sizeof( text ), "%d", n );
    return text;
}

//! the game's 0..15 colour as the swatch's
int Swatch( int r, int g, int b )
{
    int c[3] = { r, g, b };
    int rgb = 0;
    for ( int i = 0; i < 3; ++i )
        rgb = rgb * 256 + int( std::floor( std::max( 0, std::min( 15, c[i] ) ) * 255 / 15.f + .5f ) );
    return rgb;
}

//! the measures that change with the window (first-minute.css' two media queries), in pixels
struct Sizes
{
    bool column;                  // max-width 760px: the panels in a column, the way out above them at the right
    float left, top, width;       // .gm's place; `width` the panels' in a column
    float bottom;                 // how low the menu may reach
    float laneH, laneSize;        // .lane
    float rowH, rowSize;          // .lane.prow
    float actionsTop, actionsBottom, actionsW;
    float playersTop, playersW, playersMax;
};

Sizes SizesFor( float u, float W, float H )
{
    Sizes s;
    s.column = W <= 760;
    bool const low = H <= 540;
    s.left = s.column ? .04f * W : 40 * u;
    s.top = low ? .04f * H : s.column ? .14f * H : .265f * H;
    s.width = W - 2 * s.left;
    s.bottom = s.column && low ? .96f * H : H;
    s.laneH = 86 * u;
    s.laneSize = 40 * u;
    s.rowH = 62 * u;
    s.rowSize = 26 * u;
    s.actionsTop = 26 * u;
    s.actionsBottom = 12 * u;
    s.playersTop = 26 * u;
    s.playersMax = .68f * H;
    if ( s.column )
    {
        s.laneH = 56;
        s.laneSize = 26;
        s.rowH = 46;
        s.rowSize = 18;
        s.actionsTop = 40;
        s.playersMax = .4f * H;
    }
    if ( low )
    {
        s.laneH = std::max( 38.f, std::min( .105f * H, 56.f ) );
        s.laneSize = 22;
        s.rowH = 36;
        s.rowSize = 17;
        s.actionsTop = 10;
        s.actionsBottom = 6;
        s.playersTop = 12;
        s.playersMax = .92f * H;
    }
    s.actionsW = s.column ? s.width : 388 * u;
    s.playersW = s.column ? s.width : 441 * u;
    return s;
}

class Lay
{
public:
    Lay( gMenuFontMetrics const & font, gMenuMeasure const & measure, gMenuLayout & out ): font_( font ), measure_( measure ), out_( out ) {}

    gMenuText Text( std::string const & text, float size, float spacing, gMenuFace face, int rgb ) const
    {
        gMenuText t;
        t.text = text;
        t.size = size;
        t.spacing = spacing;
        t.face = face;
        t.tabular = false;
        t.x = t.baseline = 0;
        t.rgb = rgb;
        t.alpha = 1;
        t.clip = 1e9f;
        t.clipTop = -1e9f;
        t.clipBottom = 1e9f;
        return t;
    }

    float Width( gMenuText const & t ) const
    {
        return t.text.empty() ? 0 : measure_( t );
    }

    //! the text, cut with "..." at its end to fit `room` (text-overflow: ellipsis)
    gMenuText Fit( gMenuText t, float room ) const
    {
        if ( Width( t ) <= room )
            return t;
        std::string const whole = t.text;
        for ( size_t n = whole.size(); n > 0; --n )
        {
            t.text = whole.substr( 0, n - 1 ) + "...";
            if ( Width( t ) <= room )
                return t;
        }
        return t;
    }

    //! the rounded ascent and descent of a face at a size, as the browser takes them for the line box
    float Ascent( gMenuFace face, float size ) const
    {
        return std::floor( ( face == gMenuFace_Ui ? font_.uiAscent : font_.labelAscent ) * size + .5f );
    }
    float Descent( gMenuFace face, float size ) const
    {
        return std::floor( ( face == gMenuFace_Ui ? font_.uiDescent : font_.labelDescent ) * size + .5f );
    }
    //! a line `lineHeight` tall: how far its baseline is below its top
    float Above( gMenuFace face, float size, float lineHeight ) const
    {
        return ( lineHeight - Ascent( face, size ) - Descent( face, size ) ) * .5f + Ascent( face, size );
    }

    void Put( gMenuText t, float x, float baseline, float clip = 1e9f )
    {
        t.x = x;
        t.baseline = baseline;
        t.clip = clip;
        out_.texts.push_back( t );
    }

    void Rect( float x, float y, float w, float h, int rgb, float alpha )
    {
        if ( w <= 0 || h <= 0 )
            return;
        gMenuRect const r = { x, y, w, h, rgb, alpha };
        out_.rects.push_back( r );
    }

    //! a box with the cell line round it
    void Panel( float x, float y, float w, float h, float alpha )
    {
        Rect( x, y, w, h, GROUND, alpha );
        Rect( x, y, w, 1, LINE, .38f );
        Rect( x, y + h - 1, w, 1, LINE, .38f );
        Rect( x, y + 1, 1, h - 2, LINE, .38f );
        Rect( x + w - 1, y + 1, 1, h - 2, LINE, .38f );
    }

    //! a line of words wrapped to `width` at spaces (white-space: normal), or anywhere (overflow-wrap: anywhere)
    std::vector< std::string > Wrap( gMenuText const & t, float width, bool anywhere ) const
    {
        std::vector< std::string > lines;
        std::string line;
        gMenuText probe = t;
        size_t i = 0;
        while ( i < t.text.size() )
        {
            size_t end = i + 1;
            if ( !anywhere )
            {
                end = t.text.find( ' ', i );
                end = end == std::string::npos ? t.text.size() : end + 1;
            }
            std::string const word = t.text.substr( i, end - i );
            probe.text = line + word;
            // a trailing space hangs past the edge
            while ( !probe.text.empty() && probe.text[ probe.text.size() - 1 ] == ' ' )
                probe.text.erase( probe.text.size() - 1 );
            if ( !line.empty() && Width( probe ) > width )
            {
                while ( !line.empty() && line[ line.size() - 1 ] == ' ' )
                    line.erase( line.size() - 1 );
                lines.push_back( line );
                line.clear();
            }
            line += word;
            i = end;
        }
        while ( !line.empty() && line[ line.size() - 1 ] == ' ' )
            line.erase( line.size() - 1 );
        if ( !line.empty() )
            lines.push_back( line );
        return lines;
    }

    gMenuFontMetrics const & font_;
    gMenuMeasure const & measure_;
    gMenuLayout & out_;
};

std::string Word( gMenuAct act, gMenuWords const & words )
{
    switch ( act )
    {
    case gMenuAct_Resume: return words.resume;
    case gMenuAct_Teams: return words.teams;
    case gMenuAct_EventPage: return words.eventPage;
    case gMenuAct_Invite: return words.invite;
    case gMenuAct_Friends: return words.friends;
    case gMenuAct_Settings: return words.settings;
    case gMenuAct_Leave: return words.leave;
    default: return std::string();
    }
}
}

int gMenuHitAt( gMenuLayout const & layout, float x, float y )
{
    for ( size_t i = 0; i < layout.hits.size(); ++i )
    {
        gMenuHit const & h = layout.hits[i];
        if ( x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h )
            return h.lane;
    }
    return gMenuHit_None;
}

float gMenuWheel( gMenuLayout const & layout, float scroll, int notches )
{
    return std::max( 0.f, std::min( layout.scrollMost, scroll + 100.f * notches ) );
}

gMenuLayout gMenuLay( gMenuState const & state, gMenuWords const & words, int selected, float scroll, float W, float H, gMenuFontMetrics const & font, gMenuMeasure const & measure, bool follow )
{
    std::vector< gMenuHit > panels;
    gMenuLayout out;
    float const u = gScoreUnit( W );
    Sizes const s = SizesFor( u, W, H );
    Lay lay( font, measure, out );
    std::vector< gMenuLane > const lanes = gMenuLanes( state );
    size_t actions = 0;
    while ( actions < lanes.size() && lanes[ actions ].act != gMenuAct_Player )
        ++actions;
    bool const players = !state.players.empty();

    // the way out (SheetClose): 50u high; ESC and the cross, 10u apart, in 16u and 12u of padding
    gMenuText const esc = lay.Text( gScoreUpper( words.esc ), 15 * u, .1f, gMenuFace_Label, INK_QUIET );
    float const closeH = 50 * u;
    float const closeW = 1 + 16 * u + lay.Width( esc ) + 10 * u + 24 * u + 12 * u + 1;

    float x = s.left, y = s.top;
    float closeX, closeY;
    if ( s.column )
    {
        // above the panels, at their right
        closeX = s.left + s.width - closeW;
        closeY = y;
        y += closeH + 8 * u;
    }
    else
    {
        closeX = s.left + s.actionsW + 8 * u + ( players ? s.playersW + 8 * u : 0 );
        closeY = y;
    }

    // .gm-actions: padding top, 28u right, bottom, 32u left; the lanes as wide as the box inside
    {
        float const panelX = x, panelY = y;
        size_t const panelAt = out.rects.size();
        float const laneX = panelX + 1 + 32 * u;
        float const laneW = s.actionsW - 2 - 60 * u;
        float ly = panelY + 1 + s.actionsTop;
        for ( size_t i = 0; i < actions; ++i )
        {
            bool const focus = int( i ) == selected;
            if ( focus )
            {
                lay.Rect( laneX, ly, laneW, s.laneH, FOCUS, .96f );
                lay.Rect( laneX, ly, 4 * u, s.laneH, INK, 1 );
            }
            else if ( i + 1 < actions )
                lay.Rect( laneX, ly + s.laneH - 1, laneW, 1, LINE, .3f );
            gMenuFace const face = focus ? gMenuFace_LabelBold : gMenuFace_Label;
            gMenuText const text = lay.Text( gScoreUpper( Word( lanes[i].act, words ) ), s.laneSize, .03f, face, focus ? INK : INK_REST );
            float const baseline = ly + s.laneH * .5f + ( lay.Ascent( face, s.laneSize ) - lay.Descent( face, s.laneSize ) ) * .5f;
            lay.Put( text, laneX + 34 * u, baseline, laneX + laneW - 16 * u );
            gMenuHit const hit = { laneX, ly, laneW, s.laneH, int( i ) };
            out.hits.push_back( hit );
            ly += s.laneH;
        }
        // the invite's answer: Overpass 16u at 1.45, 52ch at most, 20u under the lanes; the link in ink under it
        if ( !state.notice.empty() )
        {
            float const size = 16 * u, lineH = 1.45f * size;
            gMenuText zero = lay.Text( "0", size, 0, gMenuFace_Ui, INK_REST );
            float const width = std::min( laneW, 52 * lay.Width( zero ) );
            float const above = lay.Above( gMenuFace_Ui, size, lineH );
            ly += 20 * u;
            gMenuText const say = lay.Text( state.notice, size, 0, gMenuFace_Ui, INK_REST );
            std::vector< std::string > lines = lay.Wrap( say, width, false );
            for ( size_t i = 0; i < lines.size(); ++i, ly += lineH )
                lay.Put( lay.Text( lines[i], size, 0, gMenuFace_Ui, INK_REST ), laneX, ly + above );
            ly += 6 * u;
            gMenuText const link = lay.Text( state.link, size, 0, gMenuFace_Ui, INK );
            lines = lay.Wrap( link, width, true );
            for ( size_t i = 0; i < lines.size(); ++i, ly += lineH )
                lay.Put( lay.Text( lines[i], size, 0, gMenuFace_Ui, INK ), laneX, ly + above );
        }
        float const panelH = ly + s.actionsBottom + 1 - panelY;
        // the box's ground and border go under its lanes
        std::vector< gMenuRect > box;
        {
            gMenuLayout scratch;
            Lay boxLay( font, measure, scratch );
            boxLay.Panel( panelX, panelY, s.actionsW, panelH, .9f );
            gMenuHit const hit = { panelX, panelY, s.actionsW, panelH, gMenuHit_Panel };
            panels.push_back( hit );
            box = scratch.rects;
        }
        out.rects.insert( out.rects.begin() + panelAt, box.begin(), box.end() );
        if ( s.column )
            y += panelH + 8 * u;
        else
            x += s.actionsW + 8 * u;
    }

    // .gm-players: the head (PLAYERS (n), the room), then the rows; a long room scrolls inside the box
    if ( players )
    {
        float const panelX = x, panelY = y;
        float const left = panelX + 1 + 30 * u;
        float const width = s.playersW - 2 - 60 * u;
        float py = panelY + 1 + s.playersTop;
        size_t const panelAt = out.rects.size();

        gMenuText const title = lay.Text( gScoreUpper( words.players ) + " (" + Number( int( state.players.size() ) ) + ")", 32 * u, .04f, gMenuFace_Label, INK_REST );
        gMenuText room = lay.Text( state.local ? words.training : state.room, 18 * u, 0, gMenuFace_Label, INK_QUIET );
        float const titleAbove = lay.Above( gMenuFace_Label, title.size, title.size ), roomAbove = lay.Above( gMenuFace_Label, room.size, room.size );
        float const above = std::max( titleAbove, roomAbove );
        float const below = std::max( title.size - titleAbove, room.size - roomAbove );
        lay.Put( title, left, py + above );
        float const roomRoom = std::max( 0.f, width - lay.Width( title ) - 16 * u );
        room = lay.Fit( room, roomRoom );
        lay.Put( room, left + width - lay.Width( room ), py + above );
        py += above + below + 14 * u;
        lay.Rect( left, py, width, 1, LINE, .3f );
        py += 1;

        // the rows, and how much of them the box shows
        std::vector< size_t > const order = gMenuPlayerOrder( state.players );
        float const listH = s.rowH * order.size();
        float const maxBox = std::min( s.playersMax, s.bottom - panelY );
        float const shown = std::max( s.rowH, std::min( listH, maxBox - ( py - panelY ) - 30 * u - 1 ) );
        // the focused row in sight, as the browser scrolls it (block: nearest)
        float most = std::max( 0.f, listH - shown );
        if ( follow && selected >= int( actions ) && selected < int( lanes.size() ) )
        {
            float const rowTop = s.rowH * ( selected - actions );
            if ( rowTop < scroll )
                scroll = rowTop;
            else if ( rowTop + s.rowH > scroll + shown )
                scroll = rowTop + s.rowH - shown;
        }
        scroll = std::max( 0.f, std::min( most, scroll ) );
        out.scroll = scroll;
        out.scrollMost = most;
        out.listX = left;
        out.listY = py;
        out.listW = width;
        out.listH = shown;
        float const clipTop = py, clipBottom = py + shown;

        for ( size_t i = 0; i < order.size(); ++i )
        {
            gMenuPlayer const & p = state.players[ order[i] ];
            float const rowY = py + s.rowH * i - scroll;
            if ( rowY + s.rowH <= clipTop || rowY >= clipBottom )
                continue;
            bool const focus = int( actions + i ) == selected;
            {
                float const top = std::max( rowY, clipTop ), bottom = std::min( rowY + s.rowH, clipBottom );
                gMenuHit const hit = { left, top, width, bottom - top, int( actions + i ) };
                out.hits.push_back( hit );
            }
            // a rect cut to the list's box
            auto clipped = [&]( float rx, float ry, float rw, float rh, int rgb, float alpha ) {
                float const top = std::max( ry, clipTop ), bottom = std::min( ry + rh, clipBottom );
                lay.Rect( rx, top, rw, bottom - top, rgb, alpha );
            };
            if ( focus )
            {
                clipped( left, rowY, width, s.rowH, FOCUS, .96f );
                clipped( left, rowY, 4 * u, s.rowH, INK, 1 );
            }
            else if ( i + 1 < order.size() )
                clipped( left, rowY + s.rowH - 1, width, 1, LINE, .3f );

            // the grid: 30u swatch | the name and its mark | 56u score, 20u apart, 4u in from the row's ends
            float const cx = left + 4 * u, cw = width - 8 * u;
            clipped( cx, rowY + ( s.rowH - 30 * u ) * .5f, 30 * u, 30 * u, Swatch( p.r, p.g, p.b ), 1 );
            float const whoX = cx + 30 * u + 20 * u, whoRight = cx + cw - 56 * u - 20 * u;
            gMenuFace const face = focus ? gMenuFace_LabelBold : gMenuFace_Label;
            gMenuText name = lay.Text( p.name, s.rowSize, .01f, face, INK );
            float const markSize = 19 * u;
            std::string const markWord = p.local ? words.you : p.bot ? words.bot : std::string();
            gMenuText mark = lay.Text( gScoreUpper( markWord ), markSize, .08f, gMenuFace_Label, INK_QUIET );
            mark.clipTop = clipTop;
            mark.clipBottom = clipBottom;
            float const markW = markWord.empty() ? 0 : 18 * u + lay.Width( mark );
            float const nameAbove = lay.Above( face, s.rowSize, s.rowSize ), markAbove = lay.Above( gMenuFace_Label, markSize, markSize );
            float const whoAbove = markWord.empty() ? nameAbove : std::max( nameAbove, markAbove );
            float const whoBelow = markWord.empty() ? s.rowSize - nameAbove : std::max( s.rowSize - nameAbove, markSize - markAbove );
            float const whoBase = rowY + ( s.rowH - whoAbove - whoBelow ) * .5f + whoAbove;
            name = lay.Fit( name, std::max( 0.f, whoRight - whoX - markW ) );
            // a row half out of the box: its letters cut at the box's edge, as the browser clips the list
            name.clipTop = clipTop;
            name.clipBottom = clipBottom;
            lay.Put( name, whoX, whoBase );
            if ( !markWord.empty() )
                lay.Put( mark, whoX + lay.Width( name ) + 18 * u, whoBase );
            gMenuText score = lay.Text( Number( p.score ), s.rowSize, .01f, face, INK );
            score.tabular = true;
            score.clipTop = clipTop;
            score.clipBottom = clipBottom;
            float const scoreBase = rowY + s.rowH * .5f + ( lay.Ascent( face, s.rowSize ) - lay.Descent( face, s.rowSize ) ) * .5f;
            lay.Put( score, cx + cw - lay.Width( score ), scoreBase );
        }
        float const panelH = py + shown + 30 * u + 1 - panelY;
        std::vector< gMenuRect > box;
        {
            gMenuLayout scratch;
            Lay boxLay( font, measure, scratch );
            boxLay.Panel( panelX, panelY, s.playersW, panelH, .9f );
            gMenuHit const hit = { panelX, panelY, s.playersW, panelH, gMenuHit_Panel };
            panels.push_back( hit );
            box = scratch.rects;
        }
        out.rects.insert( out.rects.begin() + panelAt, box.begin(), box.end() );
    }

    // the way out: its box, ESC, the cross (Icons.tsx "x": M6 6l12 12M18 6L6 18 on a 24 grid, 1.75 wide, square ends)
    {
        lay.Rect( closeX, closeY, closeW, closeH, GROUND, .6f );
        gMenuHit const hit = { closeX, closeY, closeW, closeH, gMenuHit_Close };
        out.hits.push_back( hit );
        lay.Rect( closeX, closeY, closeW, 1, LINE, .38f );
        lay.Rect( closeX, closeY + closeH - 1, closeW, 1, LINE, .38f );
        lay.Rect( closeX, closeY + 1, 1, closeH - 2, LINE, .38f );
        lay.Rect( closeX + closeW - 1, closeY + 1, 1, closeH - 2, LINE, .38f );
        float const middle = closeY + closeH * .5f;
        float const escX = closeX + 1 + 16 * u;
        lay.Put( esc, escX, middle + ( lay.Ascent( gMenuFace_Label, esc.size ) - lay.Descent( gMenuFace_Label, esc.size ) ) * .5f );
        float const iconX = escX + lay.Width( esc ) + 10 * u, iconY = middle - 12 * u;
        float const k = u, half = .875f * u * .70710678f;
        gMenuStroke const a = { iconX + 6 * k - half, iconY + 6 * k - half, iconX + 18 * k + half, iconY + 18 * k + half, 1.75f * u, INK_REST, 1 };
        gMenuStroke const b = { iconX + 18 * k + half, iconY + 6 * k - half, iconX + 6 * k - half, iconY + 18 * k + half, 1.75f * u, INK_REST, 1 };
        out.strokes.push_back( a );
        out.strokes.push_back( b );
    }
    out.hits.insert( out.hits.end(), panels.begin(), panels.end() );
    return out;
}

std::string gMenuWord( std::string const & utf8 )
{
    std::string out;
    for ( size_t i = 0; i < utf8.size(); )
    {
        unsigned char const c = utf8[i];
        if ( c < 0x80 )
        {
            out += char( c );
            ++i;
            continue;
        }
        int const length = c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : c >= 0xc0 ? 2 : 1;
        unsigned int code = c & ( length == 2 ? 0x1f : length == 3 ? 0x0f : 0x07 );
        bool good = length > 1 && i + length <= utf8.size();
        for ( int k = 1; good && k < length; ++k )
        {
            unsigned char const next = utf8[i + k];
            good = ( next & 0xc0 ) == 0x80;
            code = ( code << 6 ) | ( next & 0x3f );
        }
        i += good ? length : 1;
        if ( good && code >= 0xa0 && code < 0x100 )
        {
            out += char( code );
            continue;
        }
        char letter = '?';
        for ( int k = 0; good && k < 16; ++k )
            if ( gMenuExtraLetters[k] == code )
                letter = char( 0x80 + k );
        out += letter;
    }
    return out;
}
