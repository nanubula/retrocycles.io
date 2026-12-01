#include "doctest.h"
#include "rFont.h"
#include "rFontTTF.h"
#include "tConfiguration.h"
#include <cmath>
#include <limits>
#include <sstream>
#include <string>

// The TrueType font in rTextField's cells (rFont.cpp): FONT_TYPE's values, the glyph size for a cell, and where a glyph goes

namespace
{

// textures/Armagetronad.ttf, as FreeType reads it
rTrueTypeFace Armagetronad()
{
    rTrueTypeFace face;
    face.unitsPerEm = 1024;
    face.height = 1527;
    face.ascender = 1183;
    face.descender = -252;
    face.widestAdvance = 640;
    return face;
}

}

TEST_SUITE("rFont")
{
    TEST_CASE("FONT_TYPE: 0 is the bitmap font, 0.4's FreeType types draw with the TrueType font")
    {
        CHECK_FALSE( sr_FontTypeIsTrueType( rFontType_Bitmap ) );
        CHECK_FALSE( sr_FontTypeIsTrueType( -1 ) );
        for ( int type = rFontType_Pixmap; type <= rFontType_Extruded; ++type )
            CHECK( sr_FontTypeIsTrueType( type ) );
        CHECK( rFontType_Texture == 3 );
    }

    TEST_CASE("a cell of 8 by 16 pixels: the font's line height fills the cell, the glyphs stay square")
    {
        rTrueTypeCell const cell = sr_TrueTypeCell( Armagetronad(), 8, 16, 1 );
        CHECK( cell.ppemY == 11 );
        CHECK( cell.ppemX == 11 );
        // the ascender to descender band in the middle of the cell
        CHECK( cell.baseline == doctest::Approx( 13.0 ).epsilon( 0.01 ) );
        // the widest character fits the cell
        CHECK( cell.ppemX * 640 / 1024.0 <= 8 );
    }

    TEST_CASE("a narrow cell makes the glyphs narrower, not the line shorter")
    {
        rTrueTypeCell const cell = sr_TrueTypeCell( Armagetronad(), 6, 16, 1 );
        CHECK( cell.ppemY == 11 );
        CHECK( cell.ppemX == 9 );
        CHECK( cell.ppemX * 640 / 1024.0 <= 6 );
    }

    TEST_CASE("LINE_HEIGHT divides the glyph size, the cell stays")
    {
        rTrueTypeCell const one = sr_TrueTypeCell( Armagetronad(), 16, 32, 1 );
        rTrueTypeCell const two = sr_TrueTypeCell( Armagetronad(), 16, 32, 2 );
        CHECK( one.ppemY == 21 );
        CHECK( two.ppemY == 11 );
        // the smaller glyphs are still in the middle of the cell
        REAL const band = ( 1183 + 252 ) * two.ppemY / 1024.0f;
        CHECK( two.baseline - 1183 * two.ppemY / 1024.0f == doctest::Approx( ( 32 - band ) * .5f ) );
        // a value of 0 or less counts as 1
        CHECK( sr_TrueTypeCell( Armagetronad(), 16, 32, 0 ).ppemY == one.ppemY );
    }

    TEST_CASE("a glyph is never larger than a slot of the texture; a size that is no number gives none")
    {
        rTrueTypeCell const huge = sr_TrueTypeCell( Armagetronad(), 3e9f, 3e9f, 1 );
        CHECK( huge.ppemY == sr_trueTypePpemMax );
        CHECK( huge.ppemX == sr_trueTypePpemMax );
        CHECK( sr_TrueTypeCell( Armagetronad(), 16, 1e6f, 0.0001f ).ppemY == sr_trueTypePpemMax );
        float const inf = std::numeric_limits< float >::infinity();
        float const nan = std::numeric_limits< float >::quiet_NaN();
        CHECK( sr_TrueTypeCell( Armagetronad(), inf, 16, 1 ).ppemY == 0 );
        CHECK( sr_TrueTypeCell( Armagetronad(), 8, inf, 1 ).ppemY == 0 );
        CHECK( sr_TrueTypeCell( Armagetronad(), nan, 16, 1 ).ppemY == 0 );
        CHECK( sr_TrueTypeCell( Armagetronad(), 8, nan, 1 ).ppemY == 0 );
        // a LINE_HEIGHT that is no number counts as 1
        CHECK( sr_TrueTypeCell( Armagetronad(), 16, 32, nan ).ppemY == 21 );
        CHECK( sr_TrueTypeSizeStep( sr_trueTypePpemMax ) <= sr_trueTypePpemMax );
    }

    TEST_CASE("LINE_HEIGHT takes values above 0 up to its largest")
    {
        tCurrentAccessLevel level( tAccessLevel_Owner, true );
        auto set = []( char const * value ) {
            std::stringstream line( std::string( "LINE_HEIGHT " ) + value + "\n" );
            tConfItemBase::LoadLine( line );
        };
        set( "1.5" );
        CHECK( sr_lineHeight == doctest::Approx( 1.5 ) );
        set( "1e30" );
        CHECK( sr_lineHeight == doctest::Approx( 1.5 ) );
        set( "0" );
        CHECK( sr_lineHeight == doctest::Approx( 1.5 ) );
        set( "10" );
        CHECK( sr_lineHeight == doctest::Approx( 10 ) );
        set( "1" );
        CHECK( sr_lineHeight == 1 );
    }

    TEST_CASE("a font without measures gives no size")
    {
        rTrueTypeFace const none;
        CHECK( sr_TrueTypeCell( none, 8, 16, 1 ).ppemY == 0 );
    }

    TEST_CASE("each glyph has the middle of its cell: a line keeps the bitmap font's widths")
    {
        rTrueTypeCell const cell = sr_TrueTypeCell( Armagetronad(), 8, 16, 1 );
        int x = 0, y = 0;
        sr_TrueTypeGlyphPlace( cell, 100, 50, 8, 7, 1, 9, x, y );
        CHECK( x == 102 );
        CHECK( y == 54 );

        // the same glyph in the next cells moves by the cell width
        int previous = x;
        for ( int i = 1; i < 10; ++i )
        {
            sr_TrueTypeGlyphPlace( cell, 100 + 8 * i, 50, 8, 7, 1, 9, x, y );
            CHECK( x - previous == 8 );
            CHECK( y == 54 );
            previous = x;
        }
    }

    TEST_CASE("glyph sizes: the same up to 24, then a few sizes, never larger and less than a twelfth smaller")
    {
        for ( int ppem = 1; ppem <= 24; ++ppem )
            CHECK( sr_TrueTypeSizeStep( ppem ) == ppem );
        int sizes = 0, last = 0;
        for ( int ppem = 25; ppem <= 1024; ++ppem )
        {
            CAPTURE( ppem );
            int const step = sr_TrueTypeSizeStep( ppem );
            CHECK( step <= ppem );
            CHECK( ( ppem - step ) * 12 < ppem );
            CHECK( step >= last );
            if ( step != last )
                ++sizes;
            last = step;
        }
        // 1000 sizes of text share far fewer textures
        CHECK( sizes < 80 );
    }

    TEST_CASE("the baseline of a cell: the cell's own height with the glyph size the texture has")
    {
        rTrueTypeCell const cell = sr_TrueTypeCell( Armagetronad(), 8, 16, 1 );
        CHECK( sr_TrueTypeBaseline( Armagetronad(), cell.ppemY, 16 ) == doctest::Approx( cell.baseline ) );
        // a taller cell with the same glyphs: the glyphs move down by half the difference
        CHECK( sr_TrueTypeBaseline( Armagetronad(), cell.ppemY, 20 ) == doctest::Approx( cell.baseline + 2 ) );
        rTrueTypeFace const none;
        CHECK( sr_TrueTypeBaseline( none, 10, 16 ) == 0 );
    }

    TEST_CASE("a glyph moves the pen by its own advance, never by more than the cell")
    {
        // 450 pixels from the middle of the area to its edge: 9 pixels are .02 screen units
        CHECK( sr_TrueTypeAdvance( 9, 450, .05f ) == doctest::Approx( .02 ) );
        CHECK( sr_TrueTypeAdvance( 0, 450, .05f ) == 0 );
        // wider than the cell: the cell's width
        CHECK( sr_TrueTypeAdvance( 40, 450, .05f ) == doctest::Approx( .05 ) );
        // a character the font has no glyph for takes the whole cell, as do bad areas
        CHECK( sr_TrueTypeAdvance( -1, 450, .05f ) == doctest::Approx( .05 ) );
        CHECK( sr_TrueTypeAdvance( 9, 0, .05f ) == doctest::Approx( .05 ) );
    }

    TEST_CASE("a line of any glyphs is never wider than its characters in cells")
    {
        // cells of 8 by 16 pixels in an area 900 pixels wide; advances of glyphs at this size, also wider than the
        // cell (a rounding up, or a glyph wider than the font's widest ASCII character) and a missing glyph
        rTrueTypeCell const cell = sr_TrueTypeCell( Armagetronad(), 8, 16, 1 );
        REAL const half = 450, cellWidth = 8 / half;
        int const units[] = { 640, 300, 0, 512, 1100, 200, 640, 640, -1, 410 };
        int const count = sizeof( units ) / sizeof( units[0] );
        REAL width = 0;
        for ( int i = 0; i < count; ++i )
        {
            int const advance = units[i] < 0 ? -1 : ( units[i] * cell.ppemX + 512 ) / 1024;
            REAL const step = sr_TrueTypeAdvance( advance, half, cellWidth );
            CHECK( step >= 0 );
            CHECK( step <= cellWidth );
            width += step;
        }
        CHECK( width <= count * cellWidth + 1E-6 );
        // narrow glyphs make the line shorter than its cells
        CHECK( width < count * cellWidth );
    }

    TEST_CASE("a glyph whose box is its own advance starts at the pen")
    {
        rTrueTypeCell const cell = sr_TrueTypeCell( Armagetronad(), 8, 16, 1 );
        int x = 0, y = 0;
        // pen at 100.4 pixels, advance 5, the bitmap one pixel right of the pen
        sr_TrueTypeGlyphPlace( cell, 100.4f, 50, 5, 5, 1, 9, x, y );
        CHECK( x == 101 );
        sr_TrueTypeGlyphPlace( cell, 105.4f, 50, 7, 7, 1, 9, x, y );
        CHECK( x == 106 );
    }

    TEST_CASE("moving text: the glyphs keep their distances and the line moves by fractions of a pixel")
    {
        rTrueTypeCell const cell = sr_TrueTypeCell( Armagetronad(), 8, 16, 1 );
        // a line of two glyphs, advances 7 and 5, as the pen moves by a tenth of a pixel each frame
        REAL lastX = 0;
        for ( int frame = 0; frame <= 20; ++frame )
        {
            REAL const pen = 100.3f + frame * .1f;
            REAL x0 = 0, y0 = 0, x1 = 0, y1 = 0;
            sr_TrueTypeGlyphPlaceExact( cell, pen, 50.7f, 7, 7, 1, 9, x0, y0 );
            sr_TrueTypeGlyphPlaceExact( cell, pen + 7, 50.7f, 5, 5, 0, 8, x1, y1 );
            CHECK( x0 == doctest::Approx( pen + 1 ) );
            CHECK( x1 - x0 == doctest::Approx( 6 ) );
            CHECK( y1 - y0 == doctest::Approx( 1 ) );
            if ( frame > 0 )
                CHECK( x0 - lastX == doctest::Approx( .1 ).epsilon( .01 ) );
            lastX = x0;
            // the rounded place is the exact one to the nearest pixel
            int rx = 0, ry = 0;
            sr_TrueTypeGlyphPlace( cell, pen, 50.7f, 7, 7, 1, 9, rx, ry );
            CHECK( std::fabs( rx - x0 ) <= .5f + 1E-4f );
            CHECK( std::fabs( ry - y0 ) <= .5f + 1E-4f );
        }
    }

    TEST_CASE("TextWidth with the bitmap font: the widest line in cells, without color codes")
    {
        // FONT_TYPE 0 in the tests: no TrueType font
        CHECK( rTextField::TextWidth( "abc", .1f, .2f ) == doctest::Approx( .3 ) );
        CHECK( rTextField::TextWidth( "0xff0000abc", .1f, .2f ) == doctest::Approx( .3 ) );
        CHECK( rTextField::TextWidth( "0xff0000abc", .1f, .2f, rTextField::COLOR_IGNORE ) == doctest::Approx( 1.1 ) );
        CHECK( rTextField::TextWidth( "ab\nabcd\na", .1f, .2f ) == doctest::Approx( .4 ) );
        // a short code at the end is text
        CHECK( rTextField::TextWidth( "a0xff", .1f, .2f ) == doctest::Approx( .5 ) );
        CHECK( rTextField::TextWidth( "", .1f, .2f ) == 0 );
    }
}
