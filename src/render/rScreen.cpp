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

#include "defs.h"

#include <string>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <vector>
#include "rTexture.h"
#include "rScreen.h"
#include "rSysdep.h"
#include "rConsole.h"
#include "rViewport.h"
#include "rDisplayList.h"
#include "tToDo.h"
#include "tConfiguration.h"
#include "tSysTime.h"
#include "tDirectories.h"

#ifndef DEDICATED
// #include "../network/nNetwork.h"
#include "rGL.h"
#include "rSDL.h"
#if defined( AA_GLES2 ) && !defined( __EMSCRIPTEN__ )
#include "rGLES2Native.h"
#ifdef __APPLE__
#include "rMacLayer.h"
#endif
#endif

#ifdef POWERPAK_DEB
#include <PowerPak/powerdraw>
#endif
#endif

#ifndef SDL_OPENGL
#ifndef DIRTY
#define DIRTY
#endif
#endif

#ifdef DEBUG
//#ifdef WIN32
#define FORCE_WINDOW
//#endif
#endif

tCONFIG_ENUM( rResolution );
tCONFIG_ENUM( rColorDepth );
tCONFIG_ENUM( rVSync );

SDL_Surface *sr_screen=NULL; // our window

#if !defined(DEDICATED) && SDL_VERSION_ATLEAST(2,0,0)
SDL_Window * sr_window = NULL;              // the SDL2 window
unsigned long long sr_windowExtraFlags = 0;
static SDL_GLContext sr_glContext = NULL;   // and its GL context
#endif

#if !defined(DEDICATED) && SDL_VERSION_ATLEAST(3,0,0)
// exclusive fullscreen on the driver's GLES path: a real display mode instead of SDL3's borderless window (rSDL3.cpp).
// Off by default, for the page over the game; the Classic package turns it on (classic.cfg)
extern bool sr_SDL3ExclusiveFullscreen;
extern bool sr_SDL3ExclusiveAllowed;
static tConfItem< bool > sr_exclusiveConf( "NATIVE_FULLSCREEN_EXCLUSIVE", sr_SDL3ExclusiveFullscreen );
#endif

#if !defined(DEDICATED) && !defined(__EMSCRIPTEN__) && SDL_VERSION_ATLEAST(3,0,0)
// macOS Retina (sr_CreateWindow, rSDL3.cpp): 1, the default, draws the display's pixels; 0 its points, as old clients
// without high density support do (a quarter of the pixels on a 2x display; macOS scales the frame up), for a Mac whose
// GPU cannot keep up. Read when the window is made: a change shows at the next start. Known on every desktop system, so
// that the Classic package's classic.cfg sets it without an error; only macOS reads it
static bool sr_retina = true;
static tConfItem< bool > sr_retinaConf( "NATIVE_RETINA", sr_retina );
#endif

#if !defined(DEDICATED) && !defined(__EMSCRIPTEN__) && SDL_VERSION_ATLEAST(3,0,0) && defined(__APPLE__)

bool sr_RetinaPixels()
{
    return sr_retina;
}
#endif

#if !defined(DEDICATED) && !defined(__EMSCRIPTEN__) && SDL_VERSION_ATLEAST(3,0,0)
// a window with no title bar and no frame, of any size (fullscreen has none anyway). Alt and a drag moves it,
// a drag at its edges changes its size.
static bool sr_windowBorderless = false;
static tConfItem< bool > sr_windowBorderlessConf( "WINDOW_BORDERLESS", sr_windowBorderless );
bool ( *sr_windowCaptionAt )( int x, int y ) = NULL;

#ifdef _WIN32
// the keyboard as Windows has it: with the page's webview in front, its keys never reach SDL
extern "C" __declspec(dllimport) short __stdcall GetAsyncKeyState( int key );
#endif
static bool sr_AltDown()
{
#ifdef _WIN32
    return ( GetAsyncKeyState( 0x12 /* VK_MENU */ ) & 0x8000 ) != 0;
#else
    return ( SDL_GetModState() & SDL_KMOD_ALT ) != 0;
#endif
}

static SDL_HitTestResult SDLCALL sr_BorderlessHitTest( SDL_Window * window, SDL_Point const * area, void * )
{
    int w = 0, h = 0;
    SDL_GetWindowSize( window, &w, &h );
    int const edge = 6;
    bool const left = area->x < edge, right = area->x >= w - edge, top = area->y < edge, bottom = area->y >= h - edge;
    if ( top && left )
        return SDL_HITTEST_RESIZE_TOPLEFT;
    if ( top && right )
        return SDL_HITTEST_RESIZE_TOPRIGHT;
    if ( bottom && left )
        return SDL_HITTEST_RESIZE_BOTTOMLEFT;
    if ( bottom && right )
        return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
    if ( top )
        return SDL_HITTEST_RESIZE_TOP;
    if ( bottom )
        return SDL_HITTEST_RESIZE_BOTTOM;
    if ( left )
        return SDL_HITTEST_RESIZE_LEFT;
    if ( right )
        return SDL_HITTEST_RESIZE_RIGHT;
    if ( sr_AltDown() || ( sr_windowCaptionAt && sr_windowCaptionAt( area->x, area->y ) ) )
        return SDL_HITTEST_DRAGGABLE;
    return SDL_HITTEST_NORMAL;
}

// the frame as WINDOW_BORDERLESS and FULLSCREEN want it
static void sr_ApplyBorderless()
{
    if ( !sr_window )
        return;
    bool const borderless = sr_windowBorderless && !currentScreensetting.fullscreen;
    SDL_SetWindowBordered( sr_window, !borderless );
    SDL_SetWindowHitTest( sr_window, borderless ? sr_BorderlessHitTest : NULL, NULL );
}

bool sr_WindowDragAt( int x, int y )
{
    if ( !sr_window || !sr_windowBorderless || currentScreensetting.fullscreen )
        return false;
    SDL_Point const at = { x, y };
    return sr_BorderlessHitTest( sr_window, &at, NULL ) == SDL_HITTEST_DRAGGABLE;
}
#else
static void sr_ApplyBorderless() {}
bool sr_WindowDragAt( int, int ) { return false; }
#endif

#if defined(_WIN32) && defined(AA_GLES2) && !defined(__EMSCRIPTEN__) && !defined(DEDICATED) && SDL_VERSION_ATLEAST(3,0,0)
#define AA_GL_ONE_CPU
// NVIDIA's "Threaded optimization" on Auto stays off for a process that sees one CPU while it makes its GL context
// (no driver settings touched); the process gets all its CPUs back right after
static bool sr_glOneCpu = false;
static tSettingItem< bool > sr_glOneCpuConf( "NATIVE_GL_ONE_CPU", sr_glOneCpu );
class sr_OneCpuScope
{
public:
    sr_OneCpuScope( bool pin ): mask_( 0 )
    {
        DWORD_PTR system = 0;
        if ( pin && GetProcessAffinityMask( GetCurrentProcess(), &mask_, &system ) && mask_ )
            SetProcessAffinityMask( GetCurrentProcess(), mask_ & ( ~mask_ + 1 ) );
        else
            mask_ = 0;
    }
    ~sr_OneCpuScope() { Release(); }
    void Release()
    {
        if ( mask_ )
            SetProcessAffinityMask( GetCurrentProcess(), mask_ );
        mask_ = 0;
    }
private:
    DWORD_PTR mask_;
};
#endif

#ifndef DEDICATED
static int default_texturemode = GL_LINEAR_MIPMAP_LINEAR;
#endif

rDisplayListUsage sr_useDisplayLists=rDisplayList_Off;
bool              sr_blacklistDisplayLists=false;

static int width[ArmageTron_Custom+2]  = {0, 320, 320, 400, 512, 640, 800, 1024	, 1280, 1280, 1280, 1600, 1680, 2048,800,320};
static int height[ArmageTron_Custom+2] = {0, 200, 240, 300, 384, 480, 600,  768	,  800,  854, 1024, 1200, 1050, 1572,600,200};
static REAL aspect[ArmageTron_Custom+2]= {1, 1	, 1  , 1  , 1  , 1  , 1	 , 1	,    1,    1, 1   ,    1,    1,    1,1,  1};

int sr_screenWidth,sr_screenHeight;

static tSettingItem<int>  at_ch("CUSTOM_SCREEN_HEIGHT"	, height[ArmageTron_Custom]);
static tSettingItem<int>  at_cw("CUSTOM_SCREEN_WIDTH" 	, width	[ArmageTron_Custom]);
static tSettingItem<REAL> at_ca("CUSTOM_SCREEN_ASPECT" , aspect[ArmageTron_Custom]);

#define MAXEMERGENCY 6

rScreenSettings lastSuccess(ArmageTron_640_480, false);

/*
std::ostream & operator << ( std::ostream & s, rScreenSize const & size )
{
    return s;
}

std::istream & operator >> ( std::istream & s, rScreenSize const & size )
{
    return s;
}
*/

static rScreenSettings em6(ArmageTron_320_240, false, ArmageTron_ColorDepth_16, true, false);
static rScreenSettings em5(ArmageTron_320_240, false, ArmageTron_ColorDepth_Desktop, true, false);
static rScreenSettings em4(ArmageTron_640_480, false,ArmageTron_ColorDepth_16);
static rScreenSettings em3(ArmageTron_640_480, true, ArmageTron_ColorDepth_16);
static rScreenSettings em2(ArmageTron_640_480, true, ArmageTron_ColorDepth_16, false);
static rScreenSettings em1(ArmageTron_640_480);

static rScreenSettings *emergency[MAXEMERGENCY+2]={ &lastSuccess, &lastSuccess, &em1, &em2, &em3 , &em4, &em5, &em6};

#ifdef DEBUG
rScreenSettings currentScreensetting(ArmageTron_640_480);
#else
rScreenSettings currentScreensetting(sr_DesktopScreensizeSupported() ? ArmageTron_Desktop : ArmageTron_800_600, true);
#endif

bool sr_DesktopScreensizeSupported()
{
#if defined(DEDICATED)
    return false;
#elif SDL_VERSION_ATLEAST(2,0,0)
    return true;
#else
    SDL_version const & sdlVersion = *SDL_Linked_Version();

    return
    sdlVersion.major > 1 || 
    ( sdlVersion.major == 1 &&
      ( sdlVersion.minor > 2 || 
        ( sdlVersion.minor == 2 &&
          ( sdlVersion.patch >= 10 ) ) ) );
#endif
}

static int failed_attempts = 0;

static tConfItem<rResolution> screenres("ARMAGETRON_SCREENMODE",currentScreensetting.res.res);
static tConfItem<rResolution> screenresLast("ARMAGETRON_LAST_SCREENMODE",lastSuccess.res.res);

static tConfItem<rResolution> winsize("ARMAGETRON_WINDOWSIZE",currentScreensetting.windowSize.res);
static tConfItem<rResolution> winsizeLast("ARMAGETRON_LAST_WINDOWSIZE",lastSuccess.windowSize.res);

// ARMAGETRON_VSYNC from the console or the settings page while the game runs: the new swap interval at once, no restart
// (sr_VSyncChanged). While the config loads there is no context yet, and only the value changes
static void sr_VSyncChanged();
class rVSyncConf : public tConfItem< rVSync >
{
public:
    rVSyncConf( char const * name, rVSync & value ): tConfItemBase( name ), tConfItem< rVSync >( value ) {}

    virtual void ReadVal( std::istream & s )
    {
        tConfItem< rVSync >::ReadVal( s );
        sr_VSyncChanged();
    }
};
static rVSyncConf vSync("ARMAGETRON_VSYNC",currentScreensetting.vSync);
static tConfItem<rVSync> vSyncLast("ARMAGETRON_VSYNC_LAST",lastSuccess.vSync);

// the display and refresh rate of fullscreen, with 0.4's names. Display 0 is the window's display (0.4: the first display,
// and 0.4 sets the index to the window's display when the window moves); refresh rate 0 is the display's own rate, as 0.4
static tConfItem<int> sr_displayIndexConf("ARMAGETRON_DISPLAY_INDEX",currentScreensetting.displayIndex);
static tConfItem<int> sr_displayIndexLast("ARMAGETRON_LAST_DISPLAY_INDEX",lastSuccess.displayIndex);
static tConfItem<int> sr_refreshRateConf("ARMAGETRON_REFRESH_RATE",currentScreensetting.refreshRate);
static tConfItem<int> sr_refreshRateLast("ARMAGETRON_LAST_REFRESH_RATE",lastSuccess.refreshRate);

static tConfItem<int> screenres_w("ARMAGETRON_SCREENMODE_W",currentScreensetting.res.width);
static tConfItem<int> screenresLast_w("ARMAGETRON_LAST_SCREENMODE_W", lastSuccess.res.width);

static tConfItem<int> winsize_w("ARMAGETRON_WINDOWSIZE_W",currentScreensetting.windowSize.width);
static tConfItem<int> winsizeLast_w("ARMAGETRON_LAST_WINDOWSIZE_W",lastSuccess.windowSize.width);

static tConfItem<int> screenres_h("ARMAGETRON_SCREENMODE_H",currentScreensetting.res.height);
static tConfItem<int> screenresLast_h("ARMAGETRON_LAST_SCREENMODE_H", lastSuccess.res.height);

// static tConfItem<rScreenSize> winsize_wh("ARMAGETRON_WINDOWSIZE_WH",currentScreensetting.windowSize);

static tConfItem<int> winsize_h("ARMAGETRON_WINDOWSIZE_H",currentScreensetting.windowSize.height);
static tConfItem<int> winsizeLast_h("ARMAGETRON_LAST_WINDOWSIZE_H",lastSuccess.windowSize.height);

static tConfItem<bool> fs_ci("FULLSCREEN",currentScreensetting.fullscreen);
static tConfItem<bool> fs_lci("LAST_FULLSCREEN",lastSuccess.fullscreen);

static tConfItem<rColorDepth> tc("COLORDEPTH",currentScreensetting.colorDepth);
static tConfItem<rColorDepth> ltc("LAST_COLORDEPTH",lastSuccess.colorDepth);
static tConfItem<rColorDepth> tzd("ZDEPTH",currentScreensetting.zDepth);
static tConfItem<rColorDepth> ltzd("LAST_ZDEPTH",lastSuccess.zDepth);

#ifdef DIRTY
#ifdef SDL_OPENGL
static tConfItem<bool> sdl("USE_SDL",currentScreensetting.useSDL);
static tConfItem<bool> lsdl("LAST_USE_SDL",lastSuccess.useSDL);
#endif
#endif

static tConfItem<bool> check_errors("CHECK_ERRORS",currentScreensetting.checkErrors);
static tConfItem<bool> check_errorsl("LAST_CHECK_ERRORS",lastSuccess.checkErrors);

static tConfItem<int> fa("FAILED_ATTEMPTS", failed_attempts);

// The player's chosen screen settings, kept apart from the crash recovery's fallback. A fallback runs in
// currentScreensetting, so the saved ARMAGETRON_SCREENMODE family holds it; while CHOSEN_SCREEN_PENDING is set, later
// starts try these again, at most sr_chosenRetriesMax times. Picking a mode in the menu ends it.
static rScreenSettings sr_chosen(ArmageTron_640_480);
static rScreenSettings sr_fallbackInUse(ArmageTron_640_480);
static bool sr_chosenPending = false;
static int sr_chosenRetries = 0;
static int const sr_chosenRetriesMax = 3;
static bool sr_onFallback = false; // this window is a fallback, not the player's choice

static tConfItem<bool> sr_chosenPendingConf("CHOSEN_SCREEN_PENDING", sr_chosenPending);
static tConfItem<int> sr_chosenRetriesConf("CHOSEN_SCREEN_RETRIES", sr_chosenRetries);
static tConfItem<rResolution> sr_chosenRes("ARMAGETRON_CHOSEN_SCREENMODE", sr_chosen.res.res);
static tConfItem<int> sr_chosenResW("ARMAGETRON_CHOSEN_SCREENMODE_W", sr_chosen.res.width);
static tConfItem<int> sr_chosenResH("ARMAGETRON_CHOSEN_SCREENMODE_H", sr_chosen.res.height);
static tConfItem<rResolution> sr_chosenWin("ARMAGETRON_CHOSEN_WINDOWSIZE", sr_chosen.windowSize.res);
static tConfItem<int> sr_chosenWinW("ARMAGETRON_CHOSEN_WINDOWSIZE_W", sr_chosen.windowSize.width);
static tConfItem<int> sr_chosenWinH("ARMAGETRON_CHOSEN_WINDOWSIZE_H", sr_chosen.windowSize.height);
static tConfItem<bool> sr_chosenFullscreen("CHOSEN_FULLSCREEN", sr_chosen.fullscreen);
static tConfItem<rColorDepth> sr_chosenColor("CHOSEN_COLORDEPTH", sr_chosen.colorDepth);
static tConfItem<rColorDepth> sr_chosenZ("CHOSEN_ZDEPTH", sr_chosen.zDepth);
static tConfItem<bool> sr_chosenCheckErrors("CHOSEN_CHECK_ERRORS", sr_chosen.checkErrors);
static tConfItem<rVSync> sr_chosenVSync("ARMAGETRON_CHOSEN_VSYNC", sr_chosen.vSync);
static tConfItem<int> sr_chosenDisplay("ARMAGETRON_CHOSEN_DISPLAY_INDEX", sr_chosen.displayIndex);
static tConfItem<int> sr_chosenRefresh("ARMAGETRON_CHOSEN_REFRESH_RATE", sr_chosen.refreshRate);

static void sr_VSyncChanged()
{
#if !defined(DEDICATED) && SDL_VERSION_ATLEAST(2,0,0)
    if ( !sr_glContext )
        return;
    // the last screen that worked and the player's choice say the same, so the next start keeps it
    lastSuccess.vSync = currentScreensetting.vSync;
    sr_chosen.vSync = currentScreensetting.vSync;
    sr_ApplySwapInterval();
#endif
}

bool sr_VSyncMoveToOff( rVSync & current, rVSync & last, rVSync & chosen, bool & done )
{
    if ( done )
        return false;
    done = true;
    bool changed = false;
    rVSync * const values[] = { &current, &last, &chosen };
    for ( rVSync * v : values )
        if ( *v == ArmageTron_VSync_Default )
        {
            *v = ArmageTron_VSync_Off;
            changed = true;
        }
    return changed;
}

#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
// the one move of a saved VSYNC 1 (the old default) to 2, done once: see sr_VSyncMoveToOff
static bool sr_vSyncMovedToOff = false;
static tConfItem< bool > sr_vSyncMovedToOffConf( "ARMAGETRON_VSYNC_MOVED_OFF", sr_vSyncMovedToOff );

void sr_VSyncMoveToOffOnce()
{
    if ( !sr_VSyncMoveToOff( currentScreensetting.vSync, lastSuccess.vSync, sr_chosen.vSync, sr_vSyncMovedToOff ) )
        return;
    tConsole::DiagnosticLine( "WINDOW", "VSYNC moved from the driver's choice to off" );
#if SDL_VERSION_ATLEAST(2,0,0)
    if ( sr_glContext )
        sr_ApplySwapInterval();
#endif
}
#endif

static bool sr_SameScreen( rScreenSettings const & a, rScreenSettings const & b )
{
    return a.res == b.res && a.windowSize == b.windowSize && a.fullscreen == b.fullscreen &&
           a.colorDepth == b.colorDepth && a.zDepth == b.zDepth && a.displayIndex == b.displayIndex &&
           a.refreshRate == b.refreshRate;
}

bool sr_WindowSizeIsStock( rScreenSize const & size )
{
    return size.res == ArmageTron_640_480;
}

// room the frame and the title bar take around the window's own area (Windows at 200 %: about 16 across, 60 down)
static int const sr_frameRoomW = 32, sr_frameRoomH = 80;

void sr_DefaultWindowSize( int areaW, int areaH, int & w, int & h )
{
    int const maxW = std::max( areaW - sr_frameRoomW, 64 ), maxH = std::max( areaH - sr_frameRoomH, 64 );
    w = areaW * 8 / 10;
    h = w * 9 / 16;
    if ( h > areaH * 8 / 10 )
    {
        h = areaH * 8 / 10;
        w = h * 16 / 9;
    }
    // not smaller than the old default where the area has room for it
    if ( w < 640 )
    {
        w = 640;
        h = 360;
    }
    w = std::min( w, maxW ) & ~1;
    h = std::min( h, maxH ) & ~1;
}

bool sr_FitWindowSize( int areaW, int areaH, int & w, int & h )
{
    int const maxW = std::max( areaW - sr_frameRoomW, 64 ), maxH = std::max( areaH - sr_frameRoomH, 64 );
    if ( w <= maxW && h <= maxH )
        return false;
    w = std::min( w, maxW );
    h = std::min( h, maxH );
    return true;
}

bool sr_FitWindowPlace( int areaX, int areaY, int areaW, int areaH, int w, int h, int & x, int & y )
{
    // the title bar above the window's own area, a thin frame on the other sides (sr_frameRoomW, sr_frameRoomH)
    int const left = sr_frameRoomW / 2, top = sr_frameRoomH - sr_frameRoomW / 2;
    int const minX = areaX + left, maxX = std::max( minX, areaX + areaW - left - w );
    int const minY = areaY + top, maxY = std::max( minY, areaY + areaH - sr_frameRoomW / 2 - h );
    int const fitX = std::min( std::max( x, minX ), maxX ), fitY = std::min( std::max( y, minY ), maxY );
    bool const moved = fitX != x || fitY != y;
    x = fitX;
    y = fitY;
    return moved;
}

int sr_FullscreenDisplayIndex( int chosen, int displayCount )
{
    return chosen > 0 && chosen < displayCount ? chosen : -1;
}

bool sr_RefreshRateNeedsMode( int chosen, float desktopRate )
{
    return chosen > 0 && fabsf( chosen - desktopRate ) > 1;
}

bool sr_FullscreenUsesMode( bool exclusive, int chosen, float desktopRate )
{
    return exclusive || sr_RefreshRateNeedsMode( chosen, desktopRate );
}

std::vector< int > sr_ModeRates( std::vector< rModeRate > const & modes, int w, int h )
{
    std::vector< int > rates;
    for ( int pass = 0; pass < 2 && rates.empty(); ++pass )
        for ( rModeRate const & mode : modes )
        {
            if ( pass == 0 && ( mode.w != w || mode.h != h ) )
                continue;
            int const rate = int( lroundf( mode.rate ) );
            if ( rate > 0 && std::find( rates.begin(), rates.end(), rate ) == rates.end() )
                rates.push_back( rate );
        }
    std::sort( rates.begin(), rates.end() );
    return rates;
}

// before a mode is set: what this start tries, and what the choice is
static void sr_PrepareChosenScreen()
{
    // a mode picked in the menu while on a fallback is the new choice
    if ( sr_chosenPending && sr_onFallback && !sr_SameScreen( currentScreensetting, sr_fallbackInUse ) )
        sr_chosenPending = false;
    sr_onFallback = false;

    // only a new start tries the choice again, not a mode change while the game runs
    static bool start = true;
    bool const newStart = start;
    start = false;

    if ( !sr_chosenPending )
    {
        sr_chosen = currentScreensetting;
        sr_chosenRetries = 0;
    }
    else if ( failed_attempts == 0 )
    {
        if ( newStart && sr_chosenRetries < sr_chosenRetriesMax )
        {
            ++sr_chosenRetries;
            currentScreensetting = sr_chosen;
        }
        else
            sr_onFallback = true; // no tries left: the fallback stays until the player picks a mode
    }
}

// a mode is on the screen
static void sr_ScreenModeWorked()
{
    if ( sr_onFallback && !sr_SameScreen( currentScreensetting, sr_chosen ) )
    {
        sr_fallbackInUse = currentScreensetting;
        return;
    }
    sr_onFallback = false;
    sr_chosenPending = false;
    sr_chosenRetries = 0;
    sr_chosen = currentScreensetting;
}

// *******************************************

static tCallback *rPerFrameTask_anchor;

bool sr_True(){return true;}

// this frame's tasks ran already (DoPerFrameTasksNow)
static bool sr_perFrameTasksDone = false;

rPerFrameTask::rPerFrameTask(VOIDFUNC *f):tCallback(rPerFrameTask_anchor, f){}
void rPerFrameTask::DoPerFrameTasks(){
    if ( sr_perFrameTasksDone )
    {
        sr_perFrameTasksDone = false;
        return;
    }
    // prevent console rendering, that can cause nasty recursions
    rNoAutoDisplayAtNewlineCallback noAutoDisplay( sr_True );
    Exec(rPerFrameTask_anchor);
}

void rPerFrameTask::DoPerFrameTasksNow(){
    if ( !sr_glOut || sr_perFrameTasksDone )
        return;
    DoPerFrameTasks();
    sr_perFrameTasksDone = true;
}


// *******************************************

static tCallbackString *RenderId_anchor;

rRenderIdCallback::rRenderIdCallback(STRINGRETFUNC *f)
        :tCallbackString(RenderId_anchor, f){}
tString rRenderIdCallback::RenderId(){return Exec(RenderId_anchor);}

// *******************************************

// *******************************************************************************************
// *
// *   rScreenSize
// *
// *******************************************************************************************
//!
//!        @param  w   screen width
//!        @param  h  screen height
//!
// *******************************************************************************************

rScreenSize::rScreenSize( int w, int h )
        :res( ArmageTron_Invalid ), width(w), height(h)
{
}

// *******************************************************************************************
// *
// *   rScreenSize
// *
// *******************************************************************************************
//!
//!        @param  r
//!
// *******************************************************************************************

rScreenSize::rScreenSize( rResolution r )
        :res( r ), width(0), height(0)
{
    UpdateSize();
}

// *******************************************************************************************
// *
// *   UpdateSize
// *
// *******************************************************************************************
//!
//!
// *******************************************************************************************

void rScreenSize::UpdateSize( void )
{
    if ( res != ArmageTron_Invalid )
    {
        width = ::width[res];
        height = ::height[res];
        // res = ArmageTron_Invalid;
    }
}

// *******************************************************************************************
// *
// *   operator ==
// *
// *******************************************************************************************
//!
//!        @param  other   size to compare with
//!        @return true iff equal
//!
// *******************************************************************************************

bool rScreenSize::operator ==( rScreenSize const & other ) const
{
    return Compare( other ) == 0;
}

// *******************************************************************************************
// *
// *   operator !=
// *
// *******************************************************************************************
//!
//!        @param  other   size to compare with
//!        @return  true iff not equal
//!
// *******************************************************************************************

bool rScreenSize::operator !=( rScreenSize const & other ) const
{
    return Compare( other ) != 0;
}

// *******************************************************************************************
// *
// *   Compare
// *
// *******************************************************************************************
//!
//!        @param  other   size to compare with
//!        @return         0 if eqal, -1 if this is smaller, +1 if other is smaller
//!
// *******************************************************************************************

int rScreenSize::Compare( rScreenSize const & other ) const
{
    // desktop size dominates all
    if ( width == 0 && other.width != 0 )
        return 1;
    if ( other.width == 0 && width != 0 )
        return -1;

    if ( width < other.width )
        return -1;
    else if ( width > other.width )
        return 1;

    if ( height < other.height )
        return -1;
    else if ( height > other.height )
        return 1;

    /* res is not really a criterion, ignore it
    if ( res < other.res )
        return -1;
    else if ( res > other.res )
        return 1;
    */

    return 0;
}


// *******************************************************************************************
// *
// *   rScreenSettings
// *
// *******************************************************************************************
//!
//!        @param  r   the resolution
//!        @param  fs  fullscreen flag
//!        @param  cd  color depth
//!        @param  sdl use clean sdl initialization
//!        @param  ce  check for errors
//!
// *******************************************************************************************

// VSYNC's stock value: off (2) in the desktop client, Standard and Classic, whatever the driver's own default is (a bug
// report: the driver's vsync held a 180 Hz player at 180 fps); elsewhere the driver's choice. The browser ignores VSYNC
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
static rVSync const sr_vSyncStock = ArmageTron_VSync_Off;
#else
static rVSync const sr_vSyncStock = ArmageTron_VSync_Default;
#endif

rScreenSettings::rScreenSettings( rResolution r, bool fs, rColorDepth cd, bool sdl, bool ce )
        :res(r), windowSize(r), fullscreen(fs), colorDepth(cd), zDepth( ArmageTron_ColorDepth_Desktop ), useSDL(sdl), checkErrors(true), vSync( sr_vSyncStock ), displayIndex( 0 ), refreshRate( 0 ), aspect (1)
{
    // special case for desktop resolution: window size of 640x480
    if ( r == ArmageTron_Desktop )
    {
        windowSize = rScreenSize( ArmageTron_640_480 );
    }
}

// same context, new sizes: the next frame draws at the new size (rSysdep.cpp resizes the GLES frame)
// the game itself changes the window (sr_ChangeWindowInPlace): the sizes and places on the way are not the player's.
// SDL_SyncWindow hands the window's events to the game while it waits.
static bool sr_windowChanging = false;

#if !defined(DEDICATED) && !defined(__EMSCRIPTEN__) && SDL_VERSION_ATLEAST(3,0,0)
// where the window was last, as the player moved it (WINDOW_POS_UNSET: in the middle of the screen)
#define WINDOW_POS_UNSET -32768
static int sr_windowPosX = WINDOW_POS_UNSET, sr_windowPosY = WINDOW_POS_UNSET;
static tConfItem< int > sr_windowPosXConf( "WINDOW_POS_X", sr_windowPosX );
static tConfItem< int > sr_windowPosYConf( "WINDOW_POS_Y", sr_windowPosY );
static double sr_windowSaveAt = -1; // the window's size or place changed: saved when it has stayed so for a moment

// a window of its own size and place: not fullscreen, maximized or minimized
static bool sr_WindowFloating()
{
    if ( !sr_window || currentScreensetting.fullscreen || sr_windowChanging )
        return false;
    return ( SDL_GetWindowFlags( sr_window ) & ( SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED ) ) == 0;
}

// the player's size for the window, from now on and for the next start
static void sr_KeepWindowSize()
{
    if ( !sr_WindowFloating() )
        return;
    int w = 0, h = 0;
    SDL_GetWindowSize( sr_window, &w, &h );
    if ( w < 64 || h < 64 )
        return;
    rScreenSize & size = currentScreensetting.windowSize;
    size.UpdateSize();
    if ( size.width == w && size.height == h )
        return;
    size = rScreenSize( w, h );
    lastSuccess.windowSize = size;
    if ( !sr_onFallback )
        sr_chosen.windowSize = size;
    sr_windowSaveAt = tSysTimeFloat() + 1;
}

void sr_WindowMoved()
{
    if ( !sr_WindowFloating() )
        return;
    int x = 0, y = 0;
    SDL_GetWindowPosition( sr_window, &x, &y );
    if ( x == sr_windowPosX && y == sr_windowPosY )
        return;
    sr_windowPosX = x;
    sr_windowPosY = y;
    sr_windowSaveAt = tSysTimeFloat() + 1;
}

void sr_WindowFrame()
{
    if ( sr_windowSaveAt > 0 && tSysTimeFloat() > sr_windowSaveAt )
    {
        sr_windowSaveAt = -1;
        st_SaveConfig();
    }
}

// the window size for a window that opens now: the stock 640x480 becomes a size for the display it opens on
// (sr_DefaultWindowSize), and no size is larger than that display's usable area. A size the player chose stays
static void sr_FitWindowToDisplay( rScreenSize & size )
{
    SDL_DisplayID display = 0;
    if ( sr_window && !currentScreensetting.fullscreen )
        display = SDL_GetDisplayForWindow( sr_window );
    else if ( sr_windowPosX != WINDOW_POS_UNSET && sr_windowPosY != WINDOW_POS_UNSET )
    {
        SDL_Point const at = { sr_windowPosX, sr_windowPosY };
        display = SDL_GetDisplayForPoint( &at );
    }
    else if ( sr_window )
        display = SDL_GetDisplayForWindow( sr_window );
    if ( !display )
        display = SDL_GetPrimaryDisplay();
    SDL_Rect area;
    if ( !display || !SDL_GetDisplayUsableBounds( display, &area ) || area.w <= 0 || area.h <= 0 )
        return;
    int w = 0, h = 0;
    if ( sr_WindowSizeIsStock( size ) )
        sr_DefaultWindowSize( area.w, area.h, w, h );
    else
    {
        size.UpdateSize();
        w = size.width;
        h = size.height;
        if ( w <= 0 || h <= 0 || !sr_FitWindowSize( area.w, area.h, w, h ) )
            return;
    }
    size = rScreenSize( w, h );
}

// where a new window of this size opens: where the player left it, if a display still shows enough of it
static void sr_WindowStartPos( int w, int h, int & x, int & y )
{
    x = y = SDL_WINDOWPOS_CENTERED;
    if ( sr_windowPosX == WINDOW_POS_UNSET || sr_windowPosY == WINDOW_POS_UNSET )
        return;
    int count = 0;
    SDL_DisplayID * displays = SDL_GetDisplays( &count );
    if ( !displays )
        return;
    for ( int i = 0; i < count; ++i )
    {
        SDL_Rect bounds;
        if ( !SDL_GetDisplayUsableBounds( displays[i], &bounds ) )
            continue;
        int const overlapW = std::min( sr_windowPosX + w, bounds.x + bounds.w ) - std::max( sr_windowPosX, bounds.x );
        int const overlapH = std::min( sr_windowPosY + h, bounds.y + bounds.h ) - std::max( sr_windowPosY, bounds.y );
        if ( overlapW >= 100 && overlapH >= 100 )
        {
            // all of it on that display, the title bar too (a new default size at an old place ran off its edge)
            x = sr_windowPosX;
            y = sr_windowPosY;
            sr_FitWindowPlace( bounds.x, bounds.y, bounds.w, bounds.h, w, h, x, y );
            break;
        }
    }
    SDL_free( displays );
}
#else
void sr_WindowMoved() {}
void sr_WindowFrame() {}
static void sr_KeepWindowSize() {}
static void sr_FitWindowToDisplay( rScreenSize & ) {}
#if SDL_VERSION_ATLEAST(2,0,0)
static void sr_WindowStartPos( int, int, int & x, int & y ) { x = y = SDL_WINDOWPOS_CENTERED; }
#endif
#endif

// For a bug report: "WINDOW: resized to WxH" (tConsole::DiagnosticLine) when the player's resize changed the
// size, at most every half second (a drag changes it each frame); the frame task writes the size a drag ended at
static int sr_resizeNotedW = -1, sr_resizeNotedH = -1;
static double sr_resizeNotedAt = -1;
static bool sr_resizePending = false;

static void sr_NoteWindowResize()
{
    if ( !sr_resizePending )
        return;
    if ( sr_screenWidth == sr_resizeNotedW && sr_screenHeight == sr_resizeNotedH )
    {
        sr_resizePending = false;
        return;
    }
    double const at = tRealSysTimeFloat();
    if ( sr_resizeNotedAt >= 0 && at - sr_resizeNotedAt < .5 && at >= sr_resizeNotedAt )
        return;
    sr_resizePending = false;
    sr_resizeNotedW = sr_screenWidth;
    sr_resizeNotedH = sr_screenHeight;
    sr_resizeNotedAt = at;
    tConsole::DiagnosticLine( "WINDOW", "resized to " + std::to_string( sr_screenWidth ) + "x" + std::to_string( sr_screenHeight ) );
}

static rPerFrameTask sr_noteWindowResize( &sr_NoteWindowResize );

#if defined( __APPLE__ ) && defined( AA_GLES2 )
// the window's layers at the drawable's scale (rMacLayer.mm): at once after a resize, else four times a second, for a
// change SDL made no event for (a fullscreen transition)
static bool sr_layerScalePending = false;
static double sr_layerScaleAt = -1;

static void sr_KeepLayerScale()
{
    if ( !sr_window || !sr_glContext )
        return;
    double const at = tRealSysTimeFloat();
    if ( !sr_layerScalePending && sr_layerScaleAt >= 0 && at - sr_layerScaleAt < .25 && at >= sr_layerScaleAt )
        return;
    sr_layerScalePending = false;
    sr_layerScaleAt = at;
    sr_MacLayerScale( sr_window );
}

static rPerFrameTask sr_keepLayerScale( &sr_KeepLayerScale );
#endif

void sr_WindowResized()
{
#if SDL_VERSION_ATLEAST(2,0,0)
    if ( !sr_window )
        return;

    int width = 0, height = 0;
    SDL_GL_GetDrawableSize( sr_window, &width, &height );
    if ( width > 0 && height > 0 )
    {
        // the size before the first resize: a resize to the same size writes nothing
        if ( sr_resizeNotedW < 0 )
        {
            sr_resizeNotedW = sr_screenWidth;
            sr_resizeNotedH = sr_screenHeight;
        }
        sr_resizePending = true;
#if defined( __APPLE__ ) && defined( AA_GLES2 )
        sr_layerScalePending = true;
#endif
        // the display lists keep the screen's coordinates of the old size, the classic console's lines among them
        // (sr_ChangeWindowInPlace clears them at once). Here at the next safe moment: a drag can change the size
        // while a list is made
        if ( width != sr_screenWidth || height != sr_screenHeight )
            st_ToDoOnce( &rDisplayList::ClearAll );
        sr_screenWidth = width;
        sr_screenHeight = height;
#if defined( AA_GLES2 ) && !defined( __EMSCRIPTEN__ )
        // the offscreen frame takes the new size at once, not after the next swap: a menu that draws one frame and
        // then waits for a key (the classic Esc menu after Alt+Enter) drew it into the frame of the old size, and the
        // window kept that picture, the menu in the corner of the old size
        if ( sr_glContext )
            sr_GLES2FrameSetup( sr_screenWidth, sr_screenHeight, sr_GLES2FrameSamples() );
#endif
        sr_NoteWindowResize();
    }
    sr_KeepWindowSize();
#endif
}

#if defined( AA_GLES2 ) && !defined( __EMSCRIPTEN__ ) && SDL_VERSION_ATLEAST(2,0,0)

// The native GLES renderer keeps its shaders, buffers and frame in the context and knows no second
// context (a new one crashed in the next draw), so a new screen mode changes the window in place. A
// change of colour or depth bits waits for the next start.
static bool sr_ChangeWindowInPlace()
{
    if ( !sr_window )
        return false;

    rScreenSize & res = currentScreensetting.fullscreen ? currentScreensetting.res : currentScreensetting.windowSize;
    if ( !currentScreensetting.fullscreen )
        sr_FitWindowToDisplay( res );
    res.UpdateSize();
    sr_windowChanging = true;

    if ( currentScreensetting.fullscreen )
    {
#if SDL_VERSION_ATLEAST(3,0,0)
        sr_SDL3SetFullscreen( sr_window, res.width, res.height );
#else
        SDL_SetWindowFullscreen( sr_window, res.width + res.height == 0 ? SDL_WINDOW_FULLSCREEN_DESKTOP : SDL_WINDOW_FULLSCREEN );
#endif
    }
    else
    {
#if SDL_VERSION_ATLEAST(3,0,0)
        SDL_SetWindowFullscreen( sr_window, false );
        // out of fullscreen first: SDL gives the window back its size from before, and a size set earlier is lost
        SDL_SyncWindow( sr_window );
        SDL_SetWindowResizable( sr_window, true );
#else
        SDL_SetWindowFullscreen( sr_window, 0 );
        SDL_SetWindowResizable( sr_window, SDL_TRUE );
#endif
        if ( res.width + res.height > 0 )
        {
            SDL_SetWindowSize( sr_window, res.width, res.height );
            // and back where the player had it (a window that started in fullscreen knows no place of its own)
            int x = 0, y = 0;
            sr_WindowStartPos( res.width, res.height, x, y );
            SDL_SetWindowPosition( sr_window, x, y );
        }
    }
    sr_ApplyBorderless();
#if SDL_VERSION_ATLEAST(3,0,0)
    SDL_SyncWindow( sr_window );
#endif
    sr_windowChanging = false;

    sr_WindowResized();
    // the next frame without the lists of the old size: the first frames after Alt+Enter from 640x480 into 2560x1440
    // drew the classic console at the window's size (twice as wide). In fullscreen a window capture (OBS window
    // capture, Discord, Windows Graphics Capture, PrintWindow) keeps showing the last frame the compositor drew, one
    // of those first ones: the large text of the Sanity report was that picture
    rDisplayList::ClearAll();
    sr_ApplySwapInterval();
    // the player's own change, on a fallback too
    sr_onFallback = false;
    sr_ScreenModeWorked();
    lastSuccess = currentScreensetting;
    st_SaveConfig();
    return true;
}
#endif

#if !defined(DEDICATED) && SDL_VERSION_ATLEAST(3,0,0)
// the kind of fullscreen the moment wants: exclusive only with no page to show. The screen settings
// do not change; a window in fullscreen moves over at once.
void sr_ScreenFullscreenKind( bool exclusive )
{
    if ( sr_SDL3ExclusiveAllowed == exclusive )
        return;
    sr_SDL3ExclusiveAllowed = exclusive;
    // only a fullscreen with a display mode changes: NATIVE_FULLSCREEN_EXCLUSIVE or the refresh rate's mode
    if ( !sr_window || !currentScreensetting.fullscreen || !sr_SDL3FullscreenTakesMode( sr_window ) )
        return;
    // as for any other change of the screen mode: what hangs on the size follows (the frame, the viewports, textures)
    rCallbackBeforeScreenModeChange::Exec();
    sr_SDL3SetFullscreen( sr_window, currentScreensetting.res.width, currentScreensetting.res.height );
    SDL_SyncWindow( sr_window );
    SDL_RaiseWindow( sr_window );
    sr_WindowResized();
    sr_ApplySwapInterval();
    rCallbackAfterScreenModeChange::Exec();
}
#endif

void sr_ReinitDisplay(){
#if defined( AA_GLES2 ) && !defined( __EMSCRIPTEN__ ) && SDL_VERSION_ATLEAST(2,0,0)
    if ( sr_ChangeWindowInPlace() )
        return;
#endif
    sr_ExitDisplay();
    if (!sr_InitDisplay()){
        tERR_ERROR("Oops. Failed to reinit video hardware. "
                   "Resetting to defaults..\n");
        exit(-1);
    }

}


// *******************************************



// GL information

tString gl_vendor;
tString gl_renderer;
tString gl_version;
tString gl_extensions;

bool software_renderer=false;
bool last_software_renderer=false;

static tConfItem<bool> lsr("SOFTWARE_RENDERER",last_software_renderer);

tString lastError("Unknown");

#ifndef DEDICATED
static int countBits(unsigned int count)
{
    int ret = 0;
    while (count)
    {
        ret    += count & 1;
        count >>= 1;
    }

    return ret;
}

#if SDL_VERSION_ATLEAST(2,0,0)
// the swap interval for the current context: VSYNC, or 0 in the COMPETITIVE look tier
void sr_ApplySwapInterval()
{
#if defined( AA_GLES2 ) && !defined( __EMSCRIPTEN__ )
    if ( sr_GLES2FrameDirect )
    {
        SDL_GL_SetSwapInterval( 0 );
        return;
    }
#endif
    switch (currentScreensetting.vSync)
    {
    case ArmageTron_VSync_On:
        SDL_GL_SetSwapInterval( 1 );
        break;
    case ArmageTron_VSync_Off:
    case ArmageTron_VSync_MotionBlur:
        SDL_GL_SetSwapInterval( 0 );
        break;
    case ArmageTron_VSync_Default:
        break;
    }
}
#endif

#if !defined(__EMSCRIPTEN__) && defined(AA_SDL3)
float sr_WindowRefreshRate()
{
    if ( !sr_window )
        return 0;
    SDL_DisplayID const display = SDL_GetDisplayForWindow( sr_window );
    SDL_DisplayMode const * mode = display ? SDL_GetCurrentDisplayMode( display ) : NULL;
    return mode ? mode->refresh_rate : 0;
}

bool sr_SwapIntervalNow( int & interval )
{
    interval = 0;
    return sr_glContext && SDL_GL_GetSwapInterval( &interval );
}
#endif
#endif

// flag indicating whether directX is supposed to be used for input (defaults to false, crashes on my Win7)
bool sr_useDirectX = false;
static bool use_directx_back = false;
static void sr_SetGLAttributes( int rDepth, int gDepth, int bDepth, int zDepth )
{
    // SDL 1.1 required
#ifdef SDL_OPENGL
    SDL_GL_SetAttribute( SDL_GL_RED_SIZE, rDepth );
    SDL_GL_SetAttribute( SDL_GL_GREEN_SIZE, gDepth );
    SDL_GL_SetAttribute( SDL_GL_BLUE_SIZE, bDepth );
    SDL_GL_SetAttribute( SDL_GL_DEPTH_SIZE, zDepth );
    SDL_GL_SetAttribute( SDL_GL_DOUBLEBUFFER, 1 );
#if defined( AA_GLES2 ) && SDL_VERSION_ATLEAST(2,0,0)
    // the browser client's renderer (rGLES2.cpp) natively: OpenGL ES 3.0, as WebGL 2
    SDL_GL_SetAttribute( SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES );
    SDL_GL_SetAttribute( SDL_GL_CONTEXT_MAJOR_VERSION, 3 );
    SDL_GL_SetAttribute( SDL_GL_CONTEXT_MINOR_VERSION, 0 );
#ifndef __EMSCRIPTEN__
    // a test of rGLES2Frame.cpp's sr_GLES2FrameWindowLinear: an sRGB window framebuffer, as some drivers pick
    if ( char const * srgb = getenv( "RC_GL_SRGB" ) )
        if ( srgb[0] == '1' || srgb[0] == '2' )
            SDL_GL_SetAttribute( SDL_GL_FRAMEBUFFER_SRGB_CAPABLE, 1 );
#endif
#endif

#if SDL_VERSION_ATLEAST(1, 2, 10) && !SDL_VERSION_ATLEAST(2,0,0)
    // requires SDL 1.2.10; SDL2 sets the swap interval on the context instead
    switch (currentScreensetting.vSync)
    {
    case ArmageTron_VSync_On:
        SDL_GL_SetAttribute( SDL_GL_SWAP_CONTROL, 1 );
        break;
    case ArmageTron_VSync_Off:
    case ArmageTron_VSync_MotionBlur:
        SDL_GL_SetAttribute( SDL_GL_SWAP_CONTROL, 0 );
        break;
    case ArmageTron_VSync_Default:
        break;
    }
#endif
#endif
}

static bool lowlevel_sr_InitDisplay(){
#ifndef DEDICATED
    rScreenSize & res = currentScreensetting.fullscreen ? currentScreensetting.res : currentScreensetting.windowSize;

    // update pixel aspect ratio
    if ( res.res != ArmageTron_Invalid && size_t(res.res) < sizeof(aspect)/sizeof(aspect[0]) )
        currentScreensetting.aspect = aspect[res.res];

#ifndef DIRTY
    currentScreensetting.useSDL = true;
#endif
    if ( !currentScreensetting.fullscreen )
        sr_FitWindowToDisplay( res );
    res.UpdateSize();
    sr_screenWidth = res.width;
    sr_screenHeight= res.height;

    // desktop color depth
    static int desktopCD_R = 5;
    static int desktopCD_G = 5;
    static int desktopCD_B = 5;
    static int desktopCD   = 16;
    // desktop resolution
    static int sr_desktopWidth = 0, sr_desktopHeight = 0;

    // determine those values
    if ( sr_desktopWidth == 0 && !sr_screen )
    {
        // select sane defaults in case the following operation fails
        sr_desktopWidth = 800;
        sr_desktopHeight = 600;

#if SDL_VERSION_ATLEAST(2,0,0)
        SDL_DisplayMode desktopMode;
        if ( SDL_GetDesktopDisplayMode( 0, &desktopMode ) == 0 )
        {
            int const bpp = SDL_BITSPERPIXEL( desktopMode.format );
            if ( bpp >= 15 )
            {
                Uint32 rMask, gMask, bMask, aMask;
                int bppOut;
                if ( SDL_PixelFormatEnumToMasks( desktopMode.format, &bppOut, &rMask, &gMask, &bMask, &aMask ) )
                {
                    desktopCD    = bpp;
                    desktopCD_R  = countBits(rMask);
                    desktopCD_G  = countBits(gMask);
                    desktopCD_B  = countBits(bMask);
                }
            }
            sr_desktopWidth  = desktopMode.w;
            sr_desktopHeight = desktopMode.h;
        }
#else
        const SDL_VideoInfo* videoInfo     = SDL_GetVideoInfo( );
        if( videoInfo )
        {
            const SDL_PixelFormat* pixelFormat = videoInfo->vfmt;

            // don't accept anything less than 15 bpp, OpenGL doesn't like indexed colors.
            if( pixelFormat && 15 <= pixelFormat->BitsPerPixel && NULL == pixelFormat->palette )
            {
                desktopCD    = pixelFormat->BitsPerPixel;
                desktopCD_R  = countBits(pixelFormat->Rmask);
                desktopCD_G  = countBits(pixelFormat->Gmask);
                desktopCD_B  = countBits(pixelFormat->Bmask);
            }

            // the struct components we read here only exist since 
            // SDL 1.2.10. The version check here is to safeguard against
            // code compiled against SDL 1.2.10, but linked with an earlier
            // version, accessing data out of bounds.
#if SDL_VERSION_ATLEAST(1, 2, 10)
            if( sr_DesktopScreensizeSupported() )
            {
                sr_desktopWidth  = videoInfo->current_w;
                sr_desktopHeight = videoInfo->current_h;
            }
#endif
        }
#endif // SDL2
    }

    if (!sr_screen)
    {
        tString windowTitle;
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
        // the desktop client is Retrocycles (its download, its folder, the taskbar); the game is credited in the page
        windowTitle << "Retrocycles";
#else
        {
            tOutput o("$game_name");
            windowTitle << o;
        }
#endif
#if !SDL_VERSION_ATLEAST(2,0,0)
        SDL_WM_SetCaption(windowTitle, windowTitle);
        SDL_EnableUNICODE(1);
#endif

        int singleCD_R	= 5;
        int singleCD_G	= 5;
        int singleCD_B	= 5;
        int fullCD		= 16;
        int zDepth		= 16;

        switch (currentScreensetting.colorDepth)
        {
        case ArmageTron_ColorDepth_16:
            // parameters already set for this depth
            break;
        case ArmageTron_ColorDepth_Desktop:
            {
                fullCD     = desktopCD;
                singleCD_R = desktopCD_R;
                singleCD_G = desktopCD_G;
                singleCD_B = desktopCD_B;
            }
            break;
        case ArmageTron_ColorDepth_32:
            singleCD_R	= 8;
            singleCD_G	= 8;
            singleCD_B	= 8;
            fullCD		= 24;
            zDepth		= 32;
            break;
        }

        switch ( currentScreensetting.zDepth )
        {
        case ArmageTron_ColorDepth_16: zDepth = 16; break;
        case ArmageTron_ColorDepth_32: zDepth = 32; break;
        default: break;
        }

#ifdef SDL_OPENGL
        if (currentScreensetting.useSDL)
        {
            sr_SetGLAttributes( singleCD_R, singleCD_G, singleCD_B, zDepth );
        }
#else
        currentScreensetting.useSDL = false;
#endif



#if SDL_VERSION_ATLEAST(2,0,0)
        // the per channel depths went into sr_SetGLAttributes; SDL2 picks the mode itself
        (void) fullCD;

        Uint32 flags = SDL_WINDOW_OPENGL;
#ifdef AA_GL_ONE_CPU
        sr_OneCpuScope oneCpu( sr_glOneCpu );
#endif
#ifndef FORCE_WINDOW
        if (currentScreensetting.fullscreen)
            flags |= SDL_WINDOW_FULLSCREEN;
        else
#endif
            flags |= SDL_WINDOW_RESIZABLE;
#if !defined(__EMSCRIPTEN__) && SDL_VERSION_ATLEAST(3,0,0)
        if ( !( flags & SDL_WINDOW_FULLSCREEN ) && sr_windowBorderless )
            flags |= SDL_WINDOW_BORDERLESS;
#endif
        flags |= Uint32( sr_windowExtraFlags );
        // desktop resolution selected
        if ( sr_screenWidth + sr_screenHeight == 0 )
        {
            sr_screenWidth = sr_desktopWidth;
            sr_screenHeight = sr_desktopHeight;
            if ( flags & SDL_WINDOW_FULLSCREEN )
                flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
        }

        int startX = 0, startY = 0;
        sr_WindowStartPos( sr_screenWidth, sr_screenHeight, startX, startY );
#if !defined(__EMSCRIPTEN__) && SDL_VERSION_ATLEAST(3,0,0)
        if ( flags & SDL_WINDOW_FULLSCREEN )
        {
            // the display to fill: the chosen one (ARMAGETRON_DISPLAY_INDEX), else the one the window was on last
            rScreenSize window = currentScreensetting.windowSize;
            window.UpdateSize();
            SDL_Rect const place = { sr_windowPosX, sr_windowPosY, std::max( window.width, 64 ), std::max( window.height, 64 ) };
            bool const placed = sr_windowPosX != WINDOW_POS_UNSET && sr_windowPosY != WINDOW_POS_UNSET;
            SDL_DisplayID const display = sr_SDL3FullscreenDisplay( NULL, placed ? &place : NULL );
            startX = startY = SDL_WINDOWPOS_CENTERED_DISPLAY( display );
        }
#endif
        sr_window = SDL_CreateWindow( windowTitle, startX, startY,
                                      sr_screenWidth, sr_screenHeight, flags );
        if ( !sr_window && ( flags & SDL_WINDOW_FULLSCREEN ) )
        {
            // try the other way round
            flags &= ~Uint32(SDL_WINDOW_FULLSCREEN_DESKTOP);
            sr_window = SDL_CreateWindow( windowTitle, startX, startY,
                                          sr_screenWidth, sr_screenHeight, flags );
            if ( sr_window )
                currentScreensetting.fullscreen=!currentScreensetting.fullscreen;
        }
        if ( !sr_window )
        {
            lastError.Clear();
            lastError << "Couldn't create window: ";
            lastError << SDL_GetError();
            std::cerr << lastError << '\n';
            return false;
        }

#ifndef __EMSCRIPTEN__
        // the window's icon (taskbar, title bar, Alt+Tab). SDL 2 and 3 set it on a window, so only now that one exists:
        // gArmagetron.cpp's sg_SetIcon runs before it and finds none
        {
            rSurface icon( "textures/icon.png" );
            if ( icon.GetSurface() )
                SDL_SetWindowIcon( sr_window, icon.GetSurface() );
        }
#endif

        sr_glContext = SDL_GL_CreateContext( sr_window );
        if ( !sr_glContext )
        {
            lastError.Clear();
            lastError << "Couldn't create GL context: ";
            lastError << SDL_GetError();
            std::cerr << lastError << '\n';
            SDL_DestroyWindow( sr_window );
            sr_window = NULL;
            return false;
        }

#ifdef AA_GL_ONE_CPU
        oneCpu.Release();
#endif
        sr_ApplyBorderless();
        sr_ApplySwapInterval();
#if defined( __APPLE__ ) && defined( AA_GLES2 )
        // ANGLE's OpenGL layer colour matched from sRGB, as its Metal one (rMacLayer.mm)
        sr_MacLayerSRGB( sr_window );
        sr_MacLayerScale( sr_window );
#endif

        SDL_GL_GetDrawableSize( sr_window, &sr_screenWidth, &sr_screenHeight );

#ifdef AA_GLES2
        // rGLES2.cpp's real entry points, then the offscreen frame it draws into (rGLES2Frame.cpp)
        if ( !sr_GLES2LoadNative( SDL_GL_GetProcAddress ) )
        {
            lastError.Clear();
            lastError << "The OpenGL ES 3 driver lacks an entry point the renderer needs.";
            std::cerr << lastError << '\n';
            SDL_GL_DeleteContext( sr_glContext );
            sr_glContext = NULL;
            SDL_DestroyWindow( sr_window );
            sr_window = NULL;
            return false;
        }
        sr_GLES2FrameWindowLinear();
        sr_GLES2FrameSetup( sr_screenWidth, sr_screenHeight, 0 );
#endif

        // sr_screen only serves as the "display is up" flag from here on
        static SDL_Surface * dummy = SDL_CreateRGBSurface( 0, 1, 1, 32, 0, 0, 0, 0 );
        sr_screen = dummy;
#else // SDL 1.2
        /*
          #ifdef POWERPAK_DEB
          PD_SetGFXMode(sr_screenWidth, sr_screenHeight, 32, PD_DEFAULT);
          sr_screen=DoubleBuffer;
          #else
        */

        int attrib;

#ifdef SDL_OPENGL
        if (currentScreensetting.useSDL)
        {
            // SDL 1.1
#ifndef FORCE_WINDOW
            if (currentScreensetting.fullscreen)
                attrib=SDL_OPENGL | SDL_FULLSCREEN;
            else
#endif
                attrib=SDL_OPENGL;
        }
        else
#endif
        {
#ifndef FORCE_WINDOW
            if (currentScreensetting.fullscreen)
                attrib=SDL_DOUBLEBUF | SDL_SWSURFACE | SDL_FULLSCREEN;
            else
#endif
                attrib=SDL_DOUBLEBUF | SDL_SWSURFACE;
        }

#ifdef FORCE_WINDOW
#ifdef WIN32
        //		sr_screenWidth  = 400;
        //		sr_screenHeight = 300;
#else
        //		sr_screenWidth  = 640;
        //		sr_screenHeight = 480;
#endif
#endif
        int CD = fullCD;

        // only check for errors if requested and if we're not about to set the
        // desktop resolution, where SDL_VideoModeOK apparently doesn't work.
        if (currentScreensetting.checkErrors && sr_screenWidth + sr_screenHeight > 0)
        {
            // check if the video mode should be OK:
            CD = SDL_VideoModeOK
                 (sr_screenWidth, sr_screenHeight,   fullCD,
                  attrib);

            // if not quite right
            if (CD < 15){
                // check if the other fs/windowed mode is better
                int CD_fsinv = SDL_VideoModeOK
                               (sr_screenWidth, sr_screenHeight,   fullCD,
                                attrib^SDL_FULLSCREEN);

                if (CD_fsinv >= 15){
                    // yes! change the mode
                    currentScreensetting.fullscreen=!currentScreensetting.fullscreen;
                    attrib ^= SDL_FULLSCREEN;
                    CD = CD_fsinv;
                }
            }

            if (CD < fullCD && currentScreensetting.colorDepth != ArmageTron_ColorDepth_16)
            {
                currentScreensetting.colorDepth = ArmageTron_ColorDepth_16;

#ifdef SDL_OPENGL
                if (currentScreensetting.useSDL)
                {
                    sr_SetGLAttributes( 5, 5, 5, 16 );
                }
#endif
            }
        }

        // if desktop resolution was selected, pick it
        if ( sr_screenWidth + sr_screenHeight == 0 )
        {
            sr_screenWidth = sr_desktopWidth;
            sr_screenHeight = sr_desktopHeight;
        }
        else
        {
            // have the screen reinited
            sr_screen = NULL;
        }

        // only reinit the screen if the desktop res detection hasn't left us
        // with a perfectly good one.
        if ( !sr_screen && (sr_screen=SDL_SetVideoMode
                        (sr_screenWidth, sr_screenHeight,   CD,
                         attrib))
                == NULL)
        {
            if((sr_screen=SDL_SetVideoMode
                          (sr_screenWidth, sr_screenHeight,    CD,
                           attrib^SDL_FULLSCREEN))==NULL )
            {
                lastError.Clear();
                lastError << "Couldn't set video mode: ";
                lastError << SDL_GetError();
                std::cerr << lastError << '\n';
                return false;
            }
            else
            {
                currentScreensetting.fullscreen=!currentScreensetting.fullscreen;
                /*
                				// try again!
                				sr_ExitDisplay();

                				if ( (sr_screen=SDL_SetVideoMode
                					  (sr_screenWidth, sr_screenHeight,   CD,
                					   attrib))
                					 == NULL)
                				{
                					if((sr_screen=SDL_SetVideoMode
                						(sr_screenWidth, sr_screenHeight,    CD,
                						 attrib^SDL_FULLSCREEN))==NULL )
                					{
                						lastError.Clear();
                						lastError << "Couldn't set video mode: ";
                						lastError << SDL_GetError();
                						std::cerr << lastError << '\n';
                						return false;
                					}
                					else
                						currentScreensetting.fullscreen=!currentScreensetting.fullscreen;
                				}
                */
            }
        }
#endif // SDL 1.2
    }

    // sanity check texture modes
    for(int i=rTextureGroups::TEX_GROUPS-1; i>=0; --i)
    {
        int & texmode = rTextureGroups::TextureMode[i];

        // don't do anything for deliberately disabled textures
        if( i == rTextureGroups::TEX_FONT || texmode >= 0 )
        {
            // to default if the modes have been reset for some reason
            if( texmode == 0 )
            {
                texmode = default_texturemode;
            }
            if( texmode < GL_NEAREST )
            {
                texmode = GL_NEAREST;
            }
            if( texmode > GL_LINEAR_MIPMAP_LINEAR )
            {
                texmode = GL_LINEAR_MIPMAP_LINEAR;
            }
        }
    }

#ifdef DIRTY
    if (!currentScreensetting.useSDL)
        if(!rSysDep::InitGL()) return false;
#endif

#ifndef DEDICATED
    gl_vendor.SetLen(0);
    gl_renderer.SetLen(0);
    gl_version.SetLen(0);
    gl_extensions.SetLen(0);
    renderer_identification.SetLen(0);

    gl_vendor     << reinterpret_cast<const char *>(glGetString(GL_VENDOR));
    gl_renderer   << reinterpret_cast<const char *>(glGetString(GL_RENDERER));
    gl_version    << reinterpret_cast<const char *>(glGetString(GL_VERSION));
    gl_extensions << reinterpret_cast<const char *>(glGetString(GL_EXTENSIONS));

    // display list blacklist
    sr_blacklistDisplayLists=false;

    if(strstr(gl_version,"Mesa 7.0") || strstr(gl_version,"Mesa 7.1"))
    {
        // mesa DRI and software has problems in the 7.0/7.1 series
        sr_blacklistDisplayLists=true;
    }

    if(strstr(gl_vendor,"SiS"))
    {
        // almost nobody has those cards/chips, and we have
        // at least one bluescreen problem reported.
        sr_blacklistDisplayLists=true;
    }

   
#ifndef WIN32
    if(!strstr(gl_renderer,"Voodoo3"))
#endif
    {
        if(currentScreensetting.fullscreen)
            SDL_ShowCursor(0);
        else
            SDL_ShowCursor(1);
    }

#ifdef WIN32
    renderer_identification << "WIN32 ";
#else
#ifdef MACOSX
    renderer_identification << "MACOSX ";
#else
    renderer_identification << "LINUX ";
#endif
#endif
    renderer_identification << rRenderIdCallback::RenderId() << ' ';
#if SDL_VERSION_ATLEAST(3,0,0)
    renderer_identification << "SDL 3\n";
#elif SDL_VERSION_ATLEAST(2,0,0)
    renderer_identification << "SDL 2\n";
#elif defined(SDL_OPENGL)
    renderer_identification << "SDL 1.2\n";
    renderer_identification << "USE_SDL=" << currentScreensetting.useSDL
    << '\n';
#else
    renderer_identification << "SDL 1.0\n";
#endif
    renderer_identification << "CD=" << currentScreensetting.colorDepth  << '\n';
    renderer_identification << "FS=" << currentScreensetting.fullscreen  << '\n';
    renderer_identification << "GL_VENDOR=" << gl_vendor   << '\n';
    renderer_identification << "GL_RENDERER=" << gl_renderer << '\n';
    renderer_identification << "GL_VERSION=" << gl_version  << '\n';
#endif

    if (// test for Windows software GL (be a little flexible...)
        (
            strstr(gl_vendor,"icrosoft") || strstr(gl_vendor,"SGI")
        )
        && strstr(gl_renderer,"eneric")
    )
        software_renderer=true;

    if ( // test for Mesa software GL
        strstr(gl_vendor,"rian") && strstr(gl_renderer,"X11") &&
        strstr(gl_renderer,"esa")
    )
        software_renderer=true;

    if ( // test for Mesa software GL, new versions
        strstr(gl_vendor,"Mesa") &&
        strstr(gl_renderer,"Software Rasterizer")
        )
        software_renderer=true;

    if ( // test for GLX software GL
        strstr(gl_renderer,"GLX") &&
        strstr(gl_renderer,"ndirect") &&
        strstr(gl_renderer,"esa")
    )
        software_renderer=true;

    // disable storage of non-alpha textures on Savage MX
    if ( strstr( gl_renderer, "SavageMX" ) )
    {
        rISurfaceTexture::storageHack_ = true;
    }

    // fonts look best in bilinear filtering, no mipmaps
    if ( rTextureGroups::TextureMode[rTextureGroups::TEX_FONT] > GL_LINEAR )
        rTextureGroups::TextureMode[rTextureGroups::TEX_FONT] = GL_LINEAR;

    // disable trilinear filtering for ATI cards
    if ( strstr( gl_vendor, "ATI" ) )
    {
        default_texturemode = GL_LINEAR_MIPMAP_NEAREST;
    }

    // wait for activation if we were ALT-Tabbed away:
    while ( (SDL_GetAppState() & SDL_APPACTIVE) == 0)
    {
        SDL_Delay(100);
        SDL_PumpEvents();
    }

    if (software_renderer && !last_software_renderer)
        sr_LoadDefaultConfig();

    last_software_renderer=software_renderer;


    // wait for activation if we were ALT-Tabbed away:
    while ( (SDL_GetAppState() & SDL_APPACTIVE) == 0)
    {
        SDL_Delay(100);
        SDL_PumpEvents();
    }

    sr_ResetRenderState(true);

    rCallbackAfterScreenModeChange::Exec();

    sr_ScreenModeWorked();
    lastSuccess=currentScreensetting;
    failed_attempts = 0;
    sr_useDirectX = use_directx_back;
    st_SaveConfig();
#endif
    return true;
}

bool cycleprograminited = false;

// The mode one attempt asked for, for the list of failed attempts
static std::string sr_AttemptName( rScreenSettings const & s )
{
    std::ostringstream o;
    rScreenSize size = s.fullscreen ? s.res : s.windowSize;
    size.UpdateSize();
    o << ( s.fullscreen ? "fullscreen " : "window " );
    if ( size.width > 0 && size.height > 0 )
        o << size.width << "x" << size.height;
    else
        o << "desktop size";
    if ( s.fullscreen && s.displayIndex > 0 )
        o << " on display " << s.displayIndex;
    o << ( s.colorDepth == ArmageTron_ColorDepth_16 ? ", 16-bit color" : s.colorDepth == ArmageTron_ColorDepth_32 ? ", 32-bit color" : ", desktop color" );
    return o.str();
}

// One failed attempt: its mode and its reason, once. Each attempt overwrites lastError, and on Windows nothing keeps the
// game's stderr, so before this list the box showed only the last fallback's reason (a 320x240 16-bit window
// said "Could not initialize OpenGL / GLES library", which told nothing about the player's own mode).
static void sr_NoteAttempt( std::vector< std::string > & notes )
{
    std::ostringstream o;
    o << sr_AttemptName( currentScreensetting ) << ": " << lastError;
    std::string const note = o.str();
    if ( std::find( notes.begin(), notes.end(), note ) == notes.end() )
        notes.push_back( note );
}

bool sr_InitDisplay(){
    use_directx_back = sr_useDirectX;

    cycleprograminited = false;
    sr_PrepareChosenScreen();
    std::vector< std::string > attempts;
    while (failed_attempts <= MAXEMERGENCY+1)
    {
        if (failed_attempts)
        {
#ifdef DEBUG
            std::cout << "failed attempts:" << failed_attempts << "\n";
            std::cout.flush();
#endif
            currentScreensetting = *emergency[failed_attempts];

            // recovery only: sr_chosen keeps the player's choice for a later start
            sr_chosenPending = true;
            sr_onFallback = true;

            sr_useDirectX = false;
        }

        // prepare for crash, note failure and save config
        failed_attempts++;
        st_SaveConfig();


#if defined( MACOSX ) && !defined( AA_GLES2 )
        // init the screen once in windowed mode. Not with the GLES renderer: it knows one context only
        // (sr_ChangeWindowInPlace), and the second one drew from buffers it never bound (a crash in ANGLE)
        static bool first = true;
        if ( first && currentScreensetting.fullscreen )
        {
            first = false;
            currentScreensetting.fullscreen = false;

            sr_LockSDL();
            if (lowlevel_sr_InitDisplay())
            {
                sr_ExitDisplay();
            }
            sr_UnlockSDL();

            currentScreensetting.fullscreen = true;
        }
#endif

        sr_LockSDL();
        lastError.Clear();
        lastError << "no reason given";
        if (lowlevel_sr_InitDisplay())
        {
            sr_UnlockSDL();
            return true;
        }
        sr_NoteAttempt( attempts );

        st_SaveConfig();

        lastError.Clear();
        lastError << "no reason given";
        if (lowlevel_sr_InitDisplay())
        {
            sr_UnlockSDL();
            return true;
        }
        sr_NoteAttempt( attempts );
        sr_UnlockSDL();


    }

    failed_attempts = 1;
    st_SaveConfig();

    // every attempt, the first one (the player's own mode, or the last mode that worked) first
    std::ostringstream reasons;
    for ( size_t i = 0; i < attempts.size(); ++i )
        reasons << ( i + 1 ) << ". " << attempts[i] << "\n";
    {
        std::ofstream file;
        if ( tDirectories::Var().Open( file, "display_errors.txt" ) )
            file << reasons.str();
    }

    tERR_ERROR("\nSorry, played all my cards trying to "
               "initialize your video system.\n"
               << tOutput("$program_name") << " won't run on your computer. What was tried, and why it failed:\n\n"
               << reasons.str()
               << "\nI'll try again from the beginning, but the "
               << "chances of success are minimal.\n"
              );

    return false;
}


void sr_ExitDisplay(){
#ifndef DEDICATED
    rCallbackBeforeScreenModeChange::Exec();

#ifdef DIRTY
    rSysDep::ExitGL();
#endif

    if (sr_screen){
        sr_LockSDL();
#if SDL_VERSION_ATLEAST(2,0,0)
        if ( sr_glContext )
        {
            SDL_GL_DeleteContext( sr_glContext );
            sr_glContext = NULL;
        }
        if ( sr_window )
        {
            SDL_DestroyWindow( sr_window );
            sr_window = NULL;
        }
#endif
        // z-man: according to man SDL_SetVideoSurface, screen should not bee freed.
        // SDL_FreeSurface(sr_screen);
        sr_screen=NULL;
        sr_UnlockSDL();
        //SDL_Quit();
    }
#endif
}

bool    sr_alphaBlend=true;
bool    sr_glOut=true;
bool    sr_smoothShading=true;


int sr_floorMirror=0;
int sr_floorDetail=rFLOOR_TEXTURE;
bool sr_highRim=true;
bool sr_upperSky=false;
bool sr_lowerSky=false;
bool sr_skyWobble=true;
bool sr_dither=true;
bool sr_infinityPlane=false;
bool sr_laggometer=true;
bool sr_predictObjects=false;
bool sr_texturesTruecolor=false;

bool sr_textOut=false;
bool sr_FPSOut=true;
bool sr_RecordingTimeOut=true;

bool sr_keepWindowActive=true;

tString renderer_identification;

void sr_LoadDefaultConfig(){

    // High detail defaults; no problem for your ordinary 3d-card.
    sr_alphaBlend=true;
    sr_useDisplayLists=rDisplayList_Off;
    sr_textOut=true;
    sr_dither=true;
    sr_smoothShading=true;
    int i;
#ifndef DEDICATED
    for (i=rTextureGroups::TEX_GROUPS-1;i>=0;i--)
        rTextureGroups::TextureMode[i]=default_texturemode;

    // fonts look best in bilinear filtering, no mipmaps
    rTextureGroups::TextureMode[rTextureGroups::TEX_FONT]=GL_LINEAR;
#endif
    sr_floorDetail=rFLOOR_TWOTEXTURE;
    sr_floorMirror=rMIRROR_OFF;
    sr_infinityPlane=false;
    sr_lowerSky=false;
    sr_upperSky=false;
    sr_keepWindowActive=true;
    rSysDep::swapMode_=rSysDep::rSwap_glFinish;

    if (software_renderer){
        // A software renderer! Poor soul. Set low details:
        for (i=rTextureGroups::TEX_GROUPS-1;i>=0;i--)
            rTextureGroups::TextureMode[i]=-1;

#ifndef DEDICATED
        rTextureGroups::TextureMode[rTextureGroups::TEX_OBJ]=GL_NEAREST_MIPMAP_NEAREST;
        rTextureGroups::TextureMode[rTextureGroups::TEX_FONT]=GL_NEAREST_MIPMAP_NEAREST;
#endif

        sr_highRim=false;
        sr_dither=false;
        sr_alphaBlend=false;
        sr_smoothShading=true; // smooth shading does not slow down the
        // two tested renderers; leave it it.
        sr_floorDetail=rFLOOR_GRID;
        sr_floorMirror=rMIRROR_OFF;
    }
    else if(strstr(gl_vendor,"3Dfx")){
        //workaround for 3dfx renderer: aliasing must be turned on
        //sr_lineAntialias=rFEAT_OFF;
    }
    else if(strstr(gl_vendor,"NVIDIA")){
        // infinity , display lists and glFlush swapping work for NVIDIA
        sr_infinityPlane=true;
        sr_useDisplayLists=rDisplayList_CAC;
        rSysDep::swapMode_=rSysDep::rSwap_glFlush;
    }
#ifdef MACOSX
    else if(strstr(gl_vendor,"ATI")){
        // glFlush swapping work for ATI on the mac
        rSysDep::swapMode_=rSysDep::rSwap_glFlush;
    }
#endif
    else if(strstr(gl_vendor,"Matrox")){
        sr_floorDetail = rFLOOR_TEXTURE;  // double textured floor does not work
    }

    /*
    else if(strstr(gl_version,"Mesa"))
    {
        sr_useDisplayLists=rDisplayList_Off;
    }
    */
}

void sr_ResetRenderState(bool menu){
    if(!sr_glOut)
        return;
#ifndef DEDICATED

    // Z-Buffering and perspective correction

    if (menu){
        glDisable(GL_DEPTH_TEST);
        glHint (GL_PERSPECTIVE_CORRECTION_HINT, GL_FASTEST);
        glViewport (0, 0, GLsizei(sr_screenWidth), GLsizei(sr_screenHeight));
    }
    else{
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
    }

    if (sr_dither)
        glEnable(GL_DITHER);
    else
        glDisable(GL_DITHER);

    glDisable(GL_LIGHTING);

    // disable texture mapping (selecting textures will reactivate it)

    //  glDisable(GL_TEXTURE);
    glDisable(GL_TEXTURE_2D);


    // flat or smooth shading
    if (sr_smoothShading)
        glShadeModel(GL_SMOOTH);
    else
        glShadeModel(GL_FLAT);

    // alpha blending
    if (sr_alphaBlend){
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER,0);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    }
    else{
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_BLEND);
    }

    // reset matrices
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
#endif
}


/*
static uMenuItemFunction apply
(&sg_screenMenu_mode,"Apply Changes",
"This activates the changes to the resolution and fullscreen/windowed mode "
"made above. This does not work on all systems; exit and reenter Armagetron "
"instead if you experience problems.",
 sr_ReinitDisplay);
*/





//static bool offs=false;

void sr_DepthOffset(bool offset){
    // return;
    //  if(offset!=offs){
    //offs=offset;
#ifndef DEDICATED
    if (offset){
        //glMatrixMode(GL_PROJECTION);
        //glScalef(.9,.9,.9);
        glPolygonOffset(-2,-5);
        glEnable(GL_POLYGON_OFFSET_LINE);
        glEnable(GL_POLYGON_OFFSET_POINT);
        glEnable(GL_POLYGON_OFFSET_FILL);
    }
    else{
        glPolygonOffset(0,0);
        glDisable(GL_POLYGON_OFFSET_POINT);
        glDisable(GL_POLYGON_OFFSET_LINE);
        glDisable(GL_POLYGON_OFFSET_FILL);
        //glMatrixMode(GL_PROJECTION);
        //glScalef(1/.9,1/.9,1/.9);
    }
    //  }
#endif
}

// set activation staus
void sr_Activate(bool active)
{
#ifndef DEDICATED
    if ( !currentScreensetting.fullscreen && !active && sr_keepWindowActive )
    {
        sr_glOut=!active;
    }
    else
    {
        sr_glOut=active;
    }

    // unload textures and stuff if rendering gets disabled
    if (!sr_glOut)
        rCallbackBeforeScreenModeChange::Exec();

    // Jonathans fullscreen bugfix.
    // z-man's ammendmend: apparently, doing this in Linux is painful as well.
    // Only on Windows, you get a deactivation event when you ALT-TAB away
    // from th application, then iconification is the right thing to do.
    // On Linux at least, there is no standard alt-tab for fullscreen applications.
#ifdef WIN32
    if ( currentScreensetting.fullscreen && !active )
    {
#if SDL_VERSION_ATLEAST(2,0,0)
        if ( sr_window )
            SDL_MinimizeWindow( sr_window );
#else
        SDL_WM_IconifyWindow();
#endif
    }
#endif
#endif
}

//**************************************
//** Screen mode callbacks            **
//**************************************


static tCallback *sr_BeforeAnchor;

rCallbackBeforeScreenModeChange::rCallbackBeforeScreenModeChange(VOIDFUNC *f)
        :tCallback(sr_BeforeAnchor, f){}

void rCallbackBeforeScreenModeChange::Exec()
{
    tCallback::Exec(sr_BeforeAnchor);
}

static tCallback *sr_AfterAnchor;

rCallbackAfterScreenModeChange::rCallbackAfterScreenModeChange(VOIDFUNC *f)
        :tCallback(sr_AfterAnchor, f){}

void rCallbackAfterScreenModeChange::Exec()
{
    tCallback::Exec(sr_AfterAnchor);
}


#if !defined(DEDICATED) && SDL_VERSION_ATLEAST(2,0,0)

// SDL 1.2 style application state from the SDL2 window flags
Uint8 sr_GetAppState()
{
    if ( !sr_window )
        return SDL_APPACTIVE;

    Uint32 const flags = SDL_GetWindowFlags( sr_window );
    Uint8 state = 0;
    if ( !( flags & SDL_WINDOW_MINIMIZED ) )
        state |= SDL_APPACTIVE;
    if ( flags & SDL_WINDOW_INPUT_FOCUS )
        state |= SDL_APPINPUTFOCUS;
    if ( flags & SDL_WINDOW_MOUSE_FOCUS )
        state |= SDL_APPMOUSEFOCUS;
    return state;
}

// SDL 1.2 keysym number of an SDL2 scancode for the keys that have no
// ASCII keycode; 0 if unknown
int sr_KeysymFromScancode( SDL_Scancode scancode )
{
    if ( scancode >= SDL_SCANCODE_F1 && scancode <= SDL_SCANCODE_F12 )
        return 282 + ( scancode - SDL_SCANCODE_F1 );
    if ( scancode >= SDL_SCANCODE_F13 && scancode <= SDL_SCANCODE_F15 )
        return 294 + ( scancode - SDL_SCANCODE_F13 );
    if ( scancode >= SDL_SCANCODE_KP_1 && scancode <= SDL_SCANCODE_KP_9 )
        return 257 + ( scancode - SDL_SCANCODE_KP_1 );

    switch ( scancode )
    {
    case SDL_SCANCODE_KP_0:         return 256;
    case SDL_SCANCODE_KP_PERIOD:    return 266;
    case SDL_SCANCODE_KP_DIVIDE:    return 267;
    case SDL_SCANCODE_KP_MULTIPLY:  return 268;
    case SDL_SCANCODE_KP_MINUS:     return 269;
    case SDL_SCANCODE_KP_PLUS:      return 270;
    case SDL_SCANCODE_KP_ENTER:     return 271;
    case SDL_SCANCODE_KP_EQUALS:    return 272;
    case SDL_SCANCODE_UP:           return 273;
    case SDL_SCANCODE_DOWN:         return 274;
    case SDL_SCANCODE_RIGHT:        return 275;
    case SDL_SCANCODE_LEFT:         return 276;
    case SDL_SCANCODE_INSERT:       return 277;
    case SDL_SCANCODE_HOME:         return 278;
    case SDL_SCANCODE_END:          return 279;
    case SDL_SCANCODE_PAGEUP:       return 280;
    case SDL_SCANCODE_PAGEDOWN:     return 281;
    case SDL_SCANCODE_NUMLOCKCLEAR: return 300;
    case SDL_SCANCODE_CAPSLOCK:     return 301;
    case SDL_SCANCODE_SCROLLLOCK:   return 302;
    case SDL_SCANCODE_RSHIFT:       return 303;
    case SDL_SCANCODE_LSHIFT:       return 304;
    case SDL_SCANCODE_RCTRL:        return 305;
    case SDL_SCANCODE_LCTRL:        return 306;
    case SDL_SCANCODE_RALT:         return 307;
    case SDL_SCANCODE_LALT:         return 308;
    case SDL_SCANCODE_RGUI:         return 309;
    case SDL_SCANCODE_LGUI:         return 310;
    case SDL_SCANCODE_MODE:         return 313;
    // the context menu key: SDL 1.2 called it MENU, and default.cfg binds it so (TOGGLE_FULLSCREEN)
    case SDL_SCANCODE_APPLICATION:  return 319;
    case SDL_SCANCODE_HELP:         return 315;
    case SDL_SCANCODE_PRINTSCREEN:  return 316;
    case SDL_SCANCODE_SYSREQ:       return 317;
    case SDL_SCANCODE_PAUSE:        return 19;
    case SDL_SCANCODE_MENU:         return 319;
    case SDL_SCANCODE_POWER:        return 320;
    case SDL_SCANCODE_UNDO:         return 322;
    default:                        return 0;
    }
}

SDL_Keycode sr_KeycodeFromKeysym( int sym )
{
    if ( sym < 128 )
        return static_cast< SDL_Keycode >( sym );

    for ( int scancode = 0; scancode < SDL_NUM_SCANCODES; ++scancode )
        if ( sr_KeysymFromScancode( static_cast< SDL_Scancode >( scancode ) ) == sym )
#if SDL_VERSION_ATLEAST(3,0,0)
            return SDL_GetKeyFromScancode( static_cast< SDL_Scancode >( scancode ), SDL_KMOD_NONE, false );
#else
            return SDL_GetKeyFromScancode( static_cast< SDL_Scancode >( scancode ) );
#endif

    return SDLK_UNKNOWN;
}

int sr_ScancodeFromKeysym( int sym )
{
    if ( sym <= 0 )
        return -1;
    for ( int scancode = 1; scancode < SDL_NUM_SCANCODES; ++scancode )
    {
        SDL_Scancode const code = static_cast< SDL_Scancode >( scancode );
        // the translation of the key events: rSDL3.cpp sr_PollEvent's, sr_TranslateEvent's
#if SDL_VERSION_ATLEAST(3,0,0)
        int const got = sr_KeysymOfScancode( code );
#else
        int got = SDL_GetKeyFromScancode( code );
        if ( got & SDLK_SCANCODE_MASK )
            got = sr_KeysymFromScancode( code );
        else if ( got >= 128 )
            got = ( got < 256 ) ? got : 0;
        if ( got == 0 )
            got = sr_KeysymFromScancode( code );
#endif
        if ( got == sym )
            return scancode;
    }
    return -1;
}

// the character SDL 1.2 would have reported for a US layout key press
Uint16 sr_UnicodeFromKeysym( int sym, Uint16 mod )
{
    if ( sym == 8 || sym == 9 || sym == 13 || sym == 27 || sym == 127 )
        return static_cast< Uint16 >( sym );
    if ( sym == 271 )
        return 13;
    if ( sym < 32 || sym > 126 )
        return 0;

    bool const shift = ( mod & KMOD_SHIFT ) != 0;
    bool const caps  = ( mod & KMOD_CAPS ) != 0;
    if ( sym >= 'a' && sym <= 'z' )
        return static_cast< Uint16 >( ( shift != caps ) ? sym - 'a' + 'A' : sym );
    if ( !shift )
        return static_cast< Uint16 >( sym );

    static char const * const plain   = "`1234567890-=[]\\;',./";
    static char const * const shifted = "~!@#$%^&*()_+{}|:\"<>?";
    for ( int i = 0; plain[i]; ++i )
        if ( plain[i] == sym )
            return static_cast< Uint16 >( shifted[i] );

    return static_cast< Uint16 >( sym );
}

#if !SDL_VERSION_ATLEAST(3,0,0)
// SDL3 events are translated as they leave SDL (rSDL3.cpp)
bool sr_TranslateEvent( SDL_Event & event )
{
    switch ( event.type )
    {
    case SDL_KEYDOWN:
    case SDL_KEYUP:
    {
        // SDL 1.2 reported no key repeats unless asked to
        if ( event.key.repeat )
            return false;

        SDL_Keysym & keysym = event.key.keysym;
        int sym = keysym.sym;
        if ( sym & SDLK_SCANCODE_MASK )
            sym = sr_KeysymFromScancode( keysym.scancode );
        else if ( sym >= 128 )
            sym = ( sym < 256 ) ? sym : 0;      // Latin-1 keysyms exist in SDL 1.2, nothing above
        if ( sym == 0 && keysym.scancode != SDL_SCANCODE_UNKNOWN )
            sym = sr_KeysymFromScancode( keysym.scancode );

        keysym.sym = sym;
        sr_SetKeysymUnicode( keysym, sr_UnicodeFromKeysym( sym, keysym.mod ) );
        return true;
    }
    case SDL_TEXTINPUT:
    case SDL_TEXTEDITING:
        // characters are synthesized from the key events instead
        return false;
    default:
        return true;
    }
}
#endif // !SDL3

#endif // SDL2
