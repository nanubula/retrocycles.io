// The game record's format; see gRecordFormat.h. No game code here.

#include "gRecordFormat.h"

#include <zlib.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <new>

namespace gRecord
{
namespace
{
float const kCoord = 1e7f;
float const kTime = 1e8f;
float const kAngle = 8;     // radians, a little past a turn either way
float const kFov = 360;     // degrees

class Out
{
public:
    Out( std::vector< uint8_t > & out, int type ): out_( out ), start_( out.size() ), ok_( true )
    {
        out_.push_back( uint8_t( type ) );
        out_.push_back( 0 );
        out_.push_back( 0 );
    }

    void U8( uint8_t v ) { out_.push_back( v ); }
    void U16( uint16_t v ) { out_.push_back( uint8_t( v ) ); out_.push_back( uint8_t( v >> 8 ) ); }
    void U32( uint32_t v ) { for ( int i = 0; i < 4; ++i ) out_.push_back( uint8_t( v >> ( 8 * i ) ) ); }
    void U64( uint64_t v ) { for ( int i = 0; i < 8; ++i ) out_.push_back( uint8_t( v >> ( 8 * i ) ) ); }
    void F32( float v ) { uint32_t u; std::memcpy( &u, &v, 4 ); U32( u ); }
    void F64( double v ) { uint64_t u; std::memcpy( &u, &v, 8 ); U64( u ); }
    void Str( std::string const & s, size_t max = Limits::kMaxText )
    {
        if ( s.size() > max )
        {
            ok_ = false;
            return;
        }
        U16( uint16_t( s.size() ) );
        out_.insert( out_.end(), s.begin(), s.end() );
    }

    bool Done()
    {
        size_t len = out_.size() - start_ - 3;
        if ( !ok_ || len > 65535 )
        {
            out_.resize( start_ );
            return false;
        }
        out_[ start_ + 1 ] = uint8_t( len );
        out_[ start_ + 2 ] = uint8_t( len >> 8 );
        return true;
    }

private:
    std::vector< uint8_t > & out_;
    size_t start_;
    bool ok_;
};

class In
{
public:
    In( uint8_t const * data, size_t size ): data_( data ), size_( size ), pos_( 0 ), ok_( true ) {}

    bool Ok() const { return ok_; }

    uint8_t U8() { return Take( 1 ) ? data_[ pos_ - 1 ] : 0; }
    uint16_t U16() { return Take( 2 ) ? uint16_t( data_[ pos_ - 2 ] | ( data_[ pos_ - 1 ] << 8 ) ) : 0; }
    uint32_t U32()
    {
        if ( !Take( 4 ) )
            return 0;
        uint32_t v = 0;
        for ( int i = 0; i < 4; ++i )
            v |= uint32_t( data_[ pos_ - 4 + i ] ) << ( 8 * i );
        return v;
    }
    uint64_t U64()
    {
        uint64_t lo = U32();
        uint64_t hi = U32();
        return lo | ( hi << 32 );
    }
    //! a float: finite and within max, or the event is bad
    float F32( float max )
    {
        uint32_t u = U32();
        float v;
        std::memcpy( &v, &u, 4 );
        if ( !std::isfinite( v ) || std::fabs( v ) > max )
        {
            ok_ = false;
            return 0;
        }
        return v;
    }
    double F64()
    {
        uint64_t u = U64();
        double v;
        std::memcpy( &v, &u, 8 );
        if ( !std::isfinite( v ) )
        {
            ok_ = false;
            return 0;
        }
        return v;
    }
    void Skip( size_t n ) { Take( n ); }
    std::string Str( size_t max = Limits::kMaxText )
    {
        size_t len = U16();
        if ( !ok_ || len > max || !Take( len ) )
        {
            ok_ = false;
            return std::string();
        }
        return std::string( reinterpret_cast< char const * >( data_ + pos_ - len ), len );
    }

private:
    bool Take( size_t n )
    {
        if ( !ok_ || n > size_ - pos_ )
        {
            ok_ = false;
            return false;
        }
        pos_ += n;
        return true;
    }

    uint8_t const * data_;
    size_t size_, pos_;
    bool ok_;
};

void PutCycle( Out & o, CycleState const & c, bool spawn )
{
    o.U16( c.player );
    o.U8( c.kind );
    o.U8( uint8_t( c.turnDir ) );
    o.U8( c.braking );
    o.U16( c.turns );
    o.F32( c.t );
    o.F32( c.x );
    o.F32( c.y );
    o.F32( c.dx );
    o.F32( c.dy );
    o.F32( c.distance );
    o.F32( c.speed );
    o.F32( c.rubber );
    o.F32( c.rubberMalus );
    o.F32( c.brakeReservoir );
    // the two reserved floats
    o.F32( -1 );
    o.F32( -1 );
    if ( spawn )
    {
        o.F32( c.spawnTime );
        o.U32( c.life );
    }
}

bool GetCycle( In & in, CycleState & c, bool spawn )
{
    c.player = in.U16();
    c.kind = in.U8();
    c.turnDir = int8_t( in.U8() );
    c.braking = in.U8();
    c.turns = in.U16();
    c.t = in.F32( kTime );
    c.x = in.F32( kCoord );
    c.y = in.F32( kCoord );
    c.dx = in.F32( 2 );
    c.dy = in.F32( 2 );
    c.distance = in.F32( kCoord );
    c.speed = in.F32( kCoord );
    c.rubber = in.F32( kCoord );
    c.rubberMalus = in.F32( kCoord );
    c.brakeReservoir = in.F32( kCoord );
    in.Skip( 8 );
    if ( spawn )
    {
        // a first spawn's protection is written as an infinite past: -1e20
        c.spawnTime = in.F32( 1e30f );
        c.life = in.U32();
    }
    if ( c.kind > Cycle_Brake || c.turnDir < -1 || c.turnDir > 1 )
        return false;
    return in.Ok();
}
}

bool Write( std::vector< uint8_t > & out, CycleState const & c, bool spawn )
{
    Out o( out, spawn ? Ev_Spawn : Ev_Cycle );
    PutCycle( o, c, spawn );
    return o.Done();
}

bool WriteSettings( std::vector< uint8_t > & out, std::string const & lines )
{
    Out o( out, Ev_Settings );
    o.Str( lines, Limits::kMaxSettings );
    return o.Done();
}

bool Write( std::vector< uint8_t > & out, RoundBegin const & r )
{
    Out o( out, Ev_RoundBegin );
    o.U32( r.serial );
    o.U32( uint32_t( r.rounds ) );
    o.U8( r.singlePlayer );
    o.U64( uint64_t( r.unixTime ) );
    o.Str( r.map );
    return o.Done();
}

bool Write( std::vector< uint8_t > & out, Team const & t )
{
    Out o( out, Ev_Team );
    o.U16( t.id );
    o.U8( t.r );
    o.U8( t.g );
    o.U8( t.b );
    o.U32( uint32_t( t.score ) );
    o.Str( t.name );
    return o.Done();
}

bool Write( std::vector< uint8_t > & out, Player const & p )
{
    Out o( out, Ev_Player );
    o.U16( p.id );
    o.U16( p.team );
    o.U8( p.r );
    o.U8( p.g );
    o.U8( p.b );
    o.U32( uint32_t( p.score ) );
    o.F32( p.ping );
    o.Str( p.name );
    return o.Done();
}

bool WriteGone( std::vector< uint8_t > & out, int type, uint16_t id, float t )
{
    Out o( out, type );
    o.U16( id );
    o.F32( t );
    return o.Done();
}

bool WriteSetupDone( std::vector< uint8_t > & out, float t )
{
    Out o( out, Ev_SetupDone );
    o.F32( t );
    return o.Done();
}

bool Write( std::vector< uint8_t > & out, Death const & d )
{
    Out o( out, Ev_Death );
    o.U16( d.player );
    o.U16( d.killer );
    o.U8( d.cause );
    o.F32( d.t );
    o.F32( d.x );
    o.F32( d.y );
    o.F32( d.distance );
    o.Str( d.reason );
    return o.Done();
}

bool Write( std::vector< uint8_t > & out, Zone const & z )
{
    Out o( out, Ev_Zone );
    o.U16( z.id );
    o.F32( z.t );
    o.F32( z.r );
    o.F32( z.g );
    o.F32( z.b );
    o.F32( z.referenceTime );
    o.F32( z.posOffset[0] );
    o.F32( z.posOffset[1] );
    o.F32( z.posSlope[0] );
    o.F32( z.posSlope[1] );
    o.F32( z.radiusOffset );
    o.F32( z.radiusSlope );
    o.F32( z.rotationOffset );
    o.F32( z.rotationSlope );
    o.F32( z.createTime );
    o.Str( z.effect );
    return o.Done();
}

bool Write( std::vector< uint8_t > & out, Clock const & c )
{
    Out o( out, Ev_Clock );
    o.F32( c.t );
    o.F64( c.wall );
    return o.Done();
}

bool Write( std::vector< uint8_t > & out, RoundEnd const & e )
{
    Out o( out, Ev_RoundEnd );
    o.F32( e.t );
    o.U16( e.winnerTeam );
    return o.Done();
}

bool Write( std::vector< uint8_t > & out, Text const & t )
{
    Out o( out, Ev_Text );
    o.U8( t.kind );
    o.U16( t.player );
    o.F32( t.t );
    o.Str( t.text );
    return o.Done();
}

bool WriteAuths( std::vector< uint8_t > & out, std::vector< Auth > const & auths )
{
    if ( auths.size() > 65535 )
        return false;
    Out o( out, Ev_Auths );
    o.U16( uint16_t( auths.size() ) );
    for ( Auth const & a : auths )
    {
        o.U16( a.player );
        o.Str( a.auth, Limits::kMaxAuth );
    }
    return o.Done();
}

bool Write( std::vector< uint8_t > & out, PingCharity const & p )
{
    Out o( out, Ev_PingCharity );
    o.U8( p.of );
    o.U16( p.player );
    o.F32( p.t );
    o.U32( uint32_t( p.value ) );
    return o.Done();
}

bool Write( std::vector< uint8_t > & out, MapPart const & m )
{
    if ( m.parts == 0 || m.parts > Limits::kMaxMapParts || m.part >= m.parts )
        return false;
    Out o( out, Ev_MapFile );
    o.U16( m.part );
    o.U16( m.parts );
    o.Str( m.bytes, Limits::kMaxMapPart );
    return o.Done();
}

std::vector< MapPart > SplitMap( std::string const & bytes )
{
    std::vector< MapPart > parts;
    if ( bytes.empty() || bytes.size() > size_t( Limits::kMaxMap ) )
        return parts;
    size_t const n = ( bytes.size() + Limits::kMaxMapPart - 1 ) / Limits::kMaxMapPart;
    for ( size_t i = 0; i < n; ++i )
    {
        MapPart m;
        m.part = uint16_t( i );
        m.parts = uint16_t( n );
        m.bytes = bytes.substr( i * Limits::kMaxMapPart, Limits::kMaxMapPart );
        parts.push_back( std::move( m ) );
    }
    return parts;
}

bool JoinMapParts( std::vector< MapPart > const & parts, std::string & bytes )
{
    bytes.clear();
    if ( parts.empty() || parts.size() > size_t( Limits::kMaxMapParts ) )
        return false;
    size_t const n = parts.front().parts;
    if ( n != parts.size() )
        return false;
    std::vector< MapPart const * > at( n, nullptr );
    size_t total = 0;
    for ( MapPart const & m : parts )
    {
        if ( m.parts != n || m.part >= n || at[ m.part ] )
            return false;
        at[ m.part ] = &m;
        total += m.bytes.size();
    }
    if ( total == 0 || total > size_t( Limits::kMaxMap ) )
        return false;
    bytes.reserve( total );
    for ( MapPart const * m : at )
        bytes += m->bytes;
    return true;
}

bool Write( std::vector< uint8_t > & out, View const & v )
{
    Out o( out, Ev_View );
    o.U16( v.player );
    o.F32( v.t );
    o.U8( v.kind );
    switch ( v.kind )
    {
    case ViewKind_Key:
        o.U8( v.key );
        o.U8( uint8_t( ( v.down ? 1 : 0 ) | ( v.eventClock ? 2 : 0 ) ) );
        break;
    case ViewKind_Mode:
        o.U8( v.mode );
        break;
    case ViewKind_Setting:
        o.U8( v.setting );
        o.F32( v.value );
        break;
    case ViewKind_Pose:
        o.F32( v.x );
        o.F32( v.y );
        o.F32( v.z );
        o.F32( v.yaw );
        o.F32( v.pitch );
        o.F32( v.fov );
        break;
    case ViewKind_Input:
        o.U8( v.action );
        o.U8( uint8_t( ( v.down ? 1 : 0 ) | ( v.eventClock ? 2 : 0 ) | ( v.taken ? 4 : 0 ) ) );
        o.U8( v.slot );
        o.U8( v.device );
        o.U8( v.trust );
        break;
    case ViewKind_Binding:
        o.U8( v.action );
        o.U8( v.slot );
        o.U8( v.slots );
        o.U8( v.device );
        o.U8( v.row );
        o.U8( v.col );
        break;
    default:
        // a kind from a newer writer: its kind only
        break;
    }
    return o.Done();
}

size_t FrameAt( uint8_t const * data, size_t size, int & type )
{
    if ( size < 3 )
        return 0;
    size_t len = size_t( data[1] ) | ( size_t( data[2] ) << 8 );
    if ( size < 3 + len )
        return 0;
    type = data[0];
    return 3 + len;
}

bool EventReader::Next( Event & e )
{
    while ( !bad_ )
    {
        int type = 0;
        size_t frame = FrameAt( data_ + pos_, size_ - pos_, type );
        if ( frame == 0 )
            return false;

        In in( data_ + pos_ + 3, frame - 3 );
        e.type = type;
        bool ok = true;
        switch ( type )
        {
        case Ev_Settings:
            e.settings = in.Str( Limits::kMaxSettings );
            break;
        case Ev_RoundBegin:
            e.round.serial = in.U32();
            e.round.rounds = int32_t( in.U32() );
            e.round.singlePlayer = in.U8();
            e.round.unixTime = int64_t( in.U64() );
            e.round.map = in.Str();
            break;
        case Ev_Team:
            e.team.id = in.U16();
            e.team.r = in.U8();
            e.team.g = in.U8();
            e.team.b = in.U8();
            e.team.score = int32_t( in.U32() );
            e.team.name = in.Str();
            break;
        case Ev_Player:
            e.player.id = in.U16();
            e.player.team = in.U16();
            e.player.r = in.U8();
            e.player.g = in.U8();
            e.player.b = in.U8();
            e.player.score = int32_t( in.U32() );
            e.player.ping = in.F32( kTime );
            e.player.name = in.Str();
            break;
        case Ev_PlayerGone:
        case Ev_ZoneGone:
            e.id = in.U16();
            e.t = in.F32( kTime );
            break;
        case Ev_Spawn:
            ok = GetCycle( in, e.cycle, true );
            break;
        case Ev_Cycle:
            ok = GetCycle( in, e.cycle, false );
            break;
        case Ev_Death:
            e.death.player = in.U16();
            e.death.killer = in.U16();
            e.death.cause = in.U8();
            e.death.t = in.F32( kTime );
            e.death.x = in.F32( kCoord );
            e.death.y = in.F32( kCoord );
            e.death.distance = in.F32( kCoord );
            e.death.reason = in.Str();
            break;
        case Ev_Zone:
            e.zone.id = in.U16();
            e.zone.t = in.F32( kTime );
            e.zone.r = in.F32( kCoord );
            e.zone.g = in.F32( kCoord );
            e.zone.b = in.F32( kCoord );
            e.zone.referenceTime = in.F32( kTime );
            e.zone.posOffset[0] = in.F32( kCoord );
            e.zone.posOffset[1] = in.F32( kCoord );
            e.zone.posSlope[0] = in.F32( kCoord );
            e.zone.posSlope[1] = in.F32( kCoord );
            e.zone.radiusOffset = in.F32( kCoord );
            e.zone.radiusSlope = in.F32( kCoord );
            e.zone.rotationOffset = in.F32( kCoord );
            e.zone.rotationSlope = in.F32( kCoord );
            e.zone.createTime = in.F32( kTime );
            e.zone.effect = in.Str();
            break;
        case Ev_SetupDone:
            e.t = in.F32( kTime );
            break;
        case Ev_Clock:
            e.clock.t = in.F32( kTime );
            e.clock.wall = in.F64();
            break;
        case Ev_RoundEnd:
            e.roundEnd.t = in.F32( kTime );
            e.roundEnd.winnerTeam = in.U16();
            break;
        case Ev_View:
            e.view.player = in.U16();
            e.view.t = in.F32( kTime );
            e.view.kind = in.U8();
            switch ( e.view.kind )
            {
            case ViewKind_Key:
            {
                e.view.key = in.U8();
                uint8_t const flags = in.U8();
                e.view.down = flags & 1;
                e.view.eventClock = ( flags >> 1 ) & 1;
                break;
            }
            case ViewKind_Mode:
                e.view.mode = in.U8();
                break;
            case ViewKind_Setting:
                e.view.setting = in.U8();
                e.view.value = in.F32( kCoord );
                break;
            case ViewKind_Pose:
                e.view.x = in.F32( kCoord );
                e.view.y = in.F32( kCoord );
                e.view.z = in.F32( kCoord );
                e.view.yaw = in.F32( kAngle );
                e.view.pitch = in.F32( kAngle );
                e.view.fov = in.F32( kFov );
                break;
            case ViewKind_Input:
            {
                e.view.action = in.U8();
                uint8_t const flags = in.U8();
                e.view.down = flags & 1;
                e.view.eventClock = ( flags >> 1 ) & 1;
                e.view.taken = ( flags >> 2 ) & 1;
                e.view.slot = in.U8();
                e.view.device = in.U8();
                e.view.trust = in.U8();
                break;
            }
            case ViewKind_Binding:
                e.view.action = in.U8();
                e.view.slot = in.U8();
                e.view.slots = in.U8();
                e.view.device = in.U8();
                e.view.row = in.U8();
                e.view.col = in.U8();
                break;
            default:
                // a kind from a newer writer: the event keeps its kind only
                break;
            }
            break;
        case Ev_PingCharity:
            e.pingCharity.of = in.U8();
            e.pingCharity.player = in.U16();
            e.pingCharity.t = in.F32( kTime );
            e.pingCharity.value = int32_t( in.U32() );
            ok = e.pingCharity.of <= 1;
            break;
        case Ev_MapFile:
            e.mapPart.part = in.U16();
            e.mapPart.parts = in.U16();
            e.mapPart.bytes = in.Str( Limits::kMaxMapPart );
            ok = e.mapPart.parts > 0 && e.mapPart.parts <= Limits::kMaxMapParts && e.mapPart.part < e.mapPart.parts;
            break;
        case Ev_Text:
            e.text.kind = in.U8();
            e.text.player = in.U16();
            e.text.t = in.F32( kTime );
            e.text.text = in.Str();
            break;
        case Ev_Auths:
        {
            size_t const n = in.U16();
            e.auths.clear();
            for ( size_t i = 0; i < n && in.Ok(); ++i )
            {
                Auth a;
                a.player = in.U16();
                a.auth = in.Str( Limits::kMaxAuth );
                e.auths.push_back( std::move( a ) );
            }
            break;
        }
        default:
            // a type this reader does not know
            pos_ += frame;
            ++skipped_;
            continue;
        }
        if ( !ok || !in.Ok() )
        {
            bad_ = true;
            return false;
        }
        pos_ += frame;
        return true;
    }
    return false;
}

// *** file

namespace
{
uint8_t const kMagic[4] = { 'R', 'C', 'G', 'R' };

uint32_t Get32( uint8_t const * p )
{
    return uint32_t( p[0] ) | ( uint32_t( p[1] ) << 8 ) | ( uint32_t( p[2] ) << 16 ) | ( uint32_t( p[3] ) << 24 );
}

void Put32( std::vector< uint8_t > & out, uint32_t v )
{
    for ( int i = 0; i < 4; ++i )
        out.push_back( uint8_t( v >> ( 8 * i ) ) );
}
}

void WriteFileHeader( std::vector< uint8_t > & out )
{
    out.insert( out.end(), kMagic, kMagic + 4 );
    out.push_back( uint8_t( kVersion ) );
    out.push_back( uint8_t( kVersion >> 8 ) );
    out.push_back( 0 );
    out.push_back( 0 );
}

int FileVersion( uint8_t const * data, size_t size )
{
    if ( size < kFileHeaderSize || std::memcmp( data, kMagic, 4 ) != 0 )
        return 0;
    int version = data[4] | ( data[5] << 8 );
    return version == kVersion || version == kVersionCompact ? version : 0;
}

bool ReadFileHeader( uint8_t const * data, size_t size )
{
    return FileVersion( data, size ) != 0;
}

bool WriteBlock( std::vector< uint8_t > & out, uint8_t const * raw, size_t size )
{
    if ( size > size_t( Limits::kMaxBlockRaw ) )
        return false;
    uLongf stored = compressBound( uLong( size ) );
    std::vector< uint8_t > packed( stored );
    if ( compress2( packed.data(), &stored, raw, uLong( size ), 6 ) != Z_OK )
        return false;
    Put32( out, uint32_t( size ) );
    Put32( out, uint32_t( stored ) );
    Put32( out, uint32_t( crc32( crc32( 0L, Z_NULL, 0 ), raw, uInt( size ) ) ) );
    out.insert( out.end(), packed.data(), packed.data() + stored );
    return true;
}

BlockResult ReadBlock( uint8_t const * data, size_t size, std::vector< uint8_t > & raw, size_t & consumed )
{
    if ( size < 12 )
        return Block_Incomplete;
    uint32_t rawSize = Get32( data );
    uint32_t stored = Get32( data + 4 );
    uint32_t crc = Get32( data + 8 );
    // a compressed block larger than twice the limit is no block of ours
    if ( rawSize > uint32_t( Limits::kMaxBlockRaw ) || stored > uint32_t( Limits::kMaxBlockRaw ) * 2 )
        return Block_Bad;
    if ( size - 12 < stored )
        return Block_Incomplete;
    raw.resize( rawSize );
    uLongf out = rawSize;
    int r = uncompress( rawSize > 0 ? raw.data() : reinterpret_cast< Bytef * >( &out ), &out, data + 12, stored );
    if ( r != Z_OK || out != rawSize )
        return Block_Bad;
    if ( uint32_t( crc32( crc32( 0L, Z_NULL, 0 ), raw.data(), uInt( rawSize ) ) ) != crc )
        return Block_Bad;
    consumed = 12 + size_t( stored );
    return Block_Ok;
}

// *** the compact public form (version 2); the layout is in gRecordFormat.h

namespace
{
int const kQT = 1000, kQPos = 256, kQDir = 16384, kQSpeed = 64, kQFine = 256;
uint8_t const kCompactLayout = 1;

//! int64 sums and products of the stream's numbers. A file's numbers are untrusted: a result past int64 (undefined in plain
//! int64) makes ok false, and the caller refuses the data. Inside int64 the results are those of plain int64.
struct Checked
{
    bool ok = true;

    int64_t Add( int64_t a, int64_t b )
    {
        if ( ( b > 0 && a > INT64_MAX - b ) || ( b < 0 && a < INT64_MIN - b ) )
            return Fail();
        return a + b;
    }
    int64_t Sub( int64_t a, int64_t b )
    {
        if ( ( b < 0 && a > INT64_MAX + b ) || ( b > 0 && a < INT64_MIN + b ) )
            return Fail();
        return a - b;
    }
    int64_t Mul( int64_t a, int64_t b )
    {
        if ( a > 0 ? ( b > 0 ? a > INT64_MAX / b : b < INT64_MIN / a ) : ( b > 0 ? a < INT64_MIN / b : ( a != 0 && b < INT64_MAX / a ) ) )
            return Fail();
        return a * b;
    }
    int64_t Fail()
    {
        ok = false;
        return 0;
    }
};

int64_t Quant( float v, double scale, Checked & k )
{
    double const q = std::floor( double( v ) * scale + .5 );
    // also false for NaN
    if ( !( std::fabs( q ) < 9.2e18 ) )
        return k.Fail();
    return int64_t( q );
}

//! floor( a / b ) for b > 0, as Python's //
int64_t FloorDiv( int64_t a, int64_t b )
{
    int64_t q = a / b;
    if ( ( a % b ) != 0 && a < 0 )
        --q;
    return q;
}

struct Quantized
{
    int64_t t = 0, turns = 0, dx = 0, dy = 0, distance = 0, x = 0, y = 0, speed = 0, rubber = 0, malus = 0, reservoir = 0;
};

Quantized Quantize( CycleState const & c, Checked & k )
{
    Quantized q;
    q.t = Quant( c.t, kQT, k );
    q.turns = c.turns;
    q.dx = Quant( c.dx, kQDir, k );
    q.dy = Quant( c.dy, kQDir, k );
    q.distance = Quant( c.distance, kQPos, k );
    q.x = Quant( c.x, kQPos, k );
    q.y = Quant( c.y, kQPos, k );
    q.speed = Quant( c.speed, kQSpeed, k );
    q.rubber = Quant( c.rubber, kQSpeed, k );
    q.malus = Quant( c.rubberMalus, kQFine, k );
    q.reservoir = Quant( c.brakeReservoir, kQFine, k );
    return q;
}

int64_t PredictDistance( Quantized const & prev, int64_t t, Checked & k )
{
    return k.Add( prev.distance, FloorDiv( k.Add( k.Mul( k.Mul( prev.speed, k.Sub( t, prev.t ) ), 4 ), 500 ), 1000 ) );
}

void PredictPlace( Quantized const & prev, int64_t distance, int64_t & x, int64_t & y, Checked & k )
{
    int64_t const gained = k.Sub( distance, prev.distance );
    x = k.Add( prev.x, FloorDiv( k.Add( k.Mul( prev.dx, gained ), kQDir / 2 ), kQDir ) );
    y = k.Add( prev.y, FloorDiv( k.Add( k.Mul( prev.dy, gained ), kQDir / 2 ), kQDir ) );
}

void PutUVar( std::vector< uint8_t > & out, uint64_t n )
{
    for ( ;; )
    {
        uint8_t b = uint8_t( n & 0x7F );
        n >>= 7;
        if ( n )
            out.push_back( uint8_t( b | 0x80 ) );
        else
        {
            out.push_back( b );
            return;
        }
    }
}

void PutSVar( std::vector< uint8_t > & out, int64_t n )
{
    PutUVar( out, ( uint64_t( n ) << 1 ) ^ uint64_t( n >> 63 ) );
}

enum { kColumns = 11 };

//! reads the compact stream; false for bad input
class CompactIn
{
public:
    CompactIn( uint8_t const * data, size_t size ): data_( data ), size_( size ), pos_( 0 ), ok_( true ) {}
    bool Ok() const { return ok_; }
    size_t Left() const { return size_ - pos_; }
    bool AtEnd() const { return pos_ == size_; }
    uint8_t const * Take( size_t n )
    {
        if ( !ok_ || n > size_ - pos_ )
        {
            ok_ = false;
            return 0;
        }
        pos_ += n;
        return data_ + pos_ - n;
    }
    uint8_t U8()
    {
        uint8_t const * p = Take( 1 );
        return p ? *p : 0;
    }
    uint64_t UVar()
    {
        uint64_t n = 0;
        for ( int shift = 0; ok_; shift += 7 )
        {
            if ( shift > 63 )
            {
                ok_ = false;
                return 0;
            }
            uint8_t const b = U8();
            n |= uint64_t( b & 0x7F ) << shift;
            if ( !( b & 0x80 ) )
                return n;
        }
        return 0;
    }
    int64_t SVar()
    {
        uint64_t const n = UVar();
        return int64_t( n >> 1 ) ^ -int64_t( n & 1 );
    }

private:
    uint8_t const * data_;
    size_t size_, pos_;
    bool ok_;
};

bool Within( float v, float max )
{
    return std::isfinite( v ) && std::fabs( v ) <= max;
}

//! decodes a compact stream onto events; false for bad input (tooLarge: more events than Limits::kMaxEvents)
bool DecodeCompact( uint8_t const * data, size_t size, std::vector< Event > & events, bool & tooLarge )
{
    CompactIn in( data, size );
    if ( in.U8() != kCompactLayout )
        return false;
    uint8_t const hasStart = in.U8();
    float start = 0;
    if ( uint8_t const * p = in.Take( 4 ) )
        std::memcpy( &start, p, 4 );
    uint64_t const nOther = in.UVar(), nCycle = in.UVar(), nPlayers = in.UVar();
    // every count is checked before anything is sized from it. Each item takes some bytes of the stream at least: an other
    // event its gap and its frame's head (4), a cycle state its slot, its flags and its columns (2 + kColumns), a player 2.
    if ( !in.Ok() || nOther > size / 4 || nCycle > size / ( 2 + kColumns ) || nPlayers > 65535 || nPlayers * 2 > size )
        return false;
    if ( nOther + nCycle + ( hasStart ? 1 : 0 ) > uint64_t( Limits::kMaxEvents ) )
    {
        tooLarge = true;
        return false;
    }
    if ( hasStart && !Within( start, kTime ) )
        return false;
    std::vector< uint16_t > players( nPlayers );
    for ( auto & p : players )
    {
        uint8_t const * b = in.Take( 2 );
        if ( !b )
            return false;
        p = uint16_t( b[0] | ( b[1] << 8 ) );
    }
    // the other events stay frames in the stream until their place among the cycle states: a few bytes each, not an Event
    struct Other
    {
        uint64_t gap;
        uint8_t const * frame;
        size_t length;  //!< the payload's
    };
    std::vector< Other > others( nOther );
    for ( auto & o : others )
    {
        o.gap = in.UVar();
        o.frame = in.Take( 3 );
        if ( !o.frame )
            return false;
        o.length = size_t( o.frame[1] ) | ( size_t( o.frame[2] ) << 8 );
        if ( !in.Take( o.length ) )
            return false;
    }
    std::vector< uint32_t > slots( nCycle );
    for ( auto & s : slots )
        s = uint32_t( std::min< uint64_t >( in.UVar(), 0xFFFFFFFF ) );
    uint8_t const * flags = in.Take( nCycle );
    std::vector< int64_t > cols( size_t( nCycle ) * kColumns );
    for ( int c = 0; c < kColumns; ++c )
        for ( uint64_t i = 0; i < nCycle; ++i )
            cols[ size_t( c ) * nCycle + i ] = in.SVar();
    if ( !in.Ok() || !flags || !in.AtEnd() )
        return false;

    events.reserve( events.size() + size_t( nOther + nCycle ) + ( hasStart ? 1 : 0 ) );
    std::map< uint16_t, Quantized > prev;
    uint64_t next = 0;
    auto cycle = [&]() -> bool
    {
        if ( next >= nCycle || slots[ next ] >= nPlayers )
            return false;
        uint16_t const player = players[ slots[ next ] ];
        uint8_t const f = flags[ next ];
        int const kind = f & 3, turn = ( ( f >> 2 ) & 3 ) - 1, braking = f >> 4;
        if ( kind > Cycle_Brake || turn > 1 || braking > 1 )
            return false;
        Quantized const last = prev[ player ];
        auto col = [&]( int c ) { return cols[ size_t( c ) * nCycle + next ]; };
        Checked k;
        Quantized q;
        q.t = k.Add( last.t, col( 0 ) );
        // the low 16 bits of the sum, as unsigned numbers wrap
        q.turns = int64_t( ( uint64_t( last.turns ) + uint64_t( col( 1 ) ) ) & 0xFFFF );
        q.dx = k.Add( last.dx, col( 2 ) );
        q.dy = k.Add( last.dy, col( 3 ) );
        q.distance = k.Add( PredictDistance( last, q.t, k ), col( 4 ) );
        int64_t px, py;
        PredictPlace( last, q.distance, px, py, k );
        q.x = k.Add( px, col( 5 ) );
        q.y = k.Add( py, col( 6 ) );
        q.speed = k.Add( last.speed, col( 7 ) );
        q.rubber = k.Add( last.rubber, col( 8 ) );
        q.malus = k.Add( last.malus, col( 9 ) );
        q.reservoir = k.Add( last.reservoir, col( 10 ) );
        if ( !k.ok )
            return false;
        prev[ player ] = q;
        ++next;
        Event e;
        e.type = Ev_Cycle;
        CycleState & c = e.cycle;
        c.player = player;
        c.kind = uint8_t( kind );
        c.turnDir = int8_t( turn );
        c.braking = uint8_t( braking );
        c.turns = uint16_t( q.turns );
        c.t = float( double( q.t ) / kQT );
        c.x = float( double( q.x ) / kQPos );
        c.y = float( double( q.y ) / kQPos );
        c.dx = float( double( q.dx ) / kQDir );
        c.dy = float( double( q.dy ) / kQDir );
        c.distance = float( double( q.distance ) / kQPos );
        c.speed = float( double( q.speed ) / kQSpeed );
        c.rubber = float( double( q.rubber ) / kQSpeed );
        c.rubberMalus = float( double( q.malus ) / kQFine );
        c.brakeReservoir = float( double( q.reservoir ) / kQFine );
        if ( !Within( c.t, kTime ) || !Within( c.x, kCoord ) || !Within( c.y, kCoord ) || !Within( c.dx, 2 ) || !Within( c.dy, 2 ) ||
             !Within( c.distance, kCoord ) || !Within( c.speed, kCoord ) || !Within( c.rubber, kCoord ) || !Within( c.rubberMalus, kCoord ) ||
             !Within( c.brakeReservoir, kCoord ) )
            return false;
        events.push_back( std::move( e ) );
        return true;
    };
    for ( auto const & o : others )
    {
        // more cycle states before it than there are is bad input; checked first, so a huge gap costs no time
        if ( o.gap > nCycle - next )
            return false;
        for ( uint64_t k = 0; k < o.gap; ++k )
            if ( !cycle() )
                return false;
        Event e;
        EventReader reader( o.frame, 3 + o.length );
        bool const known = reader.Next( e );
        if ( reader.Bad() || ( known && reader.Consumed() != 3 + o.length ) )
            return false;
        if ( !known )
            continue;
        if ( e.type == Ev_Spawn )
        {
            Checked k;
            prev[ e.cycle.player ] = Quantize( e.cycle, k );
            if ( !k.ok )
                return false;
        }
        bool const setupDone = e.type == Ev_SetupDone;
        events.push_back( std::move( e ) );
        if ( setupDone && hasStart )
        {
            Event clock;
            clock.type = Ev_Clock;
            clock.clock.t = start;
            events.push_back( std::move( clock ) );
        }
    }
    while ( next < nCycle )
        if ( !cycle() )
            return false;
    return true;
}
}

bool WriteCompactFile( std::vector< uint8_t > & out, std::vector< Event > const & events )
{
    bool haveStart = false;
    float start = 0;
    std::vector< uint8_t > other;
    uint64_t nOther = 0, gap = 0, nCycle = 0;
    std::vector< uint16_t > players;
    std::map< uint16_t, size_t > slotOf;
    std::map< uint16_t, Quantized > prev;
    std::vector< uint8_t > slots, flags;
    std::vector< uint8_t > cols[ kColumns ];
    for ( Event const & e : events )
    {
        if ( e.type == Ev_Clock && !haveStart )
        {
            haveStart = true;
            start = e.clock.t;
        }
        // the inputs and bindings are for the full record only
        if ( e.type == Ev_Clock || e.type == Ev_Text || e.type == Ev_PingCharity || ( e.type == Ev_View && ( e.view.kind == ViewKind_Input || e.view.kind == ViewKind_Binding ) ) )
            continue;
        if ( e.type != Ev_Cycle )
        {
            PutUVar( other, gap );
            bool ok = true;
            switch ( e.type )
            {
            case Ev_Settings: ok = WriteSettings( other, e.settings ); break;
            case Ev_RoundBegin: ok = Write( other, e.round ); break;
            case Ev_Team: ok = Write( other, e.team ); break;
            case Ev_Player:
            {
                Player p = e.player;
                p.ping = 0;
                ok = Write( other, p );
                break;
            }
            case Ev_PlayerGone:
            case Ev_ZoneGone: ok = WriteGone( other, e.type, e.id, e.t ); break;
            case Ev_Spawn:
            {
                CycleState const & c = e.cycle;
                ok = Write( other, c, true );
                Checked k;
                prev[ c.player ] = Quantize( c, k );
                ok = ok && k.ok;
                break;
            }
            case Ev_Death: ok = Write( other, e.death ); break;
            case Ev_Zone: ok = Write( other, e.zone ); break;
            case Ev_SetupDone: ok = WriteSetupDone( other, e.t ); break;
            case Ev_RoundEnd: ok = Write( other, e.roundEnd ); break;
            case Ev_Auths: ok = WriteAuths( other, e.auths ); break;
            // the view stays: a public file never gets it (PublicCopy), the round's view file is made of it
            case Ev_View: ok = Write( other, e.view ); break;
            case Ev_MapFile: ok = Write( other, e.mapPart ); break;
            default: ok = false; break;
            }
            if ( !ok )
                return false;
            ++nOther;
            gap = 0;
            continue;
        }
        CycleState const & c = e.cycle;
        if ( c.kind > Cycle_Brake || c.turnDir < -1 || c.turnDir > 1 || c.braking > 1 )
            return false;
        auto slot = slotOf.find( c.player );
        if ( slot == slotOf.end() )
        {
            slot = slotOf.insert( std::make_pair( c.player, players.size() ) ).first;
            players.push_back( c.player );
        }
        // numbers past int64 cannot be written (the reader refuses them too)
        Checked k;
        Quantized const q = Quantize( c, k );
        Quantized const last = prev[ c.player ];
        int64_t px, py;
        PredictPlace( last, q.distance, px, py, k );
        int64_t const delta[ kColumns ] = { k.Sub( q.t, last.t ), k.Sub( q.turns, last.turns ), k.Sub( q.dx, last.dx ), k.Sub( q.dy, last.dy ),
                                            k.Sub( q.distance, PredictDistance( last, q.t, k ) ), k.Sub( q.x, px ), k.Sub( q.y, py ),
                                            k.Sub( q.speed, last.speed ), k.Sub( q.rubber, last.rubber ), k.Sub( q.malus, last.malus ),
                                            k.Sub( q.reservoir, last.reservoir ) };
        if ( !k.ok )
            return false;
        PutUVar( slots, slot->second );
        flags.push_back( uint8_t( c.kind | ( ( c.turnDir + 1 ) << 2 ) | ( c.braking << 4 ) ) );
        for ( int i = 0; i < kColumns; ++i )
            PutSVar( cols[i], delta[i] );
        prev[ c.player ] = q;
        ++nCycle;
        ++gap;
    }
    std::vector< uint8_t > raw;
    raw.push_back( kCompactLayout );
    raw.push_back( haveStart ? 1 : 0 );
    float const s = haveStart ? start : 0.f;
    uint8_t b[4];
    std::memcpy( b, &s, 4 );
    raw.insert( raw.end(), b, b + 4 );
    PutUVar( raw, nOther );
    PutUVar( raw, nCycle );
    PutUVar( raw, players.size() );
    for ( uint16_t p : players )
    {
        raw.push_back( uint8_t( p ) );
        raw.push_back( uint8_t( p >> 8 ) );
    }
    raw.insert( raw.end(), other.begin(), other.end() );
    raw.insert( raw.end(), slots.begin(), slots.end() );
    raw.insert( raw.end(), flags.begin(), flags.end() );
    for ( auto const & c : cols )
        raw.insert( raw.end(), c.begin(), c.end() );

    out.insert( out.end(), kMagic, kMagic + 4 );
    out.push_back( uint8_t( kVersionCompact ) );
    out.push_back( uint8_t( kVersionCompact >> 8 ) );
    out.push_back( 0 );
    out.push_back( 0 );
    for ( size_t at = 0; at < raw.size(); at += Limits::kMaxBlockRaw )
        if ( !WriteBlock( out, raw.data() + at, std::min< size_t >( raw.size() - at, Limits::kMaxBlockRaw ) ) )
            return false;
    return true;
}

namespace
{
FileResult ReadFileCore( uint8_t const * data, size_t size, std::vector< Event > & events )
{
    FileResult result;
    int const version = FileVersion( data, size );
    if ( !version )
        return result;
    result.headerOk = true;
    std::vector< uint8_t > compact;   // version 2: the stream is read whole, once all its blocks are here
    size_t pos = kFileHeaderSize;
    std::vector< uint8_t > raw;
    std::vector< uint8_t > carry; // an event may cross a block's end
    // version 1: a block of a few bytes inflates to a megabyte, so the inflated bytes and the events have limits of their own
    size_t const first = events.size();
    size_t inflated = 0;
    while ( pos < size )
    {
        size_t consumed = 0;
        BlockResult r = ReadBlock( data + pos, size - pos, raw, consumed );
        if ( r == Block_Incomplete )
        {
            result.truncated = true;
            return result;
        }
        if ( r == Block_Bad )
        {
            result.bad = true;
            return result;
        }
        pos += consumed;
        ++result.blocks;
        if ( version == kVersionCompact )
        {
            compact.insert( compact.end(), raw.begin(), raw.end() );
            if ( compact.size() > size_t( Limits::kMaxCompact ) )
            {
                result.bad = true;
                return result;
            }
            continue;
        }
        inflated += raw.size();
        if ( inflated > size_t( Limits::kMaxRaw ) )
        {
            result.bad = result.tooLarge = true;
            return result;
        }
        carry.insert( carry.end(), raw.begin(), raw.end() );
        EventReader reader( carry.data(), carry.size() );
        Event e;
        while ( reader.Next( e ) )
        {
            // one event past the limit stays in events: the caller sees that there are too many
            events.push_back( e );
            e = Event();
            if ( events.size() - first > size_t( Limits::kMaxEvents ) )
            {
                result.bad = result.tooLarge = true;
                return result;
            }
        }
        if ( reader.Bad() )
        {
            result.bad = true;
            return result;
        }
        carry.erase( carry.begin(), carry.begin() + reader.Consumed() );
        // an event can never need more than this: a larger rest is bad input
        if ( carry.size() > 70000 )
        {
            result.bad = true;
            return result;
        }
    }
    if ( !carry.empty() )
        result.truncated = true;
    if ( version == kVersionCompact && !DecodeCompact( compact.data(), compact.size(), events, result.tooLarge ) )
    {
        events.clear();
        result.bad = true;
    }
    return result;
}
}

FileResult ReadFile( uint8_t const * data, size_t size, std::vector< Event > & events )
{
    try
    {
        return ReadFileCore( data, size, events );
    }
    catch ( std::bad_alloc const & )
    {
        // the limits keep a file's memory bounded; a system short of memory refuses the file and goes on
        events.clear();
        events.shrink_to_fit();
        FileResult result;
        result.headerOk = true;
        result.bad = result.tooLarge = true;
        return result;
    }
}

// *** the queue

bool EventTime( Event const & e, float & t )
{
    switch ( e.type )
    {
    case Ev_Spawn:
    case Ev_Cycle:
        t = e.cycle.t;
        return true;
    case Ev_Death:
        t = e.death.t;
        return true;
    case Ev_Zone:
        t = e.zone.t;
        return true;
    case Ev_ZoneGone:
    case Ev_PlayerGone:
        t = e.t;
        return true;
    case Ev_RoundEnd:
        t = e.roundEnd.t;
        return true;
    case Ev_View:
        t = e.view.t;
        return true;
    case Ev_PingCharity:
        t = e.pingCharity.t;
        return true;
    case Ev_Text:
        t = e.text.t;
        return true;
    default:
        return false;
    }
}

int CyclePlayer( Event const & e )
{
    if ( e.type == Ev_Cycle || e.type == Ev_Spawn )
        return e.cycle.player;
    if ( e.type == Ev_Death )
        return e.death.player;
    return -1;
}

// The queue is a treap in queue order (no keys: a node's place is the count of nodes before it). Each node knows the count
// and the earliest due time of its part of the tree, so the rightmost event due at a time or before is found in O(log n).
struct EventQueue::Node
{
    Due d;
    Node * left = nullptr;
    Node * right = nullptr;
    Node * up = nullptr;
    uint32_t priority = 0;
    size_t count = 1;
    float earliest = 0;     //!< the earliest at of the part that is a number; NaN if none (no push stops at a NaN)
    int player = -1;        //!< CyclePlayer at the push
    bool barrier = false;   //!< a round start or a setup end: no push goes past it
};

namespace
{
typedef EventQueue::Due Due;

template< class N > size_t CountOf( N const * n )
{
    return n ? n->count : 0;
}

//! the earlier of two times; a NaN is no time
float Earlier( float a, float b )
{
    if ( a != a )
        return b;
    if ( b != b )
        return a;
    return a < b ? a : b;
}

template< class N > void Pull( N * n )
{
    n->count = 1 + CountOf( n->left ) + CountOf( n->right );
    n->earliest = n->d.at;
    if ( n->left )
    {
        n->earliest = Earlier( n->earliest, n->left->earliest );
        n->left->up = n;
    }
    if ( n->right )
    {
        n->earliest = Earlier( n->earliest, n->right->earliest );
        n->right->up = n;
    }
}

template< class N > N * Merge( N * a, N * b )
{
    if ( !a )
        return b;
    if ( !b )
        return a;
    if ( a->priority > b->priority )
    {
        a->right = Merge( a->right, b );
        Pull( a );
        return a;
    }
    b->left = Merge( a, b->left );
    Pull( b );
    return b;
}

//! the first k nodes to a, the rest to b
template< class N > void Split( N * n, size_t k, N * & a, N * & b )
{
    if ( !n )
    {
        a = b = nullptr;
        return;
    }
    if ( CountOf( n->left ) < k )
    {
        Split( n->right, k - CountOf( n->left ) - 1, n->right, b );
        a = n;
        Pull( a );
    }
    else
    {
        Split( n->left, k, a, n->left );
        b = n;
        Pull( b );
    }
}

//! the place of a node in the queue, from 0
template< class N > size_t PlaceOf( N const * n )
{
    size_t place = CountOf( n->left );
    for ( ; n->up; n = n->up )
        if ( n == n->up->right )
            place += CountOf( n->up->left ) + 1;
    return place;
}

//! the place of the last node with at <= t; -1 if none
template< class N > long long LastDueBy( N const * n, float t )
{
    size_t before = 0;
    while ( n )
    {
        if ( n->right && n->right->earliest <= t )
        {
            before += CountOf( n->left ) + 1;
            n = n->right;
        }
        else if ( n->d.at <= t )
            return (long long)( before + CountOf( n->left ) );
        else if ( n->left && n->left->earliest <= t )
            n = n->left;
        else
            return -1;
    }
    return -1;
}

template< class N > void DeleteAll( N * n )
{
    // the depth is O(log n): the recursion stays short
    if ( !n )
        return;
    DeleteAll( n->left );
    DeleteAll( n->right );
    delete n;
}

template< class N > void CopyAll( N const * n, std::vector< Due > & out )
{
    if ( !n )
        return;
    CopyAll( n->left, out );
    out.push_back( n->d );
    CopyAll( n->right, out );
}
}

size_t EventQueue::Size() const
{
    return CountOf( root_ );
}

EventQueue::Node * EventQueue::Leftmost() const
{
    Node * n = root_;
    while ( n && n->left )
        n = n->left;
    return n;
}

EventQueue::Due & EventQueue::Front()
{
    return Leftmost()->d;
}

void EventQueue::Clear()
{
    DeleteAll( root_ );
    root_ = nullptr;
    lastBarrier_ = nullptr;
    lastOf_.clear();
    bounds_.clear();
    inSetup_ = false;
    lastDue_ = -1e9f;
}

std::vector< EventQueue::Due > EventQueue::Items() const
{
    std::vector< Due > out;
    out.reserve( Size() );
    CopyAll( root_, out );
    return out;
}

void EventQueue::Push( Event && e )
{
    if ( e.type == Ev_RoundBegin )
    {
        inSetup_ = true;
        lastDue_ = -1e9f;
        bounds_.push_back( std::numeric_limits< float >::infinity() );
    }
    float t = 0;
    bool const timed = !inSetup_ && EventTime( e, t );
    // a round end goes last, as a round start does: the bounds stay in the order of the queue
    if ( e.type == Ev_RoundEnd )
        bounds_.push_back( e.roundEnd.t );
    if ( e.type == Ev_SetupDone )
        inSetup_ = false;
    std::unique_ptr< Node > made( new Node );
    Node * const node = made.get();
    seed_ ^= seed_ << 13;
    seed_ ^= seed_ >> 17;
    seed_ ^= seed_ << 5;
    node->priority = seed_;
    node->player = CyclePlayer( e );
    node->barrier = e.type == Ev_RoundBegin || e.type == Ev_SetupDone;
    // the place: the end for an event with no time, else just after the last event it does not go past
    size_t place = Size();
    if ( !timed )
        node->d.at = lastDue_;
    else
    {
        if ( t > lastDue_ )
            lastDue_ = t;
        if ( e.type == Ev_RoundEnd )
            t = 1e30f;
        node->d.at = t;
        long long stop = LastDueBy( root_, t );
        if ( lastBarrier_ )
            stop = std::max( stop, (long long)PlaceOf( lastBarrier_ ) );
        if ( node->player >= 0 )
        {
            auto const own = lastOf_.find( node->player );
            if ( own != lastOf_.end() )
                stop = std::max( stop, (long long)PlaceOf( own->second ) );
        }
        place = size_t( stop + 1 );
    }
    node->d.e = std::move( e );
    Pull( node );
    Node * a = nullptr;
    Node * b = nullptr;
    Split( root_, place, a, b );
    if ( a )
        a->up = nullptr;
    if ( b )
        b->up = nullptr;
    root_ = Merge( Merge( a, made.release() ), b );
    root_->up = nullptr;
    // the new event is the last of its cycle, and the last barrier: none goes past either
    if ( node->player >= 0 )
        lastOf_[ node->player ] = node;
    if ( node->barrier )
        lastBarrier_ = node;
}

void EventQueue::Pop()
{
    Node * front = Leftmost();
    Event const & e = front->d.e;
    if ( ( e.type == Ev_RoundBegin || e.type == Ev_RoundEnd ) && !bounds_.empty() )
        bounds_.pop_front();
    Node * a = nullptr;
    Node * b = nullptr;
    Split( root_, 1, a, b );
    root_ = b;
    if ( root_ )
        root_->up = nullptr;
    if ( front->player >= 0 )
    {
        auto const own = lastOf_.find( front->player );
        if ( own != lastOf_.end() && own->second == front )
            lastOf_.erase( own );
    }
    if ( lastBarrier_ == front )
        lastBarrier_ = nullptr;
    delete front;
}

bool EventQueue::FrontDue( float now ) const
{
    Node const * front = Leftmost();
    if ( !front )
        return false;
    Due const & d = front->d;
    float t = 0;
    if ( d.e.type == Ev_RoundEnd )
        return !EventTime( d.e, t ) || t <= now;
    if ( d.at <= now )
        return true;
    // the next bound is this round's end: when it is due, the round is over and the rest of it comes now
    return !bounds_.empty() && bounds_.front() <= now;
}

// *** settings

// *** text

namespace
{
char const * ViewActionName( int action )
{
    static char const * const names[] = { "left", "right", "brake", "brake_toggle", "glance_forward", "glance_back", "glance_right", "glance_left" };
    return action >= 0 && action < ViewAction_Count ? names[ action ] : "?";
}

char const * ViewDeviceName( int device )
{
    static char const * const names[] = { "none", "keyboard", "mouse", "gamepad", "touch" };
    return device >= 0 && device < ViewDevice_Count ? names[ device ] : "?";
}

char const * ViewTrustName( int trust )
{
    static char const * const names[] = { "unknown", "hw", "injected", "other" };
    return trust >= 0 && trust < ViewTrust_Count ? names[ trust ] : "?";
}
}

std::string ToText( Event const & e )
{
    char b[ 512 ];
    switch ( e.type )
    {
    case Ev_Settings:
        std::snprintf( b, sizeof b, "SETTINGS bytes=%d", int( e.settings.size() ) );
        return b;
    case Ev_RoundBegin:
        std::snprintf( b, sizeof b, "ROUND_BEGIN serial=%u rounds=%d sp=%d unix=%lld map=%.300s", e.round.serial, e.round.rounds,
                       e.round.singlePlayer, (long long)e.round.unixTime, e.round.map.c_str() );
        return b;
    case Ev_Team:
        std::snprintf( b, sizeof b, "TEAM id=%d rgb=%d,%d,%d score=%d name=%.300s", e.team.id, e.team.r, e.team.g, e.team.b, e.team.score, e.team.name.c_str() );
        return b;
    case Ev_Player:
        std::snprintf( b, sizeof b, "PLAYER id=%d team=%d rgb=%d,%d,%d score=%d ping=%.3f name=%.300s", e.player.id, e.player.team,
                       e.player.r, e.player.g, e.player.b, e.player.score, e.player.ping, e.player.name.c_str() );
        return b;
    case Ev_PlayerGone:
        std::snprintf( b, sizeof b, "PLAYER_GONE t=%.4f id=%d", e.t, e.id );
        return b;
    case Ev_ZoneGone:
        std::snprintf( b, sizeof b, "ZONE_GONE t=%.4f id=%d", e.t, e.id );
        return b;
    case Ev_SetupDone:
        std::snprintf( b, sizeof b, "SETUP_DONE t=%.4f", e.t );
        return b;
    case Ev_Spawn:
    case Ev_Cycle:
    {
        CycleState const & c = e.cycle;
        char const * name = e.type == Ev_Spawn ? "SPAWN" : c.kind == Cycle_Turn ? "TURN" : c.kind == Cycle_Brake ? "BRAKE" : "SAMPLE";
        int n = std::snprintf( b, sizeof b, "%s t=%.4f id=%d pos=%.3f,%.3f dir=%.2f,%.2f dist=%.3f speed=%.3f rubber=%.3f malus=%.3f brake=%d res=%.3f turns=%d",
                               name, c.t, c.player, c.x, c.y, c.dx, c.dy, c.distance, c.speed, c.rubber, c.rubberMalus, c.braking, c.brakeReservoir, c.turns );
        if ( c.kind == Cycle_Turn || c.kind == Cycle_Brake )
            n += std::snprintf( b + n, sizeof b - n, " turn=%d", c.turnDir );
        if ( e.type == Ev_Spawn )
            std::snprintf( b + n, sizeof b - n, " spawn_time=%.4g life=%u", c.spawnTime, c.life );
        return b;
    }
    case Ev_Death:
        std::snprintf( b, sizeof b, "DEATH t=%.4f id=%d killer=%d cause=%d pos=%.3f,%.3f dist=%.3f reason=%.300s", e.death.t, e.death.player, e.death.killer,
                       e.death.cause, e.death.x, e.death.y, e.death.distance, e.death.reason.c_str() );
        return b;
    case Ev_Zone:
        std::snprintf( b, sizeof b, "ZONE t=%.4f id=%d effect=%.60s ref=%.3f pos=%.3f,%.3f vel=%.3f,%.3f radius=%.3f%+.3f rot=%.3f%+.3f rgb=%.2f,%.2f,%.2f", e.zone.t, e.zone.id,
                       e.zone.effect.c_str(), e.zone.referenceTime, e.zone.posOffset[0], e.zone.posOffset[1], e.zone.posSlope[0], e.zone.posSlope[1],
                       e.zone.radiusOffset, e.zone.radiusSlope, e.zone.rotationOffset, e.zone.rotationSlope, e.zone.r, e.zone.g, e.zone.b );
        return b;
    case Ev_Clock:
        std::snprintf( b, sizeof b, "CLOCK t=%.4f wall=%.4f", e.clock.t, e.clock.wall );
        return b;
    case Ev_RoundEnd:
        std::snprintf( b, sizeof b, "ROUND_END t=%.4f winner=%d", e.roundEnd.t, e.roundEnd.winnerTeam );
        return b;
    case Ev_View:
    {
        View const & v = e.view;
        if ( v.kind == ViewKind_Key )
            std::snprintf( b, sizeof b, "VIEW t=%.4f id=%d key=%d %s%s", v.t, v.player, v.key, v.down ? "down" : "up", v.eventClock ? "" : " frame_clock" );
        else if ( v.kind == ViewKind_Mode )
            std::snprintf( b, sizeof b, "VIEW t=%.4f id=%d mode=%d", v.t, v.player, v.mode );
        else if ( v.kind == ViewKind_Setting )
            std::snprintf( b, sizeof b, "VIEW t=%.4f id=%d setting=%d value=%.4g", v.t, v.player, v.setting, v.value );
        else if ( v.kind == ViewKind_Pose )
            std::snprintf( b, sizeof b, "VIEW t=%.4f id=%d pose=%.2f,%.2f,%.2f yaw=%.3f pitch=%.3f fov=%.1f", v.t, v.player, v.x, v.y, v.z, v.yaw,
                           v.pitch, v.fov );
        else if ( v.kind == ViewKind_Input )
        {
            char slot[ 8 ];
            std::snprintf( slot, sizeof slot, v.slot == kNoSlot ? "none" : "%d", v.slot );
            std::snprintf( b, sizeof b, "VIEW t=%.4f id=%d input=%s %s slot=%s device=%s trust=%s%s%s", v.t, v.player, ViewActionName( v.action ),
                           v.down ? "down" : "up", slot, ViewDeviceName( v.device ), ViewTrustName( v.trust ), v.eventClock ? "" : " frame_clock",
                           v.taken ? "" : " not_taken" );
        }
        else if ( v.kind == ViewKind_Binding )
        {
            if ( v.slots == 0 )
                std::snprintf( b, sizeof b, "VIEW t=%.4f id=%d binding action=%s none", v.t, v.player, ViewActionName( v.action ) );
            else if ( v.device == ViewDevice_Keyboard )
                std::snprintf( b, sizeof b, "VIEW t=%.4f id=%d binding action=%s slot=%d of=%d device=keyboard row=%d col=%d", v.t, v.player,
                               ViewActionName( v.action ), v.slot, v.slots, v.row, v.col );
            else
                std::snprintf( b, sizeof b, "VIEW t=%.4f id=%d binding action=%s slot=%d of=%d device=%s button=%d", v.t, v.player,
                               ViewActionName( v.action ), v.slot, v.slots, ViewDeviceName( v.device ), v.row );
        }
        else
            std::snprintf( b, sizeof b, "VIEW t=%.4f id=%d kind=%d", v.t, v.player, v.kind );
        return b;
    }
    case Ev_PingCharity:
        std::snprintf( b, sizeof b, "PING_CHARITY t=%.4f %s id=%d value=%d", e.pingCharity.t, e.pingCharity.of ? "server" : "player",
                       e.pingCharity.player, int( e.pingCharity.value ) );
        return b;
    case Ev_MapFile:
        std::snprintf( b, sizeof b, "MAP_FILE part=%d/%d bytes=%d", e.mapPart.part, e.mapPart.parts, int( e.mapPart.bytes.size() ) );
        return b;
    case Ev_Text:
        std::snprintf( b, sizeof b, "TEXT t=%.4f kind=%d player=%d text=%.300s", e.text.t, e.text.kind, e.text.player, e.text.text.c_str() );
        return b;
    case Ev_Auths:
    {
        std::string out = "AUTHS";
        for ( Auth const & a : e.auths )
        {
            if ( out.size() > 800 )
            {
                out += " ...";
                break;
            }
            out += " " + std::to_string( a.player ) + "=" + a.auth.substr( 0, 80 );
        }
        return out;
    }
    default:
        std::snprintf( b, sizeof b, "UNKNOWN type=%d", e.type );
        return b;
    }
}
}
