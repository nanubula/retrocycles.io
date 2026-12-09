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

#ifndef ArmageTron_HUD_DRAW_H
#define ArmageTron_HUD_DRAW_H

// What the game-drawn MODERN HUD draws with (gHudModern.cpp: the rail; gHudFeed.cpp: the game feed; gHudChat.cpp: the
// chat lines): colours, a canvas in the view's pixels, runs of text in Akshar SemiBold (textures/hud_font.png,
// gHudFont.inc) or in the chat's faces (textures/hud_font_chat.png, gHudFontChat.inc) and the page's unit `hu`.
// Client only: the drawing needs GL.

#include "defs.h"

#include <string>
#include <vector>

namespace gHudDraw
{
#include "gHudFont.inc"
#include "gHudFontChat.inc"

//! the faces: Akshar SemiBold (the page's --font-label at 600, hud_font.png), and the chat's Overpass Regular and
//! SemiBold (--font-ui at 400 and 600) and Akshar Regular (hud_font_chat.png)
enum Face { LABEL, UI, UI_BOLD, LABEL_REGULAR };

//! the minus sign (U+2212) in the HUD's Latin-1 text: the byte 0x7f, which the game never prints
char const MINUS = 0x7f;

//! a face's ascent and descent as the browser takes them for its line boxes, in ems
REAL Ascent( Face face );
REAL Descent( Face face );

struct Colour
{
    REAL r, g, b, a;
};
Colour Rgb( int r, int g, int b, REAL a = 1 );
//! 0xRRGGBB
Colour Hex( int rgb, REAL a = 1 );

//! Akshar's advances at weight 500 against 600 (the variable font, its Latin characters together): text the page sets
//! at 500 is drawn this much narrower
REAL const MEDIUM = .95f;

//! the page's unit: one pixel in a 1280x720 view, growing with the view to 1.6 (styles/hud.css --hu); `least`: the
//! smallest it gets (FEED_HU for the game feed)
REAL Hu( REAL width, REAL height, REAL least = 1 );
REAL const FEED_HU = .8f; // hud.css .feed --hu: in a small window the feed gets smaller than the rail does

//! a character's place in a face's grid: 32..126, then 161..255, then MINUS; any other as "?"
int Glyph( unsigned char c );

//! false when the face's atlas image could not be read (its text is not drawn)
bool FontReady( Face face );

//! drawing in the view's pixels, the origin at its top left, between BeginQuads() and RenderEnd()
struct Canvas
{
    REAL width, height;

    REAL X( REAL px ) const { return -1 + 2 * px / width; }
    REAL Y( REAL px ) const { return 1 - 2 * px / height; }

    void Rect( REAL x, REAL y, REAL w, REAL h, Colour const & c ) const;

    //! a quad from colour `from` on its edge (x0, y0)-(x1, y1) to `to` on (x2, y2)-(x3, y3)
    void Fade( REAL x0, REAL y0, REAL x1, REAL y1, REAL x2, REAL y2, REAL x3, REAL y3, Colour const & from, Colour const & to ) const;
};

//! a run of text in one size: `size` the font size in pixels (the em), `spacing` the space after each letter in ems,
//! `tabular` gives every digit the widest digit's place, `narrow` draws the letters that much narrower (MEDIUM: the
//! page's weight 500 from the one SemiBold font), `face` the face (LABEL unless set), `cutLeft` and `cutRight` the
//! window's x it is drawn in: a letter across one is cut there, as a text field's edge cuts its text; `cutTop` and
//! `cutBottom` the same for y (a scrolled list's box). The text is Latin-1; in LABEL and LABEL_REGULAR the bytes 0x80..0x8F
//! are the Esc menu's Polish letters (gHudMenuSort.h gMenuWord), from LABEL's atlas
struct Text
{
    std::string text;
    REAL size, spacing;
    bool tabular;
    REAL narrow;
    Face face;
    REAL cutLeft, cutRight, cutTop, cutBottom;

    Text( std::string const & t, REAL s, REAL letterSpacing = 0, bool tab = false ): text( t ), size( s ), spacing( letterSpacing ), tabular( tab ), narrow( 1 ), face( LABEL ), cutLeft( -1e9f ), cutRight( 1e9f ), cutTop( -1e9f ), cutBottom( 1e9f ) {}

    REAL Advance( unsigned char c ) const;
    REAL Width() const;
    //! the quads of the text with its left end at x and its baseline at y; a letter whose right end would pass
    //! `clip` is left out
    void Quads( Canvas const & canvas, REAL x, REAL y, Colour const & c, REAL clip = 1e9, int atlas = -1 ) const;
    //! true when a letter of the run is in this atlas (0 LABEL's, 1 the chat's)
    bool Uses( int atlas ) const;
};

//! the text of the frame: collected while the shapes are drawn, then drawn in one pass over them, each run on its dark
//! shadow when `shadow` is on (the page's text-shadow, which keeps the words legible over a lit wall)
struct TextPass
{
    struct Run
    {
        Text text;
        REAL x, y;
        Colour colour;
        REAL clip;
    };
    std::vector< Run > runs;
    bool shadow;
    bool outline; // a thin dark outline all round the letters instead, for words with nothing behind them (the game feed)

    TextPass(): shadow( true ), outline( false ) {}

    void Add( Text const & text, REAL x, REAL baseline, Colour const & colour, REAL clip = 1e9 )
    {
        Run const run = { text, x, baseline, colour, clip };
        runs.push_back( run );
    }
    void Draw( Canvas const & canvas, REAL hu );
};
}

#endif
