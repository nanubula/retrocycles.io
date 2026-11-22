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

#include <cstdio>
#include <string>

void gBrowserLog( std::string const & line )
{
    printf( "NATIVE: %s\n", line.c_str() );
    fflush( stdout );
}

static void NativeLookFrame()
{
    gBrowserQualityFrame( sr_glOut, gFrame_Display );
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
