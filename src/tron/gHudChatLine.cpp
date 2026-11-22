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

/* The chat line being typed: see gHudChatLine.h. */

#include "gHudChatLine.h"
#include "gHudChatSort.h"

#include <algorithm>

namespace
{
//! a blank as JavaScript's \s takes it, in Latin-1: the no-break space too
bool Blank( unsigned char c )
{
    return c == ' ' || ( c >= '\t' && c <= '\r' ) || c == 0xa0;
}

std::string Lower( std::string text )
{
    for ( size_t i = 0; i < text.size(); ++i )
        if ( text[i] >= 'A' && text[i] <= 'Z' )
            text[i] = static_cast< char >( text[i] - 'A' + 'a' );
    return text;
}
}

gLineKey gLineKeyOf( std::string const & draft, bool console )
{
    gLineKey key;
    key.kind = gLineKey_Say;
    if ( console )
    {
        key.kind = gLineKey_Setting;
        return key;
    }
    // /^\/(\S+)(?:\s+(\S+))?/
    if ( draft.size() < 2 || draft[0] != '/' || Blank( draft[1] ) )
        return key;
    size_t end = 1;
    while ( end < draft.size() && !Blank( draft[end] ) )
        ++end;
    std::string const command = Lower( draft.substr( 1, end - 1 ) );
    size_t from = end;
    while ( from < draft.size() && Blank( draft[from] ) )
        ++from;
    size_t to = from;
    while ( to < draft.size() && !Blank( draft[to] ) )
        ++to;
    std::string const argument = draft.substr( from, to - from );

    if ( command == "t" || command == "team" )
        key.kind = gLineKey_Team;
    else if ( ( command == "w" || command == "msg" ) && !argument.empty() )
    {
        key.kind = gLineKey_To;
        key.to = argument;
        std::replace( key.to.begin(), key.to.end(), '_', ' ' );
    }
    else if ( command == "w" || command == "msg" )
        key.kind = gLineKey_Whisper;
    else if ( command == "r" )
        key.kind = gLineKey_Reply;
    else if ( command == "mute" )
        key.kind = gLineKey_Mute;
    else if ( command == "unmute" )
        key.kind = gLineKey_Unmute;
    else
        key.kind = gLineKey_Command;
    return key;
}

int gLineColour( gLineKeyKind kind )
{
    switch ( kind )
    {
    case gLineKey_Say: return gChatSay;
    case gLineKey_Team: return gChatTeam;
    case gLineKey_To:
    case gLineKey_Whisper:
    case gLineKey_Reply: return gChatWhisper;
    default: return gChatInk;
    }
}

std::string gLineFit( std::string const & text, float width, std::function< float( unsigned char c ) > const & advance )
{
    float whole = 0;
    for ( size_t i = 0; i < text.size(); ++i )
        whole += advance( text[i] );
    if ( whole <= width )
        return text;
    std::string const dots = "...";
    float room = width;
    for ( size_t i = 0; i < dots.size(); ++i )
        room -= advance( dots[i] );
    // as many characters as fit before the dots
    std::string kept;
    float x = 0;
    for ( size_t i = 0; i < text.size(); ++i )
    {
        float const a = advance( text[i] );
        if ( x + a > room )
            break;
        kept += text[i];
        x += a;
    }
    return kept + dots;
}

float gLineScroll( float scroll, float caret, float caretWidth, float textWidth, float fieldWidth )
{
    if ( caret < scroll )
        scroll = caret;
    if ( caret + caretWidth > scroll + fieldWidth )
        scroll = caret + caretWidth - fieldWidth;
    float const most = std::max( 0.f, textWidth + caretWidth - fieldWidth );
    return std::max( 0.f, std::min( most, scroll ) );
}

std::vector< float > gLineStops( std::string const & text, std::function< float( unsigned char c ) > const & advance )
{
    std::vector< float > stops( 1, 0.f );
    for ( size_t i = 0; i < text.size(); ++i )
        stops.push_back( stops.back() + advance( text[i] ) );
    return stops;
}

std::string gLineShown( std::string const & text )
{
    std::string shown( text );
    for ( size_t i = 0; i < shown.size(); ++i )
    {
        unsigned char const c = shown[i];
        if ( c >= 127 && c < 160 )
            shown[i] = '?';
        else if ( c == 160 )
            shown[i] = ' ';
    }
    return shown;
}
