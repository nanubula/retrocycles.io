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

#ifndef ArmageTron_TEXT_H
#define ArmageTron_TEXT_H

#include "defs.h"

#include <string>

//! Sharp text for the replay viewer: the name labels over the cycles in the game's font (textures/font.png), the
//! team names in the stands in Akshar Bold (textures/banner_font.png, the face of the page's score bug). A text
//! becomes a texture of its own (the game font's pixels kept square and a little bolder, so its edges stay straight
//! when a letter fills a third of the picture); mipmaps and anisotropic sampling keep it clean far off and seen
//! along a surface. Characters outside 32..126 show as "?".
class gTextTexture;

enum gTextFace
{
    gTextGame,      //!< the game's font: every character as wide as the capitals are high
    gTextBanner     //!< Akshar Bold, its own widths and a little space between the letters
};

//! the texture of a text (made once and kept while it is asked for: ask in every frame, do not hold it; at most 30 characters); null if the font cannot be read
gTextTexture * gTextFor( std::string const & text, gTextFace face = gTextGame );

//! where a text stands: centred on `origin` (the middle of its capitals), reading along `right`, its top towards
//! `up` (unit vectors), its capitals `size` high; in the game's font each character advances `size`
struct gTextFrame
{
    REAL origin[3], right[3], up[3];
    REAL size;
};

//! the text's width (its characters' advance)
REAL gTextWidth( gTextTexture const * text, REAL size );

//! draws the text in one colour (begins and ends its own quads; selects its texture)
void gTextDraw( gTextTexture * text, gTextFrame const & frame, REAL r, REAL g, REAL b, REAL a );

#endif
