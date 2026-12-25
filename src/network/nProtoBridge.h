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

#ifndef ArmageTron_PROTO_BRIDGE_H
#define ArmageTron_PROTO_BRIDGE_H

// The client on servers of Armagetron Advanced 0.4.
//
// Such a server can shut out every client below its own protocol (a map with a polygon zone does), so the client logs in
// to it with protocol 22. From then on the server sends protocol buffers (nProtoWire.h). A message is read from the packet
// here, and when its turn comes it is written as the message of the old format it stands for, which the game's own
// handlers read: they do not know the difference. What the old format has no place for stays with the message
// (nMessage::Proto()), e.g. for the shapes of zones (tron/gShapeZone.cpp). The other direction needs nothing: a 0.4
// server reads the old format from every client.
//
// The game's own protocol number stays what it is (sn_MyVersion): a server only gets the higher number if it is known to
// speak it, from its answer to the server browser or from the last login (sn_NoteServerVersion).

#include "nNetwork.h"

class nAddress;

//! the first protocol whose servers send protocol buffers, and the last one the client knows
int const sn_protoVersionFirst = 21;
int const sn_protoVersionLast  = 22;

//! set in the descriptor's id of a protocol buffer message
unsigned short const sn_protoFlag = 0x8000;

//! our descriptors for the shapes of zones: a 0.4 server's 350 and 360, but only ever with the message itself
unsigned short const sn_shapeCircleDescriptor  = 396;
unsigned short const sn_shapePolygonDescriptor = 397;

//! remembers which protocols a server speaks
void sn_NoteServerVersion( nAddress const & server, nVersion const & version );

//! true if they are known
bool sn_KnowsServerVersion( nAddress const & server );

//! the protocols to log in with
nVersion sn_LoginVersion( nAddress const & server );

//! the newest protocol the client can log in with at all
int sn_MaxLoginVersion();

//! reads a protocol buffer message from a packet. NULL: it can't be read, and must not be acknowledged; the packet goes on
//! behind it. Throws nKillHim if the packet is damaged
tJUST_CONTROLLED_PTR< nMessage > sn_ReadProtoMessage( unsigned char const * & read, unsigned char const * end, unsigned short sender );

//! writes such a message in the old format, into itself. False: there is nothing for the game in it
bool sn_TranslateProtoMessage( nMessage & m );

#endif
