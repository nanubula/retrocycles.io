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

#include "nProtoBridge.h"

#include "nConfig.h"
#include "nNetObject.h"
#include "nProtoWire.h"
#include "nSocket.h"

#include <cstring>
#include <map>

// *******************************************************************************************
// which server speaks what
// *******************************************************************************************

typedef std::map< std::string, nVersion > nServerVersions;

static nServerVersions & sn_ServerVersions()
{
    static nServerVersions versions;
    return versions;
}

static std::string sn_ServerKey( nAddress const & server )
{
    return std::string( static_cast< char const * >( server.ToString() ) );
}

void sn_NoteServerVersion( nAddress const & server, nVersion const & version )
{
    nServerVersions & versions = sn_ServerVersions();
    // far more servers than there are: somebody plays with us
    if ( versions.size() > 5000 )
        versions.clear();
    versions[ sn_ServerKey( server ) ] = version;
}

bool sn_KnowsServerVersion( nAddress const & server )
{
    return sn_ServerVersions().count( sn_ServerKey( server ) ) > 0;
}

nVersion sn_LoginVersion( nAddress const & server )
{
    nServerVersions const & versions = sn_ServerVersions();
    nServerVersions::const_iterator const known = versions.find( sn_ServerKey( server ) );
    if ( known != versions.end() && known->second.Max() >= sn_protoVersionFirst )
        return nVersion( sn_MyVersion().Min(), sn_protoVersionLast );
    return sn_MyVersion();
}

int sn_MaxLoginVersion()
{
    return sn_protoVersionLast;
}

// *******************************************************************************************
// the messages of the connection
// *******************************************************************************************

static nProtoCache & sn_ProtoCache()
{
    static nProtoCache cache;
    return cache;
}

// how many messages back the server's messages refer
static int sn_messageCacheSize = 1000;
static nReceivedSetting< int > sn_messageCacheSizeConf( "MESSAGE_CACHE_SIZE", sn_messageCacheSize );

static void sn_ProtoLoginCallback()
{
    if ( nCallbackLoginLogout::User() == 0 && !nCallbackLoginLogout::Login() )
    {
        sn_ProtoCache().Clear();
        nReceivedSettingBase::ResetAll();
    }
}
static nCallbackLoginLogout sn_protoLoginCallback( &sn_ProtoLoginCallback );

tJUST_CONTROLLED_PTR< nMessage > sn_ReadProtoMessage( unsigned char const * & read, unsigned char const * end, unsigned short sender )
{
    if ( end - read < 2 )
        nReadError( true );
    unsigned short const descriptor = static_cast< unsigned short >( ( read[0] << 8 | read[1] ) & ~sn_protoFlag );
    read += 2;

    nProtoHeader header;
    if ( !header.Read( read, end ) )
        nReadError( true );
    unsigned char const * const payload = read;
    read += header.length;

    nProtoCache::Pointer message;
    if ( nProtoDescriptor const * known = nProto_FindDescriptor( descriptor ) )
    {
        nProtoMessage content( known->type );
        if ( header.cacheRef )
        {
            nProtoCache::Pointer const earlier = sender == 0 ? sn_ProtoCache().Find( known->type, header.cacheRef ) : nProtoCache::Pointer();
            if ( !earlier )
                return NULL;
            content = *earlier;
            content.ClearRepeated();
        }
        if ( !content.Parse( payload, read ) )
            return NULL;
        message = std::make_shared< nProtoMessage const >( std::move( content ) );
    }

    // a message nobody knows is acknowledged like any other, or the server would send it for ever. It keeps the flag, so
    // that no handler of the old format has its number
    unsigned short const number = message ? descriptor : static_cast< unsigned short >( descriptor | sn_protoFlag );
    tJUST_CONTROLLED_PTR< nMessage > ret = tNEW( nMessage )( number, header.messageID, sender, message );

    if ( message && header.messageID && sender == 0 )
    {
        sn_ProtoCache().SetSize( sn_messageCacheSize );
        sn_ProtoCache().Add( ret->MessageIDBig(), message );
    }
    return ret;
}

// *******************************************************************************************
// the old format
// *******************************************************************************************

namespace
{
class nMessageSink: public nProtoSink
{
public:
    explicit nMessageSink( nMessage & m ): m_( m ) {}
    void Short( unsigned short value ) override { m_.Write( value ); }
    void Int( int value ) override { m_ << value; }
    void Real( float value ) override { m_ << REAL( value ); }
    void Bool( bool value ) override { m_ << value; }
    void String( std::string const & utf8 ) override { m_ << tString( nProto_Latin1( utf8 ).c_str() ); }
    void Raw( std::string const & bytes ) override { m_ << tString( bytes.c_str() ); }
private:
    nMessage & m_;
};

void WriteFunction( nProtoSink & sink, float offset, float slope )
{
    // tFunction's operator <<: the 1 says "linear"
    sink.Short( 1 );
    sink.Real( offset );
    sink.Real( slope );
}

void WriteFunction( nProtoSink & sink, nProtoMessage const * function )
{
    WriteFunction( sink, function ? function->Real( "offset" ) : 0, function ? function->Real( "slope" ) : 0 );
}

//! the shape of a zone, as the round zone of the old format (gZone::WriteCreate and WriteSync) that comes closest. The
//! rest is read from the message itself (gShapeZone::ReadSync)
void StreamShape( nProtoSink & sink, nProtoMessage const & message, nProtoMessage::Section section )
{
    nProtoMessage const & shape = *message.Sub( "base" );
    nProtoMessage const & object = *shape.Sub( "base" );

    object.Stream( sink, section );
    if ( section == nProtoMessage::Section_First )
    {
        sink.Real( shape.Real( "creation_time" ) );
        return;
    }

    nProtoMessage const * const color = shape.Sub( "color" );
    sink.Real( color ? color->Real( "r" ) : 1 );
    sink.Real( color ? color->Real( "g" ) : 1 );
    sink.Real( color ? color->Real( "b" ) : 1 );
    sink.Real( shape.Real( "reference_time" ) );
    WriteFunction( sink, shape.Sub( "pos_x" ) );
    WriteFunction( sink, shape.Sub( "pos_y" ) );

    // the radius: scale times radius, without the term in t^2. Nothing for a zone that is not to be seen
    float offset = 0, slope = 0;
    bool const hidden = color && color->Has( "a" ) && color->Real( "a" ) < .01f;
    nProtoMessage const * const scale = shape.Sub( "scale" );
    nProtoMessage const * const radius = !strcmp( message.Type().name, "Zone.ShapeCircleSync" ) ? message.Sub( "radius" ) : NULL;
    if ( scale && radius && !hidden )
    {
        offset = scale->Real( "offset" ) * radius->Real( "offset" );
        slope = scale->Real( "offset" ) * radius->Real( "slope" ) + scale->Real( "slope" ) * radius->Real( "offset" );
    }
    WriteFunction( sink, offset, slope );

    nProtoMessage const * const rotation = shape.Sub( "rotation2" );
    WriteFunction( sink, rotation ? float( rotation->Number( "coefficients", 1 ) ) : 0,
                   rotation ? float( rotation->Number( "coefficients", 2 ) ) : 0 );
}

bool TranslateObject( nMessage & m, nProtoDescriptor const & descriptor )
{
    static nDescriptor & sync = nNetObject::SyncDescriptor();
    bool const shape = descriptor.kind == nProtoDescriptor::Shape;
    nProtoMessage const & message = *m.Proto();

    // the innermost base has the object's id
    nProtoMessage const * object = &message;
    while ( object && strcmp( object->Type().name, "Network.NetObjectSync" ) )
        object = object->Sub( "base" );
    if ( !object || !object->Has( "object_id" ) )
        return false;
    unsigned short const id = static_cast< unsigned short >( object->Number( "object_id" ) );

    unsigned short ours = descriptor.id;
    if ( shape )
        ours = strcmp( message.Type().name, "Zone.ShapeCircleSync" ) ? sn_shapePolygonDescriptor : sn_shapeCircleDescriptor;

    // the same message creates an object and syncs it
    nMessageSink sink( m );
    nNetObject * known = nNetObject::ObjectDangerous( id );
    // An object that is gone can still get a late sync, which must not bring it back: it goes to the old object. But the
    // server uses the id again, not before a thousand others were freed: that is a new object
    REAL const gone = known ? known->TimeSinceDeletion() : -1;
    if ( gone >= 0 && object->Has( "owner_id" ) && ( known->CreatorDescriptor().ID() != ours || gone > 10 ) )
        known = NULL;
    if ( known )
    {
        if ( known->CreatorDescriptor().ID() != ours )
            return false;
        sink.Short( id );
        m.BendDescriptor( sync.ID() );
    }
    else
    {
        // only the first message has the owner; a later one of an object that is gone creates nothing
        if ( !object->Has( "owner_id" ) )
            return false;
        if ( shape )
            StreamShape( sink, message, nProtoMessage::Section_First );
        else
            message.Stream( sink, nProtoMessage::Section_First );
        m.BendDescriptor( ours );
    }

    if ( shape )
        StreamShape( sink, message, nProtoMessage::Section_Second );
    else
        message.Stream( sink, nProtoMessage::Section_Second );
    return true;
}
}

bool sn_TranslateProtoMessage( nMessage & m )
{
    nProtoDescriptor const * const descriptor = nProto_FindDescriptor( m.Descriptor() );
    if ( !descriptor || !m.Proto() )
        return false;

    switch ( descriptor->kind )
    {
    case nProtoDescriptor::Plain:
        {
            nMessageSink sink( m );
            m.Proto()->Stream( sink, nProtoMessage::Section_First );
            return true;
        }
    case nProtoDescriptor::Config:
        return nConfItemBase::s_TranslateConfig( m );
    case nProtoDescriptor::Object:
    case nProtoDescriptor::Shape:
        return TranslateObject( m, *descriptor );
    }
    return false;
}
