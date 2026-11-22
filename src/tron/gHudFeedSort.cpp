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

/* The game feed's sorter: see gHudFeedSort.h. The patterns and the words are sort.ts' EVENTS and the page's English
   catalogue (web/page/src/i18n/en/social.ts "social.event.*"); keep the three in step. A line is sorted once, when it
   comes, never per frame. */

#include "gHudFeedSort.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <regex>

namespace
{
bool IsHex( char c )
{
    return ( c >= '0' && c <= '9' ) || ( c >= 'a' && c <= 'f' ) || ( c >= 'A' && c <= 'F' );
}

//! the length of the colour code at raw[at] (0xRRGGBB or 0xRESETT), 0 for none; `colour` gets its colour, -1 for a reset
size_t CodeAt( std::string const & raw, size_t at, int & colour )
{
    if ( at + 8 > raw.size() || raw[at] != '0' || raw[at + 1] != 'x' )
        return 0;
    if ( raw.compare( at + 2, 6, "RESETT" ) == 0 )
    {
        colour = -1;
        return 8;
    }
    for ( size_t i = 2; i < 8; ++i )
        if ( !IsHex( raw[at + i] ) )
            return 0;
    colour = int( std::strtol( raw.substr( at + 2, 6 ).c_str(), NULL, 16 ) );
    return 8;
}

// JavaScript's \s, as far as the game's bytes have it
bool IsSpace( char c )
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

enum Role { Role_None, Role_Kill, Role_Fault, Role_Death };

//! the words said: a text of the page's catalogue with its name slots {a} {b} {c} left in place
typedef std::string ( *Said )( std::smatch const & m );

struct Rule
{
    char const * pattern;
    Said said;
    int pointsGroup; // 0: no points
    int sign;
    Role role;
};

std::string Number( std::string const & digits )
{
    return std::to_string( std::strtoll( digits.c_str(), NULL, 10 ) );
}

std::string Zone( std::smatch const & m )
{
    std::string const kind = m[2].str();
    if ( kind == "death" )
        return "{a} hit a death zone";
    if ( kind == "team death" )
        return "{a} hit a team death zone";
    if ( kind == "rubber" )
        return "{a} hit a rubber zone";
    return "{a} hit a blast zone";
}

std::string TimeLeft( std::smatch const & m )
{
    return m[1].str() + " left";
}

// the important things that happen in a round, in the game's own words (sort.ts EVENTS, in its order: the first
// pattern that matches wins). Scoring is the point of the room, so every line that moves a score is one
#define SAY( words ) []( std::smatch const & ) { return std::string( words ); }
Rule const RULES[] = {
    { "^(.+) core dumped teammate (.+)! Boo!", SAY( "{a} core dumped teammate {b}" ), 0, 1, Role_Kill },
    { "^(.+) core dumped (.+) for (-?\\d+) points?\\.$", SAY( "{a} core dumped {b}" ), 3, 1, Role_Kill },
    { "^(.+) core dumped (.+)\\.$", SAY( "{a} core dumped {b}" ), 0, 1, Role_Kill },
    { "^(.+) got (-?\\d+) points? for core dumping an AI player\\.$", SAY( "{a} core dumped a bot" ), 2, 1, Role_None },
    // the victim's side of a kill: folded into the kill (gFeedAppend), a line of its own only when no kill of that
    // player came just before
    { "^(.+) lost (-?\\d+) points? since it caused a general protection fault\\.$", SAY( "{a} was core dumped" ), 2, -1, Role_Fault },
    { "^(.+) shot (.+) for (-?\\d+) points?\\.$", SAY( "{a} shot {b}" ), 3, 1, Role_Kill },
    { "^(.+) got (.+) with a death shot for (-?\\d+) points?\\.$", SAY( "{a} got {b} with a death shot" ), 3, 1, Role_Kill },
    { "^(.+) self destructed and blasted (.+) for (-?\\d+) points?\\.$", SAY( "{a} blasted {b}" ), 3, 1, Role_Kill },
    { "^(.+) shot itself in the foot and lost (-?\\d+) points?\\.$", SAY( "{a} shot itself" ), 2, -1, Role_Death },
    { "^(.+) committed suicide and lost (-?\\d+) points?\\.$", SAY( "{a} crashed" ), 2, -1, Role_Death },
    { "^(.+) committed suicide\\.$", SAY( "{a} crashed" ), 0, 1, Role_Death },
    { "^(.+) lost (-?\\d+) points? for trying to escape from the game grid\\.$", SAY( "{a} hit the rim" ), 2, -1, Role_Death },
    { "^(.+) exploded on an? (death|team death|rubber|blast)zone and lost (-?\\d+) points?\\.$", &Zone, 3, -1, Role_Death },
    { "^(.+) was smitten by an administrator\\.$", SAY( "{a} was taken out by an admin" ), 0, 1, Role_Death },
    { "^(.+) has been hugged by an administrator and got (-?\\d+) points?\\.$", SAY( "{a} was given points by an admin" ), 2, 1, Role_None },
    { "^(.+) has been slapped by an administrator and lost (-?\\d+) points?\\.$", SAY( "{a} lost points to an admin" ), 2, -1, Role_None },
    { "^(.+) (?:was|were) awarded (-?\\d+) points? for conquering (.+)'s base\\.$", SAY( "{a} conquered {c}'s base" ), 2, 1, Role_None },
    { "^(.+) was awarded (-?\\d+) points? for conquering the enemy base\\.$", SAY( "{a} conquered the base" ), 2, 1, Role_None },
    { "^(.+) was awarded (-?\\d+) points? for holding the base\\.$", SAY( "{a} held the base" ), 2, 1, Role_None },
    { "^(.+) lost (-?\\d+) points? for being too defensive\\.$", SAY( "{a} was too defensive" ), 2, -1, Role_None },
    { "^(.+) was awarded (-?\\d+) points? for capturing the enemies flag\\.$", SAY( "{a} captured the flag" ), 2, 1, Role_None },
    { "^(.+) was eradicated by its collapsing zone\\.$", SAY( "{a} went down with its zone" ), 0, 1, Role_None },
    { "^(.+)'s zone collapses harmlessly", SAY( "{a}'s zone collapsed" ), 0, 1, Role_None },
    { "^(.+) was awarded (-?\\d+) points? for hitting the instant win zone\\.$", SAY( "{a} reached the win zone" ), 2, 1, Role_None },
    { "^(.+) was awarded (-?\\d+) points? for winning the race\\.$", SAY( "{a} won the race" ), 2, 1, Role_None },
    { "^(.+) was awarded (-?\\d+) points? for being last active team\\.$", SAY( "{a} won the round" ), 2, 1, Role_None },
    { "^(.+) was awarded (-?\\d+) points? for winning the round\\.$", SAY( "{a} won the round" ), 2, 1, Role_None },
    { "^(.+) got (-?\\d+) points? for surviving\\.$", SAY( "{a} survived" ), 2, 1, Role_None },
    { "^(.+) Wins (-?\\d+) points? for being The King of the Hill", SAY( "{a} held the hill" ), 2, 1, Role_None },
    // any other score the room gives or takes, in its own words after the name
    { "^(.+?) (?:got|was awarded|were awarded) (-?\\d+) points? for (.+?)\\.?$", []( std::smatch const & m ) { return "{a} " + m[3].str(); }, 2, 1, Role_None },
    { "^(.+?) lost (-?\\d+) points? for (.+?)\\.?$", []( std::smatch const & m ) { return "{a} " + m[3].str(); }, 2, -1, Role_None },
    { "^Go \\(round (\\d+) of (\\d+)\\)!$", []( std::smatch const & m ) { return "Round " + Number( m[1].str() ) + " of " + Number( m[2].str() ); }, 0, 1, Role_None },
    { "^Go \\(extra round", SAY( "Extra round: whoever takes the lead wins" ), 0, 1, Role_None },
    // a match total, not points granted: no points
    { "^Overall Winner: (.+?) (with -?\\d+ points?|after .+)\\.?$", SAY( "{a} won the match" ), 0, 1, Role_None },
    { "^Resetting scores\\.\\.\\.$", SAY( "New match" ), 0, 1, Role_None },
    { "^(Ten seconds|30 seconds|One minute|Two minutes|Five minutes|Ten minutes) left!$", &TimeLeft, 0, 1, Role_None },
};
#undef SAY
size_t const RULE_COUNT = sizeof( RULES ) / sizeof( RULES[0] );

std::vector< std::regex > const & Patterns()
{
    static std::vector< std::regex > patterns;
    if ( patterns.empty() )
        for ( size_t i = 0; i < RULE_COUNT; ++i )
            patterns.push_back( std::regex( RULES[i].pattern, std::regex::ECMAScript | std::regex::optimize ) );
    return patterns;
}

// the points as a whole number, held in an int
int Points( std::string const & digits )
{
    double const v = std::strtod( digits.c_str(), NULL );
    return int( std::max( -1e9, std::min( 1e9, v ) ) );
}
}

std::string gFeedStripCodes( std::string const & raw )
{
    std::string plain;
    plain.reserve( raw.size() );
    for ( size_t i = 0; i < raw.size(); )
    {
        int colour;
        size_t const code = CodeAt( raw, i, colour );
        if ( code )
            i += code;
        else
            plain += raw[i++];
    }
    return plain;
}

std::vector< gFeedRun > gFeedRuns( std::string const & raw )
{
    std::vector< gFeedRun > runs;
    int colour = -1;
    size_t last = 0;
    for ( size_t i = 0; i < raw.size(); )
    {
        int next;
        size_t const code = CodeAt( raw, i, next );
        if ( !code )
        {
            ++i;
            continue;
        }
        if ( i > last )
        {
            gFeedRun const run = { raw.substr( last, i - last ), colour };
            runs.push_back( run );
        }
        colour = next;
        i += code;
        last = i;
    }
    if ( last < raw.size() )
    {
        gFeedRun const run = { raw.substr( last ), colour };
        runs.push_back( run );
    }
    return runs;
}

std::string gFeedRawRange( std::string const & raw, size_t start, size_t end )
{
    size_t plain = 0;
    long from = -1;
    for ( size_t i = 0; i < raw.size(); )
    {
        int colour;
        size_t const code = CodeAt( raw, i, colour );
        if ( code )
        {
            if ( from < 0 && plain == start )
                from = long( i );
            i += code;
            continue;
        }
        if ( plain == start && from < 0 )
            from = long( i );
        if ( plain == end )
        {
            size_t const first = from < 0 ? 0 : size_t( from );
            return raw.substr( first, i - first );
        }
        ++plain;
        ++i;
    }
    return from < 0 ? std::string() : raw.substr( size_t( from ) );
}

bool gFeedSort( std::string const & line, double at, gFeedEvent & event )
{
    std::string raw( line );
    while ( !raw.empty() && IsSpace( raw[ raw.size() - 1 ] ) )
        raw.erase( raw.size() - 1 );
    std::string const full = gFeedStripCodes( raw );
    size_t lead = 0;
    while ( lead < full.size() && IsSpace( full[lead] ) )
        ++lead;
    std::string const text = full.substr( lead );
    if ( text.empty() || text.size() > gFeedSortMaxText )
        return false;

    std::vector< std::regex > const & patterns = Patterns();
    for ( size_t r = 0; r < RULE_COUNT; ++r )
    {
        std::smatch m;
        try
        {
            if ( !std::regex_search( text, m, patterns[r] ) )
                continue;
        }
        catch ( std::regex_error const & )
        {
            // a pattern the library could not run on this line (its limits): no event
            return false;
        }
        Rule const & rule = RULES[r];
        event = gFeedEvent();
        event.at = at;

        // the said text as parts: each {a} {b} {c} the group's name in its colours, the words between
        std::string const said = rule.said( m );
        size_t last = 0;
        for ( size_t i = 0; i + 2 < said.size(); ++i )
        {
            if ( said[i] != '{' || said[i + 2] != '}' || said[i + 1] < 'a' || said[i + 1] > 'c' )
                continue;
            if ( i > last )
            {
                gFeedPart const words = { said.substr( last, i - last ), false, std::vector< gFeedRun >() };
                event.parts.push_back( words );
            }
            size_t const g = size_t( said[i + 1] - 'a' + 1 );
            gFeedPart name = { std::string(), true, std::vector< gFeedRun >() };
            if ( g < m.size() && m[g].matched )
            {
                size_t const start = lead + size_t( m.position( g ) );
                name.text = m[g].str();
                name.runs = gFeedRuns( gFeedRawRange( raw, start, start + size_t( m.length( g ) ) ) );
            }
            event.parts.push_back( name );
            last = i + 3;
            i += 2;
        }
        if ( last < said.size() )
        {
            gFeedPart const words = { said.substr( last ), false, std::vector< gFeedRun >() };
            event.parts.push_back( words );
        }

        if ( rule.pointsGroup )
        {
            event.hasPoints = true;
            event.points = Points( m[ rule.pointsGroup ].str() ) * rule.sign;
        }
        if ( rule.role == Role_Kill )
            event.victim = m[2].str();
        else if ( rule.role == Role_Fault )
            event.fault = m[1].str();
        else if ( rule.role == Role_Death )
            event.death = m[1].str();
        return true;
    }
    return false;
}

// how far back, and how soon after, a victim's line finds its kill (the game prints the two one after the other)
static size_t const sg_foldBack = 4;
static double const sg_foldSeconds = 2;

void gFeedAppend( std::vector< gFeedEvent > & list, gFeedEvent const & event, size_t keep )
{
    static int ids = 0;
    if ( !event.fault.empty() && event.hasPoints )
    {
        for ( size_t i = list.size(); i > 0 && i + sg_foldBack > list.size(); --i )
        {
            gFeedEvent & kill = list[i - 1];
            if ( kill.victim == event.fault && !kill.hasVictimPoints && event.at - kill.at < sg_foldSeconds )
            {
                kill.hasVictimPoints = true;
                kill.victimPoints = event.points;
                kill.id = ++ids;
                return;
            }
        }
    }
    list.push_back( event );
    list.back().id = ++ids;
    if ( keep > 0 && list.size() > keep )
        list.erase( list.begin(), list.begin() + ( list.size() - keep ) );
}

std::string gFeedPointsText( int points )
{
    return ( points < 0 ? "-" : "+" ) + std::to_string( points < 0 ? -long( points ) : long( points ) );
}

int gFeedChannel15( int value )
{
    return std::max( 0, std::min( 15, value ) ) * 17;
}

int gFeedReadable( int rgb )
{
    double const readLuma = 96;
    int const c[3] = { ( rgb >> 16 ) & 255, ( rgb >> 8 ) & 255, rgb & 255 };
    int const ink[3] = { 242, 244, 247 };
    double const luma = .2126 * c[0] + .7152 * c[1] + .0722 * c[2];
    if ( luma >= readLuma )
        return rgb;
    double const t = ( readLuma - luma ) / ( .2126 * ink[0] + .7152 * ink[1] + .0722 * ink[2] - luma );
    int out = 0;
    for ( int i = 0; i < 3; ++i )
        out = ( out << 8 ) | int( std::floor( c[i] + ( ink[i] - c[i] ) * t + .5 ) );
    return out;
}
