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

#include "nProtoWire.h"

#include <cassert>
#include <cmath>
#include <cstring>

#include "nProtoSchema.inc"

namespace
{
int const s_typeCount = sizeof( s_types ) / sizeof( s_types[0] );

// the wire types of protocol buffers
enum { Wire_Varint = 0, Wire_64 = 1, Wire_Bytes = 2, Wire_32 = 5 };

bool ReadVarint( unsigned char const * & read, unsigned char const * end, uint64_t & value )
{
    value = 0;
    for ( int shift = 0; shift < 70; shift += 7 )
    {
        if ( read >= end )
            return false;
        unsigned char const c = *read++;
        if ( shift < 64 )
            value |= uint64_t( c & 0x7f ) << shift;
        if ( !( c & 0x80 ) )
            return true;
    }
    return false;
}

uint32_t ReadFixed32( unsigned char const * read )
{
    return uint32_t( read[0] ) | uint32_t( read[1] ) << 8 | uint32_t( read[2] ) << 16 | uint32_t( read[3] ) << 24;
}

int WireType( nProtoField::Kind kind )
{
    switch ( kind )
    {
    case nProtoField::Float:
    case nProtoField::SFixed32:
        return Wire_32;
    case nProtoField::Double:
        return Wire_64;
    case nProtoField::String:
    case nProtoField::Message:
        return Wire_Bytes;
    default:
        return Wire_Varint;
    }
}

//! reads one number; false: the bytes end too early
bool ReadNumber( nProtoField::Kind kind, unsigned char const * & read, unsigned char const * end, double & number )
{
    switch ( WireType( kind ) )
    {
    case Wire_32:
        {
            if ( end - read < 4 )
                return false;
            uint32_t const bits = ReadFixed32( read );
            read += 4;
            if ( kind == nProtoField::SFixed32 )
                number = int32_t( bits );
            else
            {
                float value;
                memcpy( &value, &bits, 4 );
                number = value;
            }
            break;
        }
    case Wire_64:
        {
            if ( end - read < 8 )
                return false;
            uint64_t const bits = uint64_t( ReadFixed32( read ) ) | uint64_t( ReadFixed32( read + 4 ) ) << 32;
            read += 8;
            memcpy( &number, &bits, 8 );
            break;
        }
    default:
        {
            uint64_t value;
            if ( !ReadVarint( read, end, value ) )
                return false;
            uint32_t const low = uint32_t( value );
            if ( kind == nProtoField::SInt32 )
                number = int32_t( ( low >> 1 ) ^ ( 0u - ( low & 1 ) ) );
            else if ( kind == nProtoField::UInt32 )
                number = low;
            else if ( kind == nProtoField::Bool )
                number = value != 0;
            else
                number = int32_t( low );
        }
    }
    if ( !std::isfinite( number ) )
        number = 0;
    return true;
}

//! skips a field that nobody reads
bool SkipField( int wireType, unsigned char const * & read, unsigned char const * end )
{
    uint64_t length = 0;
    switch ( wireType )
    {
    case Wire_Varint:
        return ReadVarint( read, end, length );
    case Wire_64:
        length = 8;
        break;
    case Wire_32:
        length = 4;
        break;
    case Wire_Bytes:
        if ( !ReadVarint( read, end, length ) )
            return false;
        break;
    default:
        return false;
    }
    if ( length > uint64_t( end - read ) )
        return false;
    read += length;
    return true;
}
}

nProtoDescriptor const * nProto_FindDescriptor( unsigned short id )
{
    for ( nProtoDescriptor const & descriptor : s_descriptors )
        if ( descriptor.id == id )
            return &descriptor;
    return NULL;
}

// *******************************************************************************************
// nProtoMessage
// *******************************************************************************************

nProtoMessage::nProtoMessage( int type )
        : type_( type )
{
    assert( type >= 0 && type < s_typeCount );
    slots_.resize( Type().count );
}

nProtoMessage::nProtoMessage( nProtoMessage const & other )
        : type_( other.type_ )
{
    slots_.resize( other.slots_.size() );
    for ( size_t i = 0; i < slots_.size(); ++i )
    {
        Slot const & from = other.slots_[i];
        slots_[i].set = from.set;
        slots_[i].number = from.number;
        if ( from.rest )
            slots_[i].rest.reset( new Rest( *from.rest ) );
    }
}

nProtoMessage & nProtoMessage::operator=( nProtoMessage const & other )
{
    if ( this != &other )
        *this = nProtoMessage( other );
    return *this;
}

nProtoType const & nProtoMessage::Type() const
{
    return s_types[ type_ ];
}

nProtoMessage::Rest & nProtoMessage::AccessRest( Slot & slot )
{
    if ( !slot.rest )
        slot.rest.reset( new Rest );
    return *slot.rest;
}

bool nProtoMessage::Parse( unsigned char const * read, unsigned char const * end )
{
    nProtoType const & type = Type();
    while ( read < end )
    {
        uint64_t key;
        if ( !ReadVarint( read, end, key ) )
            return false;
        int const wireType = int( key & 7 );
        uint64_t const number = key >> 3;

        int found = -1;
        for ( int i = 0; i < type.count && found < 0; ++i )
            if ( type.fields[i].kind != nProtoField::Marker && uint64_t( type.fields[i].number ) == number )
                found = i;

        bool ok;
        if ( found < 0 )
            ok = SkipField( wireType, read, end );
        else
            ok = ParseField( type.fields[ found ], slots_[ found ], wireType, read, end );
        if ( !ok )
            return false;
    }
    return true;
}

bool nProtoMessage::ParseField( nProtoField const & field, Slot & slot, int wireType, unsigned char const * & read, unsigned char const * end )
{
    bool const isNumber = field.kind != nProtoField::String && field.kind != nProtoField::Message;
    bool const packed = isNumber && field.repeated && wireType == Wire_Bytes;
    if ( !packed && wireType != WireType( field.kind ) )
        return SkipField( wireType, read, end );

    if ( isNumber && !packed )
    {
        double number;
        if ( !ReadNumber( field.kind, read, end, number ) )
            return false;
        slot.set = true;
        if ( field.repeated )
            AccessRest( slot ).numbers.push_back( number );
        else
            slot.number = number;
        return true;
    }

    uint64_t length;
    if ( !ReadVarint( read, end, length ) || length > uint64_t( end - read ) )
        return false;
    unsigned char const * const begin = read;
    read += length;
    slot.set = true;
    Rest & rest = AccessRest( slot );

    if ( packed )
    {
        unsigned char const * run = begin;
        while ( run < read )
        {
            double number;
            if ( !ReadNumber( field.kind, run, read, number ) )
                return false;
            rest.numbers.push_back( number );
        }
        return true;
    }

    if ( field.kind == nProtoField::String )
    {
        rest.text.assign( reinterpret_cast< char const * >( begin ), size_t( length ) );
        return true;
    }

    // a message: on top of the one that is there, or one more of a repeated field
    if ( field.repeated || rest.messages.empty() )
        rest.messages.push_back( nProtoMessage( field.message ) );
    return rest.messages.back().Parse( begin, read );
}

void nProtoMessage::ClearRepeated()
{
    nProtoType const & type = Type();
    for ( int i = 0; i < type.count; ++i )
    {
        Slot & slot = slots_[i];
        if ( type.fields[i].repeated )
            slot = Slot();
        else if ( slot.rest )
            for ( nProtoMessage & message : slot.rest->messages )
                message.ClearRepeated();
    }
}

int nProtoMessage::Find( char const * field ) const
{
    nProtoType const & type = Type();
    for ( int i = 0; i < type.count; ++i )
        if ( !strcmp( type.fields[i].name, field ) )
            return i;
    assert( 0 );
    return -1;
}

bool nProtoMessage::Has( char const * field ) const
{
    int const i = Find( field );
    return i >= 0 && slots_[i].set;
}

double nProtoMessage::Number( char const * field ) const
{
    int const i = Find( field );
    if ( i < 0 )
        return 0;
    return slots_[i].set ? slots_[i].number : Type().fields[i].defaultNumber;
}

std::string nProtoMessage::String( char const * field ) const
{
    int const i = Find( field );
    if ( i < 0 )
        return "";
    return slots_[i].rest ? slots_[i].rest->text : Type().fields[i].defaultString;
}

nProtoMessage const * nProtoMessage::Sub( char const * field ) const
{
    return Sub( field, 0 );
}

int nProtoMessage::Size( char const * field ) const
{
    int const i = Find( field );
    if ( i < 0 || !slots_[i].rest )
        return 0;
    Rest const & rest = *slots_[i].rest;
    return int( Type().fields[i].kind == nProtoField::Message ? rest.messages.size() : rest.numbers.size() );
}

double nProtoMessage::Number( char const * field, int n ) const
{
    int const i = Find( field );
    if ( i < 0 || n < 0 || !slots_[i].rest || size_t( n ) >= slots_[i].rest->numbers.size() )
        return 0;
    return slots_[i].rest->numbers[n];
}

nProtoMessage const * nProtoMessage::Sub( char const * field, int n ) const
{
    int const i = Find( field );
    if ( i < 0 || n < 0 || !slots_[i].rest || size_t( n ) >= slots_[i].rest->messages.size() )
        return NULL;
    return &slots_[i].rest->messages[n];
}

//! as 0.4 tells them (sn_FilterString)
static bool IsRaw( char const * name )
{
    return strstr( name, "_raw" ) != NULL;
}

void nProtoMessage::StreamValue( nProtoSink & sink, nProtoField const & field, double number, std::string const & text )
{
    switch ( field.kind )
    {
    case nProtoField::Int32:
    case nProtoField::SInt32:
    case nProtoField::SFixed32:
        sink.Int( int( number ) );
        break;
    case nProtoField::UInt32:
        sink.Short( static_cast< unsigned short >( uint32_t( number ) ) );
        break;
    case nProtoField::Bool:
        sink.Bool( number != 0 );
        break;
    case nProtoField::Float:
        sink.Real( float( number ) );
        break;
    case nProtoField::String:
        if ( IsRaw( field.name ) )
            sink.Raw( text );
        else
            sink.String( text );
        break;
    default:
        // a double has no place in the old format (it stands behind the last Marker)
        break;
    }
}

// The rules of nProtoBufDescriptorBase::StreamToDefault of 0.4: the fields in their order, a message inside with the rule
// it stands under: the first field (the base of an object's message) is cut into sections like the message itself, any
// other one is plain.
void nProtoMessage::Stream( nProtoSink & sink, Section section ) const
{
    nProtoType const & type = Type();
    int current = Section_First;
    for ( int i = 0; i < type.count; ++i )
    {
        nProtoField const & field = type.fields[i];
        Slot const & slot = slots_[i];
        if ( field.kind == nProtoField::Marker )
        {
            current <<= 2;
            if ( current > section )
                break;
            continue;
        }

        bool const base = i == 0 && field.kind == nProtoField::Message && !field.repeated;
        if ( !( section & current ) && !base )
            continue;

        if ( field.repeated )
        {
            if ( !slot.rest )
                continue;
            Rest const & rest = *slot.rest;
            if ( i == 0 )
            {
                // the message is a list: no length
                for ( double number : rest.numbers )
                    StreamValue( sink, field, number, "" );
                for ( nProtoMessage const & message : rest.messages )
                    message.Stream( sink, Section_First );
            }
            else if ( !rest.messages.empty() )
            {
                // the segments of a wall: their count, then the last one first
                sink.Short( static_cast< unsigned short >( rest.messages.size() ) );
                for ( size_t j = rest.messages.size(); j-- > 0; )
                    rest.messages[j].Stream( sink, Section_First );
            }
        }
        else if ( field.kind == nProtoField::Message )
        {
            Section const inside = base ? section : Section_First;
            if ( slot.rest && !slot.rest->messages.empty() )
                slot.rest->messages[0].Stream( sink, inside );
            else
                nProtoMessage( field.message ).Stream( sink, inside );
        }
        else
            StreamValue( sink, field, slot.set ? slot.number : field.defaultNumber,
                         slot.rest ? slot.rest->text : std::string( field.defaultString ) );
    }
}

// *******************************************************************************************
// nProtoHeader, nProtoCache
// *******************************************************************************************

bool nProtoHeader::Read( unsigned char const * & read, unsigned char const * end )
{
    enum { Flag_MessageID = 1, Flag_CacheRef = 2 };

    if ( read >= end )
        return false;
    int const flags = *read++;
    if ( flags & ~( Flag_MessageID | Flag_CacheRef ) )
        return false;
    if ( flags & Flag_MessageID )
    {
        if ( end - read < 2 )
            return false;
        messageID = static_cast< unsigned short >( read[0] << 8 | read[1] );
        read += 2;
    }
    uint64_t value;
    if ( flags & Flag_CacheRef )
    {
        if ( flags & Flag_MessageID )
        {
            // how many messages back
            if ( !ReadVarint( read, end, value ) )
                return false;
            cacheRef = static_cast< unsigned short >( messageID - value );
        }
        else
        {
            if ( end - read < 2 )
                return false;
            cacheRef = static_cast< unsigned short >( read[0] << 8 | read[1] );
            read += 2;
        }
    }
    if ( !ReadVarint( read, end, value ) || value > uint64_t( end - read ) )
        return false;
    length = static_cast< unsigned int >( value );
    return true;
}

void nProtoCache::SetSize( int messages )
{
    // the server refers at most `messages` back from its newest message; some more, as messages come out of order
    long const most = 0xffff;
    long const back = 100 + 2 * long( messages < 0 ? 0 : messages > most ? most : messages );
    backlog_ = static_cast< unsigned long >( back > most ? most : back );
}

void nProtoCache::Clear()
{
    types_.clear();
    backlog_ = 2100;
}

void nProtoCache::Add( unsigned long messageIDBig, Pointer const & message )
{
    if ( types_.empty() )
        types_.resize( s_typeCount );
    std::deque< Entry > & entries = types_[ message->TypeIndex() ];
    entries.push_back( Entry{ messageIDBig, message } );
    while ( long( messageIDBig - entries.front().id ) > long( backlog_ ) )
        entries.pop_front();
}

nProtoCache::Pointer nProtoCache::Find( int type, unsigned short messageID ) const
{
    if ( types_.empty() )
        return Pointer();
    std::deque< Entry > const & entries = types_[ type ];
    for ( auto entry = entries.rbegin(); entry != entries.rend(); ++entry )
        if ( ( entry->id & 0xffff ) == messageID )
            return entry->message;
    return Pointer();
}

std::string nProto_Latin1( std::string const & utf8 )
{
    std::string latin1;
    latin1.reserve( utf8.size() );
    for ( size_t i = 0; i < utf8.size(); )
    {
        unsigned char const c = utf8[i];
        int const more = c < 0x80 ? 0 : c >= 0xc2 && c < 0xe0 ? 1 : c >= 0xe0 && c < 0xf0 ? 2 : c >= 0xf0 && c < 0xf5 ? 3 : -1;
        bool valid = more >= 0 && i + more < utf8.size();
        unsigned int code = more > 0 ? c & ( 0x3f >> more ) : c;
        for ( int k = 1; valid && k <= more; ++k )
        {
            unsigned char const next = utf8[ i + k ];
            valid = ( next & 0xc0 ) == 0x80;
            code = code << 6 | ( next & 0x3f );
        }
        if ( !valid )
            return utf8;    // not UTF-8: Latin-1 already, as 0.4 takes it too
        latin1 += code < 256 ? char( code ) : '_';
        i += more + 1;
    }
    return latin1;
}
