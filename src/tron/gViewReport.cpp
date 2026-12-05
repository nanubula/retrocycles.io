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
#include <cstdlib>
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

bool InputOk( gRecord::View const & v )
{
    return v.action < gRecord::ViewAction_Count && v.down <= 1 && v.eventClock <= 1 && v.taken <= 1 &&
           ( v.slot < kMaxSlots || v.slot == gRecord::kNoSlot ) && v.device < gRecord::ViewDevice_Count && v.trust < gRecord::ViewTrust_Count;
}

bool BindingOk( gRecord::View const & v )
{
    if ( v.action >= gRecord::ViewAction_Count || v.slots > kMaxSlots || v.device >= gRecord::ViewDevice_Count )
        return false;
    // an action with no binding says so with one view: slot 255, no device
    if ( v.slots == 0 )
        return v.slot == gRecord::kNoSlot && v.device == gRecord::ViewDevice_None && v.row == 0 && v.col == 0;
    if ( v.slot >= v.slots || v.device == gRecord::ViewDevice_None )
        return false;
    if ( v.device == gRecord::ViewDevice_Keyboard )
        return v.row < gRecord::ViewRow_Count || ( v.row == gRecord::ViewRow_Unknown && v.col == gRecord::ViewRow_Unknown );
    // a button: its number, nothing else
    return v.row < 32 && v.col == 0;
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
    bool const input = r.version >= kVersionInput;
    Writer w( out );
    w.U8( input ? kVersionInput : kVersion );
    w.U16( r.periodMs );
    w.U8( r.poseRate );
    if ( input )
        w.U8( r.flags );
}

bool DecodeRequest( uint8_t const * data, size_t size, Request & r )
{
    Reader in( data, size );
    unsigned const version = in.U8();
    if ( version != kVersion && version != kVersionInput )
        return false;
    unsigned period = in.U16();
    unsigned rate = in.U8();
    // flags a newer room may set are not read
    unsigned const flags = version == kVersionInput ? in.U8() & kFlagInputs : 0;
    if ( !in.AtEnd() )
        return false;
    r.version = uint8_t( version );
    r.flags = uint8_t( flags );
    if ( period > 0 )
        period = std::max< unsigned >( kMinPeriodMs, std::min< unsigned >( kMaxPeriodMs, period ) );
    r.periodMs = uint16_t( period );
    r.poseRate = uint8_t( std::min< unsigned >( kMaxPoseRate, rate ) );
    return true;
}

bool EncodeReport( Report const & r, std::vector< uint8_t > & out )
{
    if ( r.views.empty() || r.views.size() > size_t( kMaxViews ) || ( r.version != kVersion && r.version != kVersionInput ) )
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
    w.U8( r.version );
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
        case gRecord::ViewKind_Input:
            if ( r.version < kVersionInput || !InputOk( v ) )
                return false;
            w.U8( v.action | ( v.taken ? 0x20 : 0 ) | ( v.eventClock ? 0x40 : 0 ) | ( v.down ? 0x80 : 0 ) );
            w.U8( v.slot );
            w.U8( v.device | ( v.trust << 4 ) );
            break;
        case gRecord::ViewKind_Binding:
            if ( r.version < kVersionInput || !BindingOk( v ) )
                return false;
            w.U8( v.action );
            w.U8( v.slot );
            w.U8( v.slots );
            w.U8( v.device );
            w.U8( v.row );
            w.U8( v.col );
            break;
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
    unsigned const version = in.U8();
    if ( version != kVersion && version != kVersionInput )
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
        case gRecord::ViewKind_Input:
        {
            unsigned const b = in.U8();
            v.action = uint8_t( b & 7 );
            v.taken = ( b >> 5 ) & 1;
            v.eventClock = ( b >> 6 ) & 1;
            v.down = ( b >> 7 ) & 1;
            v.slot = uint8_t( in.U8() );
            unsigned const d = in.U8();
            v.device = uint8_t( d & 7 );
            v.trust = uint8_t( ( d >> 4 ) & 3 );
            if ( version < kVersionInput || ( b & 0x18 ) || ( d & 0xc8 ) || !InputOk( v ) )
                in.Bad();
            break;
        }
        case gRecord::ViewKind_Binding:
            v.action = uint8_t( in.U8() );
            v.slot = uint8_t( in.U8() );
            v.slots = uint8_t( in.U8() );
            v.device = uint8_t( in.U8() );
            v.row = uint8_t( in.U8() );
            v.col = uint8_t( in.U8() );
            if ( version < kVersionInput || !BindingOk( v ) )
                in.Bad();
            break;
        default:
            in.Bad();
            break;
        }
        views.push_back( v );
    }
    if ( !in.AtEnd() )
        return false;
    r.version = uint8_t( version );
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
    if ( ( v.kind == gRecord::ViewKind_Input || v.kind == gRecord::ViewKind_Binding ) && !InputsWanted() )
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
    r.version = request_.version >= kVersionInput ? uint8_t( kVersionInput ) : uint8_t( kVersion );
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

namespace
{
//! a row's keys from the left, by USB HID usage
struct Row
{
    uint8_t row;
    uint8_t usages[ 16 ];
    int count;
};
// the main block: the IntlBackslash key (0x64, ISO boards) is column 1 of the bottom row, so Z is column 2 on every board;
// the key beside Enter on ISO boards (0x32) is column 12 of the home row
Row const kRows[] = {
    { gRecord::ViewRow_Number, { 0x35, 0x1e, 0x1f, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x2d, 0x2e, 0x2a }, 14 },
    { gRecord::ViewRow_Top, { 0x2b, 0x14, 0x1a, 0x08, 0x15, 0x17, 0x1c, 0x18, 0x0c, 0x12, 0x13, 0x2f, 0x30, 0x31 }, 14 },
    { gRecord::ViewRow_Home, { 0x39, 0x04, 0x16, 0x07, 0x09, 0x0a, 0x0b, 0x0d, 0x0e, 0x0f, 0x33, 0x34, 0x32, 0x28 }, 14 },
    { gRecord::ViewRow_Bottom, { 0xe1, 0x64, 0x1d, 0x1b, 0x06, 0x19, 0x05, 0x11, 0x10, 0x36, 0x37, 0x38, 0xe5 }, 13 },
    { gRecord::ViewRow_Space, { 0xe0, 0xe3, 0xe2, 0x2c, 0xe6, 0xe7, 0x65, 0xe4 }, 8 },
    { gRecord::ViewRow_Function, { 0x29, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f, 0x40, 0x41, 0x42, 0x43, 0x44, 0x45 }, 13 },
    { gRecord::ViewRow_Navigation, { 0x46, 0x47, 0x48, 0x49, 0x4a, 0x4b, 0x4c, 0x4d, 0x4e }, 9 },
    { gRecord::ViewRow_Arrows, { 0x50, 0x52, 0x51, 0x4f }, 4 },
};

struct Code
{
    char const * code;
    int usage;
};
// KeyboardEvent.code of the keys that have a place (KeyA..KeyZ, Digit0..9, F1..F12 by rule)
Code const kCodes[] = {
    { "Backquote", 0x35 }, { "Minus", 0x2d }, { "Equal", 0x2e }, { "Backspace", 0x2a }, { "Tab", 0x2b }, { "BracketLeft", 0x2f },
    { "BracketRight", 0x30 }, { "Backslash", 0x31 }, { "CapsLock", 0x39 }, { "Semicolon", 0x33 }, { "Quote", 0x34 }, { "Enter", 0x28 },
    { "ShiftLeft", 0xe1 }, { "IntlBackslash", 0x64 }, { "Comma", 0x36 }, { "Period", 0x37 }, { "Slash", 0x38 }, { "ShiftRight", 0xe5 },
    { "ControlLeft", 0xe0 }, { "MetaLeft", 0xe3 }, { "OSLeft", 0xe3 }, { "AltLeft", 0xe2 }, { "Space", 0x2c }, { "AltRight", 0xe6 },
    { "MetaRight", 0xe7 }, { "OSRight", 0xe7 }, { "ContextMenu", 0x65 }, { "ControlRight", 0xe4 }, { "Escape", 0x29 },
    { "PrintScreen", 0x46 }, { "ScrollLock", 0x47 }, { "Pause", 0x48 }, { "Insert", 0x49 }, { "Home", 0x4a }, { "PageUp", 0x4b },
    { "Delete", 0x4c }, { "End", 0x4d }, { "PageDown", 0x4e }, { "ArrowRight", 0x4f }, { "ArrowLeft", 0x50 }, { "ArrowDown", 0x51 },
    { "ArrowUp", 0x52 }, { "NumLock", 0x53 }, { "NumpadDivide", 0x54 }, { "NumpadMultiply", 0x55 }, { "NumpadSubtract", 0x56 },
    { "NumpadAdd", 0x57 }, { "NumpadEnter", 0x58 }, { "Numpad1", 0x59 }, { "Numpad2", 0x5a }, { "Numpad3", 0x5b }, { "Numpad4", 0x5c },
    { "Numpad5", 0x5d }, { "Numpad6", 0x5e }, { "Numpad7", 0x5f }, { "Numpad8", 0x60 }, { "Numpad9", 0x61 }, { "Numpad0", 0x62 },
    { "NumpadDecimal", 0x63 }, { "NumpadEqual", 0x67 },
};
}

bool KeyPlace( int usage, uint8_t & row, uint8_t & col )
{
    row = col = gRecord::ViewRow_Unknown;
    for ( Row const & r : kRows )
        for ( int i = 0; i < r.count; ++i )
            if ( r.usages[ i ] == usage )
            {
                row = r.row;
                col = uint8_t( i );
                return true;
            }
    // the numpad in USB order: NumLock, / * - + Enter, 1 to 9, 0, the decimal key; then its = (0x67)
    if ( usage >= 0x53 && usage <= 0x63 )
    {
        row = gRecord::ViewRow_Numpad;
        col = uint8_t( usage - 0x53 );
        return true;
    }
    if ( usage == 0x67 )
    {
        row = gRecord::ViewRow_Numpad;
        col = 17;
        return true;
    }
    return false;
}

int UsageOfCode( char const * code )
{
    if ( !code )
        return -1;
    size_t const len = std::strlen( code );
    if ( len == 4 && std::strncmp( code, "Key", 3 ) == 0 && code[3] >= 'A' && code[3] <= 'Z' )
        return 0x04 + ( code[3] - 'A' );
    if ( len == 6 && std::strncmp( code, "Digit", 5 ) == 0 && code[5] >= '0' && code[5] <= '9' )
        return code[5] == '0' ? 0x27 : 0x1e + ( code[5] - '1' );
    if ( ( len == 2 || len == 3 ) && code[0] == 'F' && code[1] >= '1' && code[1] <= '9' && ( len == 2 || ( code[2] >= '0' && code[2] <= '9' ) ) )
    {
        int const n = std::atoi( code + 1 );
        if ( n >= 1 && n <= 12 )
            return 0x3a + n - 1;
        return -1;
    }
    for ( Code const & c : kCodes )
        if ( std::strcmp( c.code, code ) == 0 )
            return c.usage;
    return -1;
}
}
