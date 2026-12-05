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

#ifndef ArmageTron_HUD_MENU_H
#define ArmageTron_HUD_MENU_H

#include <string>

//! The Esc menu drawn by the game (the desktop client with INTERFACE_MENU 1, in a game): the page's in-game menu on its
//! home view (web/page/src/components/GameMenu.tsx, styles/first-minute.css) in the same place, sizes, lanes, order,
//! words and colours, with no page over the game. A page over a borderless full screen game makes the driver change
//! how it shows the frames, and the player sees that change as a black flash; this menu never shows the page.
//! The room's players by team in as many columns as fit (gHudMenuSort.h), so the lanes stay on the screen.
//! RESUME, INVITE (the link to the clipboard) and LEAVE THE GAME act here. TEAMS, FRIENDS, SETTINGS and a player's
//! card open that part of the page directly (the `menuAct` event); Esc there comes back to this menu
//! (host_menu_back). The keys are the classic menu's: Up, Down, Tab, Enter, Space, Esc, and Left and Right between the
//! columns and panels; the mouse is the page's: the
//! pointer shows, hovering a lane focuses it, a click acts, a click on ESC or off the menu resumes, the wheel scrolls the
//! players. The game goes on behind it.

//! true when the INGAME_MENU key opens this menu now: the page's menu is chosen, the page is not over the game, and
//! the page has nothing for its own menu only (a challenge to a duel, a server's move, the team choice of a player on
//! no team)
bool gHudMenuWanted();

//! opens the menu, through st_ToDo: a classic menu loop with the game going on behind it, until the player leaves it
void gHudMenuOpen();

//! the menu again (host_menu_back): `act` and `player` say the lane the player went to the page from, which has the
//! focus again (gMenuAct names: "teams", "lineup", "friends", "settings", "player")
void gHudMenuBack( std::string const & act, int player );

//! true while it shows
bool gHudMenuShown();

//! draws it in the whole window, `width` x `height` pixels, in the window's -1..1 coordinates, over the game's frame and
//! its HUD (its own loop calls it, after the frame)
void gHudMenuDraw( int width, int height );

#endif
