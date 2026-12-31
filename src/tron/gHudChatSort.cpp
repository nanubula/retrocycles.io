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

/* The chat lines' sorter and layout: see gHudChatSort.h. The patterns and the words are sort.ts' PRESENCE and NOISE
   and the page's English catalogue (web/page/src/i18n/en/social.ts "social.presence.*", "social.chat.tag.*"); the
   events are gHudFeedSort's. Keep them in step. A line is sorted once, when it comes, and laid out when the lines
   shown change, never per frame. */

#include "gHudChatSort.h"
#include "tUtf8.h"

#include <algorithm>
#include <cctype>
#include <regex>

namespace
{
// JavaScript's \s, as far as the game's bytes have it
bool IsSpace( char c )
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

// the server's own words for the team and the spectators (language "player_team_message", "player_spectator_message")
char const * const TEAMMATES = "Teammates";
char const * const SPECTATORS = "Spectators";

//! who came and went (sort.ts PRESENCE, in its order); a rule without words drops the line
struct Presence
{
    char const * pattern;
    char const * said; // NULL: the line is left out
};
Presence const PRESENCE[] = {
    { "^(.+) entered the game\\.$", "{a} joined" },
    { "^(.+) entered as spectator\\.$", "{a} joined to watch" },
    { "^Spectator (.+) left\\.$", "{a} left" },
    { "^(.+) left the game\\.$", "{a} left" },
    { "^(.+) will be renamed to (.+)\\.$", NULL },
    { "^(.+) (?:has been )?renamed to (.+)\\.$", "{a} is now {b}" },
    // the teams: who plays for which, from when, and a wish the server does not allow yet (the AI team's are left out)
    { "^(.+) (?:left|(?:now )?plays for|founded) AI team\\.$", NULL },
    { "^(.+) wants to play for (.+) on the next respawn\\.$", "{a} plays for {b} from the next round" },
    { "^(.+) still wants to play for (.+), but isn't currently allowed to\\.$", "{a} wants to play for {b} but cannot yet" },
    { "^(.+) wants to leave (.+) on the next respawn\\.$", "{a} leaves {b} after this round" },
    { "^(.+) does not want to play next round\\.$", "{a} stops playing after this round" },
    { "^(.+) (?:now )?plays for (.+)\\.$", "{a} plays for {b}" },
    { "^(.+) switches from (.+) to (.+)\\.$", "{a} changed from {b} to {c}" },
    { "^(.+) founded (.+)\\.$", "{a} made the team {b}" },
    { "^(.+) left (Team .+|.+ team)\\.$", "{a} left {b}" },
    { "^(.+) cannot currently create a new team\\.$", "{a} cannot make a new team now" },
    { "^(.+) cannot currently join (.+)\\.$", "{a} cannot join {b} now" },
};
size_t const PRESENCE_COUNT = sizeof( PRESENCE ) / sizeof( PRESENCE[0] );

// the game's bookkeeping, left out (sort.ts NOISE): setting echoes, the grid being made, the chat wait, a leaver's score,
// the network statistics
char const * const NOISE[] = {
    " changed from .* to .*\\.$",
    "^Unknown command",
    "^(Creating|Deleting) (grid|objects)\\.\\.\\.$",
    "^done!$",
    "^Resetting scores and starting new match after this round\\.$",
    "^(.+) was discarded with -?\\d+ points?\\.$",
    "^Waiting up to \\d+ seconds for .+ to finish chatting\\.$",
    "^Final Scores:$",
    "^Timestamp: ",
    "^Clearing delayed commands",
    "^Watching .+$",
    "^Time:\\s+[0-9.]+ seconds",
    "^(Sent|Received):\\s+[0-9]+ bytes in [0-9]+ packets",
    "^(Team|Player):\\s",
};
size_t const NOISE_COUNT = sizeof( NOISE ) / sizeof( NOISE[0] );

std::vector< std::regex > const & PresencePatterns()
{
    static std::vector< std::regex > patterns;
    if ( patterns.empty() )
        for ( size_t i = 0; i < PRESENCE_COUNT; ++i )
            patterns.push_back( std::regex( PRESENCE[i].pattern, std::regex::ECMAScript | std::regex::optimize ) );
    return patterns;
}

std::vector< std::regex > const & NoisePatterns()
{
    static std::vector< std::regex > patterns;
    if ( patterns.empty() )
    {
        for ( size_t i = 0; i < NOISE_COUNT; ++i )
            patterns.push_back( std::regex( NOISE[i], std::regex::ECMAScript | std::regex::optimize ) );
        // "Unknown command" in any case (sort.ts /i)
        patterns[1] = std::regex( NOISE[1], std::regex::ECMAScript | std::regex::icase );
    }
    return patterns;
}

//! the said text as parts: each {a} {b} the group's name in its colours, the words between (sort.ts pieces)
std::vector< gFeedPart > Parts( std::string const & said, std::smatch const & m, std::string const & raw, size_t lead )
{
    std::vector< gFeedPart > parts;
    size_t last = 0;
    for ( size_t i = 0; i + 2 < said.size(); ++i )
    {
        if ( said[i] != '{' || said[i + 2] != '}' || said[i + 1] < 'a' || said[i + 1] > 'c' )
            continue;
        if ( i > last )
        {
            gFeedPart const words = { said.substr( last, i - last ), false, std::vector< gFeedRun >() };
            parts.push_back( words );
        }
        size_t const g = size_t( said[i + 1] - 'a' + 1 );
        gFeedPart name = { std::string(), true, std::vector< gFeedRun >() };
        if ( g < m.size() && m[g].matched )
        {
            size_t const start = lead + size_t( m.position( g ) );
            name.text = m[g].str();
            name.runs = gFeedRuns( gFeedRawRange( raw, start, start + size_t( m.length( g ) ) ) );
        }
        parts.push_back( name );
        last = i + 3;
        i += 2;
    }
    if ( last < said.size() )
    {
        gFeedPart const words = { said.substr( last ), false, std::vector< gFeedRun >() };
        parts.push_back( words );
    }
    return parts;
}

//! a colour as the page draws it on the strip: a run without a code takes the line's
int Colour( int run, int line )
{
    return run < 0 ? line : gFeedReadable( run );
}

void AddSpan( std::vector< gChatSpan > & spans, std::string const & gameText, int colour, gChatStyle style, float spacing, bool margin = false )
{
    if ( gameText.empty() )
        return;
    gChatSpan const span = { tUtf8ToLatin1( gameText ), colour, style, spacing, margin };
    spans.push_back( span );
}

void AddRuns( std::vector< gChatSpan > & spans, std::vector< gFeedRun > const & runs, int colour, gChatStyle style, float spacing )
{
    for ( size_t i = 0; i < runs.size(); ++i )
        AddSpan( spans, runs[i].text, Colour( runs[i].colour, colour ), style, spacing );
}

//! the points as the page writes them after a name or at the line's end: a space, then the signed figure with a true minus
void AddPoints( std::vector< gChatSpan > & spans, int points )
{
    std::string figure = gFeedPointsText( points );
    if ( points < 0 )
        figure[0] = 0x7f;
    AddSpan( spans, " " + figure, points < 0 ? gChatInkRest : gChatInk, points < 0 ? gChatStyle_Loss : gChatStyle_Points, .02f, true );
}
}

void gChatSortChat( std::string const & line, std::string const & name, bool local, double at, gChatLine & out )
{
    out = gChatLine();
    out.at = at;
    out.local = local;
    out.name = name;
    std::string const text = gFeedStripCodes( line );
    bool const named = !name.empty() && text.compare( 0, name.size(), name ) == 0;
    // "* name text *": a /me line (ePlayer.cpp se_ChatMe), the whole line is the message
    std::string const action = "* " + name + " ";
    if ( !named && !name.empty() && text.compare( 0, action.size(), action ) == 0 )
    {
        out.kind = gChat_Say;
        out.me = true;
        out.nameRuns = gFeedRuns( gFeedRawRange( line, 2, 2 + name.size() ) );
        out.message = gFeedRuns( gFeedRawRange( line, 0 ) );
        return;
    }
    if ( named )
        out.nameRuns = gFeedRuns( gFeedRawRange( line, 0, name.size() ) );
    else
    {
        gFeedRun const run = { name, -1 };
        out.nameRuns.push_back( run );
    }
    out.kind = gChat_Say;
    // the message from plain offset `start`: as written, colours included
    size_t start = 0;
    if ( named )
    {
        std::string const rest = text.substr( name.size() );
        size_t const arrow = rest.find( " --> " );
        size_t colon = std::string::npos;
        if ( rest.compare( 0, 2, ": " ) == 0 )
            start = name.size() + 2;
        else if ( arrow != std::string::npos && ( colon = rest.find( ": ", arrow + 5 ) ) != std::string::npos )
        {
            std::string const target = rest.substr( arrow + 5, colon - arrow - 5 );
            start = name.size() + colon + 2;
            out.kind = gChat_Team;
            if ( target == TEAMMATES )
                out.to = "team";
            else if ( target == SPECTATORS )
                out.to = "spectators";
            else
            {
                // "name (Team gold) --> Team blue: " another team; "name --> other: " a whisper
                out.to = target;
                if ( arrow == 0 )
                {
                    out.kind = gChat_Whisper;
                    out.toRuns = gFeedRuns( gFeedRawRange( line, name.size() + arrow + 5, name.size() + colon ) );
                }
            }
        }
        else
        {
            size_t skip = rest.compare( 0, 1, ":" ) == 0 ? 1 : 0;
            while ( skip < rest.size() && IsSpace( rest[skip] ) )
                ++skip;
            start = name.size() + skip;
        }
    }
    out.message = gFeedRuns( gFeedRawRange( line, start ) );
}

gChatLine gChatOfEvent( gFeedEvent const & event )
{
    gChatLine line;
    line.kind = gChat_Event;
    line.event = event;
    line.at = event.at;
    return line;
}

bool gChatSortDirect( std::string const & line, double at, gChatLine & out )
{
    static char const code[] = "0xff8cff";
    size_t lead = 0;
    while ( lead < line.size() && IsSpace( line[lead] ) )
        ++lead;
    if ( line.size() - lead < sizeof( code ) - 1 )
        return false;
    for ( size_t i = 0; i + 1 < sizeof( code ); ++i )
        if ( std::tolower( static_cast< unsigned char >( line[lead + i] ) ) != code[i] )
            return false;
    std::string text = gFeedStripCodes( line.substr( lead ) );
    while ( !text.empty() && IsSpace( text[text.size() - 1] ) )
        text.erase( text.size() - 1 );
    bool mine;
    size_t start;
    if ( text.compare( 0, 6, "[from " ) == 0 )
        mine = false, start = 6;
    else if ( text.compare( 0, 4, "[to " ) == 0 )
        mine = true, start = 4;
    else
        return false;
    size_t const close = text.find( "] ", start );
    if ( close == std::string::npos || close == start )
        return false;
    // "name @ room": the room the other player is in, when it is not this one; drawn in the label, as the page does
    std::string const label = text.substr( start, close - start );
    size_t const where = label.find( " @ " );
    out = gChatLine();
    out.at = at;
    out.kind = gChat_Whisper;
    out.local = mine;
    gFeedRun const run = { label, -1 };
    if ( mine )
    {
        out.to = label;
        out.toRuns.push_back( run );
    }
    else
    {
        out.name = where == std::string::npos ? label : label.substr( 0, where );
        out.nameRuns.push_back( run );
    }
    gFeedRun const words = { text.substr( close + 2 ), -1 };
    out.message.push_back( words );
    return true;
}

bool gChatSortEcho( std::string const & line, std::vector< std::string > const & names, double at, gChatLine & out )
{
    std::string raw( line );
    while ( !raw.empty() && IsSpace( raw[ raw.size() - 1 ] ) )
        raw.erase( raw.size() - 1 );
    std::string const text = gFeedStripCodes( raw );
    for ( size_t i = 0; i < names.size(); ++i )
    {
        std::string const & name = names[i];
        if ( name.empty() || text.compare( 0, name.size(), name ) != 0 || text.compare( name.size(), 5, " --> " ) != 0 )
            continue;
        // team chat ("name --> Teammates: ") is never printed so, but it is no whisper either
        gChatLine echo;
        gChatSortChat( raw, name, true, at, echo );
        if ( echo.kind != gChat_Whisper )
            continue;
        out = echo;
        return true;
    }
    return false;
}

bool gChatSortConsole( std::string const & line, double at, gChatLine & out, bool events )
{
    if ( gChatSortDirect( line, at, out ) )
        return true;
    gFeedEvent event;
    if ( events && gFeedSort( line, at, event ) )
    {
        out = gChatOfEvent( event );
        return true;
    }

    std::string raw( line );
    while ( !raw.empty() && IsSpace( raw[ raw.size() - 1 ] ) )
        raw.erase( raw.size() - 1 );
    std::string const full = gFeedStripCodes( raw );
    size_t lead = 0;
    while ( lead < full.size() && IsSpace( full[lead] ) )
        ++lead;
    std::string const text = full.substr( lead );
    if ( text.empty() )
        return false;

    out = gChatLine();
    out.at = at;
    // a line too long for the patterns (gFeedSortMaxText), or one the library could not run them on: shown as it is
    if ( text.size() <= gFeedSortMaxText )
    {
        try
        {
            std::vector< std::regex > const & presence = PresencePatterns();
            for ( size_t r = 0; r < PRESENCE_COUNT; ++r )
            {
                std::smatch m;
                if ( !std::regex_search( text, m, presence[r] ) )
                    continue;
                if ( !PRESENCE[r].said )
                    return false;
                out.kind = gChat_Presence;
                out.event.at = at;
                out.event.parts = Parts( PRESENCE[r].said, m, raw, lead );
                return true;
            }
            std::vector< std::regex > const & noise = NoisePatterns();
            for ( size_t r = 0; r < NOISE_COUNT; ++r )
                if ( std::regex_search( text, noise[r] ) )
                    return false;
        }
        catch ( std::regex_error const & )
        {
            out = gChatLine();
            out.at = at;
        }
    }
    out.kind = gChat_Server;
    out.message = gFeedRuns( gFeedRawRange( raw, lead ) );
    return true;
}

// how far back, and how soon after, a victim's line finds its kill (sort.ts FOLD_BACK, FOLD_MS)
static size_t const sg_foldBack = 4;
static double const sg_foldSeconds = 2;

void gChatAppend( std::vector< gChatLine > & list, gChatLine const & line, size_t keep )
{
    static int ids = 0;
    gFeedEvent const & e = line.event;
    if ( line.kind == gChat_Event && !e.fault.empty() && e.hasPoints )
    {
        for ( size_t i = list.size(); i > 0 && i + sg_foldBack > list.size(); --i )
        {
            gChatLine & kill = list[i - 1];
            if ( kill.kind == gChat_Event && kill.event.victim == e.fault && !kill.event.hasVictimPoints && line.at - kill.at < sg_foldSeconds )
            {
                kill.event.hasVictimPoints = true;
                kill.event.victimPoints = e.points;
                kill.id = ++ids;
                return;
            }
        }
    }
    list.push_back( line );
    list.back().id = ++ids;
    if ( keep > 0 && list.size() > keep )
        list.erase( list.begin(), list.begin() + ( list.size() - keep ) );
}

bool gChatIsPlayerChat( gChatKind kind )
{
    return kind == gChat_Say || kind == gChat_Team || kind == gChat_Whisper;
}

std::vector< size_t > gChatAtRest( std::vector< gChatLine > const & list, double now, double life, size_t count, bool events, double teamLife, bool chat )
{
    double const longest = std::max( life, teamLife );
    std::vector< size_t > shown;
    for ( size_t i = list.size(); i > 0 && shown.size() < count; --i )
    {
        gChatLine const & line = list[i - 1];
        if ( !events && line.kind == gChat_Event )
            continue;
        if ( !chat && gChatIsPlayerChat( line.kind ) )
            continue;
        double const age = now - line.at;
        if ( age >= longest || age < 0 )
            break;
        if ( age >= ( line.kind == gChat_Team ? longest : life ) )
            continue;
        shown.insert( shown.begin(), i - 1 );
    }
    return shown;
}

std::vector< size_t > gChatPageable( std::vector< gChatLine > const & list, bool events )
{
    std::vector< size_t > out;
    for ( size_t i = 0; i < list.size(); ++i )
        if ( events || list[i].kind != gChat_Event )
            out.push_back( i );
    return out;
}

namespace
{
// where the held lines start in pageable: at the oldest one held, or (that line gone) at the first one after its id
size_t HeldStart( gChatPaging const & paging, std::vector< gChatLine > const & list, std::vector< size_t > const & pageable )
{
    for ( size_t i = 0; i < pageable.size(); ++i )
        if ( list[ pageable[i] ].id == paging.from )
            return i;
    size_t start = 0;
    while ( start < pageable.size() && list[ pageable[start] ].id < paging.from )
        ++start;
    return start;
}
}

bool gChatLineShown( double openedAt, double drawnAt, double now, double grace, double stale )
{
    // a clock that went back counts as just now
    if ( now < openedAt || now - openedAt <= grace )
        return true;
    return drawnAt >= openedAt && now - drawnAt <= stale;
}

std::string gChatDrawNote::Note( char const * why, size_t lines, bool typed, double now )
{
    std::string const r = why ? why : "";
    if ( noted && r == reason && typed == typing )
        return std::string();
    if ( at >= 0 && now - at < .5 && now >= at )
        return std::string();
    noted = true;
    reason = r;
    typing = typed;
    at = now;
    std::string const t = std::string( " typing=" ) + ( typed ? "1" : "0" );
    return r.empty() ? "drawn lines=" + std::to_string( lines ) + t : "skipped reason=" + r + t;
}

void gChatPage( gChatPaging & paging, std::vector< gChatLine > const & list, std::vector< size_t > const & pageable, size_t shown, size_t step, int dir )
{
    size_t const n = pageable.size();
    // the oldest line on screen: the oldest held, or the oldest at rest (none at rest: past the newest)
    size_t const start = paging.from != 0 ? HeldStart( paging, list, pageable ) : n - std::min( shown, n );
    if ( dir == 0 )
        paging.from = 0;
    else if ( dir < 0 )
    {
        if ( n == 0 )
            return;
        // the classic console's PageUp: its top line `step` back, the lines from it down to the newest, so the console
        // grows taller (rConsole::Scroll, rConsoleGraph.cpp Render)
        paging.from = list[ pageable[ start > step ? start - step : 0 ] ].id;
    }
    else if ( paging.from != 0 && start + step < n )
        paging.from = list[ pageable[ start + step ] ].id;
    // past the newest line, or at rest: the lines go away, as the classic console's PageDown past its newest line clears
    // it (rConsole::Scroll); new lines show again, PageUp brings the put away ones back
    else
    {
        paging.from = 0;
        // every kept line: a kill that took its victim's points has a newer id than the lines after it
        for ( gChatLine const & line : list )
            paging.putAway = std::max( paging.putAway, line.id );
    }
}

std::vector< size_t > gChatHeld( gChatPaging const & paging, std::vector< gChatLine > const & list, std::vector< size_t > const & pageable, size_t count )
{
    std::vector< size_t > out;
    if ( paging.from == 0 )
        return out;
    for ( size_t i = HeldStart( paging, list, pageable ); i < pageable.size() && out.size() < count; ++i )
        out.push_back( pageable[i] );
    return out;
}

int gChatSize( gChatKind kind )
{
    switch ( kind )
    {
    case gChat_Event: return 19;
    case gChat_Presence:
    case gChat_Server: return 17;
    default: return 20;
    }
}

namespace
{
typedef std::function< bool( std::string const & name, std::string & nick ) > NickOf;

std::string TextOf( std::vector< gFeedRun > const & runs )
{
    std::string text;
    for ( size_t i = 0; i < runs.size(); ++i )
        text += runs[i].text;
    return text;
}

//! a name's runs as it shows: the nickname in the name's first colour, else as they are
std::vector< gFeedRun > ShownRuns( std::vector< gFeedRun > const & runs, NickOf const & nick )
{
    std::string other;
    if ( runs.empty() || !nick( TextOf( runs ), other ) )
        return runs;
    gFeedRun run = { other, -1 };
    for ( size_t i = 0; i < runs.size() && run.colour < 0; ++i )
        run.colour = runs[i].colour;
    return std::vector< gFeedRun >( 1, run );
}
}

gChatLine gChatShown( gChatLine const & line, NickOf const & nick )
{
    gChatLine shown = line;
    shown.nameRuns = ShownRuns( line.nameRuns, nick );
    shown.toRuns = ShownRuns( line.toRuns, nick );
    std::string other;
    if ( line.kind == gChat_Whisper && nick( line.to, other ) )
        shown.to = other;
    for ( size_t i = 0; i < shown.event.parts.size(); ++i )
        if ( shown.event.parts[i].name )
            shown.event.parts[i].runs = ShownRuns( line.event.parts[i].runs, nick );
    // "* name text *": the name is in the words, after the star and its blank
    if ( line.me && nick( line.name, other ) )
    {
        size_t const from = 2, to = 2 + line.name.size();
        shown.message.clear();
        size_t at = 0;
        bool placed = false;
        for ( size_t i = 0; i < line.message.size(); ++i )
        {
            gFeedRun const & run = line.message[i];
            size_t const end = at + run.text.size();
            if ( at < from )
            {
                gFeedRun const before = { run.text.substr( 0, from - at ), run.colour };
                shown.message.push_back( before );
            }
            if ( !placed && end > from )
            {
                gFeedRun const name = { other, run.colour };
                shown.message.push_back( name );
                placed = true;
            }
            if ( end > to )
            {
                gFeedRun const after = { run.text.substr( at < to ? to - at : 0 ), run.colour };
                shown.message.push_back( after );
            }
            at = end;
        }
    }
    return shown;
}

std::vector< gChatSpan > gChatSpans( gChatLine const & line )
{
    std::vector< gChatSpan > spans;
    switch ( line.kind )
    {
    case gChat_Event:
    case gChat_Presence:
    {
        // the words in the line's colour, the names in theirs; a kill with its victim's loss folded in: each number
        // right after its player ("Gdb +3 core dumped Vexa -2"), any other line: its points at the end
        gFeedEvent const & e = line.event;
        int const colour = line.kind == gChat_Event ? gChatInk : gChatInkRest;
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
            if ( part.name )
                AddRuns( spans, part.runs, colour, gChatStyle_EventName, .02f );
            else
                AddSpan( spans, part.text, colour, gChatStyle_EventWords, .02f );
            if ( both && int( i ) == first && e.hasPoints )
                AddPoints( spans, e.points );
            if ( both && int( i ) == last && last != first )
                AddPoints( spans, e.victimPoints );
        }
        if ( !both && e.hasPoints )
            AddPoints( spans, e.points );
        break;
    }
    case gChat_Server:
        AddRuns( spans, line.message, gChatInk, gChatStyle_Words, 0 );
        break;
    case gChat_Whisper:
        // [from name] or [to name]: the label in the whisper's colour, the name in its own (players
        // know each other by their colours, so a name keeps its colour in every channel)
        AddSpan( spans, line.local ? "[to " : "[from ", gChatWhisper, gChatStyle_Strong, 0 );
        if ( line.local && line.toRuns.empty() )
            AddSpan( spans, line.to, gChatWhisper, gChatStyle_Strong, 0 );
        else
            AddRuns( spans, line.local ? line.toRuns : line.nameRuns, gChatWhisper, gChatStyle_Strong, 0 );
        AddSpan( spans, "]", gChatWhisper, gChatStyle_Strong, 0 );
        AddSpan( spans, " ", gChatWhisper, gChatStyle_Words, 0 );
        AddRuns( spans, line.message, gChatWhisper, gChatStyle_Words, 0 );
        break;
    case gChat_Team:
    {
        // the label a cyan block with dark caps (team chat must read apart from public chat at a
        // glance), the words cyan; the name in its own colours, as in public chat
        std::string tag = line.to == "team" ? "team" : line.to == "spectators" ? "spectators" : "to " + line.to;
        for ( size_t c = 0; c < tag.size(); ++c )
            if ( tag[c] >= 'a' && tag[c] <= 'z' )
                tag[c] = char( tag[c] - 'a' + 'A' );
        AddSpan( spans, tag, gChatTeam, gChatStyle_Tag, .06f );
        AddSpan( spans, " ", gChatTeam, gChatStyle_Words, 0, true );
        AddRuns( spans, line.nameRuns, gChatTeam, gChatStyle_Name, .01f );
        AddSpan( spans, ": ", gChatTeam, gChatStyle_Words, 0 );
        AddRuns( spans, line.message, gChatTeam, gChatStyle_Words, 0 );
        break;
    }
    case gChat_Say:
        // a /me line as it came, in its codes
        if ( line.me )
        {
            AddRuns( spans, line.message, gChatSay, gChatStyle_Words, 0 );
            break;
        }
        // the name in its codes, white without; the rest in the chat's yellow
        AddRuns( spans, line.nameRuns, gChatInk, gChatStyle_Name, .01f );
        AddSpan( spans, ": ", gChatSay, gChatStyle_Words, 0 );
        AddRuns( spans, line.message, gChatSay, gChatStyle_Words, 0 );
        break;
    }
    return spans;
}

std::vector< gChatRow > gChatWrap( std::vector< gChatSpan > const & spans, float width, std::function< float( size_t span, unsigned char c ) > const & advance, float margin )
{
    // the characters as the browser lays them out: blanks folded, none at the start
    struct Char
    {
        size_t span;
        unsigned char c;
        float before, advance; // before: a span's margin
    };
    std::vector< Char > chars;
    for ( size_t s = 0; s < spans.size(); ++s )
    {
        bool first = true;
        for ( size_t i = 0; i < spans[s].text.size(); ++i )
        {
            unsigned char c = spans[s].text[i];
            if ( IsSpace( char( c ) ) )
            {
                c = ' ';
                if ( chars.empty() || chars.back().c == ' ' )
                    continue;
            }
            Char const ch = { s, c, first && spans[s].margin ? margin : 0.f, advance( s, c ) };
            chars.push_back( ch );
            first = false;
        }
    }

    // the rows: [begin, end) of chars each
    std::vector< std::pair< size_t, size_t > > bounds;
    size_t start = 0, blank = std::string::npos;
    float x = 0;
    for ( size_t k = 0; k < chars.size(); ++k )
    {
        float const w = chars[k].before + chars[k].advance;
        if ( chars[k].c == ' ' )
        {
            // a blank may hang past the end: it is where the row breaks
            blank = k;
            x += w;
            continue;
        }
        if ( x + w > width && k > start )
        {
            if ( blank != std::string::npos && blank >= start )
            {
                bounds.push_back( std::make_pair( start, blank ) );
                start = blank + 1;
            }
            else
            {
                // a word longer than the row breaks anywhere
                bounds.push_back( std::make_pair( start, k ) );
                start = k;
            }
            blank = std::string::npos;
            x = 0;
            for ( size_t j = start; j < k; ++j )
            {
                x += chars[j].before + chars[j].advance;
                if ( chars[j].c == ' ' )
                    blank = j;
            }
        }
        x += w;
    }
    if ( start < chars.size() )
        bounds.push_back( std::make_pair( start, chars.size() ) );

    std::vector< gChatRow > rows;
    for ( size_t r = 0; r < bounds.size(); ++r )
    {
        size_t const begin = bounds[r].first;
        size_t end = bounds[r].second;
        while ( end > begin && chars[end - 1].c == ' ' )
            --end;
        if ( end == begin )
            continue;
        gChatRow row;
        float at = 0;
        for ( size_t k = begin; k < end; ++k )
        {
            at += chars[k].before;
            if ( row.pieces.empty() || row.pieces.back().span != chars[k].span || chars[k].before > 0 )
            {
                gChatPlaced const piece = { chars[k].span, std::string(), at };
                row.pieces.push_back( piece );
            }
            row.pieces.back().text += char( chars[k].c );
            at += chars[k].advance;
        }
        row.width = at;
        rows.push_back( row );
    }
    return rows;
}
