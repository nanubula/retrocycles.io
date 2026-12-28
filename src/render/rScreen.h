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

#ifndef ArmageTron_SCREEN_H
#define ArmageTron_SCREEN_H

#include "tString.h"
#include "tCallback.h"
#include "tCallbackString.h"

#include <string>
#include <vector>

typedef enum {
    ArmageTron_Desktop=0,ArmageTron_320_200,ArmageTron_Min=ArmageTron_320_200, ArmageTron_320_240,ArmageTron_400_300,
    ArmageTron_512_384,ArmageTron_640_480,ArmageTron_800_600,
    ArmageTron_1024_768,ArmageTron_1280_800,ArmageTron_1280_854,ArmageTron_1280_1024,
    ArmageTron_1600_1200,ArmageTron_1680_1050,ArmageTron_2048_1572,ArmageTron_Custom, ArmageTron_Invalid=-1
}
rResolution;

typedef enum {
    ArmageTron_ColorDepth_16, ArmageTron_ColorDepth_Desktop,
    ArmageTron_ColorDepth_32
}
rColorDepth;

typedef enum {
    ArmageTron_VSync_On, ArmageTron_VSync_Default, ArmageTron_VSync_Off,
    ArmageTron_VSync_MotionBlur
}
rVSync;

struct rScreenSize
{
    rResolution         res;
    int                 width, height;

    rScreenSize( int width, int height ); //!< constructor
    explicit rScreenSize( rResolution r = ArmageTron_Invalid ); //!< constructor
    void UpdateSize();                                          //!< update size from res enum

    bool operator ==( rScreenSize const & other ) const; //!< comparison operator
    bool operator !=( rScreenSize const & other ) const; //!< comparison operator

    int Compare( rScreenSize const & other ) const; //!< comparison function
};

class rScreenSettings
{
public:
    rScreenSize			res;
    rScreenSize			windowSize;
    bool				fullscreen;
    rColorDepth			colorDepth;
    rColorDepth			zDepth;
    bool				useSDL;
    bool				checkErrors;
    rVSync              vSync;          // whether to wait for vsync
    int                 displayIndex;   // the display fullscreen takes, a place in SDL's list; 0: the window's display
    int                 refreshRate;    // the refresh rate fullscreen asks for, Hz; 0: the display's own rate
    REAL				aspect;			// aspect ratio of pixels ( width/height )

    rScreenSettings(rResolution r,
                    bool fs=true,
                    rColorDepth cd=ArmageTron_ColorDepth_Desktop,
                    bool sdl=true,
                    bool ce =true);
};

bool sr_DesktopScreensizeSupported();

//! whether a window size is the stock one (ARMAGETRON_WINDOWSIZE 5, 640x480: the default since 0.2.8, and what an
//! imported 0.2.8 config carries), not one the player chose: any other mode, or a size of their own (a drag), is theirs
bool sr_WindowSizeIsStock( rScreenSize const & size );
//! the window for a display's usable area (without the taskbar) of areaW x areaH: 16:9 in 80 % of it, even sizes,
//! at least 640x360 where the area has room, and always room left for the frame and the title bar
void sr_DefaultWindowSize( int areaW, int areaH, int & w, int & h );
//! a window of w x h fit into the usable area (the frame and title bar on the screen); false if it fits as it is
bool sr_FitWindowSize( int areaW, int areaH, int & w, int & h );
//! the window's place (its own area's top left, x and y) moved so that a window of w x h with its frame and title bar
//! lies in the usable area at areaX, areaY; false if it lies there already
bool sr_FitWindowPlace( int areaX, int areaY, int areaW, int areaH, int w, int h, int & x, int & y );

//! the place in the display list that fullscreen takes (ARMAGETRON_DISPLAY_INDEX): the chosen one while a display is
//! there, else -1, the display the window is on. 0 is that too.
int sr_FullscreenDisplayIndex( int chosen, int displayCount );
//! whether fullscreen needs a display mode for the chosen refresh rate (ARMAGETRON_REFRESH_RATE): a rate set, and more
//! than 1 Hz away from the rate the display runs at now (59 and 60 are 59.94)
bool sr_RefreshRateNeedsMode( int chosen, float desktopRate );
//! whether fullscreen takes a display mode: NATIVE_FULLSCREEN_EXCLUSIVE (exclusive), or a chosen rate that needs one
bool sr_FullscreenUsesMode( bool exclusive, int chosen, float desktopRate );
#ifdef __APPLE__
//! whether a macOS window draws the display's pixels (Retina, NATIVE_RETINA 1, the default) or its points (0)
bool sr_RetinaPixels();
#endif

//! a display mode's size and rate, as the rates list reads them
struct rModeRate
{
    int w, h;
    float rate;
};
//! the rates (Hz, rounded, sorted, each once) of the modes of size w x h; none of that size (or no size): the rates of
//! all the modes
std::vector< int > sr_ModeRates( std::vector< rModeRate > const & modes, int w, int h );

//! a display as the page's settings list it (rSDL3.cpp; the desktop client only)
struct rDisplayInfo
{
    int index;              // the place in SDL's list, as ARMAGETRON_DISPLAY_INDEX says it
    std::string name;
    bool main;              // the system's main display
    bool window;            // the game's window is on it now
    int rate;               // the rate it runs at now, Hz
    std::vector< int > rates; // the rates its display modes have at fullscreen's size (ARMAGETRON_SCREENMODE), Hz
};
#if !defined(DEDICATED) && !defined(__EMSCRIPTEN__) && defined(AA_SDL3)
std::vector< rDisplayInfo > sr_Displays();
#endif

extern rScreenSettings currentScreensetting;
extern rScreenSettings lastSuccess;

//! SDL2/SDL3 clients: sets the context's swap interval from VSYNC (0 in the COMPETITIVE look tier)
void sr_ApplySwapInterval();

//! the desktop client's one move to VSYNC off: each of the current, last and chosen VSYNC that is 1 (the driver's choice,
//! the stock value before) becomes 2 (off); 0 (wait, the player's own choice) and the others stay. Only while done is
//! false, and it sets done. True if a value changed
bool sr_VSyncMoveToOff( rVSync & current, rVSync & last, rVSync & chosen, bool & done );
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
//! that move on the saved settings, once (ARMAGETRON_VSYNC_MOVED_OFF), after st_LoadConfig; with a window, the new swap
//! interval at once
void sr_VSyncMoveToOffOnce();
#endif
#if !defined(DEDICATED) && !defined(__EMSCRIPTEN__) && defined(AA_SDL3)
//! for a bug report: the refresh rate of the display the window is on now, Hz (0: no window, or SDL does not say)
float sr_WindowRefreshRate();
//! for a bug report: the context's swap interval now (0 off, 1 vsync, -1 adaptive); false if SDL cannot say
bool sr_SwapIntervalNow( int & interval );
#endif

struct SDL_Surface;
extern SDL_Surface *sr_screen;

extern int sr_screenWidth,sr_screenHeight;

extern bool sr_alphaBlend;
extern bool sr_screenshotIsPlanned;
extern bool sr_smoothShading;

extern bool sr_glOut;           // do we have gl-output at all?
extern bool sr_textOut;          // display game text graphically?
extern bool sr_FPSOut;           // display frame counter?
extern bool sr_RecordingTimeOut;  // display recording/playback timer?

//! how should caching display lists be used?
enum rDisplayListUsage
{
    rDisplayList_Off=0, // not at all
    rDisplayList_CAC,   // yes, with GL_COMPILE, then glCallList.
    rDisplayList_CAE,   // yes, with GL_COMPILE_AND_EXECUTE
    rDisplayList_Count
};

extern rDisplayListUsage sr_useDisplayLists;   // use GL display lists
extern bool sr_blacklistDisplayLists;   // use GL display lists (override for buggy implementations)
// not delete the screen, just pait the background with depth test
// disabled. Gives 20% speedup.


#define rMIRROR_OFF     0
#define rMIRROR_OBJECTS 1
#define rMIRROR_WALLS   2
#define rMIRROR_ALL     10

extern int sr_floorMirror;

#define rFLOOR_OFF        0
#define rFLOOR_GRID       1
#define rFLOOR_TEXTURE    2
#define rFLOOR_TWOTEXTURE 3

extern int sr_floorDetail;

#define rFEAT_OFF    -1
#define rFEAT_DEFAULT 0
#define rFEAT_ON      1

extern bool sr_highRim;
extern bool sr_upperSky,sr_lowerSky;
extern bool sr_skyWobble;
extern bool sr_dither;
extern bool sr_infinityPlane;
extern bool sr_laggometer;
extern bool sr_predictObjects;
extern bool sr_texturesTruecolor;
extern bool sr_keepWindowActive;

extern tString renderer_identification;  // type of renderer used

extern tString gl_vendor;
extern tString gl_renderer;
extern tString gl_version;
extern tString gl_extensions;

class rPerFrameTask:public tCallback{
public:
    rPerFrameTask(VOIDFUNC *f);
    static void DoPerFrameTasks();
    //! the tasks of this frame now, before the swap, which then skips them: what is drawn after this call stands over
    //! them (the HUD). Only while the frame is drawn (sr_glOut)
    static void DoPerFrameTasksNow();
};

class rRenderIdCallback:public tCallbackString{
public:
    rRenderIdCallback(STRINGRETFUNC *f);
    static tString RenderId();
};

class rCallbackBeforeScreenModeChange:public tCallback{
public:
    rCallbackBeforeScreenModeChange(VOIDFUNC *f);
    static void Exec();
};

class rCallbackAfterScreenModeChange:public tCallback{
public:
    rCallbackAfterScreenModeChange(VOIDFUNC *f);
    static void Exec();
};

bool sr_InitDisplay();
void sr_ExitDisplay();
void sr_ReinitDisplay();
void sr_WindowResized(); //!< SDL2 and 3: the player resized the window, take over its size
//! a borderless window: does the page over it have a part that moves the window here (window pixels)? NULL: no page
extern bool ( *sr_windowCaptionAt )( int x, int y );
//! a borderless window: does a drag from here (window pixels) move it (Alt held, or the page's part for that)?
bool sr_WindowDragAt( int x, int y );
void sr_WindowMoved();   //!< the player moved the window: the next start opens it there (WINDOW_POS_X, WINDOW_POS_Y)
void sr_WindowFrame();   //!< once a frame: saves the window's size and place once it has stayed so for a moment

void sr_LoadDefaultConfig();

void sr_ResetRenderState(bool menu=0);
void sr_DepthOffset(bool offset);
void sr_Activate(bool active); // set activation staus
#if !defined(DEDICATED) && defined(AA_SDL3)
void sr_ScreenFullscreenKind( bool exclusive ); // exclusive or borderless, now and for a window yet to open
#endif

void sr_LockSDL();
void sr_UnlockSDL();
#endif
