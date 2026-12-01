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

#include "rFont.h"
#include "rFontTTF.h"
#include "rScreen.h"
#include "tConfiguration.h"
#include "tColor.h"
#include <ctype.h>
#include <math.h>
#include <cmath>
#include <string>

#ifndef DEDICATED
#include "rRender.h"
//#include <GL/gl>
//#include <SDL>
#endif

/*
#include "nConfig.h"

tString lala_font_extra("Anonymous/original/textures/font_extra.png");
static nSettingItem<tString> lalala_font_extra("TEXTURE_FONT_EXTRA", lala_font_extra);
static rFont sr_lowerPartFont(lala_font_extra);
static rFont sr_lowerPartFont("Anonymous/original/textures/font_extra.png");

tString lala_defaultFont("Anonymous/original/textures/font.png");
static nSettingItem<tString> lalala_defaultFont("TEXTURE_DEFAULT_FONT", lala_defaultFont);
rFont rFont::s_defaultFont(lala_defaultFont, &sr_lowerPartFont);
rFont rFont::s_defaultFont("Anonymous/original/textures/font.png", &sr_lowerPartFont);

tString lala_defaultFontSmall("Anonymous/original/textures/font_s.png");
static nSettingItem<tString> lalala_defaultFontSmall("TEXTURE_DEFAULT_FONT_SMALL", lala_defaultFontSmall);
rFont rFont::s_defaultFontSmall(lala_defaultFontSmall, 32,5/128.0,9/128.0,1/128.0);
rFont rFont::s_defaultFontSmall("Anonymous/original/textures/font_s.png", 32,5/128.0,9/128.0,1/128.0);
*/

#ifndef DEDICATED
//! like strnlen, but that's nonstandard :-(
static size_t my_strnlen(char const *c, size_t i) {
	char const *begin = c;
	char const *end = c + i;
	for(; *c && c != end; ++c) ;
	return c - begin;
}
#endif

static rFont sr_lowerPartFont("textures/font_extra.png");
rFont rFont::s_defaultFont("textures/font.png", &sr_lowerPartFont);
rFont rFont::s_defaultFontSmall("textures/font_s.png",32,5/128.0,9/128.0,1/128.0, -1);
//rFont rFont::s_defaultFontSmall("textures/Font.png",0,16/256.0,32/256.0);
//rFont rFont::s_defaultFontSmall("textures/Font.png",0,1/16.0,1/8.0);

rFont::rFont(const char *fileName,int Offset,REAL CWidth,REAL CHeight,REAL op, int border, rFont *lower):
        rFileTexture(rTextureGroups::TEX_FONT,fileName,0,0),
        offset(Offset),cwidth(CWidth),cheight(CHeight),
        onepixel(op),borderExtension(border), lowerPart(lower)
{
    StoreAlpha();
}

rFont::rFont(const char *fileName, rFont *lower):
        rFileTexture(rTextureGroups::TEX_FONT,fileName,0,0),
        offset(0),cwidth(1/16.0),cheight(1/8.0),
        onepixel(1/256.0),lowerPart(lower)
{
    StoreAlpha();
}

rFont::~rFont(){}

// ******************************************************************************************
// *
// *	ProcessImage
// *
// ******************************************************************************************
//!
//!		@param	surface the surface to process
//!
// ******************************************************************************************

void rFont::ProcessImage( SDL_Surface * surface )
{
#ifndef DEDICATED
    if ( sr_alphaBlend )
        return;

    // pre-blend alpha values
    GLubyte *pixels =reinterpret_cast<GLubyte *>(surface->pixels);

#if SDL_VERSION_ATLEAST(3,0,0)
    int const bytesPerPixel = SDL_BYTESPERPIXEL(surface->format);
#else
    int const bytesPerPixel = surface->format->BytesPerPixel;
#endif

    if (bytesPerPixel == 4)
    {
        for (int i=surface->w*surface->h-1;i>=0;i--){
            GLubyte alpha=pixels[4*i+3];
            pixels[4*i  ] = (alpha * pixels[4*i  ]) >> 8;
            pixels[4*i+1] = (alpha * pixels[4*i+1]) >> 8;
            pixels[4*i+2] = (alpha * pixels[4*i+2]) >> 8;
        }
    }
    else if (bytesPerPixel == 2)
    {
        for (int i=surface->w*surface->h-1;i>=0;i--){
            GLubyte alpha=pixels[2*i+1];
            pixels[2*i  ] = (alpha * pixels[2*i  ]) >> 8;
        }
    }
#endif
}

void rFont::OnSelect( bool enforce )
{
    rISurfaceTexture::OnSelect( enforce );
    if ( !Loaded() && sr_glOut )
    {
        // abort. It makes no sense to continue without a font.
        tERR_ERROR( "Font file " << this->GetFileName() << " could not be loaded.");
    }

#ifndef DEDICATED
    // wrap around so we can use the transparent pixel on the right side on the left
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
#endif
}

// displays c
#ifndef DEDICATED
static rFont * sr_lastSelected = 0;
void rFont::Render(unsigned char c,REAL left,REAL top,REAL right,REAL bot){
    //  if (c > 128 && this == &rFont::s_defaultFont)
    //rFont::s_defaultFontSmall.Render(c, left, top, right, bot);
    //  else
    // if(31<c && 256>c && sr_glOut)
    {
        c-=offset;

        int x=c%16;
        int y=c/16;

        REAL pix = onepixel *.1;
        if (rTextureGroups::TextureMode[rTextureGroups::TEX_FONT] != GL_NEAREST && rTextureGroups::TextureMode[rTextureGroups::TEX_FONT] != GL_NEAREST_MIPMAP_NEAREST)
            pix = onepixel * .5;


        REAL ttop=y*cheight+pix;
        REAL tbot=(y+1)*cheight-pix;
        REAL tleft=x*cwidth+borderExtension*pix;
        REAL tright=(x+1)*cwidth-pix;

        rFont* select = this;
        while (ttop > .999 && select->lowerPart)
        {
            tbot -= 1;
            ttop -= 1;
            select = select->lowerPart;
        }
        if ( sr_lastSelected != select )
        {
            RenderEnd(true);
            select->Select(true);
            sr_lastSelected = select;
        }
        
        BeginQuads();

        glTexCoord2f(tright,tbot);
        glVertex2f(   right, bot);

        glTexCoord2f(tright,ttop);
        glVertex2f(   right ,top);

        glTexCoord2f(tleft,ttop);
        glVertex2f(   left, top);

        glTexCoord2f(tleft,tbot);
        glVertex2f(   left, bot);
    }
}
#endif

// **************************************************

static REAL sr_bigFontThresholdWidth  = 10;
static REAL sr_bigFontThresholdHeight = 20;

static tSettingItem< REAL > sr_bigFontThresholdWidthConf(  "FONT_BIG_THRESHOLD_WIDTH", sr_bigFontThresholdWidth );
static tSettingItem< REAL > sr_bigFontThresholdHeightConf( "FONT_BIG_THRESHOLD_HEIGHT", sr_bigFontThresholdHeight );

// sharp text: the large font for all game text, also for small characters
#ifdef __EMSCRIPTEN__
static bool sr_fontSharp = false;
#else
static bool sr_fontSharp = true;
#endif
static tConfItem< bool > sr_fontSharpConf( "FONT_SHARP", sr_fontSharp );

// the TrueType font: 0.4's settings, names and values (rFontTTF.cpp draws it)
int sr_fontType = rFontType_Bitmap;
static tConfItem< int > sr_fontTypeConf( "FONT_TYPE", sr_fontType );

static bool sr_RestrictLineHeight( REAL const & newValue )
{
    return newValue > 0 && newValue <= sr_lineHeightMax;
}
REAL sr_lineHeight = 1;
static tConfItem< REAL > sr_lineHeightConf( "LINE_HEIGHT", sr_lineHeight, &sr_RestrictLineHeight );

tString sr_fontFile( "Armagetronad.ttf" );
static tConfItemLine sr_fontFileConf( "FONT_FILE", sr_fontFile );
tString sr_fontFileCustom( "" );
static tConfItemLine sr_fontFileCustomConf( "FONT_FILE_CUSTOM", sr_fontFileCustom );
int sr_useCustomFont = 0;
static tConfItem< int > sr_useCustomFontConf( "USE_CUSTOM_FONT", sr_useCustomFont );

bool sr_FontTypeIsTrueType( int type )
{
    return type > rFontType_Bitmap;
}

rTrueTypeCell sr_TrueTypeCell( rTrueTypeFace const & face, REAL cellWidth, REAL cellHeight, REAL lineHeight )
{
    rTrueTypeCell cell;
    if ( !std::isfinite( cellWidth ) || !std::isfinite( cellHeight ) )
        return cell;
    if ( face.unitsPerEm <= 0 || face.height <= 0 || cellHeight <= 0 )
        return cell;
    if ( !( lineHeight > 0 ) || !std::isfinite( lineHeight ) )
        lineHeight = 1;

    // up: the font's line height is the cell's height over LINE_HEIGHT
    REAL const ppemY = cellHeight / lineHeight * face.unitsPerEm / face.height;
    cell.ppemY = ppemY < 1 ? 1 : ppemY >= sr_trueTypePpemMax ? sr_trueTypePpemMax : int( ppemY + .5f );

    // across: the same size, smaller if the widest character would not fit the cell
    REAL ppemX = cell.ppemY;
    if ( face.widestAdvance > 0 )
    {
        REAL const fit = cellWidth * face.unitsPerEm / face.widestAdvance;
        if ( fit < ppemX )
            ppemX = fit;
    }
    cell.ppemX = ppemX < 1 ? 1 : ppemX >= sr_trueTypePpemMax ? sr_trueTypePpemMax : int( ppemX );

    cell.baseline = sr_TrueTypeBaseline( face, cell.ppemY, cellHeight );
    return cell;
}

REAL sr_TrueTypeBaseline( rTrueTypeFace const & face, int ppemY, REAL cellHeight )
{
    if ( face.unitsPerEm <= 0 )
        return 0;
    // the ascender to descender band in the middle of the cell
    REAL const scale = REAL( ppemY ) / face.unitsPerEm;
    REAL const band = ( face.ascender - face.descender ) * scale;
    return ( cellHeight - band ) * .5f + face.ascender * scale;
}

int sr_TrueTypeSizeStep( int ppem )
{
    if ( ppem <= 24 )
        return ppem;
    int step = 2;
    while ( step * 24 < ppem )
        step *= 2;
    return ppem / step * step;
}

void sr_TrueTypeGlyphPlace( rTrueTypeCell const & cell, REAL cellLeft, REAL cellTop, REAL cellWidth,
                            REAL advance, int bitmapLeft, int bitmapTop, int & x, int & y )
{
    x = int( floorf( cellLeft + ( cellWidth - advance ) * .5f + .5f ) ) + bitmapLeft;
    y = int( floorf( cellTop + cell.baseline + .5f ) ) - bitmapTop;
}

void sr_TrueTypeGlyphPlaceExact( rTrueTypeCell const & cell, REAL cellLeft, REAL cellTop, REAL cellWidth,
                                 REAL advance, int bitmapLeft, int bitmapTop, REAL & x, REAL & y )
{
    x = cellLeft + ( cellWidth - advance ) * .5f + bitmapLeft;
    y = cellTop + cell.baseline - bitmapTop;
}

REAL sr_TrueTypeAdvance( int advance, REAL halfWidth, REAL cellWidth )
{
    if ( advance < 0 || halfWidth <= 0 )
        return cellWidth;
    REAL const width = advance / halfWidth;
    return width < cellWidth ? width : cellWidth;
}

static REAL sr_smallFontThresholdWidth  = 5;
static REAL sr_smallFontThresholdHeight = 8;

static tSettingItem< REAL > sr_smallFontThresholdWidthConf(  "FONT_SMALL_THRESHOLD_WIDTH", sr_smallFontThresholdWidth );
static tSettingItem< REAL > sr_smallFontThresholdHeightConf( "FONT_SMALL_THRESHOLD_HEIGHT", sr_smallFontThresholdHeight );

rTextField::rTextField(REAL Left,REAL Top,
                       REAL Cwidth,REAL Cheight,
                       rFont *f)
        :parIndent(0),
        left(Left),top(Top),cwidth(Cwidth),cheight(Cheight),
        F(f),x(0),y(0),realx(0),penx(0),fixedCells(false),cursor(0),cursorPos(0),selecting(false),selectFrom(0),selectTo(0){
    if ( !sr_fontSharp && ( cwidth*sr_screenWidth < sr_bigFontThresholdWidth*2 || cheight*sr_screenHeight < sr_bigFontThresholdHeight*2 ) )
        F=&rFont::s_defaultFontSmall;
    if (cwidth*sr_screenWidth <= sr_smallFontThresholdWidth*2 + 1E-4)
    {
        cwidth=sr_smallFontThresholdWidth*2/REAL(sr_screenWidth);

        // try to place font at exact pixels
        left = Pixelize(left, sr_screenWidth);
    }
    if (cheight*sr_screenHeight <= sr_smallFontThresholdHeight*2 + 1E-4)
    {
        cheight=sr_smallFontThresholdHeight*2/REAL(sr_screenHeight);

        // try to place font at exact pixels
        top = Pixelize(top, sr_screenHeight);
    }

    color_ = defaultColor_;

    width = int((1-Left)/cwidth);

    buffer.SetLen(0);
    /*
    top=(int(top*sr_screenHeight)+.5)/REAL(sr_screenHeight);
    left=(int(left*sr_screenWidth)+.5)/REAL(sr_screenWidth);
    */

    cursor_x = -100;
    cursor_y = -100;
}

REAL rTextField::AspectWidthMultiplier()
{
    return std::min(((4.0f/3.0f)*sr_screenHeight)/sr_screenWidth,1.0f);
}

REAL rTextField::AspectHeightMultiplier()
{
    return std::min(((3.0f/4.0f)*sr_screenWidth)/sr_screenHeight,1.0f);
}

bool rTextField::SharpFont()
{
    return sr_fontSharp;
}

bool rTextField::SmoothFont()
{
#if defined( AA_FREETYPE ) && !defined( DEDICATED )
    return sr_FontTypeIsTrueType( sr_fontType ) && rTrueTypeReady();
#else
    return false;
#endif
}

void rTextField::SetMoving( bool moving )
{
#if defined( AA_FREETYPE ) && !defined( DEDICATED )
    rTrueTypeSetMoving( moving );
#else
    (void)moving;
#endif
}

REAL rTextField::TextWidth( char const * text, REAL cwidth, REAL cheight, ColorMode colorMode )
{
#if defined( AA_FREETYPE ) && !defined( DEDICATED )
    bool const smooth = SmoothFont();
#endif
    REAL widest = 0;
    std::string line;
    for ( char const * c = text; ; )
    {
        if ( *c == '\0' || *c == '\n' )
        {
            REAL width = cwidth * line.size();
#if defined( AA_FREETYPE ) && !defined( DEDICATED )
            if ( smooth )
                width = rTrueTypeWidth( line.c_str(), int( line.size() ), cwidth, cheight );
#endif
            if ( width > widest )
                widest = width;
            if ( *c == '\0' )
                break;
            line.clear();
            ++c;
            continue;
        }
        // a color code, as StringOutput finds it
        if ( colorMode == COLOR_USE && c[0] == '0' && c[1] == 'x' )
        {
            int i = 2;
            while ( i < 8 && c[i] )
                ++i;
            if ( i == 8 )
            {
                c += 8;
                continue;
            }
        }
        line += *c++;
    }
    return widest;
}

REAL rTextField::Pixelize(REAL xy, int WidthHeight)
{
    auto pixelIn = static_cast<int>(.5f * xy * WidthHeight);
    return (2.0f*(pixelIn+.5f))/WidthHeight;
}


void rTextField::ShiftPositions( int by )
{
    cursorPos += by;
    selectFrom += by;
    selectTo += by;
}

rTextField::~rTextField(){
#ifndef DEDICATED
    FlushLine();
    RenderEnd();

    // the selection over its characters, in the page's selection colour (page.css ::selection, --trail) seen through
    if ( !selectBoxes.empty() && sr_glOut )
    {
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(47/255.0f, 211/255.0f, 1, .4f);
        BeginQuads();
        for ( size_t i = 0; i + 3 < selectBoxes.size(); i += 4 )
        {
            glVertex2f(selectBoxes[i],selectBoxes[i+1]);
            glVertex2f(selectBoxes[i+2],selectBoxes[i+1]);
            glVertex2f(selectBoxes[i+2],selectBoxes[i+3]);
            glVertex2f(selectBoxes[i],selectBoxes[i+3]);
        }
        RenderEnd();
    }

    if (cursor && sr_glOut){
        if (cursor==2)
            glColor4f(1,1,1,.5);
        else
            glColor3f(1,1,0);

        //    glDisable(GL_TEXTURE);
        glDisable(GL_TEXTURE_2D);

        BeginLines();
        glVertex2f(cursor_x,cursor_y);
        glVertex2f(cursor_x,cursor_y-cheight);
        RenderEnd();
    }
#endif
}

void rTextField::FlushLine(int len,bool newline){
#ifndef DEDICATED
    // reload textures if alpha blending changed
    {
        static bool alphaBlendBefore = sr_alphaBlend;
        if ( alphaBlendBefore != sr_alphaBlend )
        {
            alphaBlendBefore = sr_alphaBlend;
            sr_lowerPartFont.Unload();
            rFont::s_defaultFont.Unload();
            rFont::s_defaultFontSmall.Unload();
        }
    }

    int i;

    REAL r = color_.r_;
    REAL g = color_.g_;
    REAL b = color_.b_;
    REAL a = color_.a_;

    if (sr_glOut)
    {
        bool const smooth = len > 0 && SmoothFont();
        // TrueType: each character takes its own advance, unless the field keeps cells
        bool const proportional = smooth && !fixedCells;
#ifdef AA_FREETYPE
        std::string line;
        if ( smooth )
        {
            for ( i = 0; i < len; ++i )
                line += buffer[realx + i];
        }
#endif

        // render bright background
        if ( color_.IsDark() )
        {
            RenderEnd(true);
            glDisable(GL_TEXTURE_2D);
            if ( sr_alphaBlend )
            {
                glColor4f( blendColor_.r_, blendColor_.g_, blendColor_.b_, a * blendColor_.a_ );

                REAL l=left+realx*cwidth;
                REAL t=top-y*cheight;
                REAL r=l + cwidth * len;
                REAL b=t - cheight;
#ifdef AA_FREETYPE
                if ( proportional )
                {
                    l = left + penx;
                    r = l + rTrueTypeWidth( line.c_str(), len, cwidth, cheight );
                }
#endif

                BeginQuads();

                glVertex2f(   l, b);

                glVertex2f(   r, b);

                glVertex2f(   r ,t);

                glVertex2f(   l, t);
            }
            else
            {
                if ( r < .5 ) r = .5;
                if ( g < .5 ) g = .5;
                if ( b < .5 ) b = .5;
            }
            RenderEnd(true);
            glEnable(GL_TEXTURE_2D);
        }


        if ( len > 0 )
        {
            RenderEnd(true);
#ifdef AA_FREETYPE
            if ( smooth )
                rTrueTypePrepare( line.c_str(), len, cwidth, cheight );
#endif
            glColor4f(r * blendColor_.r_,g * blendColor_.g_,b * blendColor_.b_,a * blendColor_.a_);
            sr_lastSelected = 0;
        }
        for (i=0;i<=len;i++){
            REAL l=left+realx*cwidth;
            REAL t=top-y*cheight;
            if ( proportional )
                l = left + penx;

            if (0 <= cursorPos--){
                cursor_x=l;
                cursor_y=t;
            }
            // counted down as cursorPos: this character is selected from selectFrom on, up to before selectTo
            bool const selected = selecting && selectFrom <= 0 && selectTo > 0;
            selectFrom--;
            selectTo--;
            if (i<len){
                REAL advance = cwidth;
#ifdef AA_FREETYPE
                if ( proportional )
                {
                    advance = rTrueTypeAdvance( buffer[realx], cwidth );
                    rTrueTypeRender(buffer[realx],l,t,advance,cheight);
                }
                else if ( smooth )
                    rTrueTypeRender(buffer[realx],l,t,cwidth,cheight);
                else
#endif
                F->Render(buffer[realx],l,t,l+cwidth,t-cheight);
                penx += advance;
                realx++;
                if ( selected )
                {
                    REAL const boxes[] = { l, t, l + ( proportional ? advance : cwidth ), t-cheight };
                    selectBoxes.insert( selectBoxes.end(), boxes, boxes + 4 );
                }
            }
        }
        if ( smooth )
            RenderEnd(true);
    }

#endif
    /*
    for(i=0;i<buffer.Len()-len;i++)
      buffer[i]=buffer[i+len];

    buffer.SetLen(buffer.Len()-len);
    */

    if (newline){
        y++;
        realx=x=0;
        penx=0;
    }
    else
    {
        //      realx = 0;
        //      buffer.SetLen(0);
    }
    //    x+=len;
}

void rTextField::FlushLine(bool newline){
    FlushLine(buffer.Len()-realx,newline);
}

inline void rTextField::WriteChar(unsigned char c)
{
    switch (c){
    case('\n'):
                    FlushLine();
        buffer.SetLen(0);
        break;
    default:
        buffer[x++]=c;
        break;
    }
}

/*
rTextField & rTextField::operator<<(unsigned char c){
    WriteChar( c );

    if (x>=width)
    {
        // overflow! insert newline
        int i=x-1;
        while (!isspace(buffer(i)) && i>0) i--;

        bool force=false;
        if (x-i>=width-parIndent){
            i=x;
            force=true;
        }


        FlushLine(i-realx);

        if (force)
            cursorPos++;

        for(int j=0;j<parIndent;j++){
            buffer[x++]=' ';
        }
        i++;
        while (i<width)
            buffer[x++]=buffer[i++];
        buffer.SetLen(x);
        buffer[x]='\0';
        if (cursorPos>=0)
            cursorPos+=parIndent;
    }
    return *this;
}
*/

rTextField & rTextField::StringOutput(const char * c, ColorMode colorMode )
{
#ifndef DEDICATED
    // run through string
    while (*c!='\0')
    {
        // break line if next space character is too far away
        if ( isblank(*c) )
        {
            // count number of nonblank characters following
            char const * nextSpace = c+1;
            int wordLen = 0;
            while ( *nextSpace != '\0' && *nextSpace != '\n' && !isblank(*nextSpace) )
            {
                if (*nextSpace=='0' && my_strnlen(nextSpace, 8)>=8 && nextSpace[1]=='x' && colorMode != COLOR_IGNORE )
                {
                    // skip color code
                    nextSpace += 8;
                }
                else
                {
                    // count letter
                    nextSpace++;
                    wordLen++;
                }
            }

            // see if the word plus the space fit into the current line
            if ( wordLen + x + 1 >= width )
            {
                // no. Skip to the next line
                WriteChar('\n');
                c++;
                for ( int i = parIndent-1; i >= 0; --i )
                {
                    WriteChar(' ');
                    ShiftPositions( 1 );
                }
                continue;
            }
        }

        // linebreak if line has gotten too long anyway
        if ( x >= width )
        {
            WriteChar('\n');
            ShiftPositions( 1 );
        }

        // detect presence of color code
        if (*c=='0' && my_strnlen(c, 8)>=8 && c[1]=='x' && colorMode != COLOR_IGNORE )
        {
            tColor color;
            bool use = false;

            if ( 0 ==strncmp(c,"0xRESETT",8) )
            {
                // color reset to default requested
                color = defaultColor_;
                use = true;
            }
            else
            {
                // found! extract colors
                ShiftPositions( -8 );
		color = tColor( c );
                use = true;
            }

            // advance
            if ( colorMode == COLOR_USE )
            {
                c+=8;
            }
            else
            {
                // write color code out
                ShiftPositions( 8 );
                for(int i=7; i>=0;--i)
                    WriteChar(*(c++));
            }

            // apply color
            if ( use )
            {
                FlushLine(false);
                ShiftPositions( 1 );
                color_ = color;
            }
        }
        else
            // normal operation: add char
            WriteChar(*(c++));
    }

    RenderEnd( true );
#endif

    return *this;
}

void DisplayText(REAL x,REAL y,REAL w,REAL h,const char *text,int center,int cursor,int cursorPos, rTextField::ColorMode colorMode, int selectFrom, int selectTo ){
    int colorlen = strlen(text);

    if ( colorMode == rTextField::COLOR_USE )
    {
        for(char const *c = text; *c != 0; ++c)
        {
            if(*c == '0' && c[1] == 'x')
                colorlen -= 8;
        }
    }

    // calculate top position so that does not move when we shrink the font
    REAL top = y + h*.5;

    // shrink fields that don't fit the screen
    REAL availw = 1.9f;
    if (center < 0) availw = (.9f-x);
    if (center > 0) availw = (x + .9f);
    if ( colorlen * w > availw )
    {
        h *= availw/(colorlen * w);
        w = availw/REAL(colorlen);
    }

    // the left edge: TrueType text by its own width, bitmap text by its characters
    REAL textLeft = x-(center+1)*colorlen*.5*w;
    if ( center != -1 && rTextField::SmoothFont() )
        textLeft = x-(center+1)*.5f*rTextField::TextWidth( text, w, h, colorMode );
    rTextField c(textLeft,y+h*.5,w,h);
    if (center==-1)
        c.SetWidth(int((.95-x)/c.GetCWidth()));
    else
        c.SetWidth(10000);

    // did the text field enlarge the font? If yes, there will be wrapping; better make some more room
    if ( c.GetWidth() < colorlen )
    {
        c.SetTop( top );
    }

    c.SetIndent(5);
    if (cursor)
    {
        c.SetCursor(cursor,cursorPos);
        c.SetSelection(selectFrom,selectTo);
    }
    c.StringOutput(text, colorMode );
}

void DisplayTextAutoWidth(REAL x, REAL y, const char *text, REAL h, int center, int cursor, int cursorPos, rTextField::ColorMode colorMode)
{
    DisplayText(x, y, h*(rCWIDTH_NORMAL/rCHEIGHT_NORMAL)*rTextField::AspectWidthMultiplier(), h, text, center, cursor, cursorPos, colorMode);
}

void DisplayTextAutoHeight(REAL x, REAL y, const char *text, REAL w, int center, int cursor, int cursorPos, rTextField::ColorMode colorMode)
{
    DisplayText(x, y, w, w*(rCHEIGHT_NORMAL/rCWIDTH_NORMAL)*rTextField::AspectHeightMultiplier(), text, center, cursor, cursorPos, colorMode);
}

// *******************************************************************************************
// *
// *	GetDefaultColor
// *
// *******************************************************************************************
//!
//!		@return		default color
//!
// *******************************************************************************************

tColor const & rTextField::GetDefaultColor( void )
{
    return defaultColor_;
}

// *******************************************************************************************
// *
// *	GetDefaultColor
// *
// *******************************************************************************************
//!
//!		@param	defaultColor	default color to fill
//!
// *******************************************************************************************

void rTextField::GetDefaultColor( tColor & defaultColor )
{
    defaultColor = defaultColor_;
}

// *******************************************************************************************
// *
// *	SetDefaultColor
// *
// *******************************************************************************************
//!
//!		@param	defaultColor	default color to set
//!
// *******************************************************************************************

void rTextField::SetDefaultColor( tColor const & defaultColor )
{
    defaultColor_ = defaultColor;
    if ( !sr_alphaBlend )
    {
        defaultColor_.r_ *= defaultColor_.a_;
        defaultColor_.g_ *= defaultColor_.a_;
        defaultColor_.b_ *= defaultColor_.a_;
        defaultColor_.a_ = 1;
    }
    blendColor_ = tColor();
}

// *******************************************************************************************
// *
// *	GetBlendColor
// *
// *******************************************************************************************
//!
//!		@return		color all other colors are multiplied with
//!
// *******************************************************************************************

tColor const & rTextField::GetBlendColor( void )
{
    return blendColor_;
}

// *******************************************************************************************
// *
// *	GetBlendColor
// *
// *******************************************************************************************
//!
//!		@param	blendColor	color all other colors are multiplied with to fill
//!
// *******************************************************************************************

void rTextField::GetBlendColor( tColor & blendColor )
{
    blendColor = blendColor_;
}

// *******************************************************************************************
// *
// *	SetBlendColor
// *
// *******************************************************************************************
//!
//!		@param	blendColor	color all other colors are multiplied with to set
//!
// *******************************************************************************************

void rTextField::SetBlendColor( tColor const & blendColor )
{
    blendColor_ = blendColor;
    if ( !sr_alphaBlend )
    {
        blendColor_.r_ *= blendColor_.a_;
        blendColor_.g_ *= blendColor_.a_;
        blendColor_.b_ *= blendColor_.a_;
        blendColor_.a_ = 1;
    }
}

tColor rTextField::defaultColor_;
tColor rTextField::blendColor_;

