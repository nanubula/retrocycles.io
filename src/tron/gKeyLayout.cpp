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

#include "config.h"
#include "gKeyLayout.h"
#include "rSDL.h"
#include "uKeyCodes.h"

#include <utility>
#include <vector>

#if !defined( DEDICATED ) && defined( AA_SDL3 ) && !defined( __EMSCRIPTEN__ )

int gKeyLayoutSymFromCode( char const * code )
{
    if ( !code )
        return 0;
    SDL_Scancode const scancode = sr_ScancodeOfLayoutCode( code );
    if ( scancode != SDL_SCANCODE_UNKNOWN )
        return sr_KeysymOfScancode( scancode );
    return su_KeySymFromCode( code );
}

// the layout's keys first, in the order of rSDL3.cpp's table, then the other keys of the US table by number
// (copies: su_KeyCodeFromSym names the F keys in one buffer)
static std::vector< std::pair< std::string, int > > Pairs()
{
    std::vector< std::pair< std::string, int > > pairs;
    for ( int i = 0; char const * code = sr_LayoutCode( i ); ++i )
    {
        int const sym = sr_KeysymOfScancode( sr_ScancodeOfLayoutCode( code ) );
        if ( sym > 0 )
            pairs.emplace_back( code, sym );
    }
    for ( int sym = 1; sym < SDLK_LAST; ++sym )
    {
        char const * code = su_KeyCodeFromSym( sym );
        if ( code && *code && sr_ScancodeOfLayoutCode( code ) == SDL_SCANCODE_UNKNOWN )
            pairs.emplace_back( code, sym );
    }
    return pairs;
}

char const * gKeyLayoutCodeFromSym( int sym )
{
    if ( sym <= 0 )
        return "";
    // the layout's keys have names of their own (rSDL3.cpp), the others su_KeyCodeFromSym's
    for ( int i = 0; char const * code = sr_LayoutCode( i ); ++i )
        if ( sr_KeysymOfScancode( sr_ScancodeOfLayoutCode( code ) ) == sym )
            return code;
    char const * code = su_KeyCodeFromSym( sym );
    if ( code && *code && sr_ScancodeOfLayoutCode( code ) == SDL_SCANCODE_UNKNOWN )
        return code;
    return "";
}

std::string gKeyLayoutKeysJson()
{
    // the names are ASCII words: no escapes
    std::string json = "[";
    for ( auto const & pair : Pairs() )
    {
        if ( json.size() > 1 )
            json += ",";
        json += "[\"" + pair.first + "\"," + std::to_string( pair.second ) + "]";
    }
    return json + "]";
}

#endif
