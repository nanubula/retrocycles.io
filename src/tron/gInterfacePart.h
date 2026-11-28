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
// INTERFACE_HUD): 0 classic, 2 MODERN, drawn by the game. The page's own chat, table and HUD over the game (1) are the
// browser's only: a 1 from a settings file of an earlier build, the console, the page or an import
// loads as 2, and is saved as 2.
#ifndef ArmageTron_gInterfacePart_H
#define ArmageTron_gInterfacePart_H

#include "tConfiguration.h"

//! what a value of such a setting means on the desktop client
inline int gInterfacePartChoice( int value )
{
    return value == 1 ? 2 : value;
}

//! the setting: reads as tConfItem< int >, then gInterfacePartChoice
class gInterfacePartConf : public tConfItem< int >
{
public:
    gInterfacePartConf( char const * name, int & value ): tConfItemBase( name ), tConfItem< int >( value ) {}

    virtual void ReadVal( std::istream & s )
    {
        tConfItem< int >::ReadVal( s );
        *target = gInterfacePartChoice( *target );
    }
};

#endif
