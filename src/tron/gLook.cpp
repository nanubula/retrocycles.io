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

#include "gLook.h"

#ifdef AA_GLES2

#include "rGL.h"
#include "tConfiguration.h"

#include <cstdio>

#ifdef __EMSCRIPTEN__
#include <SDL.h>   // web/wasm/sdlshim: sdlshim_SetMultisample / sdlshim_GetMultisample
#else
#include "rGLES2Native.h"
#include "rDisplayList.h"
#include "rScreen.h"
#endif

/* Antialiasing (BROWSER_MSAA <samples>, 0 off): multisampled renderbuffers
   for the offscreen frame, resolved into it before the post processing: the
   browser's SDL shim (web/wasm/sdl_shim.cpp, which clamps to GL_MAX_SAMPLES
   and ignores the value on WebGL 1, where there is no offscreen frame) or,
   natively, rGLES2Frame.cpp. A tSettingItem, so the browser persists it
   through var/autoexec.cfg (gBrowserSettingsText) and the frame applies it
   when it changed. */
static int sg_browserMsaa = 0;
static tSettingItem< int > sg_browserMsaaConf( "BROWSER_MSAA", sg_browserMsaa );
static int sg_browserMsaaApplied = -1;

static void ApplyMsaa()
{
    int & applied = sg_browserMsaaApplied;
    if ( sg_browserMsaa == applied )
        return;
    applied = sg_browserMsaa;
#ifdef __EMSCRIPTEN__
    sdlshim_SetMultisample( sg_browserMsaa );
#else
    sr_GLES2FrameSetup( sr_screenWidth, sr_screenHeight, sg_browserMsaa );
#endif
}

int gLookSamples()
{
#ifdef __EMSCRIPTEN__
    return sdlshim_GetMultisample();
#else
    return sr_GLES2FrameSamples();
#endif
}

/* Selective bloom (BROWSER_BLOOM 0/1, BROWSER_BLOOM_INTENSITY 0..1): the GL
   layer remembers the draws that declare GL_EMISSION under per pixel lighting
   (the cycle trim of CYCLE_LIGHTING 1, the only emissive material in the game)
   and adds a blurred copy of just those to the finished frame
   (src/render/rGLES2.cpp, "selective bloom"). Walls, the floor, trails, the
   HUD and the console never enter the mask. tSettingItems like BROWSER_MSAA
   above: persisted through var/autoexec.cfg and applied by the frame. */
static int sg_browserBloom = 0;
static tSettingItem< int > sg_browserBloomConf( "BROWSER_BLOOM", sg_browserBloom );
static REAL sg_browserBloomIntensity = .35;
static tSettingItem< REAL > sg_browserBloomIntensityConf( "BROWSER_BLOOM_INTENSITY", sg_browserBloomIntensity );

/* The bloom's shape (both 0 = the plain quarter resolution blur, as before):
   BROWSER_BLOOM_WIDE <weight> adds a second level blurred at a sixteenth of
   the frame - the long soft halo a bright trail throws - and
   BROWSER_BLOOM_SPILL <amount> lets strong glow burn towards white instead of
   clipping per channel (additive amber over amber stops at yellow otherwise).
   Look settings like the arena's (gCycle.cpp), not persisted. */
static REAL sg_browserBloomWide = 0;
static tSettingItem< REAL > sg_browserBloomWideConf( "BROWSER_BLOOM_WIDE", sg_browserBloomWide );
static REAL sg_browserBloomSpill = 0;
static tSettingItem< REAL > sg_browserBloomSpillConf( "BROWSER_BLOOM_SPILL", sg_browserBloomSpill );

static void ApplyBloom()
{
    static int appliedOn = -1;
    static REAL appliedIntensity = -1;
    static REAL appliedWide = -1, appliedSpill = -1;
    if ( sg_browserBloomWide != appliedWide || sg_browserBloomSpill != appliedSpill )
    {
        appliedWide = sg_browserBloomWide;
        appliedSpill = sg_browserBloomSpill;
        sr_GLES2SetBloomShape( static_cast< float >( sg_browserBloomWide ), static_cast< float >( sg_browserBloomSpill ) );
    }
    if ( sg_browserBloom == appliedOn && sg_browserBloomIntensity == appliedIntensity )
        return;
    appliedOn = sg_browserBloom;
    appliedIntensity = sg_browserBloomIntensity;
    sr_GLES2SetBloom( sg_browserBloom > 0, static_cast< float >( sg_browserBloomIntensity ) );
}

std::string gLookBloomStatus()
{
    char bloom[32];
    snprintf( bloom, sizeof( bloom ), "%d/%.2f", sg_browserBloom, static_cast< double >( sg_browserBloomIntensity ) );
    return bloom;
}

/* The COMPETITIVE look tier's frame (NATIVE_FRAME_DIRECT 0/1; native client
   only, the browser ignores it): the game draws straight into the window's back buffer, with
   no offscreen frame and so no MSAA, bloom or depth of field (rGLES2Frame.cpp), swap interval
   0 whatever VSYNC says (rScreen.cpp); MAX_FPS caps it as every tier (rSysdep.cpp). Set by
   BROWSER_QUALITY 5 (gBrowserQuality.cpp); 0 in every other tier. */
static bool sg_nativeFrameDirect = false;
static tSettingItem< bool > sg_nativeFrameDirectConf( "NATIVE_FRAME_DIRECT", sg_nativeFrameDirect );

static void ApplyDirect()
{
#ifndef __EMSCRIPTEN__
    if ( sg_nativeFrameDirect == sr_GLES2FrameDirect )
        return;
    sr_GLES2FrameSetDirect( sg_nativeFrameDirect );
    // the game's own lists exist only in this tier (rGLES2.cpp glGenLists)
    rDisplayList::ClearAll();
    sr_ApplySwapInterval();
    // back to the offscreen frame: its samples again
    sg_browserMsaaApplied = -1;
#endif
}

void gLookFrame()
{
    ApplyDirect();
    ApplyMsaa();
    ApplyBloom();
}

#endif // AA_GLES2
