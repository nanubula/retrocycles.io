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

/* The native client built with --enable-gles: what gBrowser.cpp does for the browser client's
   look, without a page. Every frame (an rPerFrameTask, run by rSysDep::SwapGL) the quality tiers
   (gBrowserQuality.cpp, BROWSER_QUALITY: Auto by default, from the GPU's name and the frame
   times) and then the frame settings they set (gLook.cpp: MSAA, bloom) are applied. */

#if defined( AA_GLES2 ) && !defined( __EMSCRIPTEN__ )

#include "gBrowser.h"
#include "gBrowserQuality.h"
#include "gLook.h"
#include "rGL.h"
#include "rScreen.h"
#include "rGLES2Native.h"
#include "tSysTime.h"
#include "tConsole.h"

#include <cstdio>
#include <string>

void gBrowserLog( std::string const & line )
{
    printf( "NATIVE: %s\n", line.c_str() );
    fflush( stdout );
    tRecentLines::Engine().Add( "NATIVE: " + line );
}

// Uncapped frames come as fast as the machine allows, and Auto quality judges their cost (gQualityCost.h). If every native
// frame counted as the display's, the frame time itself would be learned as the "refresh interval" and Auto would
// climb to Ultra at any frame rate.
// - the game's own choice of swap interval 0 (sr_ApplySwapInterval in rScreen.cpp: VSYNC off or motion blur, or the
//   COMPETITIVE look's direct frame): uncapped. From the game's settings, not from SDL, which cannot always report the
//   interval in use (EGL);
// - VSYNC "default" (the package's default) leaves the interval to the driver, which may turn vsync off: once frames
//   come faster than any display (a smoothed interval under 1.6 ms, about 625 fps), they are uncapped for as long as
//   VSYNC stays "default". Not only while they are that fast: a costly step (Ultra at 450 fps) must still be judged as
//   uncapped, or the rule never sees it.
static gBrowserFrameKind NativeFrameKind()
{
    static double last = 0, smooth = 0;
    static bool driverUncapped = false;
    double const now = tRealSysTimeFloat();
    double const interval = last > 0 ? ( now - last ) * 1000 : 0;
    last = now;
    if ( interval > 0 && interval < 250 )
        smooth = smooth > 0 ? smooth * .9 + interval * .1 : interval;

    rVSync const vsync = currentScreensetting.vSync;
    if ( vsync != ArmageTron_VSync_Default )
        driverUncapped = false;
    else if ( smooth > 0 && smooth < 1.6 && sr_glOut && gBrowserRoundInPlay() ) // drawn frames in play only: not a minimized window or a playback's fast frames
        driverUncapped = true;
    if ( sr_GLES2FrameDirect || vsync == ArmageTron_VSync_Off || vsync == ArmageTron_VSync_MotionBlur || driverUncapped )
        return gFrame_Uncapped;
    return gFrame_Display;
}

static void NativeLookFrame()
{
    gBrowserQualityFrame( sr_glOut, NativeFrameKind() );
    gLookFrame();
}

void gNativeStart()
{
    // registered here, not statically: nothing else references this file, so a static
    // task would be dropped from the link (libtron.a) and never run
    static rPerFrameTask task( &NativeLookFrame );
    gBrowserLog( std::string( "renderer " ) + reinterpret_cast< char const * >( glGetString( GL_RENDERER ) ) );
}

#endif // AA_GLES2 && !__EMSCRIPTEN__
