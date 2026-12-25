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

#ifndef ArmageTron_PROTO_WIRE_H
#define ArmageTron_PROTO_WIRE_H

// Reads the messages of Armagetron Advanced 0.4 servers (protocol 21 and up: protocol buffers), without the protobuf
// library: the tables of nProtoSchema.inc say what a message holds. Nothing here knows the game or the network; the way
// into the game is nProtoBridge.h. Everything read comes from a stranger's server: each length is checked, a field that
// is not in the tables is skipped, and a number that is not finite reads as 0.

#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

//! a field of a message
struct nProtoField
{
    enum Kind
    {
        Marker,     //!< not data: the end of a section of the old stream format
        Int32, SInt32, UInt32, SFixed32, Bool, Float, Double, String, Message
    };

    char const * name;
    int number;                 //!< the field's number on the wire
    Kind kind;
    bool repeated;
    int message;                //!< Message: the index of its type
    double defaultNumber;       //!< the value of a field that is not there
    char const * defaultString;
};

//! a type of message
struct nProtoType
{
    char const * name;
    nProtoField const * fields;
    int count;
};

//! what a server sends under a descriptor's id
struct nProtoDescriptor
{
    enum Kind
    {
        Plain,      //!< the old format has the same message under the same id
        Object,     //!< a network object: created by its first message, synced by the next ones
        Shape,      //!< a network object that the old format does not have: the shape of a zone
        Config      //!< a setting
    };

    unsigned short id;
    int type;
    Kind kind;
};

//! the descriptor of an id (without the flag), or NULL: nothing the game reads
nProtoDescriptor const * nProto_FindDescriptor( unsigned short id );

//! where the values of a message go in the old stream format
class nProtoSink
{
public:
    virtual ~nProtoSink() {}
    virtual void Short( unsigned short value ) = 0;
    virtual void Int( int value ) = 0;
    virtual void Real( float value ) = 0;
    virtual void Bool( bool value ) = 0;
    virtual void String( std::string const & utf8 ) = 0;
    virtual void Raw( std::string const & bytes ) = 0;      //!< a string whose bytes count (fields "..._raw": they go into a hash)
};

//! a message, as a tree of values
class nProtoMessage
{
public:
    //! the sections of the old stream format (the Markers end them)
    enum Section
    {
        Section_First = 1,      //!< all of a plain message; what creates an object
        Section_Second = 4      //!< an object's state
    };

    explicit nProtoMessage( int type );
    nProtoMessage( nProtoMessage const & other );
    nProtoMessage( nProtoMessage && other ) = default;
    nProtoMessage & operator=( nProtoMessage const & other );
    nProtoMessage & operator=( nProtoMessage && other ) = default;

    nProtoType const & Type() const;
    int TypeIndex() const { return type_; }

    //! reads the wire format on top of what is there: a field that comes replaces its value, a repeated one adds to it.
    //! false: the bytes are damaged (what came before the damage is read)
    bool Parse( unsigned char const * read, unsigned char const * end );

    //! removes all repeated fields, in the messages inside too: they do not come from an earlier message
    void ClearRepeated();

    // values by the field's name. A name that the type does not have is a mistake in the program and reads as nothing
    bool Has( char const * field ) const;
    double Number( char const * field ) const;                      //!< the value, or the field's default
    float Real( char const * field ) const { return float( Number( field ) ); }
    std::string String( char const * field ) const;
    nProtoMessage const * Sub( char const * field ) const;          //!< the message inside, or NULL
    int Size( char const * field ) const;                           //!< how many of a repeated field
    double Number( char const * field, int i ) const;               //!< one number of a repeated field
    nProtoMessage const * Sub( char const * field, int i ) const;   //!< one message of a repeated field, or NULL

    //! writes a section in the old stream format, as a 0.4 server does for an old client
    void Stream( nProtoSink & sink, Section section ) const;

private:
    //! what only few fields need
    struct Rest
    {
        std::string text;
        std::vector< double > numbers;
        std::vector< nProtoMessage > messages;
    };
    struct Slot
    {
        bool set = false;
        double number = 0;
        std::unique_ptr< Rest > rest;
    };

    int Find( char const * field ) const;
    Rest & AccessRest( Slot & slot );
    bool ParseField( nProtoField const & field, Slot & slot, int wireType, unsigned char const * & read, unsigned char const * end );
    static void StreamValue( nProtoSink & sink, nProtoField const & field, double number, std::string const & text );

    int type_;
    std::vector< Slot > slots_;
};

//! the frame of a message in a packet, after the descriptor's id
struct nProtoHeader
{
    unsigned short messageID = 0;   //!< 0: not acknowledged
    unsigned short cacheRef = 0;    //!< the message this one holds the difference to, 0: it holds everything
    unsigned int length = 0;        //!< the bytes that follow

    //! false: damaged, and the rest of the packet with it
    bool Read( unsigned char const * & read, unsigned char const * end );
};

//! the last messages of a connection. A message can hold only its difference to one of them
class nProtoCache
{
public:
    typedef std::shared_ptr< nProtoMessage const > Pointer;

    //! how many messages back a server refers (its MESSAGE_CACHE_SIZE)
    void SetSize( int messages );
    void Clear();

    //! remembers a message
    void Add( unsigned long messageIDBig, Pointer const & message );

    //! an earlier message of a type, or NULL
    Pointer Find( int type, unsigned short messageID ) const;
private:
    struct Entry
    {
        unsigned long id;
        Pointer message;
    };

    std::vector< std::deque< Entry > > types_;
    unsigned long backlog_ = 2100;
};

//! UTF-8 as Latin-1, what the old format's strings are; a character Latin-1 does not have is a '_'
std::string nProto_Latin1( std::string const & utf8 );

#endif
