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

#ifndef ArmageTron_GVIDEOEXPORT_H
#define ArmageTron_GVIDEOEXPORT_H

/* A clip's video made by the desktop client (the CLIP panel's DOWNLOAD VIDEO; the browser makes it with
   WebCodecs, web/page/src/platform/clipVideo.ts). The page asks with the size, the bitrate (its own rules,
   clipsModel.ts), the window of the replay that plays and the watermark as a picture; the game draws the replay frame
   by frame at that size on a held clock (1/60 s a frame, whatever the time each takes), reads each frame back two
   frames later (a ring of three pixel buffers, so the GPU and the encoder overlap), converts it to NV12 and gives it to
   the writer (gVideoEncoder.h). The window keeps its last picture meanwhile; the page shows its veil and the progress.
   The file waits in var/ until the page asks to save it (a Save dialog) or a new video replaces it.

   Messages to the page (host/desktopVideo.ts): _video {phase: recording, done, total | done, bytes, encoder |
   failed, why | cancelled}, _videoSupport {res: bool...}, _videoSaved {result: saved | cancelled | failed}. */

#include <cstdint>
#include <string>
#include <vector>

struct gVideoJob
{
    int width = 0, height = 0, fps = 60, bitrate = 0;
    double from = 0, seconds = 0;    //!< the window of the round, in seconds from its start
    std::string path;               //!< the file; empty: var/clip-video.mp4 (the page's)
    //! a still (gArmagetron.cpp --replay-still): the frames are drawn as for a video, only the last
    //! is read back, as RGBA, and written as a picture (gVideoStillWrite); no video writer, no bitrate
    bool still = false;
    // the watermark: an RGBA picture (top row first, not premultiplied) drawn over each frame at x, y (from the top left)
    int markX = 0, markY = 0, markWidth = 0, markHeight = 0;
    std::vector< uint8_t > mark;
};

namespace gVideoExport
{
//! where the messages go (gBrowserDesktop.cpp)
void SetSink( void ( *post )( char const * type, std::string const & json ) );
//! the sizes asked for, each {"res", "w", "h", "bitrate", "hardwareOnly"}: which this system writes at 60 fps (asked
//! once per size and kept), as _videoSupport. A size not asked before is asked on a thread: the answer comes at a
//! later Frame
void Probe( std::string const & sizesJson );
//! a video of the replay that plays; false and why when it cannot start
bool Start( gVideoJob const & job, std::string & error );
//! stops a video being made (the file goes)
void Cancel();
bool Running();
//! once a frame, out of the swap: Probe's answers from its thread go out, a video that stalled ends, one that
//! finished its frames is closed
void Frame();
//! the finished file to where the player chooses (a Save dialog with name in the Videos folder)
void Save( std::string const & name );
}

#endif
