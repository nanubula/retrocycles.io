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

#include "gText.h"

#ifndef DEDICATED

#include "rTexture.h"
#include "rRender.h"
#include "rGL.h"
#include "rSDL.h"
#include "tSysTime.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace
{
/* The game's font (rFont's: 16 x 8 cells of 16 x 32 pixels, thin strokes two pixels wide) read once as coverage.
   A text's texture keeps the face's pixels square: a font pixel is TX_K x TX_K texels, lit where its coverage is
   half or more, each lit pixel a little bolder (TX_BOLD texels each side). The capitals stand on cell rows 7 to
   22: a text's `size` is their height, and a character's advance is the same. */
struct Font
{
    bool tried = false, ok = false;
    int width = 0, height = 0;
    std::vector< float > cover;
    float At( int x, int y ) const
    {
        return x < 0 || y < 0 || x >= width || y >= height ? 0 : cover[ y * width + x ];
    }
};
Font sg_font;
Font sg_bannerFont;

/* The stand banners' font: Akshar Bold's characters 32..126 in a grid (textures/banner_font.png, its coverage
   white on black), and where each stands and how far it advances, both written by
   textures/tools/gen_banner_font.py */
#include "gTextBanner.inc"
int const BANNER_TRACK = 8;  //!< pixels between two letters (about a tenth of the capitals' height)
int const BANNER_PAD_X = 32, BANNER_PAD_Y = 48;  //!< a text texture's margin round the cells (the mipmaps')

bool FontLoad( gTextFace face = gTextGame )
{
    Font & font = face == gTextBanner ? sg_bannerFont : sg_font;
    if ( font.tried )
        return font.ok;
    font.tried = true;
    rSurface surface( face == gTextBanner ? "textures/banner_font.png" : "textures/font.png" );
    SDL_Surface * s = surface.GetSurface();
    if ( !s || s->w < 256 || s->h < 256 )
        return false;
#ifndef __EMSCRIPTEN__
    if ( SDL_MUSTLOCK( s ) )
        SDL_LockSurface( s );
#endif
#if SDL_VERSION_ATLEAST(3,0,0)
    int const bpp = SDL_BYTESPERPIXEL( s->format );
    SDL_PixelFormatDetails const * const details = SDL_GetPixelFormatDetails( s->format );
    SDL_Palette const * const palette = SDL_GetSurfacePalette( s );
#else
    int const bpp = s->format->BytesPerPixel;
#endif
    font.width = s->w;
    font.height = s->h;
    font.cover.assign( font.width * font.height, 0 );
    for ( int y = 0; y < s->h; ++y )
        for ( int x = 0; x < s->w; ++x )
        {
            Uint8 const * p = static_cast< Uint8 const * >( s->pixels ) + y * s->pitch + x * bpp;
            Uint32 pixel = 0;
            switch ( bpp )
            {
            case 1: pixel = *p; break;
            case 2: pixel = *reinterpret_cast< Uint16 const * >( p ); break;
            case 3: pixel = p[0] | ( p[1] << 8 ) | ( p[2] << 16 ); break;
            default: pixel = *reinterpret_cast< Uint32 const * >( p ); break;
            }
            Uint8 r = 0, g = 0, b = 0, a = 255;
#ifdef __EMSCRIPTEN__
            // the browser's SDL shim (web/wasm/sdlshim) has no SDL_GetRGBA: its PNGs are gray, RGB or RGBA by
            // mask, no palette
            if ( bpp == 1 )
                r = g = b = pixel;
            else
            {
                auto channel = []( Uint32 pixel, Uint32 mask, Uint8 none ) -> Uint8
                {
                    if ( !mask )
                        return none;
                    int shift = 0;
                    while ( !( ( mask >> shift ) & 1 ) )
                        ++shift;
                    return static_cast< Uint8 >( ( pixel & mask ) >> shift );
                };
                r = channel( pixel, s->format->Rmask, 0 );
                g = channel( pixel, s->format->Gmask, 0 );
                b = channel( pixel, s->format->Bmask, 0 );
                a = channel( pixel, s->format->Amask, 255 );
            }
#elif SDL_VERSION_ATLEAST(3,0,0)
            SDL_GetRGBA( pixel, details, palette, &r, &g, &b, &a );
#else
            SDL_GetRGBA( pixel, s->format, &r, &g, &b, &a );
#endif
            font.cover[ y * font.width + x ] = ( a / 255.f ) * ( std::max( r, std::max( g, b ) ) / 255.f );
        }
#ifndef __EMSCRIPTEN__
    if ( SDL_MUSTLOCK( s ) )
        SDL_UnlockSurface( s );
#endif
    font.ok = true;
    return true;
}

//! anisotropic sampling on the bound texture where the driver has it (up to 16; the driver clamps to its own most)
void Anisotropic()
{
    static int have = -1;
    if ( have < 0 )
    {
        char const * extensions = reinterpret_cast< char const * >( glGetString( GL_EXTENSIONS ) );
        have = extensions && strstr( extensions, "texture_filter_anisotropic" ) ? 1 : 0;
    }
    if ( have )
        glTexParameteri( GL_TEXTURE_2D, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY_EXT */, 16 );
}

// a text's texture: per character 16 x 24 font pixels (cell rows 4 to 27) at TX_K texels each, TX_PAD texels round
// it (the mipmaps' margin), 512 texels high
int const TX_K = 16, TX_PAD = 64, TX_ROW0 = 4, TX_ROWS = 24, TX_CAPS = 11; // TX_CAPS: the capitals' middle row
int const TX_BOLD = 4;     //!< texels a lit font pixel grows each side (strokes 2.5 font pixels)
int const TX_MAX_CHARS = 30;
}

//! a character's place in the banner font (32..126, others as "?")
int BannerIndex( char c )
{
    unsigned char const u = static_cast< unsigned char >( c );
    return ( u < BANNER_FIRST || u > BANNER_LAST ? '?' : u ) - BANNER_FIRST;
}

class gTextTexture: public rISurfaceTexture
{
public:
    gTextTexture( std::string const & text, gTextFace face, bool half = false )
    : rISurfaceTexture( rTextureGroups::TEX_OBJ, false, false, true ), text_( text ), face_( face ), pixels_( 0 ), half_( half )
    {
        // a text has no untextured look: with Models off (TEXTURE_MODE_2 -1) every name tag drew as a box of its colour
        LoadAlways();
        int need = (int)text_.size() * 16 * TX_K + 2 * TX_PAD;
        height_ = TX_ROWS * TX_K + 2 * TX_PAD;   // 512
        if ( face_ == gTextBanner )
        {
            for ( size_t i = 0; i < text_.size(); ++i )
                pixels_ += BANNER_ADVANCE[ BannerIndex( text_[i] ) ] + ( i ? BANNER_TRACK : 0 );
            need = pixels_ + 2 * BANNER_PAD_X;
            height_ = 1;
            while ( height_ < BANNER_CELL_H + 2 * BANNER_PAD_Y )
                height_ *= 2;   // 256
        }
        width_ = 64;
        while ( width_ < need )
            width_ *= 2;
    }

    std::string const & Text() const { return text_; }
    gTextFace Face() const { return face_; }
    //! the banner face: the text's advance in font pixels, and the texture's size in texels
    int Pixels() const { return pixels_; }
    int Width() const { return width_; }
    int Height() const { return height_; }
    //! what it takes on the graphics card, with its mipmaps
    size_t Bytes() const { return size_t( width_ ) * height_ * 4 * 4 / 3 / ( half_ ? 4 : 1 ); }
    double seen = 0; //!< when it was last asked for (gTextFor)
    //! texture coordinates of a point `column` font pixels along the text, `row` down the crop
    REAL U( REAL column ) const { return ( TX_PAD + column * TX_K ) / REAL( width_ ); }
    REAL V( REAL row ) const { return ( TX_PAD + row * TX_K ) / REAL( height_ ); }

protected:
    //! the font's coverage at font pixel (x, y) of the text (x along it, y a crop row), 0 outside
    float Pixel( int x, int y ) const
    {
        if ( x < 0 || y < 0 || y >= TX_ROWS || x >= (int)text_.size() * 16 )
            return 0;
        unsigned char c = text_[ x / 16 ];
        if ( c < 32 || c >= 128 )
            c = '?';
        return sg_font.At( ( c % 16 ) * 16 + x % 16, ( c / 16 ) * 32 + TX_ROW0 + y );
    }

    virtual void OnSelect()
    {
        if ( face_ == gTextBanner )
        {
            // the characters' cells side by side on the pen, the coverage as the alpha
            std::vector< unsigned char > rgba( width_ * height_ * 4, 255 );
            for ( int i = 0; i < width_ * height_; ++i )
                rgba[ i * 4 + 3 ] = 0;
            int pen = BANNER_PAD_X;
            for ( size_t i = 0; i < text_.size(); ++i )
            {
                int const k = BannerIndex( text_[i] );
                int const cx = ( k % BANNER_COLUMNS ) * BANNER_CELL_W, cy = ( k / BANNER_COLUMNS ) * BANNER_CELL_H;
                for ( int y = 0; y < BANNER_CELL_H; ++y )
                    for ( int x = 0; x < BANNER_CELL_W; ++x )
                    {
                        int const X = pen - BANNER_PEN_X + x, Y = BANNER_PAD_Y + y;
                        if ( X < 0 || X >= width_ || Y >= height_ )
                            continue;
                        unsigned char const v = (unsigned char)( 255 * sg_bannerFont.At( cx + x, cy + y ) + .5f );
                        unsigned char & a = rgba[ ( Y * width_ + X ) * 4 + 3 ];
                        a = std::max( a, v );
                    }
                pen += BANNER_ADVANCE[k] + BANNER_TRACK;
            }
            glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
            glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
            gluBuild2DMipmaps( GL_TEXTURE_2D, GL_RGBA, width_, height_, GL_RGBA, GL_UNSIGNED_BYTE, &rgba[0] );
            Anisotropic();
            return;
        }
        // the font pixels, lit or not, with a pixel of margin round the text
        int w = (int)text_.size() * 16 + 2, h = TX_ROWS + 2;
        std::vector< unsigned char > lit( w * h, 0 );
        for ( int y = 0; y < h; ++y )
            for ( int x = 0; x < w; ++x )
                lit[ y * w + x ] = Pixel( x - 1, y - 1 ) >= .5f;
        // Scale2x until a font pixel is TX_K texels: straight strokes stay square, a diagonal's steps become a
        // clean slope
        for ( int k = 1; k < TX_K; k *= 2 )
        {
            std::vector< unsigned char > big( 4 * w * h );
            auto at = [&]( int x, int y ) { return lit[ std::min( std::max( y, 0 ), h - 1 ) * w + std::min( std::max( x, 0 ), w - 1 ) ]; };
            for ( int y = 0; y < h; ++y )
                for ( int x = 0; x < w; ++x )
                {
                    unsigned char const P = at( x, y ), A = at( x, y - 1 ), B = at( x + 1, y ), C = at( x - 1, y ), D = at( x, y + 1 );
                    unsigned char * row0 = &big[ ( 2 * y ) * 2 * w + 2 * x ], * row1 = row0 + 2 * w;
                    row0[0] = C == A && C != D && A != B ? A : P;
                    row0[1] = A == B && A != C && B != D ? B : P;
                    row1[0] = D == C && D != B && C != A ? C : P;
                    row1[1] = B == D && B != A && D != C ? D : P;
                }
            lit.swap( big );
            w *= 2;
            h *= 2;
        }
        // texel (X, Y) in that map (the margin is TX_K texels)
        auto on = [&]( int X, int Y )
        {
            int const x = X - TX_PAD + TX_K, y = Y - TX_PAD + TX_K;
            return x >= 0 && y >= 0 && x < w && y < h && lit[ y * w + x ];
        };
        // a little bolder: a texel is lit where a lit texel lies within TX_BOLD across and down
        std::vector< unsigned char > rgba( width_ * height_ * 4, 255 );
        for ( int Y = 0; Y < height_; ++Y )
            for ( int X = 0; X < width_; ++X )
            {
                bool const v = on( X - TX_BOLD, Y - TX_BOLD ) || on( X + TX_BOLD, Y - TX_BOLD )
                               || on( X - TX_BOLD, Y + TX_BOLD ) || on( X + TX_BOLD, Y + TX_BOLD );
                rgba[ ( Y * width_ + X ) * 4 + 3 ] = v ? 255 : 0;
            }
        int tw = width_, th = height_;
        if ( half_ )
        {
            // the first mipmap as the texture: the same picture in a quarter of the memory
            tw /= 2;
            th /= 2;
            for ( int Y = 0; Y < th; ++Y )
                for ( int X = 0; X < tw; ++X )
                {
                    int const at = ( 2 * Y * width_ + 2 * X ) * 4 + 3, down = width_ * 4;
                    rgba[ ( Y * tw + X ) * 4 + 3 ] = (unsigned char)( ( rgba[at] + rgba[ at + 4 ] + rgba[ at + down ] + rgba[ at + down + 4 ] + 2 ) / 4 );
                }
        }
        glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
        glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
        gluBuild2DMipmaps( GL_TEXTURE_2D, GL_RGBA, tw, th, GL_RGBA, GL_UNSIGNED_BYTE, &rgba[0] );
        Anisotropic();
    }

private:
    std::string text_;
    gTextFace face_;
    int pixels_;
    int width_, height_;
    bool half_; //!< drawn on the screen, never larger than half of the texels above: kept at half the size
};

// the names of the rounds before: a page that plays a hundred rounds had all of them on the graphics card, 5 to 11 MB
// each, and a phone's browser ended it. Over this many bytes the ones not asked for lately go, the oldest first
size_t const TX_KEEP_BYTES = 64 * 1024 * 1024, TX_KEEP = 200;
double const TX_KEEP_SECS = 1;

gTextTexture * gTextFor( std::string const & original, gTextFace face )
{
    static std::vector< gTextTexture * > made;
    double const now = tSysTimeFloat();
    std::string text = original;
    if ( (int)text.size() > TX_MAX_CHARS )
        text.resize( TX_MAX_CHARS );
    for ( size_t i = 0; i < made.size(); ++i )
        if ( made[i]->Text() == text && made[i]->Face() == face )
        {
            made[i]->seen = now;
            return made[i];
        }
    if ( !FontLoad( face ) )
        return NULL;
    gTextTexture * const fresh = new gTextTexture( text, face, face == gTextGame );
    fresh->seen = now;
    size_t bytes = fresh->Bytes();
    for ( size_t i = 0; i < made.size(); ++i )
        bytes += made[i]->Bytes();
    while ( !made.empty() && ( bytes > TX_KEEP_BYTES || made.size() >= TX_KEEP ) )
    {
        size_t old = 0;
        for ( size_t i = 1; i < made.size(); ++i )
            if ( made[i]->seen < made[old]->seen )
                old = i;
        if ( now - made[old]->seen < TX_KEEP_SECS )
            break;
        RenderEnd( true );
        bytes -= made[old]->Bytes();
        delete made[old];
        made.erase( made.begin() + old );
    }
    made.push_back( fresh );
    return fresh;
}

REAL gTextWidth( gTextTexture const * text, REAL size )
{
    if ( text && text->Face() == gTextBanner )
        return text->Pixels() * size / BANNER_CAP;
    return text ? text->Text().size() * size : 0;
}

void gTextDraw( gTextTexture * texture, gTextFrame const & f, REAL r, REAL g, REAL b, REAL a )
{
    if ( !texture )
        return;
    std::string const & text = texture->Text();
    texture->Select();
    glColor4f( r, g, b, a );
    BeginQuads();
    if ( texture->Face() == gTextBanner )
    {
        // one quad: the whole texture's height, the text's advance across, the capitals' middle on the origin
        REAL const k = f.size / BANNER_CAP, w = texture->Width(), h = texture->Height();
        REAL const half = texture->Pixels() * k * .5f, middle = BANNER_PAD_Y + BANNER_BASELINE - BANNER_CAP * .5f;
        REAL const u0 = BANNER_PAD_X / w, u1 = ( BANNER_PAD_X + texture->Pixels() ) / w;
        auto vertex = [&]( int jx, int jy )
        {
            REAL const x = jx ? half : -half, row = jy ? h : 0, y = ( middle - row ) * k;
            glTexCoord2f( jx ? u1 : u0, row / h );
            glVertex3f( f.origin[0] + f.right[0] * x + f.up[0] * y, f.origin[1] + f.right[1] * x + f.up[1] * y,
                        f.origin[2] + f.right[2] * x + f.up[2] * y );
        };
        vertex( 0, 0 );
        vertex( 1, 0 );
        vertex( 1, 1 );
        vertex( 0, 1 );
        RenderEnd();
        return;
    }
    REAL const s = f.size;
    for ( size_t i = 0; i < text.size(); ++i )
    {
        if ( text[i] == ' ' )
            continue;
        // the font's glyphs stand in columns 1 to 12 of 16: the inked middle on the origin
        REAL const left = ( i - text.size() * .5f + 1.5f / 16 ) * s;
        auto vertex = [&]( int jx, int jy )
        {
            REAL const column = 16 * ( i + REAL( jx ) ), row = TX_ROWS * REAL( jy );
            REAL const x = left + s * REAL( jx ), y = ( TX_CAPS - row ) * s / 16;
            glTexCoord2f( texture->U( column ), texture->V( row ) );
            glVertex3f( f.origin[0] + f.right[0] * x + f.up[0] * y, f.origin[1] + f.right[1] * x + f.up[1] * y,
                        f.origin[2] + f.right[2] * x + f.up[2] * y );
        };
        vertex( 0, 0 );
        vertex( 1, 0 );
        vertex( 1, 1 );
        vertex( 0, 1 );
    }
    RenderEnd();
}

#else

gTextTexture * gTextFor( std::string const &, gTextFace ) { return 0; }
REAL gTextWidth( gTextTexture const *, REAL ) { return 0; }
void gTextDraw( gTextTexture *, gTextFrame const &, REAL, REAL, REAL, REAL ) {}

#endif
