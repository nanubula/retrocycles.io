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

/* A clip's video on the desktop client (gVideoExport.h). The order of one video:
   - Start: the writer opens its file, the game's size (sr_screenWidth/Height) becomes the video's, the offscreen
     frame (rGLES2Frame.cpp) is made at it, never direct, the clock is held (tSysTimeHold) and the replay paused at
     the window's start. sr_videoFrame takes every swap from here: the window keeps its last picture.
   - Four frames settle the camera at the window's start (drawn, not kept; as the page's frame by frame path), then
     the replay plays, and each swap is one frame of the video: the finished frame (resolve, bloom, depth of field)
     goes into the video's framebuffer, the watermark over it and a shader pass turns it into NV12 (BT.709, limited
     range; rGLES2.cpp sr_GLES2Nv12), glReadPixels starts its copy into the next of three pixel buffers, and the buffer
     read two frames before is mapped and written. Then the held clock moves on by 1/fps. Where the pass cannot run
     (or RC_VIDEO_NV12=cpu, for comparisons) the RGBA frame is read back instead, and the watermark and the conversion
     are done on a few CPU threads with the same numbers.
   - After the last frame, out of the swap (Frame): the two buffers left are written, the file finished, the game's
     size, the frame and the clock given back. A cancel, or a writer that fails, stops the same way and deletes the file.
   A still (gVideoJob::still) draws its frames the same way and reads back only the last one, as RGBA at once, for
   gVideoStillWrite. */

#include "gVideoExport.h"

#if defined( AA_GLES2 ) && defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )

#include "gVideoEncoder.h"
#include "gPageHost.h"
#include "gReplay.h"
#include "rGLES2Native.h"
#include "rScreen.h"
#include "rSysdep.h"
#include "tConfiguration.h"
#include "tDirectories.h"
#include "tSysTime.h"

#include "thirdparty/nlohmann/json.hpp"

#include <chrono>
#include <cstdlib>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#ifndef GL_READ_FRAMEBUFFER
#define GL_READ_FRAMEBUFFER 0x8CA8
#endif
#ifndef GL_RGBA8
#define GL_RGBA8 0x8058
#endif
#ifndef GL_PIXEL_PACK_BUFFER
#define GL_PIXEL_PACK_BUFFER 0x88EB
#endif
#ifndef GL_STREAM_READ
#define GL_STREAM_READ 0x88E1
#endif
#ifndef GL_MAP_READ_BIT
#define GL_MAP_READ_BIT 0x0001
#endif

// rGLES2.h, without the layer's GL names in this file (as gPageHostLinux.cpp)
GLuint sr_GLES2OverlayUpload( GLuint texture, void const * bgra, int width, int height, int firstRow, int rows, bool resized );
void sr_GLES2OverlayDraw( GLuint texture, GLuint window, int width, int height );
bool sr_GLES2Nv12( GLuint texture, GLuint target, int width, int height );

namespace
{
using Clock = std::chrono::steady_clock;

#ifdef AA_DESKTOP_TEST_BUILD
// a test's folder for the videos instead of the Save dialog (test builds only, as DESKTOP_TEST_BROWSER)
tString s_testSaveFolder( "" );
tSettingItem< tString > s_testSaveFolderConf( "DESKTOP_TEST_SAVE_FOLDER", s_testSaveFolder );
#endif

void ( *s_post )( char const *, std::string const & ) = nullptr;

void Post( char const * type, std::string const & json )
{
    if ( s_post )
        s_post( type, json );
}

int const kSettle = 4;      // frames drawn at the window's start before the replay plays (the page's path has 4)
int const kRing = 3;        // pixel buffers: each is read two frames after its copy started
double const kStall = 20;   // seconds without a frame: the video fails

struct Export
{
    gVideoJob job;
    std::unique_ptr< gVideoEncoder > writer;
    std::string path;
    int total = 0;          // frames of the video
    int settle = kSettle;
    int read = 0;           // frames whose copy started
    int written = 0;        // frames given to the writer
    bool failed = false, cancelled = false;
    std::string why;
    GLuint fbo = 0, color = 0, pbo[kRing] = {};
    // the GPU's NV12: its target, the watermark as a full frame overlay; each ring slot read as NV12 (true) or RGBA
    bool gpu = false;
    GLuint nv12Fbo = 0, nv12Color = 0, markTexture = 0;
    bool slotNv12[kRing] = {};
    int width0 = 0, height0 = 0;
    bool direct0 = false;
    Clock::time_point lastFrame, started;
    std::vector< uint8_t > nv12, row;
};
std::unique_ptr< Export > s_x;
// the finished file the page has not saved yet
std::string s_done;

std::string Path()
{
    return std::string( static_cast< char const * >( tDirectories::Var().GetWritePath( "clip-video.mp4" ) ) );
}

// ---- NV12 ----------------------------------------------------------------------------------------------------------

// BT.709, limited range, in 16 bit fixed point
inline int Y( int r, int g, int b ) { return ( ( 11966 * r + 40254 * g + 4064 * b + 32768 ) >> 16 ) + 16; }
inline int U( int r, int g, int b ) { return ( ( -6596 * r - 22189 * g + 28784 * b + 32768 ) >> 16 ) + 128; }
inline int V( int r, int g, int b ) { return ( ( 28784 * r - 26145 * g - 2639 * b + 32768 ) >> 16 ) + 128; }

//! row y (from the top) of the frame in the mapped buffer (bottom row first), with the watermark laid over it where it
//! has one; scratch holds such a row
uint8_t const * Row( Export const & x, uint8_t const * frame, int y, uint8_t * scratch )
{
    int const w = x.job.width;
    uint8_t const * src = frame + size_t( x.job.height - 1 - y ) * w * 4;
    gVideoJob const & j = x.job;
    int const my = y - j.markY;
    if ( j.mark.empty() || my < 0 || my >= j.markHeight )
        return src;
    memcpy( scratch, src, size_t( w ) * 4 );
    uint8_t const * m = &j.mark[ size_t( my ) * j.markWidth * 4 ];
    for ( int mx = 0; mx < j.markWidth; ++mx, m += 4 )
    {
        int const px = j.markX + mx;
        if ( px < 0 || px >= w || !m[3] )
            continue;
        uint8_t * d = scratch + size_t( px ) * 4;
        int const a = m[3];
        for ( int c = 0; c < 3; ++c )
            d[c] = uint8_t( ( m[c] * a + d[c] * ( 255 - a ) + 127 ) / 255 );
    }
    return scratch;
}

//! rows [y0, y1) of the picture (even numbers) into the NV12 frame
void Convert( Export const & x, uint8_t const * frame, int y0, int y1, uint8_t * nv12, uint8_t * scratch )
{
    int const w = x.job.width, h = x.job.height;
    uint8_t * yPlane = nv12;
    uint8_t * uvPlane = nv12 + size_t( w ) * h;
    for ( int y = y0; y < y1; y += 2 )
    {
        uint8_t const * a = Row( x, frame, y, scratch );
        uint8_t const * b = Row( x, frame, y + 1, scratch + size_t( w ) * 4 );
        uint8_t * ya = yPlane + size_t( y ) * w;
        uint8_t * yb = ya + w;
        uint8_t * uv = uvPlane + size_t( y / 2 ) * w;
        for ( int i = 0; i < w; i += 2 )
        {
            uint8_t const * p = a + i * 4;
            uint8_t const * q = b + i * 4;
            ya[i] = uint8_t( Y( p[0], p[1], p[2] ) );
            ya[i + 1] = uint8_t( Y( p[4], p[5], p[6] ) );
            yb[i] = uint8_t( Y( q[0], q[1], q[2] ) );
            yb[i + 1] = uint8_t( Y( q[4], q[5], q[6] ) );
            int const r = ( p[0] + p[4] + q[0] + q[4] + 2 ) >> 2;
            int const g = ( p[1] + p[5] + q[1] + q[5] + 2 ) >> 2;
            int const bl = ( p[2] + p[6] + q[2] + q[6] + 2 ) >> 2;
            uv[i] = uint8_t( U( r, g, bl ) );
            uv[i + 1] = uint8_t( V( r, g, bl ) );
        }
    }
}

// ---- the frames ----------------------------------------------------------------------------------------------------

//! the oldest copy that started: mapped, converted, written
void WriteOldest( Export & x )
{
    if ( x.written >= x.read || x.failed )
        return;
    int const w = x.job.width, h = x.job.height;
    bool const nv12 = x.slotNv12[ x.written % kRing ];
    emscripten_glBindBuffer( GL_PIXEL_PACK_BUFFER, x.pbo[ x.written % kRing ] );
    uint8_t const * frame = static_cast< uint8_t const * >( emscripten_glMapBufferRange( GL_PIXEL_PACK_BUFFER, 0, GLsizeiptr( w ) * h * ( nv12 ? 3 : 8 ) / 2, GL_MAP_READ_BIT ) );
    if ( !frame )
    {
        emscripten_glBindBuffer( GL_PIXEL_PACK_BUFFER, 0 );
        x.failed = true;
        x.why = "the frame could not be read back";
        return;
    }
    // the GPU made the NV12 frame: as it is
    if ( nv12 )
    {
        std::string error;
        bool const ok = x.writer->AddFrame( frame, x.written, error );
        emscripten_glUnmapBuffer( GL_PIXEL_PACK_BUFFER );
        emscripten_glBindBuffer( GL_PIXEL_PACK_BUFFER, 0 );
        if ( !ok )
        {
            x.failed = true;
            x.why = error;
            return;
        }
        ++x.written;
        return;
    }
    // a few threads, each a band of rows (even)
    unsigned const cores = std::thread::hardware_concurrency();
    int const parts = int( cores >= 8 ? 4 : cores >= 4 ? 2 : 1 );
    x.row.resize( size_t( w ) * 4 * 2 * parts );
    std::vector< std::thread > threads;
    int const band = ( h / 2 + parts - 1 ) / parts * 2;
    for ( int k = 0; k < parts; ++k )
    {
        int const y0 = k * band, y1 = std::min( h, y0 + band );
        if ( y0 >= y1 )
            break;
        uint8_t * scratch = &x.row[ size_t( k ) * w * 4 * 2 ];
        if ( k == parts - 1 )
            Convert( x, frame, y0, y1, &x.nv12[0], scratch );
        else
            threads.emplace_back( [&x, frame, y0, y1, scratch]() { Convert( x, frame, y0, y1, &x.nv12[0], scratch ); } );
    }
    for ( auto & t : threads )
        t.join();
    emscripten_glUnmapBuffer( GL_PIXEL_PACK_BUFFER );
    emscripten_glBindBuffer( GL_PIXEL_PACK_BUFFER, 0 );
    std::string error;
    if ( !x.writer->AddFrame( &x.nv12[0], x.written, error ) )
    {
        x.failed = true;
        x.why = error;
        return;
    }
    ++x.written;
}

// the swap's hook (rSysdep.h sr_videoFrame)
bool VideoFrame()
{
    Export * x = s_x.get();
    if ( !x )
        return false;
    double const step = 1.0 / x->job.fps;
    if ( x->failed || x->cancelled || x->read >= x->total )
        return true;
    x->lastFrame = Clock::now();
    if ( x->settle > 0 )
    {
        // the camera settles at the window's start; then the replay plays
        if ( --x->settle == 0 )
            gReplay::Play();
        tSysTimeHoldStep( step );
        return true;
    }
    if ( x->job.still )
    {
        // a still: the frames before the last only move the clock; the last one read back as it is and written
        if ( ++x->read < x->total )
        {
            tSysTimeHoldStep( step );
            return true;
        }
        int const w = x->job.width, h = x->job.height;
        sr_GLES2FramePresent( x->fbo );
        std::vector< uint8_t > pixels( size_t( w ) * h * 4 ), flipped( pixels.size() );
        emscripten_glBindFramebuffer( GL_READ_FRAMEBUFFER, x->fbo );
        emscripten_glReadPixels( 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, &pixels[0] );
        for ( int y = 0; y < h; ++y )
            memcpy( &flipped[ size_t( y ) * w * 4 ], &pixels[ size_t( h - 1 - y ) * w * 4 ], size_t( w ) * 4 );
        std::string error;
        if ( !gVideoStillWrite( x->path, &flipped[0], w, h, error ) )
        {
            x->failed = true;
            x->why = error;
        }
        x->written = x->read;
        return true;
    }
    // the finished frame into the video's framebuffer, as NV12 on the GPU where it can, its copy started; the one two
    // frames before written
    sr_GLES2FramePresent( x->fbo );
    int const slot = x->read % kRing;
    if ( x->gpu )
    {
        if ( x->markTexture )
            sr_GLES2OverlayDraw( x->markTexture, x->fbo, x->job.width, x->job.height );
        if ( !sr_GLES2Nv12( x->color, x->nv12Fbo, x->job.width, x->job.height ) )
        {
            x->gpu = false;
            printf( "NATIVE: video: no NV12 pass, the CPU converts\n" );
            fflush( stdout );
        }
    }
    x->slotNv12[ slot ] = x->gpu;
    emscripten_glBindFramebuffer( GL_READ_FRAMEBUFFER, x->gpu ? x->nv12Fbo : x->fbo );
    emscripten_glBindBuffer( GL_PIXEL_PACK_BUFFER, x->pbo[ slot ] );
    if ( x->gpu )
        emscripten_glReadPixels( 0, 0, x->job.width / 4, x->job.height * 3 / 2, GL_RGBA, GL_UNSIGNED_BYTE, nullptr );
    else
        emscripten_glReadPixels( 0, 0, x->job.width, x->job.height, GL_RGBA, GL_UNSIGNED_BYTE, nullptr );
    emscripten_glBindBuffer( GL_PIXEL_PACK_BUFFER, 0 );
    ++x->read;
    if ( x->read - x->written >= kRing )
        WriteOldest( *x );
    if ( x->read % 6 == 0 || x->read == x->total )
        Post( "_video", "{\"phase\":\"recording\",\"done\":" + std::to_string( x->read ) + ",\"total\":" + std::to_string( x->total ) + "}" );
    tSysTimeHoldStep( step );
    return true;
}

//! the game's own size, frame and clock again
void Restore( Export & x )
{
    sr_videoFrame = nullptr;
    tSysTimeHold( false );
    if ( x.pbo[0] )
        emscripten_glDeleteBuffers( kRing, x.pbo );
    if ( x.fbo )
        emscripten_glDeleteFramebuffers( 1, &x.fbo );
    if ( x.color )
        emscripten_glDeleteTextures( 1, &x.color );
    if ( x.nv12Fbo )
        emscripten_glDeleteFramebuffers( 1, &x.nv12Fbo );
    if ( x.nv12Color )
        emscripten_glDeleteRenderbuffers( 1, &x.nv12Color );
    if ( x.markTexture )
        emscripten_glDeleteTextures( 1, &x.markTexture );
    sr_screenWidth = x.width0;
    sr_screenHeight = x.height0;
    if ( x.direct0 )
        sr_GLES2FrameSetDirect( true );
    sr_GLES2FrameSetup( sr_screenWidth, sr_screenHeight, sr_GLES2FrameSamples() );
    gReplay::Pause();
}

//! the end of a video: its file finished or gone, the page told
void End()
{
    Export & x = *s_x;
    if ( !x.failed && !x.cancelled )
    {
        while ( x.written < x.read && !x.failed )
            WriteOldest( x );
    }
    Restore( x );
    double const took = std::chrono::duration< double >( Clock::now() - x.started ).count();
    std::string error;
    if ( !x.failed && !x.cancelled && x.writer && !x.writer->Finish( error ) )
    {
        x.failed = true;
        x.why = error;
    }
    if ( x.failed || x.cancelled )
    {
        if ( x.writer )
            x.writer->Abort();
        std::remove( x.path.c_str() );
        printf( "NATIVE: video %s after %d of %d frames (%.1f s)%s%s\n", x.cancelled ? "cancelled" : "failed", x.written, x.total, took,
                x.failed ? ": " : "", x.failed ? x.why.c_str() : "" );
        Post( "_video", x.cancelled ? std::string( "{\"phase\":\"cancelled\"}" ) : nlohmann::json( { { "phase", "failed" }, { "why", x.why } } ).dump() );
    }
    else
    {
        std::ifstream file( x.path, std::ios::binary | std::ios::ate );
        long long const bytes = file ? static_cast< long long >( file.tellg() ) : 0;
        printf( "NATIVE: video %dx%d, %d frames, %d bit/s: %lld bytes in %.1f s (%.1f frames a second), %s\n", x.job.width, x.job.height, x.total, x.job.bitrate,
                bytes, took, took > 0 ? x.total / took : 0., x.writer ? x.writer->Name().c_str() : "still" );
        s_done = x.path;
        Post( "_video", nlohmann::json( { { "phase", "done" }, { "bytes", bytes }, { "encoder", x.writer ? x.writer->Name() : "still" }, { "seconds", took } } ).dump() );
    }
    fflush( stdout );
    s_x.reset();
}

// the answers of Probe, by the size and rate asked
std::map< std::string, bool > s_can;

// a size Probe has no answer for yet
struct ProbeSize
{
    std::string key;
    int w, h, bitrate;
    bool hardwareOnly;
};

// Probe's encoders are opened on a thread of their own: each takes up to a second, and the Settings sheet asks as it
// opens, also in a game. The thread's answers wait in found until the frame (ProbeFrame) takes them. The thread is
// detached and can still run when the game quits: what it uses is never destroyed
struct ProbeShared
{
    std::mutex mutex;
    bool running = false;                  //!< a thread asks the encoders
    bool done = false;                     //!< and has finished: its answers are in found
    std::map< std::string, bool > found;
};
ProbeShared & s_probe = *new ProbeShared;
std::string s_probeAsked;                  //!< the sizes the page asked for last, answered when all are known

std::string ProbeKey( int w, int h, int bitrate, bool hardwareOnly )
{
    return std::to_string( w ) + "x" + std::to_string( h ) + "@" + std::to_string( bitrate ) + ( hardwareOnly ? "h" : "" );
}

void ProbeRun( std::vector< ProbeSize > sizes )
{
    std::map< std::string, bool > found;
    for ( ProbeSize const & s : sizes )
        found[ s.key ] = gVideoEncoderCan( s.w, s.h, 60, s.bitrate, s.hardwareOnly );
    std::lock_guard< std::mutex > lock( s_probe.mutex );
    s_probe.found = found;
    s_probe.done = true;
}

// the thread's answers into s_can, then the page's last question again: answered now, or a thread for what is new
void ProbeFrame()
{
    {
        std::lock_guard< std::mutex > lock( s_probe.mutex );
        if ( !s_probe.done )
            return;
        for ( auto const & found : s_probe.found )
            s_can[ found.first ] = found.second;
        s_probe.found.clear();
        s_probe.done = false;
        s_probe.running = false;
    }
    gVideoExport::Probe( s_probeAsked );
}
}

void gVideoExport::SetSink( void ( *post )( char const * type, std::string const & json ) )
{
    s_post = post;
}

void gVideoExport::Probe( std::string const & sizesJson )
{
    s_probeAsked = sizesJson;
    nlohmann::json const sizes = nlohmann::json::parse( sizesJson, nullptr, false );
    nlohmann::json out = nlohmann::json::object();
    std::vector< ProbeSize > unknown;
    if ( sizes.is_array() )
        for ( auto const & s : sizes )
        {
            if ( !s.is_object() || !s.contains( "res" ) || !s["res"].is_string() )
                continue;
            int const w = s.value( "w", 0 ), h = s.value( "h", 0 ), bitrate = s.value( "bitrate", 0 );
            bool const hardwareOnly = s.value( "hardwareOnly", false );
            std::string const key = ProbeKey( w, h, bitrate, hardwareOnly );
            if ( w <= 0 || h <= 0 || bitrate <= 0 )
                s_can[ key ] = false;
            auto const known = s_can.find( key );
            if ( known != s_can.end() )
                out[ s["res"].get< std::string >() ] = known->second;
            else
                unknown.push_back( ProbeSize{ key, w, h, bitrate, hardwareOnly } );
        }
    // the answer when every size is known; else the thread asks the encoders, and ProbeFrame answers
    if ( unknown.empty() )
    {
        Post( "_videoSupport", out.dump() );
        return;
    }
    std::lock_guard< std::mutex > lock( s_probe.mutex );
    if ( s_probe.running )
        return;
    s_probe.running = true;
    std::thread( ProbeRun, unknown ).detach();
}

bool gVideoExport::Start( gVideoJob const & job, std::string & error )
{
    if ( s_x )
    {
        error = "a video is being made";
        return false;
    }
    if ( !gReplay::Active() )
    {
        error = "no replay";
        return false;
    }
    // the length also refuses NaN; the frame rate is a step of 1/fps (0: no step, a huge one: no end)
    if ( job.width < 16 || job.height < 16 || job.width > 4096 || job.height > 4096 || ( job.width | job.height ) & 1 || ( job.bitrate <= 0 && !job.still ) ||
         !( job.seconds > 0 && job.seconds <= 120 ) || job.fps < 1 || job.fps > 120 )
    {
        error = "bad size, rate or length";
        return false;
    }
    if ( !job.mark.empty() && job.mark.size() != size_t( job.markWidth ) * job.markHeight * 4 )
    {
        error = "bad watermark";
        return false;
    }
    std::unique_ptr< Export > x( new Export );
    x->job = job;
    x->total = std::max( 1, int( std::lround( job.seconds * job.fps ) ) );
    if ( !job.still )
    {
        x->writer.reset( gVideoEncoderCreate() );
        if ( !x->writer )
        {
            error = "no video writer on this system";
            return false;
        }
    }
    // a new video replaces the last one the page did not save
    x->path = job.path.empty() ? Path() : job.path;
    std::remove( x->path.c_str() );
    s_done.clear();
    gVideoSpec spec;
    spec.width = job.width;
    spec.height = job.height;
    spec.fps = job.fps;
    spec.bitrate = job.bitrate;
    if ( x->writer && !x->writer->Open( x->path, spec, error ) )
        return false;

    // the video's framebuffer (a texture, for the NV12 pass) and the pixel buffers
    emscripten_glGenFramebuffers( 1, &x->fbo );
    emscripten_glGenTextures( 1, &x->color );
    emscripten_glBindTexture( GL_TEXTURE_2D, x->color );
    emscripten_glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA, job.width, job.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr );
    emscripten_glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
    emscripten_glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
    emscripten_glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
    emscripten_glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
    emscripten_glBindTexture( GL_TEXTURE_2D, 0 );
    emscripten_glBindFramebuffer( GL_FRAMEBUFFER, x->fbo );
    emscripten_glFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, x->color, 0 );
    bool complete = emscripten_glCheckFramebufferStatus( GL_FRAMEBUFFER ) == GL_FRAMEBUFFER_COMPLETE;
    // the NV12 pass's target: four bytes a texel
    char const * mode = getenv( "RC_VIDEO_NV12" );
    x->gpu = job.width % 4 == 0 && !( mode && !strcmp( mode, "cpu" ) ) && !job.still;
    if ( x->gpu )
    {
        emscripten_glGenFramebuffers( 1, &x->nv12Fbo );
        emscripten_glGenRenderbuffers( 1, &x->nv12Color );
        emscripten_glBindRenderbuffer( GL_RENDERBUFFER, x->nv12Color );
        emscripten_glRenderbufferStorage( GL_RENDERBUFFER, GL_RGBA8, job.width / 4, job.height * 3 / 2 );
        emscripten_glBindRenderbuffer( GL_RENDERBUFFER, 0 );
        emscripten_glBindFramebuffer( GL_FRAMEBUFFER, x->nv12Fbo );
        emscripten_glFramebufferRenderbuffer( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, x->nv12Color );
        x->gpu = emscripten_glCheckFramebufferStatus( GL_FRAMEBUFFER ) == GL_FRAMEBUFFER_COMPLETE;
        // the watermark as the layer's overlay: a whole frame of BGRA, premultiplied, top row first
        if ( x->gpu && !job.mark.empty() )
        {
            std::vector< uint8_t > full( size_t( job.width ) * job.height * 4, 0 );
            for ( int my = 0; my < job.markHeight; ++my )
                for ( int mx = 0; mx < job.markWidth; ++mx )
                {
                    int const px = job.markX + mx, py = job.markY + my;
                    if ( px < 0 || py < 0 || px >= job.width || py >= job.height )
                        continue;
                    uint8_t const * m = &job.mark[ ( size_t( my ) * job.markWidth + mx ) * 4 ];
                    uint8_t * d = &full[ ( size_t( py ) * job.width + px ) * 4 ];
                    d[0] = uint8_t( ( m[2] * m[3] + 127 ) / 255 );
                    d[1] = uint8_t( ( m[1] * m[3] + 127 ) / 255 );
                    d[2] = uint8_t( ( m[0] * m[3] + 127 ) / 255 );
                    d[3] = m[3];
                }
            x->markTexture = sr_GLES2OverlayUpload( 0, &full[0], job.width, job.height, 0, 0, true );
        }
    }
    emscripten_glGenBuffers( kRing, x->pbo );
    for ( int i = 0; i < kRing; ++i )
    {
        emscripten_glBindBuffer( GL_PIXEL_PACK_BUFFER, x->pbo[i] );
        emscripten_glBufferData( GL_PIXEL_PACK_BUFFER, GLsizeiptr( job.width ) * job.height * 4, nullptr, GL_STREAM_READ );
    }
    emscripten_glBindBuffer( GL_PIXEL_PACK_BUFFER, 0 );
    x->nv12.resize( size_t( job.width ) * job.height * 3 / 2 );

    // the game at the video's size, into its offscreen frame (never direct: that frame has the finished picture)
    x->width0 = sr_screenWidth;
    x->height0 = sr_screenHeight;
    x->direct0 = sr_GLES2FrameDirect;
    sr_GLES2FrameSetDirect( false );
    sr_screenWidth = job.width;
    sr_screenHeight = job.height;
    sr_GLES2FrameSetup( job.width, job.height, sr_GLES2FrameSamples() );
    if ( !complete || emscripten_glGetError() != GL_NO_ERROR )
    {
        Restore( *x );
        if ( x->writer )
            x->writer->Abort();
        std::remove( x->path.c_str() );
        error = "no framebuffer of that size";
        return false;
    }

    // the replay at the window's start, on a held clock
    gReplay::Pause();
    gReplay::Speed( 1 );
    gReplay::Seek( job.from );
    tSysTimeHold( true );
    x->started = x->lastFrame = Clock::now();
    printf( "NATIVE: video %dx%d at %d fps, %d bit/s, %.2f s from %.2f: %s, NV12 on the %s\n", job.width, job.height, job.fps, job.bitrate, job.seconds, job.from,
            x->writer ? x->writer->Name().c_str() : "a still", x->gpu ? "GPU" : "CPU" );
    fflush( stdout );
    s_x = std::move( x );
    sr_videoFrame = &VideoFrame;
    Post( "_video", "{\"phase\":\"recording\",\"done\":0,\"total\":" + std::to_string( s_x->total ) + "}" );
    return true;
}

void gVideoExport::Cancel()
{
    if ( !s_x )
        return;
    s_x->cancelled = true;
    End();
}

bool gVideoExport::Running()
{
    return !!s_x;
}

void gVideoExport::Frame()
{
    ProbeFrame();
    if ( !s_x )
        return;
    Export & x = *s_x;
    if ( !x.failed && std::chrono::duration< double >( Clock::now() - x.lastFrame ).count() > kStall )
    {
        x.failed = true;
        x.why = "no frame for " + std::to_string( int( kStall ) ) + " s";
    }
    // the replay went away under it
    if ( !x.failed && !gReplay::Active() )
    {
        x.failed = true;
        x.why = "the replay closed";
    }
    if ( x.failed || x.read >= x.total )
        End();
}

void gVideoExport::Save( std::string const & name )
{
    if ( s_done.empty() || s_x )
    {
        Post( "_videoSaved", "{\"result\":\"failed\"}" );
        return;
    }
    std::string chosen;
#ifdef AA_DESKTOP_TEST_BUILD
    if ( s_testSaveFolder.Len() > 1 )
        chosen = std::string( static_cast< char const * >( s_testSaveFolder ) ) + "/" + name;
    else
#endif
    if ( !gPageHostSaveFile( name, chosen ) )
    {
        Post( "_videoSaved", "{\"result\":\"cancelled\"}" );
        return;
    }
    if ( !gPageHostMoveFile( s_done, chosen ) )
    {
        printf( "NATIVE: video: could not move the file to the chosen place\n" );
        fflush( stdout );
        Post( "_videoSaved", "{\"result\":\"failed\"}" );
        return;
    }
    s_done.clear();
    Post( "_videoSaved", "{\"result\":\"saved\"}" );
}

#endif
