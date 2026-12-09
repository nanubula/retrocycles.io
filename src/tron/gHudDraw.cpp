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

/* The game-drawn HUD's drawing helpers: see gHudDraw.h. */

#include "gHudDraw.h"

#ifndef DEDICATED

#include "rTexture.h"
#include "rRender.h"
#include "rGL.h"
#include "rSDL.h"

#include <algorithm>

namespace gHudDraw
{
Colour Rgb( int r, int g, int b, REAL a )
{
    Colour const c = { r / 255.f, g / 255.f, b / 255.f, a };
    return c;
}

Colour Hex( int rgb, REAL a )
{
    return Rgb( ( rgb >> 16 ) & 255, ( rgb >> 8 ) & 255, rgb & 255, a );
}

REAL Hu( REAL width, REAL height, REAL least )
{
    return std::max( least, std::min( REAL( 1.6 ), std::min( .000651f * width, .000977f * height ) ) );
}

int Glyph( unsigned char c )
{
    if ( c >= 32 && c <= 126 )
        return c - 32;
    if ( c >= 161 )
        return c - 161 + 95;
    if ( c == static_cast< unsigned char >( MINUS ) )
        return 190;
    if ( c >= 0x80 && c < 0x80 + HUD_EXTRA )
        return HUD_GLYPHS + ( c - 0x80 );
    return '?' - 32;
}

REAL Ascent( Face face )
{
    // both Akshar faces have Akshar's metrics: the chat atlas has them as its third face
    return CHAT_ASCENT[ face == UI || face == UI_BOLD ? 0 : 2 ];
}

REAL Descent( Face face )
{
    return CHAT_DESCENT[ face == UI || face == UI_BOLD ? 0 : 2 ];
}

namespace
{
//! an atlas: white with the image's coverage as its alpha
class gHudFontTexture: public rISurfaceTexture
{
public:
    //! `sharp`: no mipmaps when it is drawn smaller (the chat's text, about half its em: a mipmap blend thins it)
    gHudFontTexture( char const * path, int width, int height, bool sharp ): rISurfaceTexture( rTextureGroups::TEX_OBJ, false, false, true ), path_( path ), width_( width ), height_( height ), sharp_( sharp ), tried_( false ) {}

    //! false if the image is not there
    bool Ready()
    {
        if ( !tried_ )
        {
            tried_ = true;
            rSurface surface( path_ );
            SDL_Surface * s = surface.GetSurface();
            if ( s && s->w == width_ && s->h == height_ )
            {
#ifndef __EMSCRIPTEN__
                if ( SDL_MUSTLOCK( s ) )
                    SDL_LockSurface( s );
#endif
#if SDL_VERSION_ATLEAST(3,0,0)
                int const bpp = SDL_BYTESPERPIXEL( s->format );
#else
                int const bpp = s->format->BytesPerPixel;
#endif
                // white with the coverage as its alpha. The image is gray, or gray in every colour channel: the first
                // byte of a pixel is its coverage
                rgba_.assign( size_t( width_ ) * height_ * 4, 255 );
                for ( int y = 0; y < height_; ++y )
                    for ( int x = 0; x < width_; ++x )
                        rgba_[ ( size_t( y ) * width_ + x ) * 4 + 3 ] = static_cast< Uint8 const * >( s->pixels )[ y * s->pitch + x * bpp ];
#ifndef __EMSCRIPTEN__
                if ( SDL_MUSTLOCK( s ) )
                    SDL_UnlockSurface( s );
#endif
            }
        }
        return !rgba_.empty();
    }

protected:
    //! the text is no model texture: it is drawn also with TEXTURE_MODE_2 (Models) off. There the atlas was never made,
    //! and every letter drew as a box of its colour. Off, it takes the default filters
    virtual void OnSelect( bool )
    {
        loaded_ = false;
        rISurfaceTexture::OnSelect( true );
        if ( loaded_ && rTextureGroups::TextureMode[ rTextureGroups::TEX_OBJ ] < 0 )
        {
            glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR );
            glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
        }
    }

    virtual void OnSelect()
    {
        loaded_ = true;
        glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
        glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
        gluBuild2DMipmaps( GL_TEXTURE_2D, GL_RGBA, width_, height_, GL_RGBA, GL_UNSIGNED_BYTE, &rgba_[0] );
        glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, sharp_ ? GL_LINEAR : GL_LINEAR_MIPMAP_LINEAR );
        glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
    }

private:
    char const * path_;
    int width_, height_;
    bool sharp_;
    bool tried_;
    bool loaded_ = false; //!< OnSelect() uploaded the atlas in this selection
    std::vector< unsigned char > rgba_;
};

//! LABEL's atlas, or the chat's (the other faces)
gHudFontTexture & Font( Face face )
{
    static gHudFontTexture label( "textures/hud_font.png", HUD_FONT_W, HUD_FONT_H, false );
    static gHudFontTexture chat( "textures/hud_font_chat.png", CHAT_FONT_W, CHAT_FONT_H, true );
    return face == LABEL ? label : chat;
}

//! one of the Esc menu's Polish letters (Glyph): LABEL's atlas has them for LABEL and LABEL_REGULAR, the UI faces none
bool Extra( int glyph )
{
    return glyph >= HUD_GLYPHS;
}

//! the glyph a face draws: a Polish letter outside the Akshar faces is "?"
int FaceGlyph( Face face, int glyph )
{
    return Extra( glyph ) && face != LABEL && face != LABEL_REGULAR ? '?' - 32 : glyph;
}

//! a character's advance in ems
REAL Em( Face face, int glyph )
{
    glyph = FaceGlyph( face, glyph );
    if ( Extra( glyph ) )
        return HUD_EXTRA_ADVANCE[ ( face == LABEL ? 0 : HUD_EXTRA ) + glyph - HUD_GLYPHS ] / REAL( HUD_EM );
    if ( face == LABEL )
        return HUD_ADVANCE[ glyph ] / REAL( HUD_EM );
    return CHAT_ADVANCE[ ( face - 1 ) * CHAT_GLYPHS + glyph ] * .001f;
}

//! the atlas a glyph of a face is drawn from: 0 LABEL's, 1 the chat's
int AtlasOf( Face face, int glyph )
{
    return face == LABEL || Extra( FaceGlyph( face, glyph ) ) ? 0 : 1;
}

REAL DigitAdvance( Face face )
{
    static REAL widest[4] = { 0, 0, 0, 0 };
    if ( !widest[face] )
        for ( char c = '0'; c <= '9'; ++c )
            widest[face] = std::max( widest[face], Em( face, Glyph( c ) ) );
    return widest[face];
}
}

bool FontReady( Face face )
{
    return Font( face ).Ready();
}

void Canvas::Rect( REAL x, REAL y, REAL w, REAL h, Colour const & c ) const
{
    if ( w <= 0 || h <= 0 )
        return;
    glColor4f( c.r, c.g, c.b, c.a );
    glVertex2f( X( x ), Y( y ) );
    glVertex2f( X( x + w ), Y( y ) );
    glVertex2f( X( x + w ), Y( y + h ) );
    glVertex2f( X( x ), Y( y + h ) );
}

void Canvas::Fade( REAL x0, REAL y0, REAL x1, REAL y1, REAL x2, REAL y2, REAL x3, REAL y3, Colour const & from, Colour const & to ) const
{
    glColor4f( from.r, from.g, from.b, from.a );
    glVertex2f( X( x0 ), Y( y0 ) );
    glVertex2f( X( x1 ), Y( y1 ) );
    glColor4f( to.r, to.g, to.b, to.a );
    glVertex2f( X( x2 ), Y( y2 ) );
    glVertex2f( X( x3 ), Y( y3 ) );
}

REAL Text::Advance( unsigned char c ) const
{
    REAL const own = tabular && c >= '0' && c <= '9' ? DigitAdvance( face ) : Em( face, Glyph( c ) );
    return ( own * narrow + spacing ) * size;
}

REAL Text::Width() const
{
    REAL w = 0;
    for ( size_t i = 0; i < text.size(); ++i )
        w += Advance( text[i] );
    return w;
}

bool Text::Uses( int atlas ) const
{
    for ( size_t i = 0; i < text.size(); ++i )
        if ( AtlasOf( face, Glyph( text[i] ) ) == atlas )
            return true;
    return false;
}

void Text::Quads( Canvas const & canvas, REAL x, REAL y, Colour const & c, REAL clip, int atlas ) const
{
    glColor4f( c.r, c.g, c.b, c.a );
    for ( size_t i = 0; i < text.size(); ++i )
    {
        unsigned char const ch = text[i];
        int const g = FaceGlyph( face, Glyph( ch ) );
        REAL const advance = Advance( ch );
        if ( x + advance - spacing * size > clip )
            break;
        // a letter of LABEL's atlas: LABEL's, or a Polish letter of LABEL_REGULAR (its cells after LABEL's own)
        bool const label = AtlasOf( face, g ) == 0;
        if ( ch != ' ' && ( atlas < 0 || atlas == ( label ? 0 : 1 ) ) )
        {
            int const em = label ? HUD_EM : CHAT_EM;
            int const cellW = label ? HUD_CELL_W : CHAT_CELL_W, cellH = label ? HUD_CELL_H : CHAT_CELL_H;
            int const columns = label ? HUD_COLUMNS : CHAT_COLUMNS, penX = label ? HUD_PEN_X : CHAT_PEN_X;
            int const baseline = label ? HUD_BASELINE : CHAT_BASELINE[ face - 1 ];
            int const first = label ? ( Extra( g ) && face != LABEL ? HUD_EXTRA : 0 ) : ( face - 1 ) * CHAT_GLYPHS;
            REAL const fontW = label ? HUD_FONT_W : CHAT_FONT_W, fontH = label ? HUD_FONT_H : CHAT_FONT_H;
            REAL const k = size / em, kx = k * narrow;
            // a digit in a wider place stands in its middle
            REAL const own = ( Em( face, g ) * narrow + spacing ) * size;
            REAL const left = x + ( advance - own ) * .5f - penX * kx, top = y - baseline * k;
            int const n = first + g;
            int const cx = ( n % columns ) * cellW, cy = ( n / columns ) * cellH;
            REAL u0 = cx / fontW, u1 = ( cx + cellW ) / fontW;
            REAL v0 = cy / fontH, v1 = ( cy + cellH ) / fontH;
            REAL y0 = top, y1 = top + cellH * k;
            REAL const dv = ( v1 - v0 ) / ( y1 - y0 );
            if ( y0 < cutTop )
            {
                v0 += ( cutTop - y0 ) * dv;
                y0 = cutTop;
            }
            if ( y1 > cutBottom )
            {
                v1 -= ( y1 - cutBottom ) * dv;
                y1 = cutBottom;
            }
            // cut at the window's edges: the quad and its texture alike
            REAL x0 = left, x1 = left + cellW * kx;
            REAL const du = ( u1 - u0 ) / ( x1 - x0 );
            if ( x0 < cutLeft )
            {
                u0 += ( cutLeft - x0 ) * du;
                x0 = cutLeft;
            }
            if ( x1 > cutRight )
            {
                u1 -= ( x1 - cutRight ) * du;
                x1 = cutRight;
            }
            if ( x1 > x0 && y1 > y0 )
            {
                glTexCoord2f( u0, v0 );
                glVertex2f( canvas.X( x0 ), canvas.Y( y0 ) );
                glTexCoord2f( u1, v0 );
                glVertex2f( canvas.X( x1 ), canvas.Y( y0 ) );
                glTexCoord2f( u1, v1 );
                glVertex2f( canvas.X( x1 ), canvas.Y( y1 ) );
                glTexCoord2f( u0, v1 );
                glVertex2f( canvas.X( x0 ), canvas.Y( y1 ) );
            }
        }
        x += advance;
    }
}

void TextPass::Draw( Canvas const & canvas, REAL hu )
{
    // one pass per atlas: LABEL's, then the chat's (a run of LABEL_REGULAR with a Polish letter is in both)
    for ( int atlas = 0; atlas < 2; ++atlas )
    {
        bool any = false;
        for ( size_t i = 0; i < runs.size() && !any; ++i )
            any = runs[i].text.Uses( atlas );
        Face const face = atlas == 0 ? LABEL : UI;
        if ( !any || !Font( face ).Ready() )
            continue;
        Font( face ).Select();
        glEnable( GL_TEXTURE_2D );
        BeginQuads();
        if ( outline )
        {
            // hud.css .feed-line text-shadow; it fades with the run
            REAL const d = std::max( REAL( 1.25 ), 1.7f * hu ), s = .7f * d;
            REAL const at[9][2] = { { 0, 2 * d }, { d, 0 }, { -d, 0 }, { 0, d }, { 0, -d }, { s, s }, { -s, s }, { s, -s }, { -s, -s } };
            for ( size_t i = 0; i < runs.size(); ++i )
            {
                if ( !runs[i].text.Uses( atlas ) )
                    continue;
                for ( int k = 0; k < 9; ++k )
                {
                    Colour const dark = { 4 / 255.f, 6 / 255.f, 9 / 255.f, ( k ? .72f : .45f ) * runs[i].colour.a };
                    runs[i].text.Quads( canvas, runs[i].x + at[k][0], runs[i].y + at[k][1], dark, runs[i].clip + at[k][0], atlas );
                }
            }
        }
        else if ( shadow )
        {
            Colour const dark = { 0, 0, 0, .55f };
            REAL const d = std::max( REAL( 1 ), hu );
            for ( size_t i = 0; i < runs.size(); ++i )
            {
                if ( !runs[i].text.Uses( atlas ) )
                    continue;
                runs[i].text.Quads( canvas, runs[i].x, runs[i].y + d, dark, runs[i].clip, atlas );
                runs[i].text.Quads( canvas, runs[i].x - d * .5f, runs[i].y + d * .5f, dark, runs[i].clip, atlas );
                runs[i].text.Quads( canvas, runs[i].x + d * .5f, runs[i].y + d * .5f, dark, runs[i].clip, atlas );
            }
        }
        for ( size_t i = 0; i < runs.size(); ++i )
            if ( runs[i].text.Uses( atlas ) )
                runs[i].text.Quads( canvas, runs[i].x, runs[i].y, runs[i].colour, runs[i].clip, atlas );
        RenderEnd();
        glDisable( GL_TEXTURE_2D );
    }
}
}

#endif
