/*

*************************************************************************

ArmageTron -- Just another Tron Lightcycle Game in 3D.
Copyright (C) 2000  Manuel Moos (manuel@moosnet.de)

**************************************************************************

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

***************************************************************************

*/

#ifndef ArmageTron_FONT_H
#define ArmageTron_FONT_H

#include "rSDL.h"

#include "defs.h"
#include "rTexture.h"
#include "tString.h"
#include "tColor.h"

#include <vector>

class rFont:public rFileTexture{
    int offset;
    REAL cwidth;
    REAL cheight;
    REAL onepixel;
    int borderExtension{1}; // does the left side pixel border of a character get moved half a pixel left or right?
    rFont *lowerPart;
public:
    rFont(const char *fileName,int Offset=0,REAL CWidth=(1/16.0),
          REAL CHeight=(1/8.0),REAL onepixel=1/256.0, int borderExtension = 1, rFont *lower=NULL);
    rFont(const char *fileName, rFont *lower);
    virtual ~rFont();

#ifndef DEDICATED
    // displays c
    void Render(unsigned char c,REAL left,REAL top,REAL right,REAL bot);
#endif
    static rFont s_defaultFont,s_defaultFontSmall;

protected:
    virtual void ProcessImage(SDL_Surface *);       //!< process the surface before uploading it to GL
    virtual void OnSelect( bool enforce );
    using rFileTexture::OnSelect;
};


// **********************************************+

//! FONT_TYPE, with 0.4's numbers. 0: the bitmap fonts (textures/font.png, font_s.png). 1 to 6 are 0.4's FreeType types;
//! a build with FreeType (AA_FREETYPE, the desktop client) draws all of them the same way, from glyph textures of the
//! TrueType font (FONT_FILE in textures/, or FONT_FILE_CUSTOM with USE_CUSTOM_FONT 1). LINE_HEIGHT divides the glyph size.
enum rFontType
{
    rFontType_Bitmap   = 0, //!< 0.4: the old font
    rFontType_Pixmap   = 1,
    rFontType_Bitmap04 = 2,
    rFontType_Texture  = 3, //!< 0.4's default
    rFontType_Polygon  = 4,
    rFontType_Outline  = 5,
    rFontType_Extruded = 6
};

//! true for the FONT_TYPE values that draw with the TrueType font
bool sr_FontTypeIsTrueType( int type );

//! a TrueType font's measures, in font units (FreeType's FT_Face fields)
struct rTrueTypeFace
{
    int unitsPerEm = 0;
    int height = 0;        //!< from one baseline to the next
    int ascender = 0;
    int descender = 0;     //!< below the baseline: zero or less
    int widestAdvance = 0; //!< the widest of the characters 32 to 126
};

//! the largest glyph size: what a slot of the glyph texture (256 pixels with a pixel of space on each side) holds
constexpr int sr_trueTypePpemMax = 254;
//! the largest LINE_HEIGHT
constexpr float sr_lineHeightMax = 10;

//! how a TrueType font fills one character cell of rTextField, in screen pixels
struct rTrueTypeCell
{
    int ppemX = 0;         //!< the glyph size FreeType draws at, across
    int ppemY = 0;         //!< and up
    REAL baseline = 0;     //!< the baseline under the top of the cell
};

//! the glyph size for a cell: the font's line height is the cell's height divided by lineHeight (LINE_HEIGHT, as in 0.4),
//! and the widest character fits the cell's width. The space from ascender to descender sits in the middle of the cell.
rTrueTypeCell sr_TrueTypeCell( rTrueTypeFace const & face, REAL cellWidth, REAL cellHeight, REAL lineHeight );

//! the baseline under the top of a cell cellHeight pixels high for glyphs of ppemY: the ascender to descender band in
//! the middle of the cell
REAL sr_TrueTypeBaseline( rTrueTypeFace const & face, int ppemY, REAL cellHeight );

//! a glyph size rounded down to one of a few sizes, so that text of many sizes (the center messages) shares textures:
//! the same up to 24, then in steps of no more than a twelfth of the size
int sr_TrueTypeSizeStep( int ppem );

//! the top left pixel of a glyph's bitmap: the glyph's advance in the middle of the cell, on the cell's baseline.
//! cellLeft and cellTop are in pixels from the left and from the top of the screen.
void sr_TrueTypeGlyphPlace( rTrueTypeCell const & cell, REAL cellLeft, REAL cellTop, REAL cellWidth,
                            REAL advance, int bitmapLeft, int bitmapTop, int & x, int & y );

//! as sr_TrueTypeGlyphPlace, to the fraction of a pixel: for text that moves on the screen (the names over the cycles).
//! The glyphs of a line keep their distances in whole pixels and the line moves smoothly, as 0.4's FTGL texture fonts
//! draw; rounded, each place steps by a whole pixel as the line moves, and the text shakes
void sr_TrueTypeGlyphPlaceExact( rTrueTypeCell const & cell, REAL cellLeft, REAL cellTop, REAL cellWidth,
                                 REAL advance, int bitmapLeft, int bitmapTop, REAL & x, REAL & y );

//! how far a TrueType glyph moves the pen, in screen units: its advance (pixels) over halfWidth (half the drawing
//! area's width in pixels), never more than cellWidth. A character the font has no glyph for (advance < 0) takes the
//! whole cell.
REAL sr_TrueTypeAdvance( int advance, REAL halfWidth, REAL cellWidth );

// maybe make this a child of std::ostream...
class rTextField{
    tString buffer;       // buffer where we store stuff before we print it
    int  width;          // width in characters
    int  parIndent;      // number of spaces to insert after automatic newline
    REAL left,top;       // top left corner of the console
    REAL cwidth,cheight; // character dimensions
    rFont *F;             // the font
    int  x,y,realx;      // current cursor position
    REAL penx;           // where the next character of the line goes, from left
    bool fixedCells;     // each character in a cell of cwidth also with a TrueType font (columns by character count)

    tColor color_;               //!< current color
    static tColor defaultColor_; //!< default color
    static tColor blendColor_;   //!< color all other colors are multiplied with

    int cursor; // display mode of the cursor; 0: disabled, 1: low, 2: high
    int cursorPos; // position of the cursor (number of chars to come)

    REAL cursor_x,cursor_y; // position on the screen

    // a text field's selection (SetSelection): its ends counted as cursorPos is, and the boxes it covers (x0 y0 x1 y1)
    bool selecting;
    int  selectFrom, selectTo;
    std::vector< REAL > selectBoxes;
    void ShiftPositions( int by ); //!< cursorPos and the selection's ends move by as much

    void FlushLine(int len,bool newline=true);
    void FlushLine(bool newline=true);
public:
    enum ColorMode {
        COLOR_IGNORE,   // ignore color codes, printing everything verbatim
        COLOR_USE,      // normal mode: hide color codes and use them
        COLOR_SHOW      // use color codes, but print them as well
    };

#define  rCWIDTH_NORMAL  (16/640.0)
#define  rCHEIGHT_NORMAL (32/480.0)

    rTextField(REAL Left,REAL Top,
               REAL Cwidth=rCWIDTH_NORMAL,REAL Cheight=rCHEIGHT_NORMAL,
               rFont *f=&rFont::s_defaultFont);

    // all the basic code assumes a 4:3 screen. We won't fix that here on 0.2.9.
    // instead, users need to either multiply their witdh (and maybe left) with
    // AspectWidthMultiplier() or their height (and Top) with AspectHeightMultiplier().
    // Pick one for each context and stick with it. The Width modification should be
    // the default.
    static REAL AspectWidthMultiplier();
    static REAL AspectHeightMultiplier();

    // puts x/y right into the middle of a screen pixel given Width or Height.
    static REAL Pixelize(REAL xy, int WidthHeight);

    //! FONT_SHARP: the large font for all text, also for small characters
    static bool SharpFont();

    //! FONT_TYPE says TrueType, and this build draws it: the font has loaded
    static bool SmoothFont();

    //! the width of the widest line of text (without color codes in COLOR_USE): with a TrueType font the sum of the
    //! characters' advances (never more than one cwidth each), else the characters times cwidth
    static REAL TextWidth( char const * text, REAL cwidth, REAL cheight, ColorMode colorMode = COLOR_USE );

    //! true: each character keeps a cell of the field's width also with a TrueType font, for text that lines up
    //! columns by counting characters (the score table, the server list)
    void SetFixedCells( bool fixed ){
        fixedCells = fixed;
    }

    //! on: the TrueType text drawn from now on moves on the screen (the names over the cycles) and keeps its place to
    //! the fraction of a pixel (sr_TrueTypeGlyphPlaceExact); off (the default): each glyph on whole pixels, sharp
    static void SetMoving( bool moving );

    virtual ~rTextField(); // for future extensions (buffered console?)

    REAL GetCWidth() const {
        return cwidth;
    }
    REAL GetCHeight() const {
        return cheight;
    }

    void SetTop( REAL t ){
        top = t;
    }

    void SetLeft( REAL l ){
        top = l;
    }
    
    REAL GetTop() const{
        return top;
    }
    REAL GetBottom() const{
        return top - cheight * y;
    }


    REAL GetLeft() const{
        return left;
    }

    void SetWidth(int w){
        width=w;
    }

    int GetWidth() const {
        return width;
    }

    void SetIndent(int i){
        parIndent=i;
    }

    int GetIndent() const {
        return parIndent;
    }

    void SetCursor(int c,int p){
        cursor=c;
        cursorPos=p;
    }

    //! the characters from `from` to before `to` show as selected (a box over them), counted as SetCursor's position
    void SetSelection(int from,int to){
        selecting=from<to;
        selectFrom=from;
        selectTo=to;
    }

    void ResetColor(){
        FlushLine(false);
        color_ = defaultColor_;
    }

    // rTextField & operator<<(unsigned char c);

    rTextField & StringOutput(const char *c, ColorMode colorMode = COLOR_USE );

    int Lines(){
        return y;
    }

    inline rTextField & SetColor( tColor const & color );	//!< Sets current color
    inline tColor const & GetColor( void ) const;	//!< Gets current color
    inline rTextField const & GetColor( tColor & color ) const;	//!< Gets current color
    static void SetDefaultColor( tColor const & defaultColor );	//!< Sets default color
    static tColor const & GetDefaultColor( void );	//!< Gets default color
    static void GetDefaultColor( tColor & defaultColor );	//!< Gets default color
    static void SetBlendColor( tColor const & blendColor );	//!< Sets color all other colors are multiplied with
    static tColor const & GetBlendColor( void );	//!< Gets color all other colors are multiplied with
    static void GetBlendColor( tColor & blendColor );	//!< Gets color all other colors are multiplied with

private:
    inline void WriteChar(unsigned char c); //!< writes a single character as it is, no automatic newline breaking
};

template<class T> rTextField & operator<<(rTextField &c,const T &x){
    tColoredString out;
    out << x;
    return c.StringOutput(out);
}

// selectFrom, selectTo: the characters shown as selected (rTextField::SetSelection), with a cursor only
void DisplayText(REAL x,REAL y,REAL w,REAL h,const char *text,int center=0,
                 int cursor=0,int cursorPos=0, rTextField::ColorMode colorMode = rTextField::COLOR_USE,
                 int selectFrom=0, int selectTo=0 );

void DisplayTextAutoWidth(REAL x,REAL y,const char *text,REAL h=rCHEIGHT_NORMAL,int center=0,
                 int cursor=0,int cursorPos=0, rTextField::ColorMode colorMode = rTextField::COLOR_USE );

void DisplayTextAutoHeight(REAL x,REAL y,const char *text,REAL w=rCWIDTH_NORMAL,int center=0,
                 int cursor=0,int cursorPos=0, rTextField::ColorMode colorMode = rTextField::COLOR_USE );

// *******************************************************************************************
// *
// *	GetColor
// *
// *******************************************************************************************
//!
//!		@return		current color
//!
// *******************************************************************************************

tColor const & rTextField::GetColor( void ) const
{
    return this->color_;
}

// *******************************************************************************************
// *
// *	GetColor
// *
// *******************************************************************************************
//!
//!		@param	color	current color to fill
//!		@return		A reference to this to allow chaining
//!
// *******************************************************************************************

rTextField const & rTextField::GetColor( tColor & color ) const
{
    color = this->color_;
    return *this;
}

// *******************************************************************************************
// *
// *	SetColor
// *
// *******************************************************************************************
//!
//!		@param	color	current color to set
//!		@return		A reference to this to allow chaining
//!
// *******************************************************************************************

rTextField & rTextField::SetColor( tColor const & color )
{
    this->color_ = color;
    return *this;
}

#endif

