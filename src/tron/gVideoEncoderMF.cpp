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

/* The clip video writer on Windows: Media Foundation's sink writer, H.264 High profile in MP4. With
   MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS the sink writer takes the GPU's encoder (NVENC, AMF, Quick Sync: a hardware
   MFT) where there is one that takes the type; if that fails at any step, a second writer without it takes Windows'
   own encoder. The frames come as NV12 in memory (gVideoExport.cpp converts them), so no colour converter runs between.
   BT.709, limited range, as browsers and players expect from H.264. The bitrate is a mean (variable, as the page's
   WebCodecs path), a keyframe every keyframeSeconds. The names the mingw-w64 headers lack: desktop/win/compat.
   Other systems: gVideoEncoderPipe.cpp. */

#include "gVideoEncoder.h"

#ifdef WIN32

#ifndef WINVER
#define WINVER 0x0A00
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <mftransform.h>
#include <codecapi.h>
#include "MediaFoundationExtras.h"

#include <cstdio>
#include <cstring>

namespace
{
template < class T > void SafeRelease( T *& p )
{
    if ( p )
        p->Release();
    p = nullptr;
}

std::wstring Widen( std::string const & s )
{
    int n = MultiByteToWideChar( CP_UTF8, 0, s.c_str(), -1, nullptr, 0 );
    std::wstring w( n > 0 ? n - 1 : 0, L'\0' );
    if ( n > 1 )
        MultiByteToWideChar( CP_UTF8, 0, s.c_str(), -1, &w[0], n );
    return w;
}

std::string Narrow( wchar_t const * w )
{
    int n = WideCharToMultiByte( CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr );
    std::string s( n > 0 ? n - 1 : 0, '\0' );
    if ( n > 1 )
        WideCharToMultiByte( CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr );
    return s;
}

std::string Hr( std::string const & what, HRESULT hr )
{
    char text[96];
    snprintf( text, sizeof( text ), " failed (0x%08lx)", static_cast< unsigned long >( hr ) );
    return what + text;
}

// Media Foundation, once for the process (MFShutdown would only matter at exit)
bool Started()
{
    static int state = 0;
    if ( state == 0 )
    {
        CoInitializeEx( nullptr, COINIT_APARTMENTTHREADED );
        state = SUCCEEDED( MFStartup( MF_VERSION, MFSTARTUP_FULL ) ) ? 1 : -1;
    }
    return state > 0;
}

// the video's colour: BT.709, limited range (what gVideoExport.cpp writes)
HRESULT VideoType( IMFMediaType * type, GUID const & subtype, gVideoSpec const & spec )
{
    HRESULT hr = type->SetGUID( MF_MT_MAJOR_TYPE, MFMediaType_Video );
    if ( SUCCEEDED( hr ) ) hr = type->SetGUID( MF_MT_SUBTYPE, subtype );
    if ( SUCCEEDED( hr ) ) hr = type->SetUINT32( MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive );
    if ( SUCCEEDED( hr ) ) hr = MFSetAttributeSize( type, MF_MT_FRAME_SIZE, spec.width, spec.height );
    if ( SUCCEEDED( hr ) ) hr = MFSetAttributeRatio( type, MF_MT_FRAME_RATE, spec.fps, 1 );
    if ( SUCCEEDED( hr ) ) hr = MFSetAttributeRatio( type, MF_MT_PIXEL_ASPECT_RATIO, 1, 1 );
    if ( SUCCEEDED( hr ) ) hr = type->SetUINT32( MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709 );
    if ( SUCCEEDED( hr ) ) hr = type->SetUINT32( MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709 );
    if ( SUCCEEDED( hr ) ) hr = type->SetUINT32( MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709 );
    if ( SUCCEEDED( hr ) ) hr = type->SetUINT32( MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235 );
    return hr;
}

class gVideoEncoderMF : public gVideoEncoder
{
public:
    ~gVideoEncoderMF() override { Abort(); }

    bool Open( std::string const & path, gVideoSpec const & spec, std::string & error ) override
    {
        Abort();
        if ( !Started() )
        {
            error = "Media Foundation did not start";
            return false;
        }
        if ( spec.width <= 0 || spec.height <= 0 || ( spec.width | spec.height ) & 1 || spec.fps <= 0 || spec.bitrate <= 0 )
        {
            error = "bad video size or rate";
            return false;
        }
        spec_ = spec;
        // the GPU's encoder first; any refusal on the way: Windows' own
        std::string hwError;
        if ( OpenWith( path, true, hwError ) )
            return true;
        Abort();
        DeleteFileW( Widen( path ).c_str() );
        if ( OpenWith( path, false, error ) )
        {
            printf( "NATIVE: video: no hardware encoder (%s), Windows' own\n", hwError.c_str() );
            fflush( stdout );
            return true;
        }
        Abort();
        error += " (hardware: " + hwError + ")";
        return false;
    }

    bool AddFrame( uint8_t const * nv12, int64_t frame, std::string & error ) override
    {
        if ( !writer_ )
        {
            error = "no file";
            return false;
        }
        DWORD const size = DWORD( spec_.width ) * spec_.height * 3 / 2;
        IMFMediaBuffer * buffer = nullptr;
        IMFSample * sample = nullptr;
        HRESULT hr = MFCreateMemoryBuffer( size, &buffer );
        BYTE * data = nullptr;
        if ( SUCCEEDED( hr ) ) hr = buffer->Lock( &data, nullptr, nullptr );
        if ( SUCCEEDED( hr ) )
        {
            memcpy( data, nv12, size );
            buffer->Unlock();
            hr = buffer->SetCurrentLength( size );
        }
        if ( SUCCEEDED( hr ) ) hr = MFCreateSample( &sample );
        if ( SUCCEEDED( hr ) ) hr = sample->AddBuffer( buffer );
        // 100 ns units; each time from the frame's number, so no rounding adds up
        if ( SUCCEEDED( hr ) ) hr = sample->SetSampleTime( frame * 10000000LL / spec_.fps );
        if ( SUCCEEDED( hr ) ) hr = sample->SetSampleDuration( ( frame + 1 ) * 10000000LL / spec_.fps - frame * 10000000LL / spec_.fps );
        if ( SUCCEEDED( hr ) ) hr = writer_->WriteSample( videoStream_, sample );
        SafeRelease( sample );
        SafeRelease( buffer );
        if ( FAILED( hr ) )
        {
            error = Hr( "WriteSample", hr );
            return false;
        }
        return true;
    }

    bool AddAudio( int16_t const *, int, std::string & error ) override
    {
        // the AAC stream's slot (gVideoSpec::audio): no sound source yet
        error = "this file has no sound track";
        return false;
    }

    bool Finish( std::string & error ) override
    {
        if ( !writer_ )
        {
            error = "no file";
            return false;
        }
        HRESULT const hr = writer_->Finalize();
        SafeRelease( writer_ );
        if ( FAILED( hr ) )
        {
            error = Hr( "Finalize", hr );
            return false;
        }
        return true;
    }

    void Abort() override
    {
        SafeRelease( writer_ );
    }

    std::string Name() const override
    {
        return name_;
    }

    bool Hardware() const
    {
        return hardware_;
    }

private:
    bool OpenWith( std::string const & path, bool hardware, std::string & error )
    {
        IMFAttributes * attributes = nullptr;
        IMFMediaType * out = nullptr, * in = nullptr;
        IMFAttributes * encoding = nullptr;
        HRESULT hr = MFCreateAttributes( &attributes, 3 );
        if ( SUCCEEDED( hr ) ) hr = attributes->SetUINT32( aaMF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, hardware ? TRUE : FALSE );
        if ( SUCCEEDED( hr ) ) hr = attributes->SetGUID( aaMF_TRANSCODE_CONTAINERTYPE, aaMFTranscodeContainerType_MPEG4 );
        if ( SUCCEEDED( hr ) ) hr = MFCreateSinkWriterFromURL( Widen( path ).c_str(), nullptr, attributes, &writer_ );
        if ( FAILED( hr ) )
            error = Hr( "the MP4 file", hr );

        // the stream: H.264 High
        if ( SUCCEEDED( hr ) ) hr = MFCreateMediaType( &out );
        if ( SUCCEEDED( hr ) ) hr = VideoType( out, MFVideoFormat_H264, spec_ );
        if ( SUCCEEDED( hr ) ) hr = out->SetUINT32( MF_MT_AVG_BITRATE, UINT32( spec_.bitrate ) );
        if ( SUCCEEDED( hr ) ) hr = out->SetUINT32( MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High );
        if ( SUCCEEDED( hr ) && FAILED( hr = writer_->AddStream( out, &videoStream_ ) ) )
            error = Hr( "the H.264 stream", hr );

        // what goes in: NV12, rows of width bytes
        if ( SUCCEEDED( hr ) ) hr = MFCreateMediaType( &in );
        if ( SUCCEEDED( hr ) ) hr = VideoType( in, MFVideoFormat_NV12, spec_ );
        if ( SUCCEEDED( hr ) ) hr = in->SetUINT32( MF_MT_DEFAULT_STRIDE, UINT32( spec_.width ) );
        // the encoder's settings: a mean bitrate, peaks up to half again, a keyframe every keyframeSeconds
        if ( SUCCEEDED( hr ) ) hr = MFCreateAttributes( &encoding, 5 );
        if ( SUCCEEDED( hr ) ) hr = encoding->SetUINT32( aaCODECAPI_AVEncCommonRateControlMode, eAVEncCommonRateControlMode_UnconstrainedVBR );
        if ( SUCCEEDED( hr ) ) hr = encoding->SetUINT32( aaCODECAPI_AVEncCommonMeanBitRate, UINT32( spec_.bitrate ) );
        if ( SUCCEEDED( hr ) ) hr = encoding->SetUINT32( aaCODECAPI_AVEncMPVGOPSize, UINT32( spec_.fps * spec_.keyframeSeconds ) );
        if ( SUCCEEDED( hr ) ) hr = encoding->SetUINT32( aaCODECAPI_AVEncCommonQualityVsSpeed, 70 );
        if ( SUCCEEDED( hr ) && FAILED( hr = writer_->SetInputMediaType( videoStream_, in, encoding ) ) )
            error = Hr( "the encoder for NV12 " + std::to_string( spec_.width ) + "x" + std::to_string( spec_.height ) + " at this rate", hr );
        if ( SUCCEEDED( hr ) && FAILED( hr = writer_->BeginWriting() ) )
            error = Hr( "BeginWriting", hr );
        SafeRelease( encoding );
        SafeRelease( in );
        SafeRelease( out );
        SafeRelease( attributes );
        if ( FAILED( hr ) )
            return false;
        Describe();
        // asked for the GPU's encoder: one that is not counts as a refusal (the second try names Windows' own)
        if ( hardware && !hardware_ )
        {
            error = "the encoder chosen is not the GPU's (" + name_ + ")";
            return false;
        }
        return true;
    }

    // the encoder the sink writer put in the stream, by name, and whether it is the GPU's
    void Describe()
    {
        name_ = "H.264 encoder";
        hardware_ = false;
        aaIMFSinkWriterEx * ex = nullptr;
        if ( FAILED( writer_->QueryInterface( aaIID_IMFSinkWriterEx, reinterpret_cast< void ** >( &ex ) ) ) || !ex )
            return;
        for ( DWORD i = 0;; ++i )
        {
            GUID category;
            IMFTransform * transform = nullptr;
            if ( FAILED( ex->GetTransformForStream( videoStream_, i, &category, &transform ) ) || !transform )
                break;
            IMFAttributes * a = nullptr;
            if ( category == MFT_CATEGORY_VIDEO_ENCODER && SUCCEEDED( transform->GetAttributes( &a ) ) && a )
            {
                wchar_t * text = nullptr;
                UINT32 length = 0;
                if ( SUCCEEDED( a->GetAllocatedString( MFT_FRIENDLY_NAME_Attribute, &text, &length ) ) && text )
                {
                    name_ = Narrow( text );
                    CoTaskMemFree( text );
                }
                UINT32 urlLength = 0;
                hardware_ = SUCCEEDED( a->GetStringLength( MFT_ENUM_HARDWARE_URL_Attribute, &urlLength ) );
                SafeRelease( a );
            }
            SafeRelease( a );
            SafeRelease( transform );
        }
        ex->Release();
        name_ += hardware_ ? ", hardware" : ", software";
    }

    gVideoSpec spec_;
    IMFSinkWriter * writer_ = nullptr;
    DWORD videoStream_ = 0;
    std::string name_;
    bool hardware_ = false;
};
}

gVideoEncoder * gVideoEncoderCreate()
{
    return Started() ? new gVideoEncoderMF : nullptr;
}

static bool Can( int width, int height, int fps, int bitrate, bool hardwareOnly )
{
    if ( !Started() )
        return false;
    // a real writer on a scratch file: the very path a video takes
    wchar_t folder[MAX_PATH], file[MAX_PATH];
    if ( !GetTempPathW( MAX_PATH, folder ) || !GetTempFileNameW( folder, L"rcv", 0, file ) )
        return false;
    DeleteFileW( file );
    std::wstring const path = std::wstring( file ) + L".mp4";
    gVideoSpec spec;
    spec.width = width;
    spec.height = height;
    spec.fps = fps;
    spec.bitrate = bitrate;
    gVideoEncoderMF writer;
    std::string error;
    bool ok = writer.Open( Narrow( path.c_str() ), spec, error ) && ( writer.Hardware() || !hardwareOnly );
    printf( "NATIVE: video: %dx%d at %d fps, %d bit/s: %s\n", width, height, fps, bitrate, ok ? writer.Name().c_str() : ( error.empty() ? writer.Name() : error ).c_str() );
    fflush( stdout );
    writer.Abort();
    DeleteFileW( path.c_str() );
    return ok;
}

bool gVideoEncoderCan( int width, int height, int fps, int bitrate, bool hardwareOnly )
{
    // gVideoExport::Probe asks on a thread of its own: COM for it, before Started can make it a single threaded one
    HRESULT const com = CoInitializeEx( nullptr, COINIT_MULTITHREADED );
    bool const ok = Can( width, height, fps, bitrate, hardwareOnly );
    if ( SUCCEEDED( com ) )
        CoUninitialize();
    return ok;
}

bool gVideoStillWrite( std::string const &, uint8_t const *, int, int, std::string & error )
{
    error = "no still writer on this system";
    return false;
}

#endif
