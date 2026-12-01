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

/* The console line's setting suggestions and the chat line's player names: see gHudSuggest.h. */

#include "gHudSuggest.h"

#include <algorithm>

namespace
{
//! a blank between the console's words
bool Blank( char c )
{
    return c == ' ' || c == '\t';
}

std::string Upper( std::string text )
{
    for ( size_t i = 0; i < text.size(); ++i )
        if ( text[i] >= 'a' && text[i] <= 'z' )
            text[i] = static_cast< char >( text[i] - 'a' + 'A' );
    return text;
}

bool Before( std::string const & a, std::string const & b )
{
    return Upper( a ) < Upper( b );
}
}

gSuggestWord gSuggestWordOf( std::string const & line, int cursor )
{
    gSuggestWord word;
    word.begin = 0;
    while ( word.begin < line.size() && Blank( line[ word.begin ] ) )
        ++word.begin;
    word.end = word.begin;
    while ( word.end < line.size() && !Blank( line[ word.end ] ) )
        ++word.end;
    word.word = line.substr( word.begin, word.end - word.begin );
    word.place = gSuggestWord::None;
    if ( word.word.empty() || cursor < 0 || size_t( cursor ) < word.begin )
        return word;
    word.place = size_t( cursor ) <= word.end ? gSuggestWord::In : gSuggestWord::Past;
    return word;
}

gSuggestWord gSuggestNameWordOf( std::string const & line, int cursor )
{
    gSuggestWord const command = gSuggestWordOf( line, cursor );
    gSuggestWord word;
    word.begin = word.end = 0;
    word.place = gSuggestWord::None;
    std::string const upper = Upper( command.word );
    if ( ( upper != "/MSG" && upper != "/W" ) || command.end >= line.size() )
        return word;
    word.begin = command.end;
    while ( word.begin < line.size() && Blank( line[ word.begin ] ) )
        ++word.begin;
    word.end = word.begin;
    while ( word.end < line.size() && !Blank( line[ word.end ] ) )
        ++word.end;
    word.word = line.substr( word.begin, word.end - word.begin );
    if ( cursor < 0 || size_t( cursor ) < word.begin )
        return word;
    word.place = size_t( cursor ) <= word.end ? gSuggestWord::In : gSuggestWord::Past;
    return word;
}

bool gSuggestHidden( std::string const & name )
{
    std::string const upper = Upper( name );
    return upper == "PASSWORD" || upper == "ADMIN_PASS" || upper == "PLATFORM_SERVER_KEY";
}

size_t gSuggestFind( std::string const & name, std::string const & word )
{
    if ( word.empty() )
        return std::string::npos;
    return Upper( name ).find( Upper( word ) );
}

std::vector< std::string > gSuggestMatch( std::vector< std::string > const & names, std::string const & word )
{
    std::vector< std::string > starting, containing;
    if ( word.empty() )
        return starting;
    std::string const upper = Upper( word );
    for ( size_t i = 0; i < names.size(); ++i )
    {
        size_t const at = Upper( names[i] ).find( upper );
        if ( at == 0 )
            starting.push_back( names[i] );
        else if ( at != std::string::npos )
            containing.push_back( names[i] );
    }
    std::sort( starting.begin(), starting.end(), Before );
    std::sort( containing.begin(), containing.end(), Before );
    starting.insert( starting.end(), containing.begin(), containing.end() );
    return starting;
}

std::string gSuggestComplete( std::string const & line, gSuggestWord const & word, std::string const & name, int & cursor, size_t maxLength )
{
    size_t from = std::min( word.end, line.size() );
    while ( from < line.size() && Blank( line[from] ) )
        ++from;
    std::string completed = line.substr( 0, std::min( word.begin, line.size() ) ) + name + " ";
    size_t const at = completed.size();
    completed += line.substr( from );
    // the classic line holds at most maxLength - 1 characters
    if ( maxLength > 0 && completed.size() >= maxLength )
        completed.erase( maxLength - 1 );
    cursor = int( std::min( at, completed.size() ) );
    return completed;
}

int gSuggestStep( int selected, int count, int step )
{
    if ( count <= 0 )
        return 0;
    return ( ( selected + step ) % count + count ) % count;
}

gSuggestRows gSuggestRowsOf( size_t count, int selected, size_t most )
{
    gSuggestRows rows = { 0, count, 0 };
    if ( count <= most || most < 2 )
        return rows;
    // the last row says how many more; the window follows the selection
    rows.shown = most - 1;
    rows.more = count - rows.shown;
    size_t const at = selected < 0 ? 0 : size_t( selected );
    if ( at >= rows.shown )
        rows.first = std::min( at + 1 - rows.shown, count - rows.shown );
    return rows;
}

gSuggest::gSuggest( Matcher const & match, WordOf wordOf, bool one )
: match_( match ), wordOf_( wordOf ), one_( one ), selected_( 0 ), place_( gSuggestWord::None ), completedCursor_( -1 ), cycling_( false ), cursor_( -1 ), version_( 0 )
{
}

bool gSuggest::Update( std::string const & line, int cursor )
{
    if ( line == line_ && cursor == cursor_ )
        return false;
    line_ = line;
    cursor_ = cursor;
    if ( cycling_ && line == completed_ && cursor == completedCursor_ )
        return false;

    bool changed = cycling_;
    cycling_ = false;
    gSuggestWord const word = wordOf_( line, cursor );
    std::string const stem = Upper( word.word );
    if ( stem != stem_ )
    {
        stem_ = stem;
        matches_ = stem.empty() ? std::vector< std::string >() : match_( stem );
        selected_ = 0;
        exact_.clear();
        for ( size_t i = 0; i < matches_.size(); ++i )
            if ( Upper( matches_[i] ) == stem )
                exact_ = matches_[i];
        changed = true;
    }
    if ( word.place != place_ )
    {
        place_ = word.place;
        changed = true;
    }
    if ( changed )
        ++version_;
    return changed;
}

gSuggest::Show gSuggest::Showing() const
{
    if ( cycling_ || ( place_ == gSuggestWord::In && !matches_.empty() ) )
        return List;
    if ( one_ && place_ == gSuggestWord::Past && !exact_.empty() )
        return One;
    return Nothing;
}

void gSuggest::Complete( std::string & line, int & cursor, size_t maxLength )
{
    line = gSuggestComplete( line, wordOf_( line, cursor ), matches_[ selected_ ], cursor, maxLength );
    if ( matches_.size() > 1 )
    {
        // Tab again goes on through the same names while the line stays as completed
        cycling_ = true;
        completed_ = line;
        completedCursor_ = cursor;
        line_ = line;
        cursor_ = cursor;
    }
    else
        // the one name: its value is typed next
        Update( line, cursor );
}

bool gSuggest::Press( Key key, bool browsing, std::string & line, int & cursor, size_t maxLength )
{
    Update( line, cursor );
    if ( Showing() != List )
        return false;
    int const count = int( matches_.size() );
    switch ( key )
    {
    case Next:
        if ( cycling_ )
            selected_ = gSuggestStep( selected_, count, 1 );
        Complete( line, cursor, maxLength );
        break;
    case Back:
        selected_ = gSuggestStep( selected_, count, -1 );
        Complete( line, cursor, maxLength );
        break;
    case Up:
    case Down:
        if ( browsing )
            return false;
        selected_ = gSuggestStep( selected_, count, key == Up ? -1 : 1 );
        if ( cycling_ )
            Complete( line, cursor, maxLength );
        break;
    }
    ++version_;
    return true;
}
