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

#ifndef ArmageTron_GVIDEOENCODER_H
#define ArmageTron_GVIDEOENCODER_H

/* The desktop client's clip video writer (gVideoExport.h): H.264 in an MP4 file, from NV12 frames. One small interface;
   the code behind it is per system: Media Foundation on Windows (gVideoEncoderMF.cpp: the GPU's encoder first, else
   Windows' own), an encoder program on a pipe elsewhere (gVideoEncoderPipe.cpp: ffmpeg). A still picture (the clip
   preview's) goes the same ways: gVideoStillWrite. Not thread safe: one writer at a time, from the game's thread. */

#include <cstdint>
#include <string>

struct gVideoSpec
{
    int width = 0, height = 0;      //!< even
    int fps = 60;
    int bitrate = 0;                //!< bits a second the encoder aims at (variable, not constant)
    int keyframeSeconds = 2;
    //! a sound track: an AAC stream beside the video. No writer takes one yet (the desktop client's own sound capture
    //! comes later); the slot is here so the file's layout does not change then
    bool audio = false;
    int audioRate = 48000, audioChannels = 2, audioBitrate = 160000;
};

class gVideoEncoder
{
public:
    virtual ~gVideoEncoder() {}
    //! the file at path (UTF-8), its tracks as spec says; false and why if it cannot
    virtual bool Open( std::string const & path, gVideoSpec const & spec, std::string & error ) = 0;
    //! the next frame (NV12: width x height luma rows, then width x height / 2 of interleaved chroma), the
    //! frame-th of the video
    virtual bool AddFrame( uint8_t const * nv12, int64_t frame, std::string & error ) = 0;
    //! sound for the AAC stream (interleaved 16 bit PCM at spec's rate and channels); false when the file has none
    virtual bool AddAudio( int16_t const * pcm, int frames, std::string & error ) = 0;
    //! the file finished and closed
    virtual bool Finish( std::string & error ) = 0;
    //! stops; the file is incomplete (the caller deletes it)
    virtual void Abort() = 0;
    //! the encoder in use, for the log ("NVIDIA H.264 Encoder MFT, hardware")
    virtual std::string Name() const = 0;
};

//! a writer, or nullptr on a system without one
gVideoEncoder * gVideoEncoderCreate();
//! whether this system writes a video of this size at fps at that bitrate; hardwareOnly: only with the GPU's encoder.
//! Asks the encoder itself (up to a second on Windows): call it off the game's thread, once per size
bool gVideoEncoderCan( int width, int height, int fps, int bitrate, bool hardwareOnly );
//! one picture (RGBA, top row first, width x height) written to path (a JPEG); false and why if it cannot. Only the
//! pipe's writer has one (gVideoEncoderPipe.cpp)
bool gVideoStillWrite( std::string const & path, uint8_t const * rgba, int width, int height, std::string & error );

#endif
