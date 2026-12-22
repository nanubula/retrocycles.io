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

#ifndef ArmageTron_MacLayer_H
#define ArmageTron_MacLayer_H

struct SDL_Window;

//! macOS, ANGLE's OpenGL back end (rSDL3.cpp): its layer under the window's view (a CAOpenGLLayer) is made opaque and
//! colour matched from sRGB, as the Metal back end's CAMetalLayer is. Call when the GL context is made; does nothing to
//! a window without such a layer
void sr_MacLayerSRGB( SDL_Window * window );

//! macOS: the window's view layer and ANGLE's OpenGL layer under it at the drawable's pixels per point (the display's
//! scale with SDL_WINDOW_HIGH_PIXEL_DENSITY, else 1), so that the frame fills the window after a change of display or of
//! display mode (rMacLayer.mm). Cheap; call after a resize and now and then
void sr_MacLayerScale( SDL_Window * window );

#endif
