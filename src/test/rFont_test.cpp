#include "doctest.h"
#include "rFont.h"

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
}
