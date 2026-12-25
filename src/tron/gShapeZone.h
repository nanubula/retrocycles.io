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
#ifndef ArmageTron_SHAPEZONE_H
#define ArmageTron_SHAPEZONE_H

// The zones of a 0.4 server, as it describes them: a shape (a circle or any polygon) whose place, size, angle and look
// are functions of the time. Only the client has them, and only to show them: who is in a zone and what that does is
// the server's business. The message's first part is a round zone that gZone reads (nProtoBridge.cpp), the rest is read
// from the message itself.

#include "gWinZone.h"

class nProtoMessage;

//! a polynomial of the game time as 0.4 has it (tPolynomial): the i-th coefficient counts 1/i
class gShapePolynomial
{
public:
    void Read( nProtoMessage const * polynomial );      //!< NULL: stays what it is
    bool Set() const { return !coefficients_.empty(); } //!< false: the server leaves the value to the client
    REAL operator()( REAL time ) const;
private:
    REAL reference_ = 0;
    std::vector< REAL > coefficients_;
};

//! a piece of a zone's outline
struct gShapeEdge
{
    eCoord from, to;
};

class gShapeZone: public gZone
{
public:
    explicit gShapeZone( nMessage & m );

    virtual bool Visible() const;
    virtual eCoord Position() const;                            //!< the center now, wherever it is

    REAL Scale() const;                                         //!< the size now
    virtual void Outline( std::vector< gShapeEdge > & edges ) const = 0;    //!< the outline now, on the ground
protected:
    virtual bool Timestep( REAL currentTime );
    virtual void ReadSync( nMessage & m );
    virtual void Render( eCamera const * cam );
    virtual void Render2D( eCoord scale ) const;

    //! reads what only this shape has; the message is the shape's own one
    virtual void ReadShape( nProtoMessage const & message ) = 0;
    virtual bool HasFloor() const { return false; }             //!< true: the ring on the ground (floor scale) is drawn

    eCoord Turned( eCoord const & point ) const;                //!< a point of the shape at its angle and place now

    tFunction scale_;
    gShapePolynomial angle_;
    REAL alpha_;                                                //!< the zone's own alpha

    // the look; what is not set is the player's setting
    gShapePolynomial bottom_, height_, segments_, segmentLength_, segmentSteps_, floorScale_, proximityDistance_, proximityOffset_;
};

//! a round zone
class gShapeCircle: public gShapeZone
{
public:
    explicit gShapeCircle( nMessage & m );
    virtual void Outline( std::vector< gShapeEdge > & edges ) const;
protected:
    virtual void ReadShape( nProtoMessage const & message );
    virtual bool HasFloor() const { return true; }
private:
    virtual nDescriptor & CreatorDescriptor() const;

    tFunction shapeRadius_;     //!< the radius at scale 1
};

//! a zone with corners
class gShapePolygon: public gShapeZone
{
public:
    explicit gShapePolygon( nMessage & m );
    virtual bool Round() const { return false; }
    virtual void Outline( std::vector< gShapeEdge > & edges ) const;
protected:
    virtual void ReadShape( nProtoMessage const & message );
private:
    virtual nDescriptor & CreatorDescriptor() const;

    struct Corner
    {
        tFunction x, y;
    };
    std::vector< Corner > corners_;
};

//! does nothing. gWinZone.cpp calls it: the linker leaves out a file of libtron.a that nobody refers to, and with it the
//! descriptors of these zones
void sg_UseShapeZones();

#endif
