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

/* the longest text looked at: a link longer than this is no link of ours */
#define LINK_MAX 160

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
    if ( length == 0 || !Known( path ) )
        return 0;
    if ( length + 2 > size )
        return 0;
    out[0] = '/';
    memcpy( out + 1, path, length + 1 );
    return 1;
}
