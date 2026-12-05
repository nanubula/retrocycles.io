/*

*************************************************************************

ArmageTron -- Just another Tron Lightcycle Game in 3D.
Copyright (C) 2026  Armagetron Advanced Team (http://sourceforge.net/projects/armagetronad/)

**************************************************************************

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

***************************************************************************

*/

// rGLES2Frame.cpp: the frame rGLES2.cpp draws into outside the browser (AA_GLES2 without
// __EMSCRIPTEN__), what web/wasm/sdl_shim.cpp does in the browser: the game
// draws into an offscreen RGBA8 frame (with a multisampled twin when samples are asked
// for), and sr_GLES2FramePresent resolves it, adds the bloom and the depth of field
// (both need the frame's colour and depth as a texture/renderbuffer pair, which the
// window's own framebuffer does not offer) and copies it into the window's framebuffer
// with one blit. rScreen.cpp sets it up with the context, rSysdep.cpp presents it before
// every swap. The COMPETITIVE look tier (sr_GLES2FrameDirect) has no offscreen frame: the
// game draws straight into the window's back buffer.

#if defined( AA_GLES2 ) && !defined( __EMSCRIPTEN__ )

#include "rGLES2Native.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

// the layer's post processing (rGLES2.cpp)
bool sr_GLES2BloomPending();
void sr_GLES2Bloom( GLuint target, GLuint depth, int width, int height );
bool sr_GLES2DepthOfFieldPending();
void sr_GLES2DepthOfField( GLuint target, int width, int height );

#ifndef GL_READ_FRAMEBUFFER
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#endif
#ifndef GL_RGBA8
#define GL_RGBA8 0x8058
#endif
#ifndef GL_DEPTH_COMPONENT24
#define GL_DEPTH_COMPONENT24 0x81A6
#endif
#ifndef GL_MAX_SAMPLES
#define GL_MAX_SAMPLES 0x8D57
#endif

namespace
{
bool s_ok = true;              // false: no offscreen frame, the game draws into the window
GLuint s_frameFbo = 0, s_frameColor = 0, s_frameDepth = 0;
int s_width = 0, s_height = 0;
GLuint s_msFbo = 0, s_msColor = 0, s_msDepth = 0;
int s_samples = 0, s_maxSamples = -1;

void DeleteMultisample()
{
    if ( !s_msFbo )
        return;
    emscripten_glDeleteFramebuffers( 1, &s_msFbo );
    emscripten_glDeleteRenderbuffers( 1, &s_msColor );
    emscripten_glDeleteRenderbuffers( 1, &s_msDepth );
    s_msFbo = s_msColor = s_msDepth = 0;
    s_samples = 0;
}

void UpdateMultisample( int samples )
{
    if ( s_maxSamples < 0 )
        emscripten_glGetIntegerv( GL_MAX_SAMPLES, &s_maxSamples );
    if ( samples > s_maxSamples )
        samples = s_maxSamples;
    if ( samples <= 0 )
    {
        DeleteMultisample();
        return;
    }
    if ( !s_msFbo )
    {
        emscripten_glGenFramebuffers( 1, &s_msFbo );
        emscripten_glGenRenderbuffers( 1, &s_msColor );
        emscripten_glGenRenderbuffers( 1, &s_msDepth );
    }
    s_samples = samples;
    emscripten_glBindRenderbuffer( GL_RENDERBUFFER, s_msColor );
    emscripten_glRenderbufferStorageMultisample( GL_RENDERBUFFER, samples, GL_RGBA8, s_width, s_height );
    emscripten_glBindRenderbuffer( GL_RENDERBUFFER, s_msDepth );
    emscripten_glRenderbufferStorageMultisample( GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, s_width, s_height );
    emscripten_glBindRenderbuffer( GL_RENDERBUFFER, 0 );
    emscripten_glBindFramebuffer( GL_FRAMEBUFFER, s_msFbo );
    emscripten_glFramebufferRenderbuffer( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, s_msColor );
    emscripten_glFramebufferRenderbuffer( GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, s_msDepth );
    if ( emscripten_glCheckFramebufferStatus( GL_FRAMEBUFFER ) != GL_FRAMEBUFFER_COMPLETE )
    {
        printf( "rGLES2: %d samples not supported, multisampling off.\n", samples );
        DeleteMultisample();
    }
}

//! the framebuffer the game draws into
GLuint DrawTarget()
{
    return s_msFbo ? s_msFbo : s_frameFbo;
}
}

/* The offscreen frame at the window's drawable size with `samples` (0: none); allocates on
   the first call and when the size or the samples change, and binds it for the game's
   drawing. Call with the context current. */
void sr_GLES2FrameSetup( int width, int height, int samples )
{
    if ( !s_ok || width <= 0 || height <= 0 )
        return;
    if ( sr_GLES2FrameDirect )
    {
        emscripten_glBindFramebuffer( GL_FRAMEBUFFER, 0 );
        return;
    }
    if ( s_frameFbo && width == s_width && height == s_height )
    {
        if ( samples != s_samples )
            UpdateMultisample( samples );
        emscripten_glBindFramebuffer( GL_FRAMEBUFFER, DrawTarget() );
        return;
    }
    if ( !s_frameFbo )
    {
        emscripten_glGenFramebuffers( 1, &s_frameFbo );
        emscripten_glGenRenderbuffers( 1, &s_frameColor );
        emscripten_glGenRenderbuffers( 1, &s_frameDepth );
    }
    s_width = width;
    s_height = height;
    emscripten_glBindRenderbuffer( GL_RENDERBUFFER, s_frameColor );
    emscripten_glRenderbufferStorage( GL_RENDERBUFFER, GL_RGBA8, width, height );
    emscripten_glBindRenderbuffer( GL_RENDERBUFFER, s_frameDepth );
    emscripten_glRenderbufferStorage( GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height );
    emscripten_glBindRenderbuffer( GL_RENDERBUFFER, 0 );
    emscripten_glBindFramebuffer( GL_FRAMEBUFFER, s_frameFbo );
    emscripten_glFramebufferRenderbuffer( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, s_frameColor );
    emscripten_glFramebufferRenderbuffer( GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, s_frameDepth );
    if ( emscripten_glCheckFramebufferStatus( GL_FRAMEBUFFER ) != GL_FRAMEBUFFER_COMPLETE )
    {
        printf( "rGLES2: offscreen frame incomplete, drawing into the window (no bloom, no depth of field).\n" );
        emscripten_glBindFramebuffer( GL_FRAMEBUFFER, 0 );
        emscripten_glDeleteFramebuffers( 1, &s_frameFbo );
        emscripten_glDeleteRenderbuffers( 1, &s_frameColor );
        emscripten_glDeleteRenderbuffers( 1, &s_frameDepth );
        s_frameFbo = s_frameColor = s_frameDepth = 0;
        DeleteMultisample();
        s_ok = false;
        return;
    }
    UpdateMultisample( samples );
    emscripten_glBindFramebuffer( GL_FRAMEBUFFER, DrawTarget() );
}

#ifndef GL_FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING
#define GL_FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING 0x8210
#endif
#ifndef GL_SRGB
#define GL_SRGB 0x8C40
#endif
#ifndef GL_FRAMEBUFFER_SRGB_EXT
#define GL_FRAMEBUFFER_SRGB_EXT 0x8DB9
#endif

/* The game's colours are already what the display shows (sRGB), as in the browser, whose WebGL canvas is never
   converted. A driver may give the context an sRGB window framebuffer (WGL picks the pixel format) and convert every
   write and every blit into it (an OpenGL ES context's default, EXT_sRGB_write_control): the frame came out lighter,
   the dark floor grey and the stands white. The conversion is turned off here.
   RC_GL_SRGB=1 asks SDL for an sRGB framebuffer (rScreen.cpp), to test this on a driver that does not pick one;
   RC_GL_SRGB=2 also turns the conversion on, as those drivers have it (the look without this fix). */
void sr_GLES2FrameWindowLinear()
{
    while ( emscripten_glGetError() != GL_NO_ERROR )
        ;
    emscripten_glBindFramebuffer( GL_FRAMEBUFFER, 0 );
    GLint encoding = 0;
    emscripten_glGetFramebufferAttachmentParameteriv( GL_FRAMEBUFFER, GL_BACK, GL_FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING, &encoding );
    GLenum const error = emscripten_glGetError();
    if ( error != GL_NO_ERROR || encoding != GL_SRGB )
    {
        printf( "rGLES2: the window's framebuffer is %s.\n", error != GL_NO_ERROR ? "of an unknown encoding" : "linear" );
        return;
    }
    char const * test = getenv( "RC_GL_SRGB" );
    if ( test && test[0] == '2' )
        emscripten_glEnable( GL_FRAMEBUFFER_SRGB_EXT );
    else
        emscripten_glDisable( GL_FRAMEBUFFER_SRGB_EXT );
    // no EXT_sRGB_write_control (the enum unknown): an OpenGL ES context converts always
    GLboolean const enabled = emscripten_glIsEnabled( GL_FRAMEBUFFER_SRGB_EXT );
    bool const converts = emscripten_glGetError() != GL_NO_ERROR || enabled;
    while ( emscripten_glGetError() != GL_NO_ERROR )
        ;
    printf( converts ? "rGLES2: the window's framebuffer is sRGB and converts what is drawn: the frame looks lighter.\n"
                     : "rGLES2: the window's framebuffer is sRGB, its conversion is off.\n" );
}

bool sr_GLES2FrameDirect = false;

/* Direct: the offscreen frame (and its multisampled twin) goes, the window's framebuffer is
   bound for the game's drawing and sr_GLES2FramePresent has nothing to do. Back from direct,
   the next sr_GLES2FrameSetup allocates the frame again (without samples: gLook.cpp applies
   BROWSER_MSAA again). Call with the context current. */
void sr_GLES2FrameSetDirect( bool direct )
{
    if ( direct == sr_GLES2FrameDirect )
        return;
    sr_GLES2FrameDirect = direct;
    if ( !direct || !s_frameFbo )
        return;
    emscripten_glBindFramebuffer( GL_FRAMEBUFFER, 0 );
    DeleteMultisample();
    emscripten_glDeleteFramebuffers( 1, &s_frameFbo );
    emscripten_glDeleteRenderbuffers( 1, &s_frameColor );
    emscripten_glDeleteRenderbuffers( 1, &s_frameDepth );
    s_frameFbo = s_frameColor = s_frameDepth = 0;
    s_width = s_height = 0;
}

//! the samples in use (0: none, or no offscreen frame)
int sr_GLES2FrameSamples()
{
    return s_ok ? s_samples : 0;
}

/* The finished frame into `window` (the window's framebuffer, 0 for SDL's): resolve, bloom,
   depth of field, one copy; then the offscreen frame is bound again for the next one. The
   batch must be flushed (rSysDep::SwapGL's glFlush). */
static void * s_captureNext = NULL;
static int s_captureWidth = 0, s_captureHeight = 0;

/* The next presented frame, finished (post processed), into rgba (width * height * 4 bytes,
   bottom row first), read in sr_GLES2FramePresent: the game clears the frame right after
   the swap, so a read after it finds it black unless a multisampled twin took the clear. */
void sr_GLES2FrameCaptureNext( void * rgba, int width, int height )
{
    s_captureNext = rgba;
    s_captureWidth = width;
    s_captureHeight = height;
}

//! the capture sr_GLES2FrameCaptureNext asked for, from the bound read framebuffer
static void Capture()
{
    if ( !s_captureNext )
        return;
    emscripten_glReadPixels( 0, 0, s_captureWidth, s_captureHeight, GL_RGBA, GL_UNSIGNED_BYTE, s_captureNext );
    s_captureNext = NULL;
}

void sr_GLES2FramePresent( GLuint window )
{
    if ( s_captureNext && ( sr_GLES2FrameDirect || !s_ok || !s_frameFbo ) )
    {
        // no offscreen frame: the back buffer, before the swap
        emscripten_glBindFramebuffer( GL_READ_FRAMEBUFFER, window );
        Capture();
    }
    if ( !s_ok || !s_frameFbo )
        return;
    bool const bloom = sr_GLES2BloomPending();
    bool const dof = sr_GLES2DepthOfFieldPending();
    if ( s_msFbo )
    {
        emscripten_glBindFramebuffer( GL_READ_FRAMEBUFFER, s_msFbo );
        emscripten_glBindFramebuffer( GL_DRAW_FRAMEBUFFER, s_frameFbo );
        emscripten_glBlitFramebuffer( 0, 0, s_width, s_height, 0, 0, s_width, s_height, GL_COLOR_BUFFER_BIT, GL_NEAREST );
        if ( bloom || dof )
            emscripten_glBlitFramebuffer( 0, 0, s_width, s_height, 0, 0, s_width, s_height, GL_DEPTH_BUFFER_BIT, GL_NEAREST );
    }
    if ( bloom )
        sr_GLES2Bloom( s_frameFbo, s_frameDepth, s_width, s_height );
    if ( dof )
        sr_GLES2DepthOfField( s_frameFbo, s_width, s_height );
    if ( s_captureNext )
    {
        emscripten_glBindFramebuffer( GL_READ_FRAMEBUFFER, s_frameFbo );
        Capture();
    }
    emscripten_glBindFramebuffer( GL_READ_FRAMEBUFFER, s_frameFbo );
    emscripten_glBindFramebuffer( GL_DRAW_FRAMEBUFFER, window );
    emscripten_glBlitFramebuffer( 0, 0, s_width, s_height, 0, 0, s_width, s_height, GL_COLOR_BUFFER_BIT, GL_NEAREST );
    emscripten_glBindFramebuffer( GL_FRAMEBUFFER, DrawTarget() );
}

#endif // AA_GLES2 && !__EMSCRIPTEN__
