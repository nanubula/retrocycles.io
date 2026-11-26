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

// rFontTTF.h: rTextField's text from a TrueType font (FONT_TYPE 1 to 6), with FreeType. Only builds with AA_FREETYPE
// compile rFontTTF.cpp (configure --enable-freetype, the desktop client). The glyphs of each cell size go into one
// texture of their own, rendered at that size in screen pixels, and each character is one quad in its rTextField cell,
// so the text keeps the bitmap font's layout.

#ifndef ArmageTron_rFontTTF_H
#define ArmageTron_rFontTTF_H

#include "defs.h"
#include "tString.h"

// the settings (rFont.cpp): FONT_TYPE, LINE_HEIGHT, FONT_FILE, FONT_FILE_CUSTOM, USE_CUSTOM_FONT
extern int sr_fontType;
extern REAL sr_lineHeight;
extern tString sr_fontFile;
extern tString sr_fontFileCustom;
extern int sr_useCustomFont;

#ifdef AA_FREETYPE

//! loads the font if the settings changed (FONT_TYPE, the font files, LINE_HEIGHT, the screen, ALPHA_BLEND); true if
//! text is drawn with it now
bool rTrueTypeReady();

//! puts the glyphs of text into the texture of this cell size and uploads it if it changed. Call before rTrueTypeRender
//! for a line, outside BeginQuads.
void rTrueTypePrepare( char const * text, int len, REAL cellWidth, REAL cellHeight );

//! draws c in the cell whose top left corner is left, top (screen coordinates, -1 to 1)
void rTrueTypeRender( unsigned char c, REAL left, REAL top, REAL cellWidth, REAL cellHeight );

//! drops the font and its textures; the next rTrueTypeReady loads them again
void rTrueTypeReset();

#endif

#endif
