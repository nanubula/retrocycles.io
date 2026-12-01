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

// see rFontTTF.h
#include "rFontTTF.h"
#include "rFont.h"

#if defined( AA_FREETYPE ) && !defined( DEDICATED )

#include "rDisplayList.h"
#include "rGL.h"
#include "rRender.h"
#include "rScreen.h"
#include "tConsole.h"
#include "tDirectories.h"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <cstdlib>
#include <map>
#include <string>
#include <utility>
#include <vector>

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE GL_CLAMP
#endif

namespace
{

// the characters the game writes: Latin-1 32 to 255, one slot each in a texture of 16 columns
int const firstChar = 32;
int const charCount = 256 - firstChar;
int const columns = 16;
int const rows = ( charCount + columns - 1 ) / columns;
// the most cell sizes that keep a texture; the one used longest ago goes first
size_t const maxAtlases = 32;

struct Glyph
{
    bool loaded = false;
    bool empty = true;     //!< nothing to draw (a space, or no glyph in the font)
    int advance = -1;      //!< in pixels; -1: the font has no glyph for the character
    int left = 0, top = 0; //!< the bitmap's offset from the pen, FreeType's bitmap_left and bitmap_top
    int width = 0, height = 0;
};

struct Atlas
{
    rTrueTypeCell cell;    //!< the glyph size (its baseline is the cell's own, rTrueTypeRender)
    int slotWidth = 0, slotHeight = 0;
    int width = 0, height = 0; //!< height: the rows of slots the glyphs loaded so far need
    bool uploaded = false; //!< the texture has the pixels at some size: a new height needs new texture coordinates
    std::vector< unsigned char > pixels; //!< RGBA, the texture's copy
    Glyph glyphs[ charCount ];
    GLuint texture = 0;
    bool dirty = false;    //!< pixels changed since the last upload
    unsigned long used = 0;
};

struct Settings
{
    int fontType = 0;
    REAL lineHeight = 1;
    std::string file, custom;
    int useCustom = 0;
    int screenWidth = 0, screenHeight = 0;
    bool alphaBlend = true;

    bool operator==( Settings const & other ) const
    {
        return fontType == other.fontType && lineHeight == other.lineHeight && file == other.file && custom == other.custom &&
               useCustom == other.useCustom && screenWidth == other.screenWidth && screenHeight == other.screenHeight &&
               alphaBlend == other.alphaBlend;
    }
};

FT_Library s_library = 0;
FT_Face s_face = 0;
rTrueTypeFace s_measures;
bool s_tried = false;      //!< the face was loaded (or failed) for s_settings
Settings s_settings;
// by glyph size across and up
std::map< std::pair< int, int >, Atlas > s_atlases;
Atlas * s_current = 0;     //!< the atlas of the line rTrueTypePrepare got
Atlas * s_bound = 0;       //!< the atlas whose texture is bound
unsigned long s_clock = 0;
// half the size in pixels of the area the line is drawn in (glViewport), as rTrueTypePrepare found it. Screen
// coordinates -1 to 1 span this area: the HUD's area is as wide as the screen and taller, so its pixels are not the
// screen's height over 2.
REAL s_halfWidth = 0, s_halfHeight = 0;
// rTrueTypeSetMoving: the glyphs keep their place to the fraction of a pixel
bool s_moving = false;

Settings CurrentSettings()
{
    Settings now;
    now.fontType = sr_fontType;
    now.lineHeight = sr_lineHeight;
    now.file = static_cast< char const * >( sr_fontFile );
    now.custom = static_cast< char const * >( sr_fontFileCustom );
    now.useCustom = sr_useCustomFont;
    now.screenWidth = sr_screenWidth;
    now.screenHeight = sr_screenHeight;
    now.alphaBlend = sr_alphaBlend;
    return now;
}

void DropAtlases()
{
    bool any = false;
    for ( auto & entry : s_atlases )
    {
        if ( entry.second.texture )
        {
            glDeleteTextures( 1, &entry.second.texture );
            any = true;
        }
    }
    s_atlases.clear();
    s_current = s_bound = 0;
    // display lists may hold the deleted textures
    if ( any )
        rDisplayList::ClearAll();
}

void DropFace()
{
    if ( s_face )
        FT_Done_Face( s_face );
    s_face = 0;
}

// opens the font file as s_face; false (and s_face as it was) if it is no font the text can use
bool OpenFace( std::string const & path )
{
    if ( path.empty() || !s_library )
        return false;
    FT_Face face = 0;
    if ( FT_New_Face( s_library, path.c_str(), 0, &face ) != 0 )
        return false;
    // an outline font with a Unicode map; Latin-1 codes are the same in Unicode
    if ( !FT_IS_SCALABLE( face ) || face->units_per_EM <= 0 || FT_Select_Charmap( face, FT_ENCODING_UNICODE ) != 0 )
    {
        FT_Done_Face( face );
        return false;
    }
    rTrueTypeFace measures;
    measures.unitsPerEm = face->units_per_EM;
    measures.height = face->height > 0 ? face->height : face->ascender - face->descender;
    measures.ascender = face->ascender;
    measures.descender = face->descender;
    measures.widestAdvance = 0;
    for ( int c = 32; c < 127; ++c )
    {
        if ( FT_Get_Char_Index( face, c ) == 0 || FT_Load_Char( face, c, FT_LOAD_NO_SCALE ) != 0 )
            continue;
        int const advance = int( face->glyph->metrics.horiAdvance );
        if ( advance > measures.widestAdvance )
            measures.widestAdvance = advance;
    }
    if ( measures.height <= 0 )
    {
        FT_Done_Face( face );
        return false;
    }
    DropFace();
    s_face = face;
    s_measures = measures;
    return true;
}

// Latin-1 to UTF-8
std::string Utf8( std::string const & latin1 )
{
    std::string out;
    for ( unsigned char const c : latin1 )
    {
        if ( c < 0x80 )
            out += char( c );
        else
        {
            out += char( 0xC0 | ( c >> 6 ) );
            out += char( 0x80 | ( c & 0x3F ) );
        }
    }
    return out;
}

// loads the face for the settings: USE_CUSTOM_FONT 1 takes FONT_FILE_CUSTOM as it is, else FONT_FILE in textures/.
// Either one missing: textures/Armagetronad.ttf, as in 0.4.
bool LoadFace()
{
    if ( !s_library && FT_Init_FreeType( &s_library ) != 0 )
    {
        s_library = 0;
        return false;
    }
    std::string wanted;
    if ( s_settings.useCustom == 1 )
        wanted = s_settings.custom;
    else if ( !s_settings.file.empty() )
        wanted = static_cast< char const * >( tDirectories::Data().GetReadPath( ( "textures/" + s_settings.file ).c_str() ) );
    if ( OpenFace( wanted ) )
        return true;
#ifndef WIN32
    // the settings are Latin-1; the file systems of Linux and macOS have UTF-8 names
    if ( s_settings.useCustom == 1 && OpenFace( Utf8( wanted ) ) )
        return true;
#endif
    std::string const stock = static_cast< char const * >( tDirectories::Data().GetReadPath( "textures/Armagetronad.ttf" ) );
    if ( stock != wanted && OpenFace( stock ) )
    {
        con << "The font file \"" << ( s_settings.useCustom == 1 ? s_settings.custom : s_settings.file ).c_str()
            << "\" could not be loaded. The text uses Armagetronad.ttf.\n";
        return true;
    }
    con << "No TrueType font could be loaded. The text uses the bitmap font.\n";
    return false;
}

// the atlas with at least rowCount rows of slots; the new rows are empty
void Grow( Atlas & atlas, int rowCount )
{
    int const height = std::min( rowCount, rows ) * atlas.slotHeight;
    if ( height <= atlas.height )
        return;
    size_t const before = atlas.pixels.size();
    atlas.pixels.resize( size_t( atlas.width ) * height * 4, 0 );
    if ( s_settings.alphaBlend )
        for ( size_t i = before; i < atlas.pixels.size(); i += 4 )
            atlas.pixels[i] = atlas.pixels[i + 1] = atlas.pixels[i + 2] = 255;
    atlas.height = height;
    atlas.dirty = true;
    // display lists hold texture coordinates for the old height
    if ( atlas.uploaded )
        rDisplayList::ClearAll();
}

// s_halfWidth and s_halfHeight from the viewport the text is drawn in; the screen if there is none yet
void ReadViewport()
{
    GLint viewport[4] = { 0, 0, 0, 0 };
#ifdef AA_GLES2
    sr_GLES2Viewport( viewport );
#else
    glGetIntegerv( GL_VIEWPORT, viewport );
#endif
    s_halfWidth = .5f * ( viewport[2] > 0 ? viewport[2] : sr_screenWidth );
    s_halfHeight = .5f * ( viewport[3] > 0 ? viewport[3] : sr_screenHeight );
}

Atlas & AtlasFor( REAL cellWidth, REAL cellHeight )
{
    REAL const widthPixels = cellWidth * s_halfWidth;
    REAL const heightPixels = cellHeight * s_halfHeight;
    rTrueTypeCell cell = sr_TrueTypeCell( s_measures, widthPixels, heightPixels, s_settings.lineHeight );
    // a few glyph sizes only: the center messages' cells have a size for each length of text
    // a cell of no size (a size that is no number) still draws, at the smallest glyphs
    cell.ppemX = sr_TrueTypeSizeStep( std::max( cell.ppemX, 1 ) );
    cell.ppemY = sr_TrueTypeSizeStep( std::max( cell.ppemY, 1 ) );
    std::pair< int, int > const key( cell.ppemX, cell.ppemY );
    auto found = s_atlases.find( key );
    if ( found != s_atlases.end() )
        return found->second;

    if ( s_atlases.size() >= maxAtlases )
    {
        auto oldest = s_atlases.begin();
        for ( auto i = s_atlases.begin(); i != s_atlases.end(); ++i )
            if ( i->second.used < oldest->second.used )
                oldest = i;
        if ( oldest->second.texture )
        {
            glDeleteTextures( 1, &oldest->second.texture );
            rDisplayList::ClearAll();
        }
        s_atlases.erase( oldest );
        s_bound = 0;
    }

    Atlas & atlas = s_atlases[ key ];
    atlas.cell = cell;
    // a slot holds the font's height and one and a half times its widest ASCII character (the font's bounding box can
    // be far wider: Armagetronad.ttf has glyphs of 2.5 em the game never writes), and a pixel of space on each side.
    // A wider glyph is cut off at the slot's edge.
    FT_BBox const & box = s_face->bbox;
    int const widest = std::max( s_measures.widestAdvance, s_measures.unitsPerEm / 2 );
    int const boxWidth = int( 1.5f * widest * cell.ppemX / s_measures.unitsPerEm + 1 );
    int const boxHeight = int( REAL( box.yMax - box.yMin ) * cell.ppemY / s_measures.unitsPerEm + 1 );
    atlas.slotWidth = std::min( std::max( boxWidth, cell.ppemX ) + 2, 256 );
    atlas.slotHeight = std::min( std::max( boxHeight, cell.ppemY ) + 2, 256 );
    atlas.width = atlas.slotWidth * columns;
    // the first row now; LoadGlyph adds the rows its glyphs need
    Grow( atlas, 1 );
    return atlas;
}

// renders one character into its slot
void LoadGlyph( Atlas & atlas, int index )
{
    Glyph & glyph = atlas.glyphs[ index ];
    glyph.loaded = true;
    FT_ULong const code = FT_ULong( index + firstChar );
    FT_UInt const ftIndex = FT_Get_Char_Index( s_face, code );
    if ( ftIndex == 0 || FT_Load_Glyph( s_face, ftIndex, FT_LOAD_RENDER | FT_LOAD_NO_BITMAP ) != 0 )
        return;
    FT_GlyphSlot const slot = s_face->glyph;
    glyph.advance = int( ( slot->advance.x + 32 ) >> 6 );
    glyph.left = slot->bitmap_left;
    glyph.top = slot->bitmap_top;
    FT_Bitmap const & bitmap = slot->bitmap;
    glyph.width = std::min( int( bitmap.width ), atlas.slotWidth - 2 );
    glyph.height = std::min( int( bitmap.rows ), atlas.slotHeight - 2 );
    if ( glyph.width <= 0 || glyph.height <= 0 || !bitmap.buffer )
        return;
    glyph.empty = false;
    Grow( atlas, index / columns + 1 );

    int const x0 = ( index % columns ) * atlas.slotWidth + 1;
    int const y0 = ( index / columns ) * atlas.slotHeight + 1;
    for ( int y = 0; y < glyph.height; ++y )
    {
        unsigned char const * row = bitmap.buffer + ( bitmap.pitch >= 0 ? y : int( bitmap.rows ) - 1 - y ) * std::abs( bitmap.pitch );
        for ( int x = 0; x < glyph.width; ++x )
        {
            unsigned char coverage;
            if ( bitmap.pixel_mode == FT_PIXEL_MODE_MONO )
                coverage = ( row[ x >> 3 ] & ( 0x80 >> ( x & 7 ) ) ) ? 255 : 0;
            else
                coverage = row[ x ];
            unsigned char * out = &atlas.pixels[ ( size_t( y0 + y ) * atlas.width + x0 + x ) * 4 ];
            // white with the coverage as alpha; without alpha blending premultiplied, as rFont::ProcessImage does
            if ( !s_settings.alphaBlend )
                out[0] = out[1] = out[2] = coverage;
            out[3] = coverage;
        }
    }
    atlas.dirty = true;
}

void Bind( Atlas & atlas )
{
    if ( s_bound == &atlas && !atlas.dirty )
        return;
    RenderEnd( true );
    // no texture made or uploaded inside a display list. A list that stops here is drawn at once and binds its own
    // textures, so it stops before the atlas's texture is bound: the upload must go to the atlas
    if ( !atlas.texture || atlas.dirty )
        rDisplayList::Cancel();
    if ( !atlas.texture )
    {
        glGenTextures( 1, &atlas.texture );
        atlas.dirty = true;
    }
    glBindTexture( GL_TEXTURE_2D, atlas.texture );
    if ( atlas.dirty )
    {
        glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
        glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
        glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
        glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
        glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA, atlas.width, atlas.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, &atlas.pixels[0] );
        atlas.dirty = false;
        atlas.uploaded = true;
    }
    glEnable( GL_TEXTURE_2D );
    s_bound = &atlas;
}

// before every screen mode change (also between exclusive and borderless fullscreen): the textures go with the old
// context; the font stays loaded
void ScreenModeChange()
{
    DropAtlases();
}
rCallbackBeforeScreenModeChange s_screenModeChange( &ScreenModeChange );

}

bool rTrueTypeReady()
{
    Settings const now = CurrentSettings();
    if ( !( now == s_settings ) )
    {
        bool const sameFace = now.file == s_settings.file && now.custom == s_settings.custom && now.useCustom == s_settings.useCustom;
        DropAtlases();
        if ( !sameFace )
        {
            DropFace();
            s_tried = false;
        }
        s_settings = now;
    }
    if ( !sr_FontTypeIsTrueType( s_settings.fontType ) )
        return false;
    if ( !s_tried )
    {
        s_tried = true;
        if ( !LoadFace() )
            DropFace();
    }
    return s_face != 0;
}

namespace
{

// the atlas of the cell size in the current viewport, with the glyphs of text loaded; 0 without a font
Atlas * LoadLine( char const * text, int len, REAL cellWidth, REAL cellHeight )
{
    if ( !s_face || !sr_glOut )
        return 0;
    ReadViewport();
    Atlas & atlas = AtlasFor( cellWidth, cellHeight );
    atlas.used = ++s_clock;
    bool sized = false;
    for ( int i = 0; i < len; ++i )
    {
        int const index = int( static_cast< unsigned char >( text[i] ) ) - firstChar;
        if ( index < 0 || atlas.glyphs[ index ].loaded )
            continue;
        if ( !sized )
        {
            FT_Set_Pixel_Sizes( s_face, atlas.cell.ppemX, atlas.cell.ppemY );
            sized = true;
        }
        LoadGlyph( atlas, index );
    }
    return &atlas;
}

// the advance of c in atlas, in screen units (sr_TrueTypeAdvance)
REAL Advance( Atlas const & atlas, unsigned char c, REAL cellWidth )
{
    int const index = int( c ) - firstChar;
    return sr_TrueTypeAdvance( index < 0 ? -1 : atlas.glyphs[ index ].advance, s_halfWidth, cellWidth );
}

}

void rTrueTypePrepare( char const * text, int len, REAL cellWidth, REAL cellHeight )
{
    s_current = 0;
    // other code binds textures between the lines
    s_bound = 0;
    Atlas * const atlas = LoadLine( text, len, cellWidth, cellHeight );
    if ( !atlas )
        return;
    s_current = atlas;
    Bind( *atlas );
}

REAL rTrueTypeAdvance( unsigned char c, REAL cellWidth )
{
    if ( !s_current )
        return cellWidth;
    return Advance( *s_current, c, cellWidth );
}

REAL rTrueTypeWidth( char const * text, int len, REAL cellWidth, REAL cellHeight )
{
    Atlas const * const atlas = LoadLine( text, len, cellWidth, cellHeight );
    if ( !atlas )
        return len * cellWidth;
    REAL width = 0;
    for ( int i = 0; i < len; ++i )
        width += Advance( *atlas, static_cast< unsigned char >( text[i] ), cellWidth );
    return width;
}

void rTrueTypeRender( unsigned char c, REAL left, REAL top, REAL cellWidth, REAL cellHeight )
{
    Atlas * const atlas = s_current;
    int const index = int( c ) - firstChar;
    if ( !atlas || index < 0 || s_halfWidth <= 0 || s_halfHeight <= 0 )
        return;
    Glyph const & glyph = atlas->glyphs[ index ];
    if ( !glyph.loaded || glyph.empty )
        return;
    Bind( *atlas );

    REAL const halfWidth = s_halfWidth, halfHeight = s_halfHeight;
    // the atlas's glyph size on this cell's own baseline
    rTrueTypeCell cell = atlas->cell;
    cell.baseline = sr_TrueTypeBaseline( s_measures, cell.ppemY, cellHeight * halfHeight );
    REAL x = 0, y = 0;
    if ( s_moving )
        sr_TrueTypeGlyphPlaceExact( cell, ( left + 1 ) * halfWidth, ( 1 - top ) * halfHeight, cellWidth * halfWidth,
                                    REAL( glyph.advance ), glyph.left, glyph.top, x, y );
    else
    {
        int px = 0, py = 0;
        sr_TrueTypeGlyphPlace( cell, ( left + 1 ) * halfWidth, ( 1 - top ) * halfHeight, cellWidth * halfWidth,
                               REAL( glyph.advance ), glyph.left, glyph.top, px, py );
        x = REAL( px );
        y = REAL( py );
    }

    REAL const l = x / halfWidth - 1, r = ( x + glyph.width ) / halfWidth - 1;
    REAL const t = 1 - y / halfHeight, b = 1 - ( y + glyph.height ) / halfHeight;
    int const ax = ( index % columns ) * atlas->slotWidth + 1;
    int const ay = ( index / columns ) * atlas->slotHeight + 1;
    REAL const tl = REAL( ax ) / atlas->width, tr = REAL( ax + glyph.width ) / atlas->width;
    REAL const tt = REAL( ay ) / atlas->height, tb = REAL( ay + glyph.height ) / atlas->height;

    BeginQuads();
    glTexCoord2f( tr, tb );
    glVertex2f( r, b );
    glTexCoord2f( tr, tt );
    glVertex2f( r, t );
    glTexCoord2f( tl, tt );
    glVertex2f( l, t );
    glTexCoord2f( tl, tb );
    glVertex2f( l, b );
}

void rTrueTypeSetMoving( bool moving )
{
    s_moving = moving;
}

void rTrueTypeReset()
{
    DropAtlases();
    DropFace();
    s_tried = false;
}

#endif
