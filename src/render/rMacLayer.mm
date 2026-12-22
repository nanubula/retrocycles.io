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

/* ANGLE's OpenGL back end on macOS (rSDL3.cpp) shows its frames through a layer of its own, a CAOpenGLLayer
   (ANGLESwapCGLLayer) added under the layer of the SDL window's view when the surface is made. ANGLE gives it no colour
   space, and a CAOpenGLLayer without one is not colour matched: the game's sRGB colours went to a wide gamut (P3) display
   as they were, stronger than in the browser or on the Metal back end, whose CAMetalLayer ANGLE makes sRGB. Nor is it
   opaque, so macOS blended each frame with what is behind the window.
   Its scale is the view layer's when the surface is made, and ANGLE never sets it again; the surface's size (the view
   layer's frame times its scale) follows the view. After a change of scale (the window on a 1x display, or a display mode
   of another scale) the frame went to the bottom-left quarter of the window: the layer's pixels are 2x but the frame's 1x.
   SDL sets the view layer's scale when the backing changes, but not during a fullscreen transition, and to the display's scale also for a window without SDL_WINDOW_HIGH_PIXEL_DENSITY (NATIVE_RETINA 0), whose
   drawable is in points. Built only on macOS, as Objective-C++ with ARC (src/Makefile.am). */

#include "rMacLayer.h"

#ifdef __APPLE__

#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#include <SDL3/SDL.h>

#include <cstdio>

void sr_MacLayerSRGB( SDL_Window * window )
{
    if ( !window )
        return;
    NSWindow * const nsWindow = (__bridge NSWindow *)SDL_GetPointerProperty( SDL_GetWindowProperties( window ),
                                                                             SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL );
    CALayer * const root = nsWindow.contentView.layer;
    if ( !root )
        return;
    CGColorSpaceRef const srgb = CGColorSpaceCreateWithName( kCGColorSpaceSRGB );
    int changed = 0;
    for ( CALayer * layer in root.sublayers )
    {
        if ( ![layer isKindOfClass:[CAOpenGLLayer class]] )
            continue;
        CAOpenGLLayer * const gl = (CAOpenGLLayer *)layer;
        gl.colorspace = srgb;
        gl.opaque = YES;
        ++changed;
    }
    CGColorSpaceRelease( srgb );
    if ( changed )
        printf( "NATIVE: OpenGL layer in sRGB and opaque\n" );
}

void sr_MacLayerScale( SDL_Window * window )
{
    if ( !window )
        return;
    @autoreleasepool
    {
        NSWindow * const nsWindow = (__bridge NSWindow *)SDL_GetPointerProperty( SDL_GetWindowProperties( window ),
                                                                                 SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL );
        CALayer * const root = nsWindow.contentView.layer;
        if ( !root )
            return;
        // the drawable's pixels per point, as SDL_GetWindowSizeInPixels counts them
        CGFloat const scale = ( SDL_GetWindowFlags( window ) & SDL_WINDOW_HIGH_PIXEL_DENSITY ) ? nsWindow.backingScaleFactor : 1;
        if ( scale <= 0 )
            return;
        bool changed = false;
        if ( root.contentsScale != scale )
        {
            root.contentsScale = scale;
            changed = true;
        }
        for ( CALayer * layer in root.sublayers )
        {
            if ( ![layer isKindOfClass:[CAOpenGLLayer class]] || layer.contentsScale == scale )
                continue;
            layer.contentsScale = scale;
            changed = true;
        }
        if ( changed )
            printf( "NATIVE: window layers at scale %g\n", (double)scale );
    }
}

#endif
