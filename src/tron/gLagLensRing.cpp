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

// The lag lens's ring, no game code (gLagLensRing.h).

#include "gLagLensRing.h"

#include <cmath>
#include <cstdio>
#include <limits>

namespace gLagLens
{
int Fields( int kind )
{
    static int const fields[ Kind_Count ] = { 6, 6, 3, 4 };
    return kind >= 0 && kind < Kind_Count ? fields[ kind ] : 0;
}

Ring::Ring() : samples_( kCapacity ) {}

void Ring::Clear()
{
    start_ = count_ = 0;
}

Sample & Ring::Add( int kind, double sys, float t )
{
    int slot;
    if ( count_ < kCapacity )
        slot = ( start_ + count_++ ) % kCapacity;
    else
    {
        slot = start_;
        start_ = ( start_ + 1 ) % kCapacity;
    }
    Sample & s = samples_[ slot ];
    s.sys = sys;
    s.t = t;
    s.kind = uint8_t( kind );
    for ( float & v : s.v )
        v = std::numeric_limits< float >::quiet_NaN();
    return s;
}

Sample * Ring::Newest( int kind, double sinceSys )
{
    for ( int i = count_ - 1; i >= 0; --i )
    {
        Sample & s = samples_[ ( start_ + i ) % kCapacity ];
        if ( s.sys < sinceSys )
            return nullptr;
        if ( s.kind == kind )
            return &s;
    }
    return nullptr;
}

// the spent field of a frame row is v[1], of a sync row v[5]
static float SpentOf( Sample const & s )
{
    if ( s.kind == Kind_Frame )
        return s.v[ 1 ];
    if ( s.kind == Kind_Sync )
        return s.v[ 5 ];
    return std::numeric_limits< float >::quiet_NaN();
}

float Ring::SpentIn( double sys, double seconds, float spentNow ) const
{
    // the oldest row inside the window that says it
    for ( int i = 0; i < count_; ++i )
    {
        Sample const & s = At( i );
        if ( s.sys < sys - seconds )
            continue;
        float const spent = SpentOf( s );
        if ( std::isfinite( spent ) )
            return spentNow > spent ? spentNow - spent : 0;
    }
    return 0;
}

std::string Number( double value )
{
    if ( !std::isfinite( value ) )
        return "null";
    char buffer[ 48 ];
    std::snprintf( buffer, sizeof( buffer ), "%.4f", value );
    std::string text = buffer;
    size_t const dot = text.find( '.' );
    if ( dot != std::string::npos )
    {
        size_t end = text.size();
        while ( end > dot + 1 && text[ end - 1 ] == '0' )
            --end;
        if ( end == dot + 1 )
            --end;
        text.resize( end );
    }
    if ( text == "-0" )
        text = "0";
    return text;
}

// a short text of the client's or the server's as a JSON string: printable ASCII only
static std::string Text( std::string const & text )
{
    std::string out = "\"";
    for ( char c : text.substr( 0, 120 ) )
    {
        if ( c == '"' || c == '\\' )
            out += '\\';
        out += ( c >= 32 && c < 127 ) ? c : '?';
    }
    return out + "\"";
}

std::string Ring::Json( Header const & header, int maxRows ) const
{
    std::string json = "{\"v\":1,\"why\":" + Text( header.why );
    json += ",\"at\":" + std::to_string( static_cast< long long >( header.unixMs ) );
    json += ",\"gameTime\":" + Number( header.gameTime );
    json += ",\"client\":" + std::to_string( header.client );
    json += ",\"player\":" + std::to_string( header.player );
    json += ",\"rubberMax\":" + Number( header.rubberMax );
    json += ",\"roundStem\":" + ( header.roundStem.empty() ? std::string( "null" ) : Text( header.roundStem ) );
    json += ",\"rounds\":[";
    for ( size_t i = 0; i < header.rounds.size(); ++i )
        json += ( i ? ",[" : "[" ) + std::to_string( static_cast< long long >( header.rounds[ i ].first ) ) + "," + Number( header.rounds[ i ].second ) + "]";
    json += "],\"rows\":[";
    // the rows inside the window, the newest maxRows of them
    int first = count_;
    while ( first > 0 && At( first - 1 ).sys >= header.sys - kKeepSeconds && count_ - first < maxRows )
        --first;
    bool comma = false;
    for ( int i = first; i < count_; ++i )
    {
        Sample const & s = At( i );
        if ( s.sys > header.sys )
            break;
        json += comma ? ",[" : "[";
        comma = true;
        json += std::to_string( int( s.kind ) );
        json += "," + std::to_string( static_cast< long long >( std::llround( ( header.sys - s.sys ) * 1000 ) ) );
        json += "," + Number( s.t );
        for ( int f = 0; f < Fields( s.kind ); ++f )
            json += "," + Number( s.v[ f ] );
        json += "]";
    }
    json += "]}";
    return json;
}

bool Pace::Due( double sys )
{
    if ( last_ >= 0 && sys - last_ < kPeriod && sys >= last_ )
        return false;
    // keep the cadence unless the frames fell far behind it
    last_ = ( last_ >= 0 && sys - last_ < 2 * kPeriod ) ? last_ + kPeriod : sys;
    return true;
}

bool UnforeseenDeath( float clientRubber, float rubberMax, float spentLastSecond )
{
    if ( !( rubberMax > 0 ) || !std::isfinite( clientRubber ) )
        return false;
    return clientRubber < rubberMax * ( 1 - kLeftShare ) && spentLastSecond >= rubberMax * kGrindShare;
}
}
