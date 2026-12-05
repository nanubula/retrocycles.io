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

#ifndef ArmageTron_GKEYLAYOUT_H
#define ArmageTron_GKEYLAYOUT_H

/* The desktop client's page names keys by their place (KeyboardEvent.code); the game's key events carry the character
   of the key with the player's layout (rSDL3.cpp sr_KeysymOfScancode). Here the page's names go to the game's numbers
   the way the key events do: on a German layout KeyY is 'z', on a French one KeyQ is 'a' and Quote is 249. Keys that
   type no character of the layout keep the US table (uKeyCodes.h), which the browser uses for every key. */

#include <string>

//! the game's number of the key with this page name, with the player's layout; 0 if none
int gKeyLayoutSymFromCode( char const * code );

//! the page's name of a key that gives this number with the player's layout (the first in gKeyLayoutKeysJson's list); "" if none
char const * gKeyLayoutCodeFromSym( int sym );

//! every page name with its number, as the page's JSON list [[code, sym], ...] (the boot's keys, _keys)
std::string gKeyLayoutKeysJson();

#endif
