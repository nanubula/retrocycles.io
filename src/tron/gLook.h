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

#ifndef ArmageTron_GLOOK_H
#define ArmageTron_GLOOK_H

/* The renderer's frame settings, shared by the browser client and the native client built
   with --enable-gles: BROWSER_MSAA and the selective bloom (BROWSER_BLOOM,
   _INTENSITY, _WIDE, _SPILL). They used to live in gBrowser.cpp; the quality tiers
   (gBrowserQuality.cpp) set them by name in both builds. */

#ifdef AA_GLES2

#include <string>

//! once per frame: hands changed values to the frame's owner (the browser's SDL shim, or
//! rGLES2Frame.cpp natively) and to the GL layer's bloom
void gLookFrame();

//! the antialiasing samples in use (the status line's msaa=)
int gLookSamples();

//! BROWSER_BLOOM and its intensity, "1/0.45" (the status line's bloom=)
std::string gLookBloomStatus();

#endif

#endif
