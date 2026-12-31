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

// The desktop client's choice for the chat, the score table and the HUD in a game (INTERFACE_CHAT, INTERFACE_SCORES,
#include "eShownNames.h"

#include "ePlayer.h"
#include "eTeam.h"
#include "nNetwork.h"
#include "rConsole.h"
#include "tConfiguration.h"
#include "tSysTime.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>

namespace
{
//! the length of the colour code at `at` (0xRRGGBB, 0xRESETT), or 0
size_t CodeAt( std::string const & s, size_t at )
{
    if ( at + 8 > s.size() || s[at] != '0' || s[at + 1] != 'x' )
        return 0;
    if ( s.compare( at + 2, 6, "RESETT" ) == 0 )
        return 8;
    for ( size_t i = at + 2; i < at + 8; ++i )
        if ( !std::isxdigit( static_cast< unsigned char >( s[i] ) ) )
            return 0;
    return 8;
}

//! a line without its codes, and where each character stands in the line
struct Plain
{
    std::string text;
    std::vector< size_t > at;   // in the line; one more: the line's end
    std::vector< char > code;   // a code stands right before it; one more: right before the line's end

    explicit Plain( std::string const & line )
    {
        bool coded = false;
        for ( size_t i = 0; i < line.size(); )
        {
            if ( size_t const n = CodeAt( line, i ) )
            {
                i += n;
                coded = true;
                continue;
            }
            text += line[i];
            at.push_back( i++ );
            code.push_back( coded );
            coded = false;
        }
        at.push_back( line.size() );
        code.push_back( coded );
    }

    bool Has( size_t from, char const * words ) const
    {
        return from <= text.size() && text.compare( from, std::strlen( words ), words ) == 0;
    }

    //! the words stand right before it
    bool After( size_t to, char const * words ) const
    {
        size_t const n = std::strlen( words );
        return to >= n && text.compare( to - n, n, words ) == 0;
    }

    //! nothing but the line's end comes there
    bool Ends( size_t i ) const
    {
        return i >= text.size() || text[i] == '\n' || text[i] == '\r';
    }
};

//! the player a vote is about stands at [from, to): "Kick wolf" (in quotes in a line, `bare` in the voting menu), and in
//! the menu's details "If accepted, wolf will be". The servers write these in English whatever this client's language is
bool IsVoted( Plain const & p, size_t from, size_t to, bool bare )
{
    if ( bare && p.After( from, "If accepted, " ) && p.Has( to, " will be " ) )
        return true;
    if ( !p.Has( to, "\"" ) && !( bare && ( p.Ends( to ) || p.Has( to, " (Already resolved)" ) ) ) && !p.Has( to, " (Already resolved)\"" ) )
        return false;
    static char const * const acts[] = { "Kick ", "Suspend ", "Silenced ", "Silence ", "Voice " };
    for ( char const * act : acts )
        if ( p.After( from, act ) )
        {
            size_t const start = from - std::strlen( act );
            return start == 0 ? bare : p.text[start - 1] == '"';
        }
    return false;
}

//! the game writes a name at [from, to) of the line; `first` is where the line's words start
bool IsName( Plain const & p, size_t from, size_t to, size_t first )
{
    if ( p.code[from] )
        return p.code[to] || p.Ends( to );
    static char const * const plainAfter[] = { " has been logged ", " wants to play for ", " still wants to play for ", " voted for Poll \"", " voted against Poll \"" };
    if ( from == first )
        for ( char const * words : plainAfter )
            if ( p.Has( to, words ) )
                return true;
    if ( ( p.After( from, "\" submitted by " ) || p.After( from, "This vote was submitted by " ) ) && p.Has( to, "." ) )
        return true;
    static char const * const wait = " for ";
    return from >= 5 && p.Has( from - 5, wait ) && p.Has( to, " to finish chatting" ) && p.Has( first, "Waiting " );
}
}

std::map< unsigned short, std::string > eShownNamesParse( std::string const & config )
{
    std::map< unsigned short, std::string > names;
    size_t from = 0;
    while ( from < config.size() )
    {
        size_t end = config.find( ';', from );
        if ( end == std::string::npos )
            end = config.size();
        std::string const entry = config.substr( from, end - from );
        from = end + 1;
        size_t const eq = entry.find( '=' );
        if ( eq == std::string::npos || eq + 1 >= entry.size() )
            continue;
        int const key = std::atoi( entry.substr( 0, eq ).c_str() );
        if ( key > 0 && key < 65536 )
            names[ static_cast< unsigned short >( key ) ] = entry.substr( eq + 1 );
    }
    return names;
}

namespace
{
//! eShownNamesLine and eShownNamesVote (`bare`)
std::string Shown( std::string const & line, eShownNamesTable const & names, bool bare )
{
    if ( names.empty() )
        return line;
    Plain const p( line );
    size_t first = 0;
    while ( first < p.text.size() && std::isspace( static_cast< unsigned char >( p.text[first] ) ) )
        ++first;

    std::string out;
    size_t copied = 0; // of the line
    size_t stop = p.text.size();
    for ( size_t i = 0; i < stop; )
    {
        // the longest name that stands here
        eShownNamesTable::const_iterator best = names.end();
        for ( eShownNamesTable::const_iterator n = names.begin(); n != names.end(); ++n )
        {
            std::string const & name = n->first;
            if ( name.empty() || ( best != names.end() && name.size() <= best->first.size() ) )
                continue;
            if ( p.text.compare( i, name.size(), name ) == 0 && ( IsVoted( p, i, i + name.size(), bare ) || IsName( p, i, i + name.size(), first ) ) )
                best = n;
        }
        if ( best == names.end() )
        {
            ++i;
            continue;
        }
        size_t const end = i + best->first.size();
        if ( !best->second.empty() )
        {
            out += line.substr( copied, p.at[i] - copied );
            out += best->second;
            // a vote says both names, as the menus that act on a player do
            if ( best->second != best->first && IsVoted( p, i, end, bare ) )
                out += " (" + best->first + ")";
            copied = p.at[end - 1] + 1;
        }
        // a player's words follow the name that starts a chat line: "name: ", "name --> other: ", "name (team) --> team: ",
        // "* name text *"
        if ( i == first )
        {
            size_t const colon = p.text.find( ": ", end ), arrow = p.text.find( " --> ", end );
            if ( colon != std::string::npos && ( colon == end || arrow < colon ) )
                stop = colon;
        }
        else if ( i == first + 2 && p.Has( first, "* " ) )
            stop = end;
        i = end;
    }
    return out + line.substr( copied );
}
}

std::string eShownNamesLine( std::string const & line, eShownNamesTable const & names )
{
    return Shown( line, names, false );
}

std::string eShownNamesVote( std::string const & text, eShownNamesTable const & names )
{
    return Shown( text, names, true );
}

eShownNamesFound eShownNamesFind( std::vector< eShownNamesPlayer > const & players, std::string const & word, eShownNamesKey const & key, std::vector< size_t > & found )
{
    found.clear();
    std::string const typed = key( word );
    if ( typed.empty() )
        return eShownNames_None;
    std::vector< std::string > names, shown;
    for ( size_t i = 0; i < players.size(); ++i )
    {
        names.push_back( key( players[i].name ) );
        shown.push_back( players[i].nick.empty() ? names.back() : key( players[i].nick ) );
    }
    for ( size_t i = 0; i < players.size(); ++i )
        if ( shown[i] == typed )
            found.push_back( i );
    // two show it: the one really called so
    if ( found.size() > 1 )
        for ( size_t i = 0; i < found.size(); ++i )
            if ( names[ found[i] ] == typed )
            {
                found.assign( 1, size_t( found[i] ) );
                break;
            }
    for ( size_t i = 0; found.empty() && i < players.size(); ++i )
        if ( names[i] == typed )
        {
            found.push_back( i );
            // "falconer" is this one's name in the room, and the screen has another player's "Falconer13": who is meant?
            // (Not asked when only the room's name tells this one apart)
            if ( eShownNamesTyped( players, i, key ) != players[i].name )
                for ( size_t j = 0; j < players.size(); ++j )
                    if ( j != i && shown[j].find( typed ) != std::string::npos )
                        found.push_back( j );
            return found.size() == 1 ? eShownNames_One : eShownNames_Many;
        }
    if ( found.empty() )
        for ( size_t i = 0; i < players.size(); ++i )
            if ( shown[i].find( typed ) != std::string::npos )
                found.push_back( i );
    if ( found.empty() )
        for ( size_t i = 0; i < players.size(); ++i )
            if ( names[i].find( typed ) != std::string::npos )
                found.push_back( i );
    return found.empty() ? eShownNames_None : found.size() == 1 ? eShownNames_One : eShownNames_Many;
}

std::string eShownNamesTyped( std::vector< eShownNamesPlayer > const & players, size_t player, eShownNamesKey const & key )
{
    eShownNamesPlayer const & p = players[ player ];
    if ( p.nick.empty() )
        return p.name;
    std::string const shown = key( p.nick );
    for ( size_t i = 0; i < players.size(); ++i )
        if ( i != player && key( players[i].nick.empty() ? players[i].name : players[i].nick ) == shown )
            return p.name;
    return p.nick;
}

namespace
{
char const * const se_blanks = " \t";

//! the next word of the line from `pos` on: false when no blank comes before one there (the line ends)
bool NextWord( std::string const & line, size_t pos, eShownNamesSlot & word )
{
    if ( pos >= line.size() )
        return false;
    word.begin = std::min( line.find_first_not_of( se_blanks, pos ), line.size() );
    word.end = std::min( line.find_first_of( se_blanks, word.begin ), line.size() );
    return true;
}

//! is the word one of `list` ("|a|b|"), case ignored?
bool OneOf( std::string const & line, eShownNamesSlot const & word, char const * list )
{
    std::string text = line.substr( word.begin, word.end - word.begin );
    if ( text.empty() || text.find( '|' ) != std::string::npos )
        return false;
    for ( size_t i = 0; i < text.size(); ++i )
        if ( text[i] >= 'A' && text[i] <= 'Z' )
            text[i] = static_cast< char >( text[i] - 'A' + 'a' );
    return strstr( list, ( "|" + text + "|" ).c_str() ) != NULL;
}

bool IsAdmin( std::string const & line )
{
    eShownNamesSlot command;
    return NextWord( line, 0, command ) && OneOf( line, command, "|/admin|" );
}
}

std::vector< eShownNamesSlot > eShownNamesSlots( std::string const & line )
{
    std::vector< eShownNamesSlot > slots;
    eShownNamesSlot word, name;
    if ( !NextWord( line, 0, word ) )
        return slots;
    size_t count = 1;
    bool rest = false;
    if ( OneOf( line, word, "|/sub|/substitute|" ) )
        count = 2;
    else if ( OneOf( line, word, "|/vote|/callvote|" ) )
    {
        // the server reads the name to the end of the line
        if ( !NextWord( line, word.end, word ) || !OneOf( line, word, "|kick|suspend|silence|voice|" ) )
            return slots;
        rest = true;
    }
    else if ( OneOf( line, word, "|/admin|" ) )
    {
        if ( !NextWord( line, word.end, word ) ||
             !OneOf( line, word, "|kick|boot|ban|kick_to|move_to|move_here|kill|slap|suspend|unsuspend|silence|voice|unsilence|op|deop|rename"
                                 "|allow_rename_player|disallow_rename_player|allow_team_change_player|disallow_team_change_player"
                                 "|points|give_points|take_points|shuffle_player|player_message|center_player_message"
                                 "|player_center_message|player_fullscreen_message|fullscreen_player_message|" ) )
            return slots;
    }
    else if ( !OneOf( line, word, "|/msg|/w|/invite|/uninvite|/op|/deop|/rtfm|/teach|/report|/f|/friend|/pass|/kick|" ) )
        return slots;
    for ( size_t pos = word.end; count > 0 && NextWord( line, pos, name ); --count, pos = name.end )
    {
        if ( rest )
            name.end = std::max( name.begin, line.find_last_not_of( se_blanks ) + 1 );
        slots.push_back( name );
    }
    return slots;
}

eShownNamesFound eShownNamesCommand( std::string const & typed, std::vector< eShownNamesPlayer > const & players, eShownNamesKey const & key, std::string & out )
{
    std::vector< eShownNamesSlot > const slots = eShownNamesSlots( typed );
    bool const admin = IsAdmin( typed );
    std::string line = typed;
    eShownNamesFound how = eShownNames_None;
    // the last first: the places of the ones before it stay
    for ( size_t i = slots.size(); i-- > 0; )
    {
        std::string const word = typed.substr( slots[i].begin, slots[i].end - slots[i].begin );
        if ( admin && word.find_first_not_of( "0123456789" ) == std::string::npos )
            continue;
        std::vector< size_t > found;
        eShownNamesFound const one = eShownNamesFind( players, word, key, found );
        if ( one == eShownNames_Many )
        {
            out.clear();
            for ( size_t j = 0; j < found.size(); ++j )
                out += ( j ? ", " : "" ) + se_ChatCommandName( eShownNamesTyped( players, found[j], key ) );
            return one;
        }
        if ( one == eShownNames_One )
        {
            line.replace( slots[i].begin, slots[i].end - slots[i].begin, se_ChatCommandName( players[ found[0] ].name ) );
            how = one;
        }
    }
    if ( how == eShownNames_One )
        out = line;
    return how;
}

std::string eShownNamesTeam( std::string const & team, eShownNamesTable const & names )
{
    std::string const plain = Plain( team ).text;
    for ( eShownNamesTable::const_iterator n = names.begin(); n != names.end(); ++n )
    {
        std::string const & name = n->first;
        if ( name.empty() || n->second.empty() || plain.compare( 0, name.size(), name ) != 0 )
            continue;
        if ( plain.size() == name.size() || plain[ name.size() ] == '\'' )
            return n->second + plain.substr( name.size() );
    }
    return team;
}

// ---- the game's players now ------------------------------------------------------------------------------------------

namespace
{
class eShownNamesConf: public tConfItemLine
{
public:
    eShownNamesConf( char const * title, tString & s ): tConfItemBase( title ), tConfItemLine( title, s ) {}
    bool Save() override { return false; }
};
tString se_shownNames;
eShownNamesConf se_shownNamesConf( "SHOWN_NAMES", se_shownNames );

std::map< unsigned short, std::string > se_byId;
// the nicknames by the names in the room, also of players who left: their lines still come
eShownNamesTable se_byName;
int se_revision = 0;

std::string Text( tString const & s )
{
    return std::string( static_cast< char const * >( s ) );
}

//! reads the setting again when it changed; false: no other name shows. The name tags ask in each frame: no more than this
bool Parsed()
{
    static std::string parsedFrom;
    char const * const value = static_cast< char const * >( se_shownNames );
    if ( parsedFrom != value )
    {
        parsedFrom = value;
        se_byId = eShownNamesParse( parsedFrom );
        ++se_revision;
    }
    return !se_byId.empty() && sn_GetNetState() == nCLIENT;
}

//! brings the names in the room up to date too, for a line or a name in one
bool Refresh()
{
    if ( !Parsed() )
    {
        if ( !se_byName.empty() )
        {
            se_byName.clear();
            ++se_revision;
        }
        return false;
    }
    // a name in the room now is its player's, with a nickname or none; one two players have is nobody's
    eShownNamesTable now;
    for ( int i = se_PlayerNetIDs.Len() - 1; i >= 0; --i )
    {
        ePlayerNetID const * p = se_PlayerNetIDs( i );
        std::string const name = Text( p->GetName() );
        std::map< unsigned short, std::string >::const_iterator const nick = se_byId.find( p->ID() );
        std::pair< eShownNamesTable::iterator, bool > const put =
            now.insert( std::make_pair( name, nick == se_byId.end() ? std::string() : nick->second ) );
        if ( !put.second )
            put.first->second.clear();
    }
    bool changed = false;
    for ( eShownNamesTable::const_iterator n = now.begin(); n != now.end(); ++n )
    {
        eShownNamesTable::iterator const old = se_byName.find( n->first );
        if ( old != se_byName.end() && old->second == n->second )
            continue;
        se_byName[ n->first ] = n->second;
        changed = true;
    }
    if ( changed )
        ++se_revision;
    return true;
}

#ifndef DEDICATED
struct eShownNamesHook
{
    eShownNamesHook() { rConsole::s_shownLine = &se_ShownLine; }
};
eShownNamesHook const se_shownNamesHook;
#endif
}

bool se_ShownNick( ePlayerNetID const * p, std::string & nick )
{
    if ( !p || !Parsed() )
        return false;
    std::map< unsigned short, std::string >::const_iterator const found = se_byId.find( p->ID() );
    if ( found == se_byId.end() )
        return false;
    nick = found->second;
    return true;
}

bool se_ShownNick( std::string const & name, std::string & nick )
{
    if ( !Refresh() )
        return false;
    eShownNamesTable::const_iterator const found = se_byName.find( name );
    if ( found == se_byName.end() || found->second.empty() )
        return false;
    nick = found->second;
    return true;
}

tString se_ShownName( ePlayerNetID const * p )
{
    std::string nick;
    return se_ShownNick( p, nick ) ? tString( nick.c_str() ) : p->GetName();
}

tColoredString se_ShownColoredName( ePlayerNetID const * p, size_t max )
{
    std::string nick;
    if ( !se_ShownNick( p, nick ) )
        return p->GetColoredName();
    if ( max > 0 && nick.size() > max )
        nick.resize( max );
    // the colour the name starts in
    std::string const own = Text( p->GetColoredName() );
    tColoredString ret;
    if ( size_t const code = CodeAt( own, 0 ) )
        ret << own.substr( 0, code ).c_str();
    else
        ret << tColoredString::ColorString( p->r / 15.0, p->g / 15.0, p->b / 15.0 );
    ret << nick.c_str();
    return ret;
}

tString se_ShownNameAndReal( ePlayerNetID const * p )
{
    std::string nick;
    std::string const name = Text( p->GetName() );
    if ( !se_ShownNick( p, nick ) || nick == name )
        return p->GetName();
    return tString( ( nick + " (" + name + ")" ).c_str() );
}

tString se_ShownTeamName( eTeam const * team )
{
    std::string const name = Text( team->Name() );
    // only its own players name a team
    eShownNamesTable members;
    if ( Parsed() )
        for ( int i = team->NumPlayers() - 1; i >= 0; --i )
        {
            ePlayerNetID const * p = team->Player( i );
            std::string nick;
            if ( p && se_ShownNick( p, nick ) )
                members[ Text( p->GetName() ) ] = nick;
        }
    return members.empty() ? team->Name() : tString( eShownNamesTeam( name, members ).c_str() );
}

tString se_ShownLine( tString const & line )
{
    if ( !Refresh() )
        return line;
    return tString( eShownNamesLine( Text( line ), se_byName ).c_str() );
}

bool se_ShownPlayers( std::vector< eShownNamesPlayer > & players )
{
    players.clear();
    if ( !Parsed() )
        return false;
    bool any = false;
    for ( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
    {
        ePlayerNetID const * p = se_PlayerNetIDs( i );
        if ( !p || p->Owner() == sn_myNetID )
            continue;
        eShownNamesPlayer other;
        other.name = Text( p->GetName() );
        any = se_ShownNick( p, other.nick ) || any;
        players.push_back( other );
    }
    return any;
}

std::string se_ShownKey( std::string const & name )
{
    return Text( ePlayerNetID::FilterName( tString( se_ChatCommandName( name ).c_str() ) ) );
}

tString se_ShownVote( tString const & text )
{
    if ( !Refresh() )
        return text;
    return tString( eShownNamesVote( Text( text ), se_byName ).c_str() );
}

int se_ShownNamesRevision()
{
    // the drawings ask in each frame: the players' names are looked at ten times a second
    static double at = -1;
    double const now = tSysTimeFloat();
    if ( now >= at + .1 || now < at )
    {
        at = now;
        Refresh();
    }
    return se_revision;
}
