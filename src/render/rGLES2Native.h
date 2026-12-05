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

// rGLES2Native.h: rGLES2.cpp outside the browser (AA_GLES2 without __EMSCRIPTEN__).
// In the browser the layer reaches the real GLES2 entry points through
// Emscripten's emscripten_gl* aliases (webgl/webgl1.h), because it defines the gl*
// names the game calls itself. A native build has the same clash with the driver's
// gl* symbols, so the emscripten_gl* names become function pointers here, loaded
// from the driver once a GLES 3 context is current (sr_GLES2LoadNative, with
// SDL_GL_GetProcAddress or eglGetProcAddress): the layer's code is the same on both.

#ifndef ArmageTron_rGLES2Native_H
#define ArmageTron_rGLES2Native_H

#ifndef __EMSCRIPTEN__

#include <GLES2/gl2.h>

// every real entry point the layer calls: X( name, return type, parameters )
#define RGLES2_NATIVE_ENTRY_POINTS( X ) \
    X( ActiveTexture, void, ( GLenum ) ) \
    X( AttachShader, void, ( GLuint, GLuint ) ) \
    X( BindAttribLocation, void, ( GLuint, GLuint, GLchar const * ) ) \
    X( BindBuffer, void, ( GLenum, GLuint ) ) \
    X( BindFramebuffer, void, ( GLenum, GLuint ) ) \
    X( BindRenderbuffer, void, ( GLenum, GLuint ) ) \
    X( BindTexture, void, ( GLenum, GLuint ) ) \
    X( BlendFunc, void, ( GLenum, GLenum ) ) \
    X( BlitFramebuffer, void, ( GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum ) ) \
    X( BufferData, void, ( GLenum, GLsizeiptr, void const *, GLenum ) ) \
    X( CheckFramebufferStatus, GLenum, ( GLenum ) ) \
    X( Clear, void, ( GLbitfield ) ) \
    X( ClearColor, void, ( GLfloat, GLfloat, GLfloat, GLfloat ) ) \
    X( ColorMask, void, ( GLboolean, GLboolean, GLboolean, GLboolean ) ) \
    X( CompileShader, void, ( GLuint ) ) \
    X( CopyTexSubImage2D, void, ( GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei ) ) \
    X( CreateProgram, GLuint, ( void ) ) \
    X( CreateShader, GLuint, ( GLenum ) ) \
    X( CullFace, void, ( GLenum ) ) \
    X( DeleteBuffers, void, ( GLsizei, GLuint const * ) ) \
    X( DeleteFramebuffers, void, ( GLsizei, GLuint const * ) ) \
    X( DeleteProgram, void, ( GLuint ) ) \
    X( DeleteRenderbuffers, void, ( GLsizei, GLuint const * ) ) \
    X( DeleteShader, void, ( GLuint ) ) \
    X( DeleteTextures, void, ( GLsizei, GLuint const * ) ) \
    X( DepthFunc, void, ( GLenum ) ) \
    X( DepthMask, void, ( GLboolean ) ) \
    X( Disable, void, ( GLenum ) ) \
    X( DisableVertexAttribArray, void, ( GLuint ) ) \
    X( DrawArrays, void, ( GLenum, GLint, GLsizei ) ) \
    X( DrawElements, void, ( GLenum, GLsizei, GLenum, void const * ) ) \
    X( Enable, void, ( GLenum ) ) \
    X( EnableVertexAttribArray, void, ( GLuint ) ) \
    X( Flush, void, ( void ) ) \
    X( FramebufferRenderbuffer, void, ( GLenum, GLenum, GLenum, GLuint ) ) \
    X( FramebufferTexture2D, void, ( GLenum, GLenum, GLenum, GLuint, GLint ) ) \
    X( FrontFace, void, ( GLenum ) ) \
    X( GenBuffers, void, ( GLsizei, GLuint * ) ) \
    X( GenFramebuffers, void, ( GLsizei, GLuint * ) ) \
    X( GenRenderbuffers, void, ( GLsizei, GLuint * ) ) \
    X( GenTextures, void, ( GLsizei, GLuint * ) ) \
    X( GenerateMipmap, void, ( GLenum ) ) \
    X( GetError, GLenum, ( void ) ) \
    X( GetFloatv, void, ( GLenum, GLfloat * ) ) \
    X( GetFramebufferAttachmentParameteriv, void, ( GLenum, GLenum, GLenum, GLint * ) ) \
    X( GetIntegerv, void, ( GLenum, GLint * ) ) \
    X( GetProgramInfoLog, void, ( GLuint, GLsizei, GLsizei *, GLchar * ) ) \
    X( GetProgramiv, void, ( GLuint, GLenum, GLint * ) ) \
    X( GetShaderInfoLog, void, ( GLuint, GLsizei, GLsizei *, GLchar * ) ) \
    X( GetShaderiv, void, ( GLuint, GLenum, GLint * ) ) \
    X( GetString, GLubyte const *, ( GLenum ) ) \
    X( GetUniformLocation, GLint, ( GLuint, GLchar const * ) ) \
    X( IsEnabled, GLboolean, ( GLenum ) ) \
    X( LineWidth, void, ( GLfloat ) ) \
    X( LinkProgram, void, ( GLuint ) ) \
    X( MapBufferRange, void *, ( GLenum, GLintptr, GLsizeiptr, GLbitfield ) ) \
    X( BufferSubData, void, ( GLenum, GLintptr, GLsizeiptr, void const * ) ) \
    X( PixelStorei, void, ( GLenum, GLint ) ) \
    X( PolygonOffset, void, ( GLfloat, GLfloat ) ) \
    X( ReadPixels, void, ( GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void * ) ) \
    X( RenderbufferStorage, void, ( GLenum, GLenum, GLsizei, GLsizei ) ) \
    X( RenderbufferStorageMultisample, void, ( GLenum, GLsizei, GLenum, GLsizei, GLsizei ) ) \
    X( ShaderSource, void, ( GLuint, GLsizei, GLchar const * const *, GLint const * ) ) \
    X( TexImage2D, void, ( GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, void const * ) ) \
    X( TexSubImage2D, void, ( GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void const * ) ) \
    X( TexParameteri, void, ( GLenum, GLenum, GLint ) ) \
    X( Uniform1f, void, ( GLint, GLfloat ) ) \
    X( UnmapBuffer, GLboolean, ( GLenum ) ) \
    X( Uniform1fv, void, ( GLint, GLsizei, GLfloat const * ) ) \
    X( Uniform1i, void, ( GLint, GLint ) ) \
    X( Uniform2f, void, ( GLint, GLfloat, GLfloat ) ) \
    X( Uniform2fv, void, ( GLint, GLsizei, GLfloat const * ) ) \
    X( Uniform3fv, void, ( GLint, GLsizei, GLfloat const * ) ) \
    X( Uniform4fv, void, ( GLint, GLsizei, GLfloat const * ) ) \
    X( UniformMatrix4fv, void, ( GLint, GLsizei, GLboolean, GLfloat const * ) ) \
    X( UseProgram, void, ( GLuint ) ) \
    X( VertexAttrib4f, void, ( GLuint, GLfloat, GLfloat, GLfloat, GLfloat ) ) \
    X( VertexAttribPointer, void, ( GLuint, GLint, GLenum, GLboolean, GLsizei, void const * ) ) \
    X( Viewport, void, ( GLint, GLint, GLsizei, GLsizei ) )

#define RGLES2_NATIVE_DECLARE( name, ret, params ) extern ret ( GL_APIENTRY * emscripten_gl##name ) params;
RGLES2_NATIVE_ENTRY_POINTS( RGLES2_NATIVE_DECLARE )
#undef RGLES2_NATIVE_DECLARE

//! load the entry points from the current context's driver; false (and the name of
//! the first one missing printed) when one is not there
bool sr_GLES2LoadNative( void * ( *getProcAddress )( char const * name ) );

// the offscreen frame (rGLES2Frame.cpp): set up / resized with the window, presented into
// the window's framebuffer before every swap, read back for a screenshot
void sr_GLES2FrameSetup( int width, int height, int samples );
//! the window's framebuffer kept linear (rGLES2Frame.cpp): call once with a new context current
void sr_GLES2FrameWindowLinear();
int sr_GLES2FrameSamples();
void sr_GLES2FramePresent( GLuint window );
//! the next presented frame, finished, into rgba (width * height * 4, bottom row first) during
//! its present (a read after the swap finds a cleared frame without MSAA)
void sr_GLES2FrameCaptureNext( void * rgba, int width, int height );
//! direct (the COMPETITIVE look tier): no offscreen frame, the game draws straight into the
//! window's back buffer (no MSAA, bloom or depth of field), swap interval 0; MAX_FPS caps it as every tier
//! (rScreen.cpp, rSysdep.cpp). Set it with sr_GLES2FrameSetDirect (gLook.cpp, NATIVE_FRAME_DIRECT).
extern bool sr_GLES2FrameDirect;
void sr_GLES2FrameSetDirect( bool direct );
//! the end of a frame that is swapped right after: as glFlush, without the driver's flush
void sr_GLES2EndFrameNoFlush();

#endif // __EMSCRIPTEN__

#endif
