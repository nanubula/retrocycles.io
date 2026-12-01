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

/* gDesktopLink.h. The routes are web/page/src/desktopRoute.ts's: change both together. */

#include "gDesktopLink.h"

#include <string.h>

/* the longest text looked at: a link longer than this is no link of ours (a Direct Connect name has up to 253
   characters) */
#define LINK_MAX 320

static int TokenChar( char c )
{
    return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' ) || c == '_' || c == '-';
}

/* the length of the token at s (up to the next '/' or the end), 0 if it holds another character */
static size_t Token( char const * s )
{
    size_t n = 0;
    while ( s[n] && s[n] != '/' )
    {
        if ( !TokenChar( s[n] ) )
            return 0;
        ++n;
    }
    return n;
}

static int Starts( char const * s, char const * prefix )
{
    return strncmp( s, prefix, strlen( prefix ) ) == 0;
}

/* path: the route without its leading "/" and without a "/" at its end; 1 if it is one of ours */
static int Known( char const * path )
{
    size_t n;
    if ( Starts( path, "clip/" ) )
    {
        n = Token( path + 5 );
        return n >= 8 && n <= 64 && path[5 + n] == 0;
    }
    if ( Starts( path, "replay/" ) )
    {
        n = Token( path + 7 );
        return n == 32 && path[7 + n] == 0;
    }
    if ( Starts( path, "pickup/" ) )
    {
        /* a match's number */
        for ( n = 0; path[7 + n] >= '0' && path[7 + n] <= '9'; ++n )
            ;
        return n >= 1 && n <= 18 && path[7 + n] == 0;
    }
    if ( strcmp( path, "tournaments" ) == 0 )
        return 1;
    if ( Starts( path, "tournaments/" ) )
    {
        char const * rest = path + 12;
        /* /team or /teams, then a slug; or a slug alone */
        if ( Starts( rest, "teams/" ) )
            rest += 6;
        else if ( Starts( rest, "team/" ) )
            rest += 5;
        n = Token( rest );
        return n >= 1 && n <= 64 && rest[n] == 0;
    }
    return 0;
}

/* ---- the invites: join/<server id>[/<invite code>] and connect/<host:port>[/<invite code>] ---- */

/* the platform's server id as its signalling gateway routes one (A-Z a-z 0-9 first, then also . _ -, at most 64), up to
   the next '/' or the end; its length, 0 if it is none */
static size_t ServerId( char const * s )
{
    size_t n = 0;
    if ( !TokenChar( s[0] ) || s[0] == '_' || s[0] == '-' )
        return 0;
    while ( s[n] && s[n] != '/' )
    {
        if ( !( TokenChar( s[n] ) || s[n] == '.' ) || n >= 64 )
            return 0;
        ++n;
    }
    return n;
}

/* the sender's invite code (the platform's: a-z 0-9 _ -, at most 32), to the end of s; 1 if s is one */
static int InviteCode( char const * s )
{
    size_t n;
    for ( n = 0; s[n]; ++n )
        if ( !( ( s[n] >= 'a' && s[n] <= 'z' ) || ( s[n] >= '0' && s[n] <= '9' ) || s[n] == '_' || s[n] == '-' ) || n >= 32 )
            return 0;
    return n >= 1;
}

static int Digit( char c )
{
    return c >= '0' && c <= '9';
}

static int Hex( char c )
{
    return Digit( c ) || ( c >= 'a' && c <= 'f' ) || ( c >= 'A' && c <= 'F' );
}

/* an IPv4 address of exactly s[0..n): four numbers 0-255 with dots between, no leading zero */
static int Ipv4( char const * s, size_t n )
{
    size_t i = 0;
    int part;
    for ( part = 0; part < 4; ++part )
    {
        size_t digits = 0;
        int value = 0;
        if ( part > 0 )
        {
            if ( i >= n || s[i] != '.' )
                return 0;
            ++i;
        }
        while ( i < n && Digit( s[i] ) )
        {
            if ( ++digits > 3 )
                return 0;
            value = value * 10 + ( s[i] - '0' );
            ++i;
        }
        if ( digits == 0 || value > 255 || ( digits > 1 && s[i - digits] == '0' ) )
            return 0;
    }
    return i == n;
}

/* an IPv6 address of exactly s[0..n), without brackets or zone: groups of 1-4 hex digits, eight of them, or fewer with one
   "::"; the last two groups may be an IPv4 address */
static int Ipv6( char const * s, size_t n )
{
    size_t i = 0;
    int groups = 0, gap = 0;
    if ( n < 2 || n > 45 )
        return 0;
    if ( s[0] == ':' )
    {
        if ( s[1] != ':' )
            return 0;
        gap = 1;
        i = 2;
    }
    while ( i < n )
    {
        size_t const start = i;
        size_t digits = 0;
        while ( i < n && Hex( s[i] ) )
        {
            ++i;
            ++digits;
        }
        if ( i < n && s[i] == '.' )
        {
            /* the IPv4 address: to the end */
            if ( !Ipv4( s + start, n - start ) )
                return 0;
            groups += 2;
            break;
        }
        if ( digits == 0 || digits > 4 )
            return 0;
        ++groups;
        if ( i == n )
            break;
        if ( s[i] != ':' )
            return 0;
        ++i;
        if ( i < n && s[i] == ':' )
        {
            if ( gap )
                return 0;
            gap = 1;
            ++i;
        }
        else if ( i == n )
            return 0; /* one ':' at the end */
    }
    return gap ? groups <= 7 : groups == 8;
}

/* a host name of exactly s[0..n): two labels or more of A-Z a-z 0-9 -, each 1-63 long without '-' at its ends, at most
   253 in all. A name whose last label is a number is an IPv4 address or nothing */
static int HostName( char const * s, size_t n )
{
    size_t i = 0, labels = 0, last = 0;
    if ( n == 0 || n > 253 )
        return 0;
    while ( i < n )
    {
        size_t const start = i;
        while ( i < n && s[i] != '.' )
        {
            if ( !( ( s[i] >= 'a' && s[i] <= 'z' ) || ( s[i] >= 'A' && s[i] <= 'Z' ) || Digit( s[i] ) || s[i] == '-' ) )
                return 0;
            ++i;
        }
        if ( i == start || i - start > 63 || s[start] == '-' || s[i - 1] == '-' )
            return 0;
        last = start;
        ++labels;
        if ( i < n && ++i == n )
            return 0; /* a '.' at the end */
    }
    if ( labels < 2 )
        return 0;
    for ( i = last; i < n && Digit( s[i] ); ++i )
        ;
    return i == n ? Ipv4( s, n ) : 1;
}

/* host:port at s, up to the next '/' or the end: a name, an IPv4 address or an IPv6 address in brackets, then the port
   1-65535 without a leading zero; its length, 0 if it is none */
static size_t HostPort( char const * s )
{
    size_t n = 0, colon, i;
    long port = 0;
    while ( s[n] && s[n] != '/' )
        ++n;
    /* the port: the digits after the last ':' */
    for ( colon = n; colon > 0 && s[colon - 1] != ':'; --colon )
        ;
    if ( colon == 0 || n - colon < 1 || n - colon > 5 || s[colon] == '0' )
        return 0;
    for ( i = colon; i < n; ++i )
    {
        if ( !Digit( s[i] ) )
            return 0;
        port = port * 10 + ( s[i] - '0' );
    }
    if ( port < 1 || port > 65535 )
        return 0;
    --colon; /* now at the ':' */
    if ( s[0] == '[' )
        return colon >= 3 && s[colon - 1] == ']' && Ipv6( s + 1, colon - 2 ) ? n : 0;
    return HostName( s, colon ) ? n : 0;
}

/* path: as Known's; 1 if it is an invite. The path stays as it is: the page reads it as the site's invite link
   (/?join=<id> or /?connect=<host:port>, with c=invite and l=<code>; web/page/src/platform/desktopLinksModel.ts) */
static int Invite( char const * path )
{
    char const * value;
    size_t n;
    if ( Starts( path, "join/" ) )
    {
        value = path + 5;
        n = ServerId( value );
    }
    else if ( Starts( path, "connect/" ) )
    {
        value = path + 8;
        n = HostPort( value );
    }
    else
        return 0;
    return n > 0 && ( value[n] == 0 || ( value[n] == '/' && InviteCode( value + n + 1 ) ) );
}

int gDesktopLinkRoute( char const * text, char * out, size_t size )
{
    char path[LINK_MAX + 1];
    size_t length, i;
    int scheme = 0;
    if ( out && size )
        out[0] = 0;
    if ( !text || !out || size < 2 )
        return 0;
    length = strlen( text );
    if ( length == 0 || length > LINK_MAX )
        return 0;
    /* the scheme, in any case; then "//" or nothing */
    if ( length >= 12 )
    {
        static char const name[] = "retrocycles:";
        for ( i = 0; i < 12; ++i )
        {
            char c = text[i];
            if ( c >= 'A' && c <= 'Z' )
                c = (char)( c - 'A' + 'a' );
            if ( c != name[i] )
                break;
        }
        if ( i == 12 )
        {
            scheme = 1;
            text += 12;
            /* retrocycles://clip/..., else retrocycles:clip/... or retrocycles:/clip/... */
            if ( text[0] == '/' && text[1] == '/' )
                text += 2;
            else if ( text[0] == '/' )
                ++text;
        }
        else if ( text[0] != '/' )
            return 0;
    }
    else if ( text[0] != '/' )
        return 0;
    /* the page's path */
    if ( *text == '/' && !scheme )
        ++text;
    length = strlen( text );
    if ( length == 0 || length >= sizeof( path ) )
        return 0;
    memcpy( path, text, length + 1 );
    if ( path[length - 1] == '/' )
        path[--length] = 0;
    if ( length == 0 || !( Known( path ) || Invite( path ) ) )
        return 0;
    if ( length + 2 > size )
        return 0;
    out[0] = '/';
    memcpy( out + 1, path, length + 1 );
    return 1;
}
