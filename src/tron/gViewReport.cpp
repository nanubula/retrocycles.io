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

// The camera report's protocol; see gViewReport.h. No game code here.

#include "gViewReport.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace gView
{
namespace
{
double const kTurn = 6.283185307179586;
double const kPosScale = 64;
int32_t const kMaxPos = ( 1 << 23 ) - 1;
double const kPitchScale = 10000;
int const kMaxPitch = 15708;        // a quarter turn
int const kMaxFov = 18000;          // 180 degrees
float const kMaxTime = 1e7f;
float const kMaxValue = 1e6f;
int const kModes = 8;               // eCamMode's CAMERA_COUNT

class Writer
{
public:
    explicit Writer( std::vector< uint8_t > & out ): out_( out ) {}
    void U8( unsigned v ) { out_.push_back( uint8_t( v ) ); }
    void U16( unsigned v ) { U8( v & 0xff ); U8( ( v >> 8 ) & 0xff ); }
    void I24( int32_t v ) { uint32_t const u = uint32_t( v ); U8( u & 0xff ); U8( ( u >> 8 ) & 0xff ); U8( ( u >> 16 ) & 0xff ); }
    void F32( float v )
    {
        uint32_t u;
        std::memcpy( &u, &v, 4 );
        U16( u & 0xffff );
        U16( u >> 16 );
    }

private:
    std::vector< uint8_t > & out_;
};

class Reader
{
public:
    Reader( uint8_t const * data, size_t size ): data_( data ), size_( size ) {}
    bool Ok() const { return ok_; }
    bool AtEnd() const { return ok_ && pos_ == size_; }
    unsigned U8()
    {
        if ( !ok_ || pos_ >= size_ )
        {
            ok_ = false;
            return 0;
        }
        return data_[ pos_++ ];
    }
    unsigned U16()
    {
        unsigned const lo = U8();
        return lo | ( U8() << 8 );
    }
    int32_t I24()
    {
        uint32_t u = U8();
        u |= uint32_t( U8() ) << 8;
        u |= uint32_t( U8() ) << 16;
        if ( u & 0x800000 )
            u |= 0xff000000u;
        return int32_t( u );
    }
    //! a float: finite and within max, or the message is bad
    float F32( float max )
    {
        uint32_t u = U16();
        u |= uint32_t( U16() ) << 16;
        float v;
        std::memcpy( &v, &u, 4 );
        if ( !std::isfinite( v ) || std::fabs( v ) > max )
            ok_ = false;
        return ok_ ? v : 0;
    }
    void Bad() { ok_ = false; }

private:
    uint8_t const * data_;
    size_t size_, pos_ = 0;
    bool ok_ = true;
};

int32_t Position( float v )
{
    double const q = std::floor( double( v ) * kPosScale + .5 );
    return int32_t( std::max< double >( -kMaxPos, std::min< double >( kMaxPos, q ) ) );
}

bool Finite( gRecord::View const & v )
{
    return std::isfinite( v.t ) && std::isfinite( v.value ) && std::isfinite( v.x ) && std::isfinite( v.y ) && std::isfinite( v.z ) &&
           std::isfinite( v.yaw ) && std::isfinite( v.pitch ) && std::isfinite( v.fov );
}

//! the smallest turn from a to b, radians
double AngleBetween( double a, double b )
{
    double d = std::fmod( b - a, kTurn );
    if ( d > kTurn / 2 )
        d -= kTurn;
    if ( d < -kTurn / 2 )
        d += kTurn;
    return std::fabs( d );
}
}

void EncodeRequest( Request const & r, std::vector< uint8_t > & out )
{
    Writer w( out );
    w.U8( kVersion );
    w.U16( r.periodMs );
    w.U8( r.poseRate );
}

bool DecodeRequest( uint8_t const * data, size_t size, Request & r )
{
    Reader in( data, size );
    if ( in.U8() != kVersion )
        return false;
    unsigned period = in.U16();
    unsigned rate = in.U8();
    if ( !in.AtEnd() )
        return false;
    if ( period > 0 )
        period = std::max< unsigned >( kMinPeriodMs, std::min< unsigned >( kMaxPeriodMs, period ) );
    r.periodMs = uint16_t( period );
    r.poseRate = uint8_t( std::min< unsigned >( kMaxPoseRate, rate ) );
    return true;
}

bool EncodeReport( Report const & r, std::vector< uint8_t > & out )
{
    if ( r.views.empty() || r.views.size() > size_t( kMaxViews ) )
        return false;
    float t0 = r.views[0].t, last = t0;
    for ( gRecord::View const & v : r.views )
    {
        if ( !Finite( v ) )
            return false;
        t0 = std::min( t0, v.t );
        last = std::max( last, v.t );
    }
    if ( std::fabs( t0 ) > kMaxTime || double( last ) - t0 > 65.5 )
        return false;

    std::vector< uint8_t > bytes;
    Writer w( bytes );
    w.U8( kVersion );
    w.U16( r.player );
    w.F32( t0 );
    w.U8( unsigned( r.views.size() ) );
    for ( gRecord::View const & v : r.views )
    {
        double const ms = std::floor( ( double( v.t ) - t0 ) * 1000 + .5 );
        w.U16( unsigned( std::min( 65535.0, std::max( 0.0, ms ) ) ) );
        w.U8( v.kind );
        switch ( v.kind )
        {
        case gRecord::ViewKind_Key:
            if ( v.key >= gRecord::ViewKey_Count )
                return false;
            w.U8( v.key | ( v.eventClock ? 0x40 : 0 ) | ( v.down ? 0x80 : 0 ) );
            break;
        case gRecord::ViewKind_Mode:
            if ( v.mode >= kModes )
                return false;
            w.U8( v.mode );
            break;
        case gRecord::ViewKind_Setting:
            if ( v.setting >= gRecord::ViewSetting_Count || std::fabs( v.value ) > kMaxValue )
                return false;
            w.U8( v.setting );
            w.F32( v.value );
            break;
        case gRecord::ViewKind_Pose:
        {
            w.I24( Position( v.x ) );
            w.I24( Position( v.y ) );
            w.I24( Position( v.z ) );
            double yaw = std::fmod( double( v.yaw ), kTurn );
            if ( yaw < 0 )
                yaw += kTurn;
            w.U16( unsigned( std::floor( yaw / kTurn * 65536 + .5 ) ) & 0xffff );
            double const pitch = std::floor( double( v.pitch ) * kPitchScale + .5 );
            w.U16( unsigned( int( std::max< double >( -kMaxPitch, std::min< double >( kMaxPitch, pitch ) ) ) ) & 0xffff );
            double const fov = std::floor( double( v.fov ) * 100 + .5 );
            w.U16( unsigned( std::max< double >( 0, std::min< double >( kMaxFov, fov ) ) ) );
            break;
        }
        default:
            return false;
        }
    }
    if ( bytes.size() > size_t( kMaxReportBytes ) )
        return false;
    out.insert( out.end(), bytes.begin(), bytes.end() );
    return true;
}

bool DecodeReport( uint8_t const * data, size_t size, Report & r )
{
    if ( size > size_t( kMaxReportBytes ) )
        return false;
    Reader in( data, size );
    if ( in.U8() != kVersion )
        return false;
    uint16_t const player = uint16_t( in.U16() );
    float const t0 = in.F32( kMaxTime );
    unsigned const count = in.U8();
    if ( !in.Ok() || count == 0 || count > unsigned( kMaxViews ) )
        return false;
    std::vector< gRecord::View > views;
    views.reserve( count );
    for ( unsigned i = 0; i < count && in.Ok(); ++i )
    {
        gRecord::View v;
        v.player = player;
        v.t = float( double( t0 ) + in.U16() / 1000.0 );
        v.kind = uint8_t( in.U8() );
        switch ( v.kind )
        {
        case gRecord::ViewKind_Key:
        {
            unsigned const b = in.U8();
            v.key = uint8_t( b & 0x3f );
            v.eventClock = ( b >> 6 ) & 1;
            v.down = ( b >> 7 ) & 1;
            if ( v.key >= gRecord::ViewKey_Count )
                in.Bad();
            break;
        }
        case gRecord::ViewKind_Mode:
            v.mode = uint8_t( in.U8() );
            if ( v.mode >= kModes )
                in.Bad();
            break;
        case gRecord::ViewKind_Setting:
            v.setting = uint8_t( in.U8() );
            v.value = in.F32( kMaxValue );
            if ( v.setting >= gRecord::ViewSetting_Count )
                in.Bad();
            break;
        case gRecord::ViewKind_Pose:
        {
            v.x = float( in.I24() / kPosScale );
            v.y = float( in.I24() / kPosScale );
            v.z = float( in.I24() / kPosScale );
            unsigned const yaw = in.U16();
            v.yaw = float( ( yaw < 32768 ? double( yaw ) : double( yaw ) - 65536 ) * kTurn / 65536 );
            int const pitch = int16_t( uint16_t( in.U16() ) );
            unsigned const fov = in.U16();
            if ( pitch < -kMaxPitch || pitch > kMaxPitch || fov > unsigned( kMaxFov ) )
                in.Bad();
            v.pitch = float( pitch / kPitchScale );
            v.fov = float( fov / 100.0 );
            break;
        }
        default:
            in.Bad();
            break;
        }
        views.push_back( v );
    }
    if ( !in.AtEnd() )
        return false;
    r.player = player;
    r.views.swap( views );
    return true;
}

bool RateLimit::Allow( double now, size_t views )
{
    if ( !started_ )
    {
        started_ = true;
        last_ = now;
        messages_ = 2 * messageRate_;
        views_ = 2 * viewRate_;
    }
    double const dt = std::max( 0.0, now - last_ );
    last_ = std::max( last_, now );
    messages_ = std::min( 2 * messageRate_, messages_ + dt * messageRate_ );
    views_ = std::min( 2 * viewRate_, views_ + dt * viewRate_ );
    if ( messages_ < 1 || views_ < double( views ) )
        return false;
    messages_ -= 1;
    views_ -= double( views );
    return true;
}

bool PoseFilter::Want( gRecord::View const & pose, double now, int perSecond )
{
    if ( perSecond <= 0 )
        return false;
    if ( have_ )
    {
        // a little slack: a frame that comes a bit early still makes the rate
        if ( now - lastTime_ < .95 / perSecond && now >= lastTime_ )
            return false;
        bool const moved = std::fabs( pose.x - last_.x ) > .05f || std::fabs( pose.y - last_.y ) > .05f || std::fabs( pose.z - last_.z ) > .05f ||
                           AngleBetween( last_.yaw, pose.yaw ) > .005 || std::fabs( pose.pitch - last_.pitch ) > .005f ||
                           std::fabs( pose.fov - last_.fov ) > .25f;
        if ( !moved )
            return false;
    }
    have_ = true;
    last_ = pose;
    lastTime_ = now;
    return true;
}

void Collector::SetRequest( Request const & r )
{
    request_ = r;
    if ( !On() )
    {
        held_.clear();
        poses_.Reset();
    }
}

void Collector::Reset()
{
    request_ = Request { 0, 0 };
    held_.clear();
    poses_.Reset();
    lastSent_ = -1e9;
}

void Collector::Add( gRecord::View const & v )
{
    if ( !On() || !Finite( v ) )
        return;
    held_.push_back( v );
    while ( held_.size() > size_t( kMaxHeld ) )
    {
        held_.pop_front();
        ++lost_;
    }
}

void Collector::AddPose( gRecord::View const & v, double now )
{
    if ( On() && Finite( v ) && poses_.Want( v, now, request_.poseRate ) )
        Add( v );
}

bool Collector::Due( double now, bool force ) const
{
    return On() && !held_.empty() && ( force || now - lastSent_ >= request_.periodMs / 1000.0 || now < lastSent_ );
}

bool Collector::Take( uint16_t player, double now, std::vector< uint8_t > & out )
{
    if ( held_.empty() )
        return false;
    Report r;
    r.player = player;
    float low = held_.front().t, high = low;
    for ( gRecord::View const & v : held_ )
    {
        float const lo = std::min( low, v.t ), hi = std::max( high, v.t );
        if ( r.views.size() >= size_t( kMaxViews ) || double( hi ) - lo > 60 )
            break;
        low = lo;
        high = hi;
        r.views.push_back( v );
    }
    held_.erase( held_.begin(), held_.begin() + r.views.size() );
    lastSent_ = now;
    if ( !EncodeReport( r, out ) )
    {
        lost_ += r.views.size();
        return false;
    }
    return true;
}
}
