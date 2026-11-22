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

#ifndef ArmageTron_HUD_MODERN_H
#define ArmageTron_HUD_MODERN_H

class ePlayer;

//! The MODERN HUD drawn by the game: the page's rail (web/page/src/components/CycleHud.tsx and styles/hud.css) with the
//! same measures, colours and font, so a desktop player gets that look with no page over the game. The rubber left in
//! cells with its figure, the brake under it, the speed at the right, the screen's edges warming as the rubber runs out
//! (HUD_RUBBER_GLOW) and the riders still alive (HUD_ALIVE_COUNT).

//! true while this HUD is the chosen one (the desktop client's INTERFACE_HUD 2)
bool gHudModernActive();

//! draws it for the player of the selected viewport, `width` x `height` pixels, in the viewport's -1..1 coordinates
void gHudModernDraw( ePlayer * player, int width, int height );

#endif
