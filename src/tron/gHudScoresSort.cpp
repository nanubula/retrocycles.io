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

/* The score table's order and layout: see gHudScoresSort.h. The order is MatchView's (Scoreboard.tsx); every measure is
   styles/boards.css' (.gameframe > .sc, .sc-tabs, .sc-tab, .sc-sub, .bt, .sc-match) in the page's unit `u`, with the
   browser's rules where they matter: a face's ascent and descent rounded to whole pixels, border-box cells centred
   on their row, borders under 1 px drawn 1 px wide. */

#include "gHudScoresSort.h"
#include "gHudFeedSort.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

bool gScoreEntry::operator==( gScoreEntry const & o ) const
{
    return id == o.id && name == o.name && r == o.r && g == o.g && b == o.b && drawRgb == o.drawRgb && score == o.score && hasTeam == o.hasTeam &&
           teamId == o.teamId && teamName == o.teamName && teamR == o.teamR && teamG == o.teamG && teamB == o.teamB && teamScore == o.teamScore && teamMax == o.teamMax && deaths == o.deaths && ping == o.ping &&
           local == o.local && bot == o.bot && alive == o.alive && spectating == o.spectating;
}

namespace
{
unsigned char Lower( unsigned char c )
{
    if ( ( c >= 'A' && c <= 'Z' ) || ( c >= 0xc0 && c <= 0xde && c != 0xd7 ) )
        return c + 32;
    return c;
}

unsigned char Upper( unsigned char c )
{
    if ( ( c >= 'a' && c <= 'z' ) || ( c >= 0xe0 && c <= 0xfe && c != 0xf7 ) )
        return c - 32;
    // the Esc menu's Polish letters (gHudMenuSort.h gMenuWord): small ones on odd bytes, after their capitals
    if ( c >= 0x80 && c < 0x90 && ( c & 1 ) )
        return c - 1;
    return c;
}

bool HexDigit( char c )
{
    return ( c >= '0' && c <= '9' ) || ( c >= 'a' && c <= 'f' ) || ( c >= 'A' && c <= 'F' );
}
}

int gScoreTeamMax( int maxPlayers, int members, bool replay )
{
    return replay ? members : maxPlayers;
}

bool gScoreNameBefore( std::string const & a, std::string const & b )
{
    size_t const n = std::min( a.size(), b.size() );
    for ( size_t i = 0; i < n; ++i )
    {
        unsigned char const la = Lower( a[i] ), lb = Lower( b[i] );
        if ( la != lb )
            return la < lb;
    }
    if ( a.size() != b.size() )
        return a.size() < b.size();
    // the same letters: lower case first
    for ( size_t i = 0; i < n; ++i )
        if ( a[i] != b[i] )
            return static_cast< unsigned char >( a[i] ) > static_cast< unsigned char >( b[i] );
    return false;
}

std::string gScoreUpper( std::string const & text )
{
    std::string out( text );
    for ( size_t i = 0; i < out.size(); ++i )
        out[i] = static_cast< char >( Upper( out[i] ) );
    return out;
}

std::string gScoreStripColours( std::string const & text )
{
    std::string out;
    for ( size_t i = 0; i < text.size(); ++i )
    {
        // Colored.tsx CODE: 0x and six hex digits, or 0xRESETT
        if ( text[i] == '0' && i + 8 <= text.size() && text[i + 1] == 'x' )
        {
            bool code = text.compare( i + 2, 6, "RESETT" ) == 0;
            if ( !code )
            {
                code = true;
                for ( size_t k = 2; code && k < 8; ++k )
                    code = HexDigit( text[i + k] );
            }
            if ( code )
            {
                i += 7;
                continue;
            }
        }
        out += text[i];
    }
    return out;
}

std::string gScoreLatin1( std::string const & utf8 )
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
        int length = c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : c >= 0xc0 ? 2 : 1;
        unsigned int code = c & ( length == 2 ? 0x1f : length == 3 ? 0x0f : 0x07 );
        bool good = length > 1 && i + length <= utf8.size();
        for ( int k = 1; good && k < length; ++k )
        {
            unsigned char const next = utf8[i + k];
            good = ( next & 0xc0 ) == 0x80;
            code = ( code << 6 ) | ( next & 0x3f );
        }
        out += good && code < 0x100 ? char( code ) : '?';
        i += good ? length : 1;
    }
    return out;
}

std::vector< gScoreGroup > gScoreGroups( std::vector< gScoreEntry > const & players )
{
    struct ByScore
    {
        std::vector< gScoreEntry > const & players;
        bool operator()( size_t a, size_t b ) const
        {
            if ( players[a].score != players[b].score )
                return players[a].score > players[b].score;
            return gScoreNameBefore( players[a].name, players[b].name );
        }
    };
    ByScore const byScore = { players };

    // the teams in the order their first player comes; a player with no team is a team of one. A team is its id and its
    // name (hudSides.ts teamKey): in a local game every team's id is 0 (the ids are network ids)
    typedef std::pair< int, std::string > TeamKey;
    std::vector< std::vector< size_t > > teams;
    std::map< TeamKey, size_t > teamOf;
    for ( size_t i = 0; i < players.size(); ++i )
    {
        gScoreEntry const & p = players[i];
        if ( p.spectating )
            continue;
        if ( !p.hasTeam )
        {
            teams.push_back( std::vector< size_t >( 1, i ) );
            continue;
        }
        TeamKey const key( p.teamId, p.teamName );
        std::map< TeamKey, size_t >::const_iterator found = teamOf.find( key );
        if ( found == teamOf.end() )
        {
            teamOf[ key ] = teams.size();
            teams.push_back( std::vector< size_t >( 1, i ) );
        }
        else
            teams[ found->second ].push_back( i );
    }

    std::vector< gScoreGroup > groups;
    // a team game (a team takes more than one player) splits always; else the table splits by team only when a team
    // has more than one player
    bool teamGame = false;
    for ( size_t i = 0; i < players.size(); ++i )
        teamGame = teamGame || ( players[i].hasTeam && players[i].teamMax > 1 );
    bool split = teamGame;
    for ( size_t t = 0; t < teams.size(); ++t )
        split = split || teams[t].size() > 1;
    if ( !split )
    {
        gScoreGroup all;
        all.team = false;
        all.r = all.g = all.b = 0;
        all.score = 0;
        for ( size_t t = 0; t < teams.size(); ++t )
            all.players.push_back( teams[t][0] );
        std::stable_sort( all.players.begin(), all.players.end(), byScore );
        groups.push_back( all );
        return groups;
    }
    for ( size_t t = 0; t < teams.size(); ++t )
    {
        gScoreEntry const & first = players[ teams[t][0] ];
        gScoreGroup group;
        // a team of two or more has a head, in a team game every team; a player alone (on none, or outside a team game
        // on a team of one) is a plain row, placed by their own score among the teams
        group.team = first.hasTeam && ( teams[t].size() > 1 || teamGame );
        group.name = first.teamName;
        group.r = group.team ? first.teamR : first.r;
        group.g = group.team ? first.teamG : first.g;
        group.b = group.team ? first.teamB : first.b;
        group.score = 0;
        if ( group.team )
            group.score = first.teamScore;
        else
            for ( size_t i = 0; i < teams[t].size(); ++i )
                group.score += players[ teams[t][i] ].score;
        group.players = teams[t];
        std::stable_sort( group.players.begin(), group.players.end(), byScore );
        groups.push_back( group );
    }
    struct ByTeamScore
    {
        bool operator()( gScoreGroup const & a, gScoreGroup const & b ) const { return a.score > b.score; }
    };
    std::stable_sort( groups.begin(), groups.end(), ByTeamScore() );
    return groups;
}

float gScoreUnit( float width )
{
    return std::max( .8f, std::min( 1.25f, .000651f * width ) );
}

namespace
{
// faces.css: --ink, --ink-rest, --ink-quiet; --hairline and --cell-line are this colour at .3 and .38
int const INK = 0xf2f4f7, INK_REST = 0xb3bfcf, INK_QUIET = 0x8995a6, LINE = 0x8e9cb0;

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

//! a border's width as the browser draws it: whole pixels, at least one
float Border( float w )
{
    return std::max( 1.f, std::floor( w ) );
}

//! a line box: how far it reaches above and below the baseline
struct Box
{
    float above, below;

    Box(): above( 0 ), below( 0 ) {}
    Box( float a, float b ): above( a ), below( b ) {}

    void Add( Box const & o )
    {
        above = std::max( above, o.above );
        below = std::max( below, o.below );
    }
    float Height() const { return above + below; }
};

class Lay
{
public:
    Lay( gScoreFontMetrics const & font, gScoreMeasure const & measure, float u, gScoreLayout & out ): font_( font ), measure_( measure ), u_( u ), out_( out ) {}

    //! text at a size in u: its line box at line-height normal
    Box Line( float size ) const
    {
        float const px = size * u_;
        return Box( std::floor( font_.ascent * px + .5f ), std::floor( font_.descent * px + .5f ) );
    }

    gScoreText Text( std::string const & text, float size, float spacing, bool bold, int rgb, float alpha = 1 ) const
    {
        gScoreText t;
        t.text = text;
        t.size = size * u_;
        t.spacing = spacing;
        t.bold = bold;
        t.tabular = true;
        t.x = t.baseline = 0;
        t.rgb = rgb;
        t.alpha = alpha;
        t.clip = 1e9f;
        return t;
    }

    float Width( gScoreText const & t ) const
    {
        return t.text.empty() ? 0 : measure_( t );
    }

    void Put( gScoreText t, float x, float baseline, float clip = 1e9f )
    {
        t.x = x;
        t.baseline = baseline;
        t.clip = clip;
        out_.texts.push_back( t );
    }

    //! a run whose right end is at x
    void PutRight( gScoreText const & t, float x, float baseline )
    {
        Put( t, x - Width( t ), baseline );
    }

    void Rect( float x, float y, float w, float h, int rgb, float alpha )
    {
        gScoreRect const r = { x, y, w, h, rgb, alpha };
        out_.rects.push_back( r );
    }

    float U( float v ) const { return v * u_; }

    gScoreFontMetrics const & font_;
    gScoreMeasure const & measure_;
    float u_;
    gScoreLayout & out_;
};
}

gScoreLayout gScoreLay( gScoreTable const & table, gScoreWords const & words, float W, float H, gScoreFontMetrics const & font, gScoreMeasure const & measure )
{
    gScoreLayout out;
    float const u = gScoreUnit( W );
    Lay lay( font, measure, u, out );

    // .gameframe > .sc: the box, its border and its padding (22 28 18 32)
    out.x = lay.U( 40 );
    out.y = std::floor( .034f * H * 64 + .5f ) / 64;
    out.w = std::min( lay.U( 760 ), W - lay.U( 80 ) );
    float const maxH = H - .068f * H;
    float const left = out.x + 1 + lay.U( 32 );
    float const width = out.w - 2 - lay.U( 60 );
    float const right = left + width;
    float y = out.y + 1 + lay.U( 22 );
    // the box's ground and border first: their height is known at the end
    out.rects.push_back( gScoreRect() );
    for ( int i = 0; i < 4; ++i )
        out.rects.push_back( gScoreRect() );

    // .sc-tabs: MATCH alone (the other tabs are the platform's boards), on the hairline, its 2u ink rule over it
    {
        gScoreText const tab = lay.Text( gScoreUpper( words.match ), 18, .09f, true, INK );
        Box const line = lay.Line( 18 );
        float const rule = Border( lay.U( 2 ) );
        float const tabH = lay.U( 18 ) + lay.U( 12 ) + rule;
        lay.Put( tab, left, y + ( lay.U( 18 ) - line.Height() ) * .5f + line.above );
        lay.Rect( left, y + tabH - 1, width, 1, LINE, .3f );
        lay.Rect( left, y + tabH - rule, lay.Width( tab ), rule, INK, 1 );
        y += tabH + lay.U( 14 );
    }

    std::vector< gScoreGroup > const groups = gScoreGroups( table.players );
    size_t count = 0;
    for ( size_t i = 0; i < groups.size(); ++i )
        count += groups[i].players.size();

    // .sc-sub: the room, and the players on the right
    {
        Box const line = lay.Line( 16 );
        float const baseline = y + line.above;
        gScoreText const players = lay.Text( gScoreUpper( Number( int( count ) ) + " " + ( count == 1 ? words.onePlayer : words.players ) ), 16, .08f, false, INK_QUIET );
        float const playersX = right - lay.Width( players );
        lay.Put( lay.Text( gScoreUpper( table.room ), 16, .08f, true, INK_REST ), left, baseline, playersX - lay.U( 22 ) );
        lay.Put( players, playersX, baseline );
        y += line.Height() + lay.U( 14 );
    }

    // the columns: SCORE, DEATHS and PING as wide as their widest text, each 16u from the one before
    gScoreText const heads[3] = {
        lay.Text( gScoreUpper( words.score ), 14, .1f, true, INK_REST ),
        lay.Text( gScoreUpper( words.deaths ), 14, .1f, false, INK_QUIET ),
        lay.Text( gScoreUpper( words.ping ), 14, .1f, false, INK_QUIET ) };
    // the sorted head's mark: a 5u square 6u after it
    float const mark = lay.U( 6 ) + lay.U( 5 );
    float content[3] = { lay.Width( heads[0] ) + mark, lay.Width( heads[1] ), lay.Width( heads[2] ) };
    for ( size_t gi = 0; gi < groups.size(); ++gi )
    {
        gScoreGroup const & group = groups[gi];
        if ( group.team )
            content[0] = std::max( content[0], lay.Width( lay.Text( Number( group.score ), 30, 0, true, INK ) ) );
        for ( size_t i = 0; i < group.players.size(); ++i )
        {
            gScoreEntry const & p = table.players[ group.players[i] ];
            content[0] = std::max( content[0], lay.Width( lay.Text( Number( p.score ), 22, 0, true, INK ) ) );
            content[1] = std::max( content[1], lay.Width( lay.Text( Number( p.deaths ), 20, 0, false, INK_REST ) ) );
            content[2] = std::max( content[2], lay.Width( lay.Text( Number( p.ping ), 20, 0, false, INK_REST ) ) );
        }
    }
    float columnRight[3];
    columnRight[2] = right;
    columnRight[1] = columnRight[2] - content[2] - lay.U( 16 );
    columnRight[0] = columnRight[1] - content[1] - lay.U( 16 );
    float const whoRight = columnRight[0] - content[0] - lay.U( 16 );
    float const whoX = left + lay.U( 56 );

    // the heads: PLAYER over the place and the player, the others on the right of their columns
    {
        Box const line = lay.Line( 14 );
        float const baseline = y + line.above;
        lay.Put( lay.Text( gScoreUpper( words.player ), 14, .1f, false, INK_QUIET ), left, baseline );
        lay.PutRight( heads[0], columnRight[0] - mark, baseline );
        // vertical-align: middle, the square's middle half an x height over the baseline
        float const middle = baseline - font.xHeight * lay.U( 14 ) * .5f;
        lay.Rect( columnRight[0] - lay.U( 5 ), middle - lay.U( 5 ) * .5f, lay.U( 5 ), lay.U( 5 ), INK_REST, 1 );
        lay.PutRight( heads[1], columnRight[1], baseline );
        lay.PutRight( heads[2], columnRight[2], baseline );
        y += line.Height() + lay.U( 10 );
    }

    // the cells' line boxes: each cell's text on the cell's own strut (20u), centred on its row
    Box const strut = lay.Line( 20 );
    // the swatch: 20u, 3u under the baseline
    Box const swatch( lay.U( 17 ), lay.U( 3 ) );

    int place = 0;
    for ( size_t gi = 0; gi < groups.size(); ++gi )
    {
        gScoreGroup const & group = groups[gi];
        if ( group.team )
        {
            // .sc-teamhead: 52u, no rule; after other rows (a team's or a player's alone) 18u more above it
            float const padTop = gi > 0 ? lay.U( 18 ) : 0;
            Box who = strut;
            who.Add( lay.Line( 19 ) );
            who.Add( lay.Line( 14 ) );
            who.Add( swatch );
            Box score = strut;
            score.Add( lay.Line( 30 ) );
            float const height = std::max( lay.U( 52 ), padTop + std::max( who.Height(), score.Height() ) );
            float const inner = height - padTop;
            float const whoBase = y + padTop + ( inner - who.Height() ) * .5f + who.above;
            float const scoreBase = y + padTop + ( inner - score.Height() ) * .5f + score.above;
            lay.Rect( whoX, whoBase - swatch.above, lay.U( 20 ), lay.U( 20 ), Swatch( group.r, group.g, group.b ), 1 );
            gScoreText const name = lay.Text( gScoreUpper( group.name ), 19, .1f, true, gFeedReadable( Swatch( group.r, group.g, group.b ) ) );
            gScoreText const members = lay.Text( gScoreUpper( Number( int( group.players.size() ) ) + " " + ( group.players.size() == 1 ? words.onePlayer : words.players ) ), 14, .08f, false, INK_QUIET );
            float const nameX = whoX + lay.U( 20 ) + lay.U( 12 );
            float const nameClip = std::max( nameX, whoRight - lay.U( 14 ) - lay.Width( members ) );
            lay.Put( name, nameX, whoBase, nameClip );
            lay.Put( members, std::min( nameX + lay.Width( name ), nameClip ) + lay.U( 14 ), whoBase );
            lay.PutRight( lay.Text( Number( group.score ), 30, 0, true, INK ), columnRight[0], scoreBase );
            y += height;
        }

        for ( size_t i = 0; i < group.players.size(); ++i )
        {
            gScoreEntry const & p = table.players[ group.players[i] ];
            ++place;
            bool const you = p.local && !p.bot;
            bool const dead = !p.alive;
            Box rank = strut, who = strut, score = strut, number = strut;
            rank.Add( lay.Line( 17 ) );
            who.Add( lay.Line( 23 ) );
            who.Add( swatch );
            who.Add( lay.Line( 14 ) );
            score.Add( lay.Line( 22 ) );
            float const height = std::max( lay.U( 44 ), std::max( std::max( rank.Height(), who.Height() ), score.Height() ) );
            // the player's own row: a ground a step lighter; every row a hairline over it
            if ( you )
                lay.Rect( left, y, width, height, INK, .06f );
            lay.Rect( left, y, width, 1, LINE, .3f );
            lay.Put( lay.Text( Number( place ), 17, 0, false, INK_QUIET ), left + lay.U( 12 ), y + ( height - rank.Height() ) * .5f + rank.above );

            float const whoBase = y + ( height - who.Height() ) * .5f + who.above;
            // waiting to respawn: the swatch faded, the name quiet
            int const own = p.drawRgb >= 0 ? p.drawRgb : Swatch( p.r, p.g, p.b );
            lay.Rect( whoX, whoBase - swatch.above, lay.U( 20 ), lay.U( 20 ), own, dead ? .3f : 1 );
            // the name in its cycle's colour, as the game feed draws it (gHudFeed.cpp Sides::Colour) and as the swatch;
            // without one, a team with a head gives its colour, a player alone keeps their own; waiting to respawn, the
            // colour faded
            int const nameRgb = gFeedReadable( p.drawRgb >= 0 || !group.team ? own : Swatch( group.r, group.g, group.b ) );
            gScoreText const name = lay.Text( p.name, 23, .01f, you, nameRgb, dead ? .5f : 1 );
            float const nameX = whoX + lay.U( 20 ) + lay.U( 12 );
            if ( p.local || p.bot )
            {
                gScoreText const tag = lay.Text( gScoreUpper( p.bot ? words.bot : words.you ), 14, .08f, false, INK_QUIET );
                float const nameClip = std::max( nameX, whoRight - lay.U( 14 ) - lay.Width( tag ) );
                lay.Put( name, nameX, whoBase, nameClip );
                lay.Put( tag, std::min( nameX + lay.Width( name ), nameClip ) + lay.U( 14 ), whoBase );
            }
            else
                lay.Put( name, nameX, whoBase, whoRight );

            lay.PutRight( lay.Text( Number( p.score ), 22, 0, true, INK ), columnRight[0], y + ( height - score.Height() ) * .5f + score.above );
            float const numberBase = y + ( height - number.Height() ) * .5f + number.above;
            lay.PutRight( lay.Text( Number( p.deaths ), 20, 0, false, INK_REST ), columnRight[1], numberBase );
            lay.PutRight( lay.Text( Number( p.ping ), 20, 0, false, INK_REST ), columnRight[2], numberBase );
            y += height;
        }
    }

    // the box: as tall as its rows, at most the window less 6.8vh; the rows past it are hidden
    out.h = std::min( maxH, y + lay.U( 18 ) + 1 - out.y );
    out.clipTop = out.y + 1;
    out.clipBottom = out.y + out.h - 1;
    gScoreRect const ground = { out.x, out.y, out.w, out.h, 0x080b10, .9f };
    out.rects[0] = ground;
    gScoreRect const borders[4] = {
        { out.x, out.y, out.w, 1, LINE, .38f },
        { out.x, out.y + out.h - 1, out.w, 1, LINE, .38f },
        { out.x, out.y + 1, 1, out.h - 2, LINE, .38f },
        { out.x + out.w - 1, out.y + 1, 1, out.h - 2, LINE, .38f } };
    for ( int i = 0; i < 4; ++i )
        out.rects[ 1 + i ] = borders[i];

    // past the box's foot: the rects cut there, a text whose baseline is past it left out
    std::vector< gScoreRect > rects;
    for ( size_t i = 0; i < out.rects.size(); ++i )
    {
        gScoreRect r = out.rects[i];
        if ( i > 4 )
            r.h = std::min( r.h, out.clipBottom - r.y );
        if ( r.h > 0 )
            rects.push_back( r );
    }
    out.rects.swap( rects );
    std::vector< gScoreText > texts;
    for ( size_t i = 0; i < out.texts.size(); ++i )
        if ( out.texts[i].baseline <= out.clipBottom )
            texts.push_back( out.texts[i] );
    out.texts.swap( texts );
    return out;
}
