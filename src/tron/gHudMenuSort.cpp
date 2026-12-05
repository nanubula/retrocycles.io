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

/* The Esc menu's lanes and layout: see gHudMenuSort.h. The lanes are GameMenu.tsx's home view, the room panel is
   MenuRoom.tsx's with menuRoom.ts' groups and columns; every measure is styles/first-minute.css' (.gm, .gm-panel,
   .gm-actions, .gm .lane, .gm-room, .gm-head, .rm-head, .rm-row, .gm-notice and its media queries for small windows) and
   profile.css' .sheet-x, in the page's unit `u`, with the browser's rules where they matter: a face's ascent and descent
   rounded to whole pixels, text at line-height 1 centred on its lane. */

#include "gHudMenuSort.h"
#include "gHudScoresSort.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

bool gMenuPlayer::operator==( gMenuPlayer const & o ) const
{
    return id == o.id && name == o.name && r == o.r && g == o.g && b == o.b && score == o.score && local == o.local && bot == o.bot &&
           team == o.team && teamName == o.teamName && tr == o.tr && tg == o.tg && tb == o.tb && teamScore == o.teamScore;
}

bool gMenuState::operator==( gMenuState const & o ) const
{
    return local == o.local && room == o.room && teams == o.teams && lineup == o.lineup && eventPage == o.eventPage && invite == o.invite && friends == o.friends &&
           clips == o.clips && players == o.players && notice == o.notice && link == o.link;
}

bool gMenuWords::operator==( gMenuWords const & o ) const
{
    return resume == o.resume && teams == o.teams && lineup == o.lineup && eventPage == o.eventPage && invite == o.invite && friends == o.friends && settings == o.settings &&
           leave == o.leave && players == o.players && training == o.training && you == o.you && bot == o.bot && esc == o.esc && yours == o.yours &&
           noTeam == o.noTeam && clips == o.clips;
}

namespace
{
//! people by name, then bots by name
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
}

std::vector< gMenuGroup > gMenuGroups( std::vector< gMenuPlayer > const & players )
{
    std::vector< gMenuGroup > groups;
    if ( players.empty() )
        return groups;
    ByName const byName = { players };
    // a team game: a team of two or more (a game of teams of one is every player for themselves)
    std::vector< int > teams;
    bool shared = false;
    int mine = -1;
    for ( size_t i = 0; i < players.size(); ++i )
    {
        int const t = players[i].team;
        if ( players[i].local )
            mine = t;
        if ( t < 0 )
            continue;
        if ( std::find( teams.begin(), teams.end(), t ) != teams.end() )
            shared = true;
        else
            teams.push_back( t );
    }
    if ( !shared )
    {
        gMenuGroup all;
        all.head = false;
        all.team = -1;
        all.r = all.g = all.b = 15;
        all.own = false;
        for ( size_t i = 0; i < players.size(); ++i )
            all.players.push_back( i );
        std::stable_sort( all.players.begin(), all.players.end(), byName );
        groups.push_back( all );
        return groups;
    }
    // the game's order, the player's own team first
    std::sort( teams.begin(), teams.end() );
    std::vector< int >::iterator const own = std::find( teams.begin(), teams.end(), mine );
    if ( own != teams.end() )
        std::rotate( teams.begin(), own, own + 1 );
    teams.push_back( -1 );
    for ( size_t k = 0; k < teams.size(); ++k )
    {
        gMenuGroup group;
        group.head = true;
        group.team = teams[k];
        group.r = group.g = group.b = 15;
        group.own = teams[k] >= 0 && teams[k] == mine;
        for ( size_t i = 0; i < players.size(); ++i )
            if ( players[i].team == teams[k] )
            {
                if ( group.players.empty() )
                {
                    group.name = players[i].teamName;
                    group.r = players[i].tr;
                    group.g = players[i].tg;
                    group.b = players[i].tb;
                }
                group.players.push_back( i );
            }
        if ( group.players.empty() )
            continue;
        std::stable_sort( group.players.begin(), group.players.end(), byName );
        groups.push_back( group );
    }
    return groups;
}

std::vector< size_t > gMenuPlayerOrder( std::vector< gMenuPlayer > const & players )
{
    std::vector< size_t > order;
    std::vector< gMenuGroup > const groups = gMenuGroups( players );
    for ( size_t k = 0; k < groups.size(); ++k )
        order.insert( order.end(), groups[k].players.begin(), groups[k].players.end() );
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
    if ( state.lineup )
    {
        lane.act = gMenuAct_Lineup;
        lanes.push_back( lane );
    }
    if ( state.clips )
    {
        lane.act = gMenuAct_Clips;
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

//! the measures that change with the window (first-minute.css' media queries), in pixels
struct Sizes
{
    bool column;                  // max-width 760px: the panels in a column, the way out above them at the right
    float left, top, right, bottom; // .gm's inset: the box the menu stands in
    float lift;                   // .gm::before: how far below the box's top the panels start when they leave room
    float laneH, laneSize, laneIn;  // .gm .lane: height, font size, the words' inset
    float actionsTop, actionsBottom, actionsSide, actionsW;
    float roomTop, roomBottom, roomSide; // .gm-room's padding
    float titleSize, roomSize;    // .gm-head-title, .gm-head-room
    float headH, headGap, headSize, swatch, stateSize; // .rm-head
    float rowH, rowSize, dot, markSize, scoreW;      // .rm-row
    float colW, colGap;           // .rm-cols
};

Sizes SizesFor( float u, float W, float H )
{
    Sizes s;
    s.column = W <= 760;
    bool const low = H <= 540;
    s.left = s.right = s.column ? .04f * W : 40 * u;
    s.top = s.bottom = low ? .03f * H : s.column ? .04f * H : 40 * u;
    s.lift = s.column ? 0 : std::max( 0.f, .265f * H - 40 * u );
    s.laneH = 64 * u;
    s.laneSize = 32 * u;
    s.laneIn = 30 * u;
    s.actionsTop = 20 * u;
    s.actionsBottom = 10 * u;
    s.actionsSide = 22 * u;
    s.roomTop = 22 * u;
    s.roomBottom = 20 * u;
    s.roomSide = 24 * u;
    s.titleSize = 26 * u;
    s.roomSize = 16 * u;
    s.headH = 36 * u;
    s.headGap = 8 * u;
    s.headSize = 17 * u;
    s.swatch = 14 * u;
    s.stateSize = 13 * u;
    s.rowH = 32 * u;
    s.rowSize = 19 * u;
    s.dot = 10 * u;
    s.markSize = 13 * u;
    s.scoreW = 40 * u;
    s.colW = 300 * u;
    s.colGap = 22 * u;
    if ( s.column )
    {
        s.laneH = 48;
        s.laneSize = 22;
        s.laneIn = 22;
        s.actionsTop = 12;
        s.actionsBottom = 6;
        s.roomTop = 14;
        s.roomBottom = 12;
        s.roomSide = 14;
        s.titleSize = 18;
        s.roomSize = 13;
        s.headH = 44;
        s.headGap = 6;
        s.headSize = 14;
        s.swatch = 14;
        s.stateSize = 11;
        s.rowH = 40;
        s.rowSize = 16;
        s.dot = 10;
        s.markSize = 11;
        s.scoreW = 36;
    }
    if ( low )
    {
        s.laneH = std::max( 34.f, std::min( .095f * H, 48.f ) );
        s.laneSize = 20;
        s.actionsTop = 8;
        s.actionsBottom = 4;
        s.rowH = 30;
        s.rowSize = 15;
        s.headH = 32;
        s.headGap = 4;
        s.headSize = 13;
        s.roomTop = 10;
    }
    s.actionsW = s.column ? W - s.left - s.right : 340 * u;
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
    //! the baseline of a line of text centred in a box `h` high at `y` (align-items: center, line-height 1)
    float Middle( gMenuFace face, float size, float y, float h ) const
    {
        return y + h * .5f + ( Ascent( face, size ) - Descent( face, size ) ) * .5f;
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
        Border( x, y, w, h, LINE, .38f );
    }

    //! a 1 px line round a box
    void Border( float x, float y, float w, float h, int rgb, float alpha )
    {
        Rect( x, y, w, 1, rgb, alpha );
        Rect( x, y + h - 1, w, 1, rgb, alpha );
        Rect( x, y + 1, 1, h - 2, rgb, alpha );
        Rect( x + w - 1, y + 1, 1, h - 2, rgb, alpha );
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
    case gMenuAct_Lineup: return words.lineup;
    case gMenuAct_EventPage: return words.eventPage;
    case gMenuAct_Invite: return words.invite;
    case gMenuAct_Friends: return words.friends;
    case gMenuAct_Settings: return words.settings;
    case gMenuAct_Leave: return words.leave;
    case gMenuAct_Clips: return words.clips;
    default: return std::string();
    }
}

//! a row of the room panel (menuRoom.ts RoomRow): a team's head, or a player (`player` into the state's players)
struct Row
{
    int group;
    int player; // -1: the group's head
};

//! the rows cut into `count` columns at the allowed cuts (`cut[i]`: a column may start at row i), the tallest column as
//! low as it can be; empty when they cannot be cut so
std::vector< std::vector< Row > > Cut( std::vector< Row > const & rows, std::vector< float > const & heights, std::vector< bool > const & cut, int count, float & tallest )
{
    size_t const n = rows.size();
    std::vector< float > pre( 1, 0 );
    for ( size_t i = 0; i < n; ++i )
        pre.push_back( pre.back() + heights[i] );
    float const none = std::numeric_limits< float >::infinity();
    std::vector< std::vector< float > > best( count + 1, std::vector< float >( n + 1, none ) );
    std::vector< std::vector< int > > from( count + 1, std::vector< int >( n + 1, -1 ) );
    best[0][0] = 0;
    for ( int k = 1; k <= count; ++k )
        for ( size_t i = 1; i <= n; ++i )
            for ( size_t j = k - 1; j < i; ++j )
            {
                if ( j > 0 && !cut[j] )
                    continue;
                float const h = std::max( best[k - 1][j], pre[i] - pre[j] );
                if ( h < best[k][i] )
                {
                    best[k][i] = h;
                    from[k][i] = int( j );
                }
            }
    std::vector< std::vector< Row > > cols;
    tallest = best[count][n];
    if ( tallest == none )
        return cols;
    cols.resize( count );
    size_t i = n;
    for ( int k = count; k > 0; --k )
    {
        size_t const j = size_t( from[k][i] );
        cols[k - 1].assign( rows.begin() + j, rows.begin() + i );
        i = j;
    }
    return cols;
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

int gMenuAcross( gMenuLayout const & layout, int selected, bool left )
{
    gMenuHit const * from = NULL;
    for ( size_t i = 0; i < layout.hits.size() && !from; ++i )
        if ( layout.hits[i].lane == selected )
            from = &layout.hits[i];
    if ( !from )
        return selected;
    float const mid = from->y + from->h * .5f;
    int best = selected;
    float score = std::numeric_limits< float >::infinity();
    for ( size_t i = 0; i < layout.hits.size(); ++i )
    {
        gMenuHit const & h = layout.hits[i];
        if ( h.lane < 0 || h.lane == selected )
            continue;
        // wholly to that side
        if ( left ? h.x + h.w > from->x + 1 : h.x < from->x + from->w - 1 )
            continue;
        float const dx = left ? from->x - ( h.x + h.w ) : h.x - ( from->x + from->w );
        float const dy = std::max( 0.f, std::max( h.y - mid, mid - ( h.y + h.h ) ) );
        float const s = dy * 4 + dx;
        if ( s < score )
        {
            score = s;
            best = h.lane;
        }
    }
    return best;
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
    float const boxW = W - s.left - s.right, boxH = H - s.top - s.bottom;

    // the way out (SheetClose): 50u high; ESC and the cross, 10u apart, in 16u and 12u of padding
    gMenuText const esc = lay.Text( gScoreUpper( words.esc ), 15 * u, .1f, gMenuFace_Label, INK_QUIET );
    float const closeH = 50 * u;
    float const closeW = 1 + 16 * u + lay.Width( esc ) + 10 * u + 24 * u + 12 * u + 1;

    // .gm-actions' height: its padding, the lanes, the invite's answer (Overpass 16u at 1.45, 52ch at most, 20u under
    // the lanes, the link in ink 6u under it)
    float const laneX0 = 1 + s.actionsSide, laneW = s.actionsW - 2 - 2 * s.actionsSide;
    std::vector< std::string > noticeLines, linkLines;
    float const noticeSize = 16 * u, noticeLineH = 1.45f * noticeSize;
    if ( !state.notice.empty() )
    {
        gMenuText const zero = lay.Text( "0", noticeSize, 0, gMenuFace_Ui, INK_REST );
        float const width = std::min( laneW, 52 * lay.Width( zero ) );
        noticeLines = lay.Wrap( lay.Text( state.notice, noticeSize, 0, gMenuFace_Ui, INK_REST ), width, false );
        linkLines = lay.Wrap( lay.Text( state.link, noticeSize, 0, gMenuFace_Ui, INK ), width, true );
    }
    float const noticeH = noticeLines.empty() ? 0 : 20 * u + noticeLineH * noticeLines.size() + 6 * u + noticeLineH * linkLines.size();
    float const actionsH = 1 + s.actionsTop + s.laneH * actions + noticeH + s.actionsBottom + 1;

    // the room panel: its head, then the groups' rows in columns (menuRoom.ts roomColumns)
    std::vector< gMenuGroup > const groups = gMenuGroups( state.players );
    std::vector< Row > rows;
    std::vector< float > heights;
    std::vector< bool > teamCut, rowCut;
    for ( size_t k = 0; k < groups.size(); ++k )
    {
        if ( groups[k].head )
        {
            Row const head = { int( k ), -1 };
            teamCut.push_back( true );
            rowCut.push_back( rows.empty() || rows.back().player >= 0 );
            rows.push_back( head );
            heights.push_back( s.headGap + s.headH );
        }
        for ( size_t i = 0; i < groups[k].players.size(); ++i )
        {
            Row const row = { int( k ), int( groups[k].players[i] ) };
            teamCut.push_back( false );
            rowCut.push_back( rows.empty() || rows.back().player >= 0 );
            rows.push_back( row );
            heights.push_back( s.rowH );
        }
    }
    gMenuText const title = lay.Text( gScoreUpper( words.players ) + " (" + Number( int( state.players.size() ) ) + ")", s.titleSize, .04f, gMenuFace_Label, INK_REST );
    gMenuText room = lay.Text( state.local ? words.training : state.room, s.roomSize, 0, gMenuFace_Label, INK_QUIET );
    float const titleAbove = lay.Above( gMenuFace_Label, title.size, title.size ), roomAbove = lay.Above( gMenuFace_Label, room.size, room.size );
    float const headAbove = std::max( titleAbove, roomAbove );
    float const headBelow = std::max( title.size - titleAbove, room.size - roomAbove );
    // the panel less its columns: border, padding, the head and its hairline
    float const roomOver = 1 + s.roomTop + headAbove + headBelow + 12 * u + 1 + s.roomBottom + 1;
    // the height the columns may take: the box's (beside the actions), or what the actions leave in a column
    float const roomMost = s.column ? boxH - closeH - 8 * u - actionsH - 8 * u : boxH;
    float const fit = roomMost - roomOver - 6 * u;
    // as many columns as the width leaves beside the actions and the way out
    int most = 1;
    if ( !s.column )
    {
        float const wide = boxW - s.actionsW - 8 * u - closeW - 8 * u - 2 * s.roomSide - 2;
        most = std::max( 1, std::min( 3, int( std::floor( ( wide + s.colGap ) / ( s.colW + s.colGap ) ) ) ) );
    }
    std::vector< std::vector< Row > > cols;
    if ( !rows.empty() )
    {
        // the fewest columns that fit, cut between teams where that fits; none fits: the most, and the list scrolls
        cols.assign( 1, rows );
        for ( int count = 1; count <= std::min( most, int( rows.size() ) ); ++count )
        {
            float tallest = 0;
            std::vector< std::vector< Row > > byTeam = Cut( rows, heights, teamCut, count, tallest );
            if ( !byTeam.empty() && tallest <= fit )
            {
                cols = byTeam;
                break;
            }
            std::vector< std::vector< Row > > byRow = Cut( rows, heights, rowCut, count, tallest );
            if ( !byRow.empty() )
            {
                cols = byRow;
                if ( tallest <= fit )
                    break;
            }
        }
    }
    // each column's height as drawn: a head at a column's top has no gap over it
    float listH = 0;
    for ( size_t c = 0; c < cols.size(); ++c )
    {
        float h = 0;
        for ( size_t i = 0; i < cols[c].size(); ++i )
            h += cols[c][i].player >= 0 ? s.rowH : ( i ? s.headGap : 0 ) + s.headH;
        listH = std::max( listH, h );
    }
    float const colsW = s.column ? s.actionsW - 2 - 2 * s.roomSide : cols.size() * s.colW + ( cols.size() - 1 ) * s.colGap;
    float const roomW = colsW + 2 + 2 * s.roomSide;
    float const shown = std::max( 0.f, std::min( listH, roomMost - roomOver ) );
    float const roomH = roomOver + shown;

    // where the panels stand: the box's top, lowered by .gm::before as far as the tallest panel leaves room
    float const content = s.column ? closeH + 8 * u + actionsH + ( players ? 8 * u + roomH : 0 ) : std::max( std::max( actionsH, players ? roomH : 0.f ), closeH );
    float const top = s.top + std::max( 0.f, std::min( s.lift, boxH - content ) );
    float actionsX = s.left, actionsY = top, roomX = 0, roomY = 0, closeX, closeY = top;
    if ( s.column )
    {
        closeX = s.left + boxW - closeW;
        actionsY = top + closeH + 8 * u;
        roomX = s.left;
        roomY = actionsY + actionsH + 8 * u;
    }
    else
    {
        roomX = s.left + s.actionsW + 8 * u;
        roomY = top;
        closeX = players ? roomX + roomW + 8 * u : roomX;
    }

    // .gm-actions: the lanes as wide as the box inside its padding
    {
        lay.Panel( actionsX, actionsY, s.actionsW, actionsH, .9f );
        gMenuHit const panel = { actionsX, actionsY, s.actionsW, actionsH, gMenuHit_Panel };
        panels.push_back( panel );
        float const laneX = actionsX + laneX0;
        float ly = actionsY + 1 + s.actionsTop;
        // one size for all lanes, small enough that the widest word fits in bold: the focused lane is bold, and its
        // word must not be cut (LEAVE THE GAME at full size bold can be wider than the lane), nor change size with the focus
        float laneSize = s.laneSize;
        {
            float const room = laneW - s.laneIn - 16 * u;
            float widest = 0;
            for ( size_t i = 0; i < actions; ++i )
                widest = std::max( widest, lay.Width( lay.Text( gScoreUpper( Word( lanes[i].act, words ) ), s.laneSize, .03f, gMenuFace_LabelBold, INK ) ) );
            if ( widest > room && room > 0 )
                laneSize = std::floor( s.laneSize * room / widest );
        }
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
            gMenuText const text = lay.Text( gScoreUpper( Word( lanes[i].act, words ) ), laneSize, .03f, face, focus ? INK : INK_REST );
            lay.Put( text, laneX + s.laneIn, lay.Middle( face, laneSize, ly, s.laneH ), laneX + laneW - 16 * u );
            gMenuHit const hit = { laneX, ly, laneW, s.laneH, int( i ) };
            out.hits.push_back( hit );
            ly += s.laneH;
        }
        if ( !noticeLines.empty() )
        {
            float const above = lay.Above( gMenuFace_Ui, noticeSize, noticeLineH );
            ly += 20 * u;
            for ( size_t i = 0; i < noticeLines.size(); ++i, ly += noticeLineH )
                lay.Put( lay.Text( noticeLines[i], noticeSize, 0, gMenuFace_Ui, INK_REST ), laneX, ly + above );
            ly += 6 * u;
            for ( size_t i = 0; i < linkLines.size(); ++i, ly += noticeLineH )
                lay.Put( lay.Text( linkLines[i], noticeSize, 0, gMenuFace_Ui, INK ), laneX, ly + above );
        }
    }

    // .gm-room: the head (PLAYERS (n), the room), then the columns; a room past three columns scrolls inside the box
    out.columns = int( cols.size() );
    if ( players )
    {
        lay.Panel( roomX, roomY, roomW, roomH, .9f );
        gMenuHit const panel = { roomX, roomY, roomW, roomH, gMenuHit_Panel };
        panels.push_back( panel );
        float const left = roomX + 1 + s.roomSide;
        float py = roomY + 1 + s.roomTop;
        lay.Put( title, left, py + headAbove );
        room = lay.Fit( room, std::max( 0.f, colsW - lay.Width( title ) - 16 * u ) );
        lay.Put( room, left + colsW - lay.Width( room ), py + headAbove );
        py += headAbove + headBelow + 12 * u;
        lay.Rect( left, py, colsW, 1, LINE, .3f );
        py += 1;

        // the focused row in sight, as the browser scrolls it (block: nearest)
        float const most = std::max( 0.f, listH - shown );
        int lane = int( actions );
        for ( size_t c = 0; c < cols.size(); ++c )
        {
            float y = 0, from = 0;
            for ( size_t i = 0; i < cols[c].size(); ++i )
            {
                Row const & row = cols[c][i];
                if ( row.player < 0 )
                {
                    y += i ? s.headGap : 0;
                    from = y;
                    y += s.headH;
                    continue;
                }
                // a team's first player brings its head into sight too
                if ( i == 0 || cols[c][i - 1].player >= 0 )
                    from = y;
                if ( follow && lane == selected )
                {
                    if ( from < scroll )
                        scroll = from;
                    else if ( y + s.rowH > scroll + shown )
                        scroll = y + s.rowH - shown;
                }
                y += s.rowH;
                ++lane;
            }
        }
        scroll = std::max( 0.f, std::min( most, scroll ) );
        out.scroll = scroll;
        out.scrollMost = most;
        out.listX = left;
        out.listY = py;
        out.listW = colsW;
        out.listH = shown;
        float const clipTop = py, clipBottom = py + shown;
        // a rect cut to the list's box
        auto clipped = [&]( float rx, float ry, float rw, float rh, int rgb, float alpha ) {
            float const t = std::max( ry, clipTop ), b = std::min( ry + rh, clipBottom );
            lay.Rect( rx, t, rw, b - t, rgb, alpha );
        };
        // a text cut at the list's box (a row half out of it, as the browser clips the list)
        auto put = [&]( gMenuText t, float x, float baseline, float clip ) {
            t.clipTop = clipTop;
            t.clipBottom = clipBottom;
            lay.Put( t, x, baseline, clip );
        };

        lane = int( actions );
        for ( size_t c = 0; c < cols.size(); ++c )
        {
            float const cx = left + c * ( s.colW + s.colGap );
            float const cw = s.column ? colsW : s.colW;
            float y = py - scroll;
            for ( size_t i = 0; i < cols[c].size(); ++i )
            {
                Row const & row = cols[c][i];
                gMenuGroup const & group = groups[ row.group ];
                if ( row.player < 0 )
                {
                    // a team's head: swatch, name, count | YOUR TEAM | the team's score; the own team in ink on a lifted
                    // ground
                    if ( i )
                        y += s.headGap;
                    if ( y + s.headH > clipTop && y < clipBottom )
                    {
                        if ( group.own )
                            clipped( cx, y, cw, s.headH, INK, .05f );
                        clipped( cx, y + s.headH - 1, cw, 1, LINE, group.own ? .38f : .3f );
                        int const rgb = group.own ? INK : group.team < 0 ? INK_QUIET : INK_REST;
                        float x = cx + 8 * u;
                        float const sy = y + ( s.headH - s.swatch ) * .5f;
                        if ( group.team >= 0 )
                            clipped( x, sy, s.swatch, s.swatch, Swatch( group.r, group.g, group.b ), 1 );
                        else
                        {
                            clipped( x, sy, s.swatch, 1, INK_QUIET, 1 );
                            clipped( x, sy + s.swatch - 1, s.swatch, 1, INK_QUIET, 1 );
                            clipped( x, sy + 1, 1, s.swatch - 2, INK_QUIET, 1 );
                            clipped( x + s.swatch - 1, sy + 1, 1, s.swatch - 2, INK_QUIET, 1 );
                        }
                        x += s.swatch + 10 * u;
                        float const base = lay.Middle( gMenuFace_LabelBold, s.headSize, y, s.headH );
                        float const right = cx + cw - 6 * u;
                        // the score at the right end, YOUR TEAM before it
                        int teamScore = 0;
                        bool hasScore = false;
                        for ( size_t k = 0; k < group.players.size() && group.team >= 0; ++k )
                        {
                            teamScore = hasScore ? std::max( teamScore, state.players[ group.players[k] ].teamScore ) : state.players[ group.players[k] ].teamScore;
                            hasScore = true;
                        }
                        float end = right - s.scoreW;
                        if ( hasScore )
                        {
                            gMenuText score = lay.Text( Number( teamScore ), s.headSize, .02f, gMenuFace_LabelBold, rgb );
                            score.tabular = true;
                            put( score, right - lay.Width( score ), base, 1e9f );
                        }
                        if ( group.own )
                        {
                            gMenuText yours = lay.Text( gScoreUpper( words.yours ), s.stateSize, .1f, gMenuFace_LabelBold, INK );
                            end -= 10 * u + lay.Width( yours );
                            put( yours, end, lay.Middle( gMenuFace_LabelBold, s.stateSize, y, s.headH ), 1e9f );
                        }
                        gMenuText count = lay.Text( Number( int( group.players.size() ) ), s.headSize, .02f, gMenuFace_Label, INK_QUIET );
                        count.tabular = true;
                        gMenuText name = lay.Text( gScoreUpper( group.team < 0 ? words.noTeam : group.name ), s.headSize, .06f, gMenuFace_LabelBold, rgb );
                        name = lay.Fit( name, std::max( 0.f, end - 10 * u - x - 10 * u - lay.Width( count ) ) );
                        put( name, x, base, 1e9f );
                        put( count, x + lay.Width( name ) + 10 * u, base, 1e9f );
                    }
                    y += s.headH;
                    continue;
                }
                gMenuPlayer const & p = state.players[ row.player ];
                bool const focus = lane == selected;
                if ( y + s.rowH > clipTop && y < clipBottom )
                {
                    float const top = std::max( y, clipTop ), bottom = std::min( y + s.rowH, clipBottom );
                    gMenuHit const hit = { cx, top, cw, bottom - top, lane };
                    out.hits.push_back( hit );
                    if ( group.own )
                        clipped( cx, y, cw, s.rowH, INK, .05f );
                    if ( focus )
                    {
                        clipped( cx, y, cw, s.rowH, FOCUS, .96f );
                        clipped( cx, y, 4 * u, s.rowH, INK, 1 );
                    }
                    // the row: 12u in, the dot, 10u, the name and its mark, the score in 40u at the right, 6u from the end
                    float const dx = cx + 12 * u;
                    clipped( dx, y + ( s.rowH - s.dot ) * .5f, s.dot, s.dot, Swatch( p.r, p.g, p.b ), 1 );
                    float const nameX = dx + s.dot + 10 * u, scoreRight = cx + cw - 6 * u;
                    gMenuFace const face = focus || p.local ? gMenuFace_LabelBold : gMenuFace_Label;
                    float const base = lay.Middle( face, s.rowSize, y, s.rowH );
                    std::string const markWord = p.local ? words.you : p.bot ? words.bot : std::string();
                    gMenuText mark = lay.Text( gScoreUpper( markWord ), s.markSize, .1f, gMenuFace_Label, INK_QUIET );
                    float const markW = markWord.empty() ? 0 : 10 * u + lay.Width( mark );
                    gMenuText name = lay.Text( p.name, s.rowSize, .01f, face, INK );
                    name = lay.Fit( name, std::max( 0.f, scoreRight - s.scoreW - 10 * u - nameX - markW ) );
                    put( name, nameX, base, 1e9f );
                    if ( !markWord.empty() )
                        put( mark, nameX + lay.Width( name ) + 10 * u, lay.Middle( gMenuFace_Label, s.markSize, y, s.rowH ), 1e9f );
                    gMenuText score = lay.Text( Number( p.score ), s.rowSize, .01f, face, INK );
                    score.tabular = true;
                    put( score, scoreRight - lay.Width( score ), base, 1e9f );
                }
                y += s.rowH;
                ++lane;
            }
        }
    }

    // the way out: its box, ESC, the cross (Icons.tsx "x": M6 6l12 12M18 6L6 18 on a 24 grid, 1.75 wide, square ends)
    {
        lay.Rect( closeX, closeY, closeW, closeH, GROUND, .6f );
        gMenuHit const hit = { closeX, closeY, closeW, closeH, gMenuHit_Close };
        out.hits.push_back( hit );
        lay.Border( closeX, closeY, closeW, closeH, LINE, .38f );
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
