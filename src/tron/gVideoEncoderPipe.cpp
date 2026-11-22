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

/* The clip video writer on other systems than Windows: the NV12 frames go down a pipe to
   an encoder program. RC_VIDEO_PIPE names a command that is run as "<command> <width> <height> <fps> <bitrate> <file>"
   and reads raw NV12 frames on its standard input (a script with ffmpeg, say); without it
   ffmpeg itself: libx264, RC_VIDEO_X264 as its options (default "-preset veryfast -crf 26 -maxrate 700k -bufsize
   1400k": 1-3 MB for 8-30 s at 640x360), BT.709 limited range tagged, faststart. The bitrate is ignored by the
   default command (CRF).
   A still (gVideoStillWrite, gArmagetron.cpp --replay-still): RGBA down a pipe, to RC_STILL_PIPE run as "<command>
   <width> <height> <file>" (a script that writes the JPEG, say), else to ffmpeg: one JPEG at -q:v 2. */

#include "gVideoEncoder.h"

#if !defined( WIN32 ) && !defined( __EMSCRIPTEN__ )

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace
{
std::string Quote( std::string const & s )
{
    std::string q = "'";
    for ( char c : s )
        if ( c == '\'' )
            q += "'\\''";
        else
            q += c;
    return q + "'";
}

class gVideoEncoderPipe : public gVideoEncoder
{
public:
    ~gVideoEncoderPipe() override { Abort(); }

    bool Open( std::string const & path, gVideoSpec const & spec, std::string & error ) override
    {
        spec_ = spec;
        std::string const size = std::to_string( spec.width ) + " " + std::to_string( spec.height ) + " " + std::to_string( spec.fps ) + " " + std::to_string( spec.bitrate );
        std::string command;
        char const * pipe = getenv( "RC_VIDEO_PIPE" );
        if ( pipe && *pipe )
        {
            command = std::string( pipe ) + " " + size + " " + Quote( path );
            name_ = pipe;
        }
        else
        {
            char const * x264 = getenv( "RC_VIDEO_X264" );
            std::string const options = x264 && *x264 ? x264 : "-preset veryfast -crf 26 -maxrate 700k -bufsize 1400k";
            command = "ffmpeg -hide_banner -loglevel error -y -f rawvideo -pix_fmt nv12 -s " + std::to_string( spec.width ) + "x" + std::to_string( spec.height ) +
                      " -r " + std::to_string( spec.fps ) + " -i - -c:v libx264 " + options +
                      " -pix_fmt yuv420p -color_primaries bt709 -color_trc bt709 -colorspace bt709 -color_range tv -movflags +faststart " + Quote( path );
            name_ = "ffmpeg libx264 " + options;
        }
        // a writer that went away must not end the game: its writes fail instead
        signal( SIGPIPE, SIG_IGN );
        out_ = popen( command.c_str(), "w" );
        if ( !out_ )
        {
            error = "the encoder could not start";
            return false;
        }
        return true;
    }

    bool AddFrame( uint8_t const * nv12, int64_t, std::string & error ) override
    {
        size_t const bytes = size_t( spec_.width ) * spec_.height * 3 / 2;
        if ( !out_ || fwrite( nv12, 1, bytes, out_ ) != bytes )
        {
            error = "the encoder took no more frames";
            return false;
        }
        return true;
    }

    bool AddAudio( int16_t const *, int, std::string & ) override { return false; }

    bool Finish( std::string & error ) override
    {
        if ( !out_ )
            return false;
        int const status = pclose( out_ );
        out_ = nullptr;
        if ( status != 0 )
        {
            error = "the encoder failed (" + std::to_string( status ) + ")";
            return false;
        }
        return true;
    }

    void Abort() override
    {
        if ( out_ )
            pclose( out_ );
        out_ = nullptr;
    }

    std::string Name() const override { return name_; }

private:
    gVideoSpec spec_;
    FILE * out_ = nullptr;
    std::string name_;
};
}

gVideoEncoder * gVideoEncoderCreate()
{
    return new gVideoEncoderPipe;
}

bool gVideoEncoderCan( int, int, int, int, bool hardwareOnly )
{
    return !hardwareOnly;
}

bool gVideoStillWrite( std::string const & path, uint8_t const * rgba, int width, int height, std::string & error )
{
    std::string const size = std::to_string( width ) + " " + std::to_string( height );
    std::string command;
    char const * pipe = getenv( "RC_STILL_PIPE" );
    if ( pipe && *pipe )
        command = std::string( pipe ) + " " + size + " " + Quote( path );
    else
        command = "ffmpeg -hide_banner -loglevel error -y -f rawvideo -pix_fmt rgba -s " + std::to_string( width ) + "x" + std::to_string( height ) +
                  " -i - -frames:v 1 -q:v 2 " + Quote( path );
    signal( SIGPIPE, SIG_IGN );
    FILE * out = popen( command.c_str(), "w" );
    if ( !out )
    {
        error = "the still writer could not start";
        return false;
    }
    size_t const bytes = size_t( width ) * height * 4;
    bool const sent = fwrite( rgba, 1, bytes, out ) == bytes;
    int const status = pclose( out );
    if ( !sent || status != 0 )
    {
        error = "the still writer failed (" + std::to_string( status ) + ")";
        return false;
    }
    return true;
}

#endif
