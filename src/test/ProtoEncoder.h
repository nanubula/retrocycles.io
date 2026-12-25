#ifndef ArmageTron_PROTOENCODER_H
#define ArmageTron_PROTOENCODER_H

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

//! writes protocol buffers for the tests of network/nProtoWire
class ProtoEncoder
{
public:
    std::vector< unsigned char > bytes;

    static void Varint( std::vector< unsigned char > & to, uint64_t value )
    {
        for ( ; value >= 0x80; value >>= 7 )
            to.push_back( static_cast< unsigned char >( value | 0x80 ) );
        to.push_back( static_cast< unsigned char >( value ) );
    }
    ProtoEncoder & Int( int field, int64_t value )      // int32, uint32, bool
    {
        Varint( bytes, field << 3 );
        Varint( bytes, uint64_t( value ) );
        return *this;
    }
    ProtoEncoder & SInt( int field, int value )         // sint32
    {
        return Int( field, ( uint32_t( value ) << 1 ) ^ uint32_t( value >> 31 ) );
    }
    ProtoEncoder & Float( int field, float value )
    {
        Varint( bytes, field << 3 | 5 );
        Raw( bytes, value );
        return *this;
    }
    ProtoEncoder & Text( int field, std::string const & text )
    {
        Varint( bytes, field << 3 | 2 );
        Varint( bytes, text.size() );
        bytes.insert( bytes.end(), text.begin(), text.end() );
        return *this;
    }
    ProtoEncoder & Sub( int field, ProtoEncoder const & message )
    {
        return Text( field, std::string( message.bytes.begin(), message.bytes.end() ) );
    }
    unsigned char const * Begin() const { return bytes.data(); }
    unsigned char const * End() const { return bytes.data() + bytes.size(); }

    static void Raw( std::vector< unsigned char > & to, float value )
    {
        uint32_t bits;
        memcpy( &bits, &value, 4 );
        for ( int i = 0; i < 4; ++i )
            to.push_back( static_cast< unsigned char >( bits >> ( 8 * i ) ) );
    }

    //! offset + slope * t
    static ProtoEncoder Function( float offset, float slope )
    {
        return ProtoEncoder().Float( 1, offset ).Float( 2, slope );
    }

    //! a packet's bytes of the message: descriptor, frame, content
    std::vector< unsigned char > Framed( unsigned short descriptor, unsigned short id, unsigned short back = 0 ) const
    {
        std::vector< unsigned char > out;
        descriptor |= 0x8000;
        out.push_back( descriptor >> 8 );
        out.push_back( descriptor & 255 );
        out.push_back( ( id ? 1 : 0 ) | ( back ? 2 : 0 ) );
        if ( id )
        {
            out.push_back( id >> 8 );
            out.push_back( id & 255 );
        }
        if ( back )
            Varint( out, back );
        Varint( out, bytes.size() );
        out.insert( out.end(), bytes.begin(), bytes.end() );
        return out;
    }
};

#endif
