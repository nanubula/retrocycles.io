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
#include "rSDL.h"

#include "gShapeZone.h"

#include "eCamera.h"
#include "eGrid.h"
#include "eTess2.h"
#include "nProtoBridge.h"
#include "nProtoWire.h"
#include "rRender.h"
#include "rScreen.h"
#include "tMath.h"

#include <algorithm>

// *******************************************************************************************
// values
// *******************************************************************************************

void gShapePolynomial::Read( nProtoMessage const * polynomial )
{
    if ( !polynomial )
        return;
    reference_ = polynomial->Real( "reference" );
    coefficients_.clear();
    for ( int i = 0; i < polynomial->Size( "coefficients" ); ++i )
        coefficients_.push_back( REAL( polynomial->Number( "coefficients", i ) ) );
}

REAL gShapePolynomial::operator()( REAL time ) const
{
    REAL const t = time - reference_;
    REAL value = 0;
    for ( size_t i = coefficients_.size(); i-- > 1; )
        value = ( value + coefficients_[i] / i ) * t;
    return coefficients_.empty() ? 0 : value + coefficients_[0];
}

static void sg_ReadFunction( tFunction & f, nProtoMessage const * function )
{
    if ( function )
        f.SetOffset( function->Real( "offset" ) ).SetSlope( function->Real( "slope" ) );
}

// a value of the look: the server's, or the player's own
static REAL sg_LookValue( gShapePolynomial const & server, REAL time, REAL player )
{
    return server.Set() ? server( time ) : player;
}

// *******************************************************************************************
// gShapeZone
// *******************************************************************************************

gShapeZone::gShapeZone( nMessage & m )
        : gZone( m ), alpha_( 1 )
{
    scale_.SetOffset( 1 ).SetSlope( 0 );
}

void gShapeZone::ReadSync( nMessage & m )
{
    gZone::ReadSync( m );

    nProtoMessage const * const message = m.Proto();
    nProtoMessage const * const shape = message ? message->Sub( "base" ) : NULL;
    if ( !shape )
        return;

    sg_ReadFunction( scale_, shape->Sub( "scale" ) );
    angle_.Read( shape->Sub( "rotation2" ) );
    bottom_.Read( shape->Sub( "pos_z_bottom" ) );
    height_.Read( shape->Sub( "height" ) );
    segments_.Read( shape->Sub( "segments" ) );
    segmentLength_.Read( shape->Sub( "segment_length" ) );
    segmentSteps_.Read( shape->Sub( "segment_steps" ) );
    floorScale_.Read( shape->Sub( "floor_scale_pct" ) );
    proximityDistance_.Read( shape->Sub( "proximity_distance" ) );
    proximityOffset_.Read( shape->Sub( "proximity_offset" ) );

    // a server that sends no alpha leaves it to its setting
    nProtoMessage const * const color = shape->Sub( "color" );
    alpha_ = color && color->Has( "a" ) ? color->Real( "a" ) : sg_ZoneLook().alphaServer * .7f;

    ReadShape( *message );
}

// a shape that shrank to nothing can grow again: only the server removes it
bool gShapeZone::Timestep( REAL time )
{
    lastTime = time;
    // not Move(): that stops at the arena's walls, and the center of a shape can be anywhere
    pos = Position();
    currentFace = NULL;
    return false;
}

eCoord gShapeZone::Position() const
{
    REAL const dt = lastTime - referenceTime_;
    return eCoord( posx_( dt ), posy_( dt ) );
}

bool gShapeZone::Visible() const
{
    return alpha_ > 0;
}

REAL gShapeZone::Scale() const
{
    return scale_( lastTime - referenceTime_ );
}

eCoord gShapeZone::Turned( eCoord const & point ) const
{
    REAL const angle = angle_( lastTime );
    return Position() + point.Turn( cos( angle ), sin( angle ) );
}

void gShapeZone::Render( eCamera const * cam )
{
#ifndef DEDICATED
    if ( !Visible() )
        return;
    std::vector< gShapeEdge > edges;
    Outline( edges );
    if ( edges.empty() )
        return;

    gZoneLook const look = sg_ZoneLook();
    REAL const bottom = sg_LookValue( bottom_, lastTime, look.bottom );
    REAL height = sg_LookValue( height_, lastTime, look.height );

    // a zone can be flat until somebody comes near, or the other way round
    REAL const distance = sg_LookValue( proximityDistance_, lastTime, -1 );
    if ( distance >= 0 && cam && cam->Center() )
    {
        REAL const offset = sg_LookValue( proximityOffset_, lastTime, 0 );
        REAL const away = sqrt( ( cam->Center()->Position() - Position() ).NormSquared() ) - GetRadius();
        REAL const part = distance == offset ? ( away > distance ? 1 : 0 ) : ( away - offset ) / ( distance - offset );
        height *= std::min( REAL( 1 ), std::max( REAL( 0 ), part ) );
    }
    REAL const top = bottom + height;

    ModelMatrix();
    glPushMatrix();
    glDisable( GL_LIGHT0 );
    glDisable( GL_LIGHT1 );
    glDisable( GL_LIGHTING );
    glDisable( GL_CULL_FACE );
    glDisable( GL_TEXTURE_2D );
    glDepthMask( GL_FALSE );
    glBlendFunc( GL_SRC_ALPHA, GL_ONE );
    glColor4f( color_.r, color_.g, color_.b, std::min( REAL( 1 ), alpha_ * look.alpha ) );

    if ( look.useAlpha )
    {
        BeginQuads();
        for ( gShapeEdge const & edge : edges )
        {
            glVertex3f( edge.from.x, edge.from.y, bottom );
            glVertex3f( edge.from.x, edge.from.y, top );
            glVertex3f( edge.to.x, edge.to.y, top );
            glVertex3f( edge.to.x, edge.to.y, bottom );
        }
        REAL const floor = sg_LookValue( floorScale_, lastTime, 1 );
        if ( HasFloor() && floor != 1 )
        {
            eCoord const center = Position();
            for ( gShapeEdge const & edge : edges )
            {
                eCoord const from = center + ( edge.from - center ) * floor, to = center + ( edge.to - center ) * floor;
                glVertex3f( edge.from.x, edge.from.y, 0 );
                glVertex3f( edge.to.x, edge.to.y, 0 );
                glVertex3f( to.x, to.y, 0 );
                glVertex3f( from.x, from.y, 0 );
            }
        }
        RenderEnd();
    }
    else
    {
        sr_DepthOffset( true );
        BeginLines();
        for ( gShapeEdge const & edge : edges )
        {
            REAL const x[5] = { edge.from.x, edge.from.x, edge.to.x, edge.to.x, edge.from.x };
            REAL const y[5] = { edge.from.y, edge.from.y, edge.to.y, edge.to.y, edge.from.y };
            REAL const z[5] = { bottom, top, top, bottom, bottom };
            for ( int i = 0; i < 4; ++i )
            {
                glVertex3f( x[i], y[i], z[i] );
                glVertex3f( x[i+1], y[i+1], z[i+1] );
            }
        }
        RenderEnd();
        sr_DepthOffset( false );
    }

    glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    glDepthMask( GL_TRUE );
    glPopMatrix();
#endif
}

void gShapeZone::Render2D( eCoord ) const
{
#ifndef DEDICATED
    if ( !Visible() )
        return;
    std::vector< gShapeEdge > edges;
    Outline( edges );
    if ( edges.empty() )
        return;

    ModelMatrix();
    glPushMatrix();
    glColor4f( color_.r, color_.g, color_.b, std::min( REAL( 1 ), alpha_ ) );
    BeginLines();
    for ( gShapeEdge const & edge : edges )
    {
        glVertex2f( edge.from.x, edge.from.y );
        glVertex2f( edge.to.x, edge.to.y );
    }
    RenderEnd();
    glPopMatrix();
#endif
}

void sg_UseShapeZones()
{
}

// *******************************************************************************************
// gShapeCircle
// *******************************************************************************************

static nNOInitialisator< gShapeCircle > sg_shapeCircle_init( sn_shapeCircleDescriptor, "shape_circle" );

gShapeCircle::gShapeCircle( nMessage & m )
        : gShapeZone( m )
{
}

nDescriptor & gShapeCircle::CreatorDescriptor() const
{
    return sg_shapeCircle_init;
}

void gShapeCircle::ReadShape( nProtoMessage const & message )
{
    sg_ReadFunction( shapeRadius_, message.Sub( "radius" ) );
}

void gShapeCircle::Outline( std::vector< gShapeEdge > & edges ) const
{
    REAL const radius = Scale() * shapeRadius_( lastTime - referenceTime_ );
    if ( !( radius > 0 ) )
        return;

    // the numbers are the server's: not more of them than anyone can see
    gZoneLook const look = sg_ZoneLook();
    int const segments = int( std::min( REAL( 200 ), std::max( REAL( 1 ), sg_LookValue( segments_, lastTime, look.segments ) ) ) );
    int const steps = int( std::min( REAL( 20 ), std::max( REAL( 1 ), sg_LookValue( segmentSteps_, lastTime, 1 ) ) ) );
    REAL const length = 2 * M_PI / segments * sg_LookValue( segmentLength_, lastTime, look.segmentLength );
    for ( int i = 0; i < segments; ++i )
    {
        REAL const begin = i * 2 * M_PI / segments;
        eCoord last = Turned( eCoord( sin( begin ), cos( begin ) ) * radius );
        for ( int s = 1; s <= steps; ++s )
        {
            REAL const a = begin + length * s / steps;
            eCoord const next = Turned( eCoord( sin( a ), cos( a ) ) * radius );
            edges.push_back( gShapeEdge{ last, next } );
            last = next;
        }
    }
}

// *******************************************************************************************
// gShapePolygon
// *******************************************************************************************

static nNOInitialisator< gShapePolygon > sg_shapePolygon_init( sn_shapePolygonDescriptor, "shape_polygon" );

gShapePolygon::gShapePolygon( nMessage & m )
        : gShapeZone( m )
{
}

nDescriptor & gShapePolygon::CreatorDescriptor() const
{
    return sg_shapePolygon_init;
}

void gShapePolygon::ReadShape( nProtoMessage const & message )
{
    // only the first message has the corners
    int const corners = message.Size( "points" );
    if ( corners > 0 )
    {
        corners_.clear();
        for ( int i = 0; i < corners; ++i )
        {
            Corner corner;
            sg_ReadFunction( corner.x, message.Sub( "points", i )->Sub( "x" ) );
            sg_ReadFunction( corner.y, message.Sub( "points", i )->Sub( "y" ) );
            corners_.push_back( corner );
        }
    }

    // the circle around it, for whoever asks a zone for its radius (the HUD's map)
    REAL most = 0;
    if ( Visible() )
        for ( Corner const & corner : corners_ )
            most = std::max( most, eCoord( corner.x.GetOffset(), corner.y.GetOffset() ).NormSquared() );
    most = sqrt( most );
    radius_.SetOffset( most * scale_.GetOffset() ).SetSlope( most * scale_.GetSlope() );
}

void gShapePolygon::Outline( std::vector< gShapeEdge > & edges ) const
{
    REAL const scale = Scale();
    if ( !( scale > 0 ) || corners_.size() < 2 )
        return;

    REAL const dt = lastTime - referenceTime_;
    Corner const & end = corners_.back();
    eCoord last = Turned( eCoord( end.x( dt ), end.y( dt ) ) * scale );
    for ( Corner const & corner : corners_ )
    {
        eCoord const next = Turned( eCoord( corner.x( dt ), corner.y( dt ) ) * scale );
        edges.push_back( gShapeEdge{ last, next } );
        last = next;
    }
}
