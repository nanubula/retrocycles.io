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

#ifndef ArmageTron_HUD_SCORES_H
#define ArmageTron_HUD_SCORES_H

//! The score table drawn by the game (the desktop client's INTERFACE_SCORES 2): the page's scoreboard on its MATCH tab
//! (web/page/src/components/Scoreboard.tsx, styles/boards.css) in the same place, sizes, columns, order, groups and
//! colours, read from the game: the players, their teams, scores, the deaths this client saw, pings. It shows while
//! the SCORE key (or the game, between rounds) shows the table; the classic table is not drawn then, and the chat
//! lines the game draws (gHudChat.cpp) step aside, as the page's do.

//! true while this table is the chosen one (the desktop client's INTERFACE_SCORES 2)
bool gHudScoresActive();

//! true while it shows: chosen, and the table asked for
bool gHudScoresShown();

//! draws the table in the whole window, `width` x `height` pixels, in the window's -1..1 coordinates
void gHudScoresDraw( int width, int height );

#endif
