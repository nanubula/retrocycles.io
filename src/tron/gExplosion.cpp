/*

*************************************************************************

ArmageTron -- Just another Tron Lightcycle Game in 3D.
Copyright (C) 2000  Manuel Moos (manuel@moosnet.de)

**************************************************************************

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

***************************************************************************

*/

#include "gExplosion.h"
#include "rModel.h"
#include "rRender.h"
#include "tInitExit.h"
#include "gWall.h"
#include "gCycle.h"
#include "eGrid.h"
#include "tRandom.h"
#include "tMath.h"
#include "tConfiguration.h"
#include "nConfig.h"
#include <algorithm>
#include <vector>
#include "eCamera.h"
#include "rScreen.h"
#ifdef AA_GLES2
#include "rGLES2.h"
#endif

static eWavData explode("moviesounds/dietron.wav","sound/expl.wav");

static tList< gExplosion > sg_Explosions;

static void clamp01(REAL &c)
{
    if (!std::isfinite(c))
        c = 0.5;

    if (c<0)
        c = 0;

    if (c>1)
        c = 1;
}

int	gExplosion::expansionSteps=5;
REAL gExplosion::expansionTime = 0.2f;

static eCoord s_explosionCoord;
static REAL   s_explosionRadius;
static REAL	  s_explosionTime;
static gExplosion * s_holer = 0;

// a 0.4 server's: the faster the cycle, the bigger the hole
static REAL sg_explosionSpeedFactor = 0;
static nReceivedSetting< REAL > sg_explosionSpeedFactorConf( "EXPLOSION_RADIUS_SPEED_FACTOR", sg_explosionSpeedFactor );

REAL gExplosion::Radius() const
{
    return gCycle::ExplosionRadius() + extraRadius_;
}

// blow a hole centered at s_explosionCoord with radius s_explosionRadius into wall w
static void S_BlowHoles( eWall * w )
{
    // determine the point closest to s_explosionCoord
    eCoord normal = w->Vec().Conj();
    normal.Normalize();

    eCoord Pos1 = normal.Turn( w->EndPoint(0) - s_explosionCoord );
    eCoord Pos2 = normal.Turn( w->EndPoint(1) - s_explosionCoord );

    tASSERT( fabs( Pos1.y - Pos2.y ) <= fabs( Pos1.y + Pos2.y + .1f ) * .1f );

    REAL alpha = .5f;
    if ( Pos1.x != Pos2.x)
        alpha = Pos1.x / ( Pos1.x - Pos2.x );

    REAL radius = s_explosionRadius * s_explosionRadius - Pos1.y * Pos2.y;

    // wall too far away
    if ( radius < 0 )
        return;

    radius = sqrt( radius );

    // works only for player walls
    gPlayerWall* wall = dynamic_cast<gPlayerWall*>( w );
    if ( ! wall )
        return;

    REAL closestPos = wall->Pos( alpha );

    REAL start = closestPos - radius;
    REAL end = closestPos + radius;

    // only cut away walls that were created before the explosion started
    REAL wallEnd = wall->EndPos();
    REAL wallBeg = wall->BegPos();
    if ( wallEnd <= wallBeg )
    {
        return;
    }
    REAL endAlpha = ( end - wallBeg ) / ( wallEnd - wallBeg );
    // std::cout << wall->BegTime() << "\n";
    clamp01( endAlpha );
    REAL endHoleTime = wall->Time( endAlpha );
    if ( endHoleTime > s_explosionTime )
    {
        REAL begTime = wall->BegTime();
        REAL endTime = wall->EndTime();
        REAL timeNorm = endTime - begTime;
        if ( timeNorm != 0.0f )
        {
            endAlpha = ( s_explosionTime - begTime ) / timeNorm;
            end = wall->Pos( endAlpha );
        }
    }

    if ( end > start )
    {
        wall->BlowHole ( start, end, s_holer );
    }
}

/*
// synchronize walls affected by explosion
static void S_Sync( eWall * w )
{
	// works only for player walls
	gPlayerWall* wall = dynamic_cast<gPlayerWall*>( w );
	if ( ! wall )
		return;

	wall->RequestSync ();
}
*/

gExplosion::gExplosion(eGrid *grid, const eCoord &pos,REAL time, gRealColor& color, gCycle * owner )
        :eReferencableGameObject(grid, pos, eCoord(0,0), NULL, true),
        sound(explode),
        createTime(time),
        expansion(0),
        listID(-1),
        owner_(owner) 
{
    holeAccountedFor_ = false;
    extraRadius_ = owner && sg_explosionSpeedFactor != 0 ? owner->Speed() * sg_explosionSpeedFactor : 0;

    lastTime = time;
    explosion_r = color.r;
    explosion_g = color.g;
    explosion_b = color.b;
    sound.Reset();
    sg_Explosions.Add( this, listID );
    z=0;

    theExplosion = 0;
#ifdef USE_PARTICLES
    ParticleSystem expParams;

    expParams.particle_size = 10.0f;  // Obviously, the size of the particles
    expParams.numParticles = 1000;     // Total number of particles in the system
    expParams.initialSpread = 1.0f;    // Initial spread of particles
    expParams.gravity = 2.0f;        // (Gravity)
    expParams.generateNewParticles = false; // Flag, if false don't generate new particles
    expParams.numStartParticles = 1000;  // Number of active particles to initialize with
    expParams.life = 10000.0f;           // Average lifetime of a particle
    expParams.lifeRand = 1.03f;       // Factor to use to randomize particle lifetime
    expParams.expansion = 1.0f;      // The rate at which the system will run
    expParams.flow = 1.0f;

    glCoord theVector;

    theVector.x = 0;
    theVector.y = 0;
    theVector.z = 2;

    theExplosion = new gParticles(pos, theVector, time, expParams);
#endif

    // add to game object lists
    AddToList();
}

gExplosion::~gExplosion(){
    sg_Explosions.Remove( this, listID );

    if ( s_explosionRadius > 0 )
    {
        /*
        s_explosionCoord  = pos;
        s_explosionRadius = gCycle::ExplosionRadius()*1.5f;

        grid->ProcessWallsInRange( &S_Sync,
        						   s_explosionCoord,
        						   s_explosionRadius,
        						   this->CurrentFace() );
        */
    }
    delete theExplosion;
}

// virtual eGameObject_type type();


bool gExplosion::Timestep(REAL currentTime){
    lastTime=currentTime;

    int currentExpansion = int(REAL( expansionSteps )*((currentTime - createTime)/expansionTime)) + 1;
    if ( currentExpansion > expansionSteps )
        currentExpansion = expansionSteps;

    if ( currentExpansion > expansion )
    {
        expansion = currentExpansion;

        s_explosionCoord  = pos;
        REAL factor = expansion / REAL( expansionSteps );
        s_explosionRadius = Radius() * sqrt(factor);
        s_explosionTime = currentTime;
        s_holer = this;

        if ( s_explosionRadius > 0 && (currentTime < createTime+4) )
        {
            grid->ProcessWallsInRange( &S_BlowHoles,
                                       s_explosionCoord,
                                       s_explosionRadius,
                                       this->CurrentFace() );
        }

        s_holer = 0;
    }

    /*
    	// see every once in a while if all cycles did a turn since the expl was created
    	if ( expansion >= expansionSteps )
    	{
    		currentExpansion = expansionSteps + 1 + int( REAL( expansion ) * ( currentTime - createTime ) );
    	}
    	if ( currentExpansion > expansion )
    	{
    		expansion = currentExpansion;
    		REAL time = createTime + 5.0f;
    		
    		const tList<eGameObject>& gameObjects = this->Grid()->GameObjects();
    		for ( int i = gameObjects.Len() - 1; i>=0; --i )
    		{
    			eGameObject* o = gameObjects( i );

    			gCycle* c = dynamic_cast< gCycle* >( o );
    			if ( c && c->Alive() )
    			{
    				const gPlayerWall* w = c->CurrentWall();

    				if ( !w	|| w->BegTime() < time || w->EndTime() < time )
    				{
    					// c has not made a turn; we need to stay around some more
    					return false;
    				}
    			}
    		}
    	}
    */
#ifdef USE_PARTICLES
    return theExplosion->Timestep(currentTime);
#else
    if (currentTime>createTime+4)
        return true;
    else
        return false;
#endif
}

void gExplosion::InteractWith(eGameObject *,REAL ,int){}

void gExplosion::PassEdge(const eWall *,REAL ,REAL ,int){}

void gExplosion::Kill(){
    createTime=lastTime-100;
}

bool gExplosion::AccountForHole()
{
    bool ret = !holeAccountedFor_;
    holeAccountedFor_ = true;
    return ret;
}

void gExplosion::OnNewWall( eWall* w )
{
    for ( int i = sg_Explosions.Len() - 1; i>=0; --i )
    {
        const gExplosion* e = sg_Explosions(i);
        if ( e->expansion >= expansionSteps )
        {
            // e is a already completed explosion
            s_explosionCoord  = e->pos;
            s_explosionRadius = e->Radius();
            s_explosionTime = e->createTime;

            S_BlowHoles( w );
        }
    }
}

static tArray<Vec3> expvec;

static void init_exp(){
    int i=0;
    expvec[i++]=Vec3(0,0,1);
    expvec[i++]=Vec3(0,1,1);
    expvec[i++]=Vec3(0,-1,1);
    expvec[i++]=Vec3(1,0,1);
    expvec[i++]=Vec3(-1,0,1);
    expvec[i++]=Vec3(1,1,1);
    expvec[i++]=Vec3(-1,1,1);
    expvec[i++]=Vec3(1,-1,1);
    expvec[i++]=Vec3(-1,-1,1);

    const REAL fak=7;

    tRandomizer & randomizer = tRandomizer::GetInstance();

    for (int j=i;j<40;j++){
        expvec[i++]=Vec3(fak*( randomizer.Get() -.5f ),
                         fak*( randomizer.Get() -.5f ),
                         1);
        //        expvec[i++]=Vec3(fak*(rand()/static_cast<REAL>(RAND_MAX)-.5f),
        //                         fak*(rand()/static_cast<REAL>(RAND_MAX)-.5f),
        //                         1);
    }

    for (int k=expvec.Len()-1;k>=0;k--)
        expvec[k]=expvec[k]*(1/expvec[k].Norm());

#ifndef DEDICATED
    eCamera::AddAfterWorld( &gExplosion::RenderAfterWorld );
#endif
}

static tInitExit ie_exp(&init_exp);

bool sg_crashExplosion = true;
bool sg_crashExplosionHud = true;
static tConfItem< bool > sg_crashExplosionHudConf( "EXPLOSION_HUD", sg_crashExplosionHud );

// how far the rays fly, as a fraction of the stock 200 units (the browser's
// attract scene shortens them: they streaked across its stadium)
REAL sg_explosionRayLength = 1;
static tSettingItem< REAL > sg_explosionRayLengthConf( "EXPLOSION_RAY_LENGTH", sg_explosionRayLength );

// the look of a crash: 0 the game's rays; 1 the replay viewer's: a flash, a shock ring in the cycle's colour,
// the hole's edges glowing, shards that fall and bounce, a burst of sparks (EXPLOSION_SIZE their size)
int sg_explosionStyle = 0;
static tSettingItem< int > sg_explosionStyleConf( "EXPLOSION_STYLE", sg_explosionStyle );

#ifndef DEDICATED
namespace
{
// explosion style 1: the replay viewer's (the TST stream's) explosion, drawn over the finished world
// (eCamera::afterWorld) from each explosion's age on the game clock. No particle keeps a state: the noise is a
// hash of the particle's keys, so a seek and playback show the same picture. Light in the cycle's own colour,
// added to the picture, white only while hot.

//! deterministic noise in [0, 1) from three keys
REAL FxNoise( unsigned a, unsigned b, unsigned c = 0 )
{
    unsigned h = a * 0x9E3779B1u ^ ( b + 0x7F4A7C15u ) * 0x85EBCA77u ^ ( c + 0x165667B1u ) * 0xC2B2AE3Du;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return ( h >> 8 ) * ( 1.0f / 16777216.0f );
}

REAL FxSmooth( REAL edge0, REAL edge1, REAL x )
{
    REAL t = ( x - edge0 ) / ( edge1 - edge0 );
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return t * t * ( 3 - 2 * t );
}

void FxColor( REAL r, REAL g, REAL b, REAL a ) { glColor4f( r, g, b, a ); }
void FxVertex( REAL x, REAL y, REAL z ) { glVertex3f( x, y, z ); }
void FxVertex( eCoord const & p, REAL z ) { glVertex3f( p.x, p.y, z ); }

// the eye, for streaks that face it
REAL sg_fxEye[3] = { 0, 0, 0 };

/* A spark's streak, inside BeginQuads: a strip `width` wide facing the eye from its head (a, za)
   in colour at alpha `head` to its tail (b, zb) at `tail` (a line is one pixel at any distance) */
void FxStreak( eCoord const & a, REAL za, eCoord const & b, REAL zb, REAL width, REAL r, REAL g, REAL bl, REAL head, REAL tail )
{
    REAL const d[3] = { b.x - a.x, b.y - a.y, zb - za };
    REAL const v[3] = { sg_fxEye[0] - a.x, sg_fxEye[1] - a.y, sg_fxEye[2] - za };
    REAL s[3] = { d[1] * v[2] - d[2] * v[1], d[2] * v[0] - d[0] * v[2], d[0] * v[1] - d[1] * v[0] };
    REAL const n = sqrt( s[0] * s[0] + s[1] * s[1] + s[2] * s[2] );
    if ( n < 1E-6 )
    {
        s[0] = width;
        s[1] = s[2] = 0;
    }
    else
        for ( int k = 0; k < 3; ++k )
            s[k] *= width / n;
    FxColor( r, g, bl, head );
    glVertex3f( a.x - s[0], a.y - s[1], za - s[2] );
    glVertex3f( a.x + s[0], a.y + s[1], za + s[2] );
    FxColor( r, g, bl, tail );
    glVertex3f( b.x + s[0], b.y + s[1], zb + s[2] );
    glVertex3f( b.x - s[0], b.y - s[1], zb - s[2] );
}

/* A particle thrown from height z0 up at vz under gravity g, bouncing on the floor with e of its
   fall speed and f of its speed along the floor each time, at age t: its height, and how far it
   went along the floor in seconds of its first speed there. */
void FxBallistic( REAL z0, REAL vz, REAL g, REAL e, REAL f, REAL t, REAL & z, REAL & along )
{
    along = 0;
    REAL h = 1;
    for ( int bounce = 0; bounce < 6; ++bounce )
    {
        REAL const disc = vz * vz + 2 * g * z0;
        REAL const fall = ( vz + sqrt( disc > 0 ? disc : 0 ) ) / g;
        if ( t <= fall )
        {
            z = z0 + vz * t - .5 * g * t * t;
            along += h * t;
            return;
        }
        t -= fall;
        along += h * fall;
        vz = ( g * fall - vz ) * e;
        z0 = 0;
        h *= f;
        if ( vz < .4 )
            break;
    }
    // at rest: it slides on a little
    REAL const slide = t < .25 ? t - t * t * 2 : .125;
    along += h * slide;
    z = 0;
}

//! v turned about the unit axis k by angle a (Rodrigues)
void FxTurn( REAL const k[3], REAL a, REAL const v[3], REAL out[3] )
{
    REAL const c = cos( a ), s = sin( a ), d = k[0] * v[0] + k[1] * v[1] + k[2] * v[2];
    REAL const x[3] = { k[1] * v[2] - k[2] * v[1], k[2] * v[0] - k[0] * v[2], k[0] * v[1] - k[1] * v[0] };
    for ( int i = 0; i < 3; ++i )
        out[i] = v[i] * c + x[i] * s + k[i] * d * ( 1 - c );
}

//! a soft disc facing the eye at p (height z): bright centre, dark rim
void FxGlow( eCamera const * cam, eCoord const & p, REAL z, REAL radius, REAL r, REAL g, REAL b, REAL a )
{
    eCoord view = p - cam->CameraPos();
    if ( view.NormSquared() < 1E-6 )
        view = eCoord( 1, 0 );
    view = view * ( 1 / sqrt( view.NormSquared() ) );
    eCoord const right( view.y, -view.x );
    int const sides = 14;
    BeginTriangles();
    for ( int k = 0; k < sides; ++k )
    {
        REAL const a0 = 2 * M_PI * k / sides, a1 = 2 * M_PI * ( k + 1 ) / sides;
        FxColor( r, g, b, a );
        FxVertex( p, z );
        FxColor( r, g, b, 0 );
        FxVertex( p + right * ( cos( a0 ) * radius ), z + sin( a0 ) * radius );
        FxVertex( p + right * ( cos( a1 ) * radius ), z + sin( a1 ) * radius );
    }
    RenderEnd();
}

//! a soft disc on the floor
void FxPool( eCoord const & p, REAL radius, REAL r, REAL g, REAL b, REAL a )
{
    int const sides = 24;
    BeginTriangles();
    for ( int k = 0; k < sides; ++k )
    {
        REAL const a0 = 2 * M_PI * k / sides, a1 = 2 * M_PI * ( k + 1 ) / sides;
        FxColor( r, g, b, a );
        FxVertex( p, .03 );
        FxColor( r, g, b, 0 );
        FxVertex( p + eCoord( cos( a0 ), sin( a0 ) ) * radius, .03 );
        FxVertex( p + eCoord( cos( a1 ), sin( a1 ) ) * radius, .03 );
    }
    RenderEnd();
}

// the walls near a point (ProcessWallsInRange takes a plain function)
std::vector< gPlayerWall * > sg_fxWalls;
void FxCollectWall( eWall * w )
{
    if ( gPlayerWall * wall = dynamic_cast< gPlayerWall * >( w ) )
        sg_fxWalls.push_back( wall );
}
void FxWallsNear( eGrid * grid, eCoord const & p, REAL range )
{
    sg_fxWalls.clear();
    if ( !grid )
        return;
    eFace * face = grid->FindSurroundingFace( p );
    if ( face )
        grid->ProcessWallsInRange( &FxCollectWall, p, range, face );
}

//! the colour of a trail wall: its cycle's
void FxWallColor( gPlayerWall const * w, REAL & r, REAL & g, REAL & b )
{
    gCycle const * cycle = w->Cycle();
    r = cycle ? cycle->color_.r : 1;
    g = cycle ? cycle->color_.g : 1;
    b = cycle ? cycle->color_.b : 1;
}

/* The explosion at p, `age` game seconds after the death, `scale` (1 the normal size), `seed` its own noise,
   `now` the walls' time (for the holes): a flash, a shock ring on the floor, the hole's edges glowing, the
   cycle's shards thrown up and bouncing, and a burst of sparks. */
void FxBoom( eCamera const * cam, eGrid * grid, eCoord const & p, REAL cr, REAL cg, REAL cb, REAL age, REAL scale, unsigned seed, REAL now, REAL hole )
{
    if ( age < 0 )
        return;
    REAL const z0 = 0;
    REAL const S = scale > .1 ? scale : .1;
    REAL const speed = sqrt( S );

    // the flash: 150 ms of light on the floor, on the walls round it and in the air
    if ( age < .15 )
    {
        REAL const k = 1 - age / .15;
        REAL const I = k * k;
        REAL const wr = cr + ( 1 - cr ) * .6, wg = cg + ( 1 - cg ) * .6, wb = cb + ( 1 - cb ) * .6;
        FxPool( p, 8 * S, wr, wg, wb, .45 * I );
        FxGlow( cam, p, z0 + 1 * S, 4 * S, wr, wg, wb, .4 * I );
        FxGlow( cam, p, z0 + .7 * S, 1.2 * S, 1, 1, 1, .6 * I );
        // the walls round it lit, fading with the distance
        REAL const range = 9 * S;
        FxWallsNear( grid, p, range );
        BeginQuads();
        for ( size_t i = 0; i < sg_fxWalls.size(); ++i )
        {
            eCoord const a = sg_fxWalls[i]->EndPoint( 0 ), b = sg_fxWalls[i]->EndPoint( 1 );
            int const pieces = 8;
            for ( int j = 0; j < pieces; ++j )
            {
                eCoord const q0 = a + ( b - a ) * ( REAL( j ) / pieces ), q1 = a + ( b - a ) * ( REAL( j + 1 ) / pieces );
                REAL const d0 = sqrt( ( q0 - p ).NormSquared() ) / range, d1 = sqrt( ( q1 - p ).NormSquared() ) / range;
                if ( d0 >= 1 && d1 >= 1 )
                    continue;
                REAL const l0 = d0 < 1 ? ( 1 - d0 ) * ( 1 - d0 ) * I : 0, l1 = d1 < 1 ? ( 1 - d1 ) * ( 1 - d1 ) * I : 0;
                FxColor( wr, wg, wb, l0 );
                FxVertex( q0, 0 );
                FxColor( wr, wg, wb, l1 );
                FxVertex( q1, 0 );
                FxColor( wr, wg, wb, l1 * .4 );
                FxVertex( q1, 1 );
                FxColor( wr, wg, wb, l0 * .4 );
                FxVertex( q0, 1 );
            }
        }
        RenderEnd();
    }

    // the shockwave: a ring on the floor in the cycle's colour, out over .6 s, and a low fence of light on it
    REAL const ringTime = .6 * ( S > 1 ? sqrt( S ) : 1 );
    if ( age < ringTime )
    {
        REAL const x = age / ringTime;
        REAL const e = 1 - ( 1 - x ) * ( 1 - x ) * ( 1 - x );
        REAL const R = 9 * S * e + .3;
        REAL const w = ( .5 + 1.4 * x ) * S;
        REAL const A = pow( 1 - x, 1.4 );
        REAL const hot = .45 * ( 1 - x );
        REAL const r = cr + ( 1 - cr ) * hot, g = cg + ( 1 - cg ) * hot, b = cb + ( 1 - cb ) * hot;
        REAL const fence = ( 1.1 * S ) * ( 1 - x ) + .15;
        int const sides = 72;
        BeginQuads();
        for ( int k = 0; k < sides; ++k )
        {
            eCoord const d0( cos( 2 * M_PI * k / sides ), sin( 2 * M_PI * k / sides ) );
            eCoord const d1( cos( 2 * M_PI * ( k + 1 ) / sides ), sin( 2 * M_PI * ( k + 1 ) / sides ) );
            REAL const in = R - w > 0 ? R - w : 0, out = R + w * .3;
            // the band on the floor: dark inside, the crest at R, a short soft outer edge
            FxColor( r, g, b, 0 );
            FxVertex( p + d0 * in, .04 );
            FxVertex( p + d1 * in, .04 );
            FxColor( r, g, b, A );
            FxVertex( p + d1 * R, .04 );
            FxVertex( p + d0 * R, .04 );
            FxVertex( p + d0 * R, .04 );
            FxVertex( p + d1 * R, .04 );
            FxColor( r, g, b, 0 );
            FxVertex( p + d1 * out, .04 );
            FxVertex( p + d0 * out, .04 );
            FxColor( r, g, b, A * .7 );
            FxVertex( p + d0 * R, 0 );
            FxVertex( p + d1 * R, 0 );
            FxColor( r, g, b, 0 );
            FxVertex( p + d1 * R, fence );
            FxVertex( p + d0 * R, fence );
        }
        RenderEnd();
    }

    // the hole's edges: where the explosion's circle cut the walls, a line of light down each cut edge,
    // white hot, cooling to the wall's colour
    if ( age > .04 && age < 2 )
    {
        REAL const rh = hole;
        REAL const cool = FxSmooth( 0, 1.1, age ), fade = 1 - FxSmooth( .7, 2, age );
        FxWallsNear( grid, p, rh + .5 );
        BeginQuads();
        for ( size_t i = 0; rh > 0 && i < sg_fxWalls.size(); ++i )
        {
            gPlayerWall const * wall = sg_fxWalls[i];
            eCoord const a = wall->EndPoint( 0 ), ab = wall->EndPoint( 1 ) - a;
            REAL const L2 = ab.NormSquared();
            if ( L2 < 1E-6 )
                continue;
            // |a + ab t - p| = rh
            eCoord const ap = a - p;
            REAL const B = 2 * eCoord::F( ab, ap ), C = ap.NormSquared() - rh * rh;
            REAL const disc = B * B - 4 * L2 * C;
            if ( disc <= 0 )
                continue;
            REAL wr, wg, wb;
            FxWallColor( wall, wr, wg, wb );
            REAL const r = 1 + ( wr - 1 ) * cool, g = 1 + ( wg - 1 ) * cool, b = 1 + ( wb - 1 ) * cool;
            for ( int side = -1; side <= 1; side += 2 )
            {
                REAL const t = ( -B + side * sqrt( disc ) ) / ( 2 * L2 );
                if ( t <= 0 || t >= 1 )
                    continue;
                // an edge only where the wall goes on outside the circle
                REAL const outside = t + side * .02 / sqrt( L2 );
                if ( outside <= 0 || outside >= 1 || !wall->IsDangerous( outside, now ) )
                    continue;
                eCoord const q = a + ab * t;
                for ( int k = 0; k < 2; ++k )
                {
                    REAL const width = k ? .45 : .09;
                    REAL const alpha = ( k ? .35 : 1 ) * fade;
                    eCoord const across = k ? eCoord( 1, 0 ) * width : eCoord( 0, 1 ) * width;
                    for ( int axis = 0; axis < 2; ++axis )
                    {
                        eCoord const off = axis ? across : eCoord( across.y, across.x );
                        FxColor( r, g, b, alpha );
                        FxVertex( q - off, 0 );
                        FxVertex( q + off, 0 );
                        FxColor( r, g, b, alpha * .6 );
                        FxVertex( q + off, 1 );
                        FxVertex( q - off, 1 );
                    }
                }
            }
        }
        RenderEnd();
    }

    // the debris: shards of the cycle, glowing, thrown up, falling and bouncing on the floor
    {
        int const count = std::min( 90, (int)( 40 * ( S > 1 ? S : 1 ) ) );
        REAL const g = 14;
        BeginTriangles();
        for ( int i = 0; i < count; ++i )
        {
            REAL const n1 = FxNoise( seed, i, 1 ), n2 = FxNoise( seed, i, 2 ), n3 = FxNoise( seed, i, 3 ),
                       n4 = FxNoise( seed, i, 4 ), n5 = FxNoise( seed, i, 5 ), n6 = FxNoise( seed, i, 6 );
            REAL const life = ( 1.3 + 1.2 * n4 ) * pow( S, .3 );
            if ( age >= life )
                continue;
            REAL const az = 2 * M_PI * n1;
            REAL const vz = ( 3 + 8 * n2 ) * speed;
            REAL const vh = ( 2 + 7 * n3 ) * speed;
            REAL z, along;
            FxBallistic( z0 + .4, vz, g, .42, .55, age, z, along );
            eCoord const c = p + eCoord( cos( az ), sin( az ) ) * ( vh * along );
            REAL const size = ( .28 + .4 * n5 ) * speed;
            REAL axis[3] = { FxNoise( seed, i, 7 ) - .5f, FxNoise( seed, i, 8 ) - .5f, FxNoise( seed, i, 9 ) - .5f };
            REAL const an = sqrt( axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2] ) + 1E-6;
            for ( int k = 0; k < 3; ++k )
                axis[k] /= an;
            REAL const spin = ( 4 + 12 * n6 ) * along + n6 * 6;
            REAL const local[3][3] = { { size, 0, 0 }, { -size * .5f, size * .4f, 0 }, { -size * .5f, -size * .4f, size * .1f } };
            REAL const heat = 1 - FxSmooth( 0, .3, age );
            REAL const fade = 1 - FxSmooth( life * .55, life, age );
            REAL const r = cr + ( 1 - cr ) * heat * .5, gg = cg + ( 1 - cg ) * heat * .5, b = cb + ( 1 - cb ) * heat * .5;
            FxColor( r, gg, b, fade );
            for ( int k = 0; k < 3; ++k )
            {
                REAL v[3];
                FxTurn( axis, spin, local[k], v );
                REAL const vzz = z + v[2] > 0 ? z + v[2] : 0;
                FxVertex( c.x + v[0], c.y + v[1], vzz );
            }
        }
        RenderEnd();
    }

    // the spark burst: fast hot streaks
    {
        int const count = std::min( 80, (int)( 30 * ( S > 1 ? S : 1 ) ) );
        BeginQuads();
        for ( int i = 0; i < count; ++i )
        {
            REAL const n1 = FxNoise( seed, i, 11 ), n2 = FxNoise( seed, i, 12 ), n3 = FxNoise( seed, i, 13 ),
                       n4 = FxNoise( seed, i, 14 );
            REAL const life = .35 + .45 * n4;
            if ( age >= life )
                continue;
            REAL const az = 2 * M_PI * n1;
            REAL const el = ( .15 + .9 * n2 );
            REAL const v = ( 10 + 20 * n3 ) * speed;
            REAL const vz = sin( el ) * v, vh = cos( el ) * v;
            eCoord const dir( cos( az ), sin( az ) );
            REAL const tail = age > .06 ? age - .06 : 0;
            REAL z1, a1, z2, a2;
            FxBallistic( z0 + .5, vz, 20, .3, .6, age, z1, a1 );
            FxBallistic( z0 + .5, vz, 20, .3, .6, tail, z2, a2 );
            REAL const k = age / life;
            REAL const hot = .55 * ( 1 - k );
            REAL const r = cr + ( 1 - cr ) * hot, g = cg + ( 1 - cg ) * hot, b = cb + ( 1 - cb ) * hot;
            FxStreak( p + dir * ( vh * a1 ), z1, p + dir * ( vh * a2 ), z2, .035 * speed, r, g, b, 1 - k * k, 0 );
        }
        RenderEnd();
    }
}
}

REAL sg_explosionSize = .85;
static tSettingItem< REAL > sg_explosionSizeConf( "EXPLOSION_SIZE", sg_explosionSize );

//! every explosion of style 1, over the finished world: additive, no depth writes
void gExplosion::RenderAfterWorld( eCamera const * cam )
{
    if ( sg_explosionStyle != 1 || !cam || !sr_alphaBlend || sg_Explosions.Len() == 0 )
        return;
    RenderEnd();
    bool const cull = glIsEnabled( GL_CULL_FACE ), lighting = glIsEnabled( GL_LIGHTING ),
               texture = glIsEnabled( GL_TEXTURE_2D ), depth = glIsEnabled( GL_DEPTH_TEST );
    glEnable( GL_DEPTH_TEST );
    glDisable( GL_LIGHTING );
    glDisable( GL_TEXTURE_2D );
    glDisable( GL_CULL_FACE );
    glDepthMask( GL_FALSE );
    glBlendFunc( GL_SRC_ALPHA, GL_ONE );
    ModelMatrix();
    sg_fxEye[0] = cam->CameraPos().x;
    sg_fxEye[1] = cam->CameraPos().y;
    sg_fxEye[2] = cam->CameraZ();
#ifdef AA_GLES2
    sr_GLES2SetGlow( 1 );
#endif
    for ( int i = sg_Explosions.Len() - 1; i >= 0; --i )
    {
        gExplosion const * e = sg_Explosions( i );
        REAL const age = e->lastTime - e->createTime;
        if ( age < 0 || age > 4 )
            continue;
        unsigned const seed = unsigned( int( e->pos.x * 8 ) * 73856093 ) ^ unsigned( int( e->pos.y * 8 ) * 19349663 );
        FxBoom( cam, e->Grid(), e->pos, e->explosion_r, e->explosion_g, e->explosion_b, age, sg_explosionSize, seed, e->lastTime, e->Radius() );
    }
    RenderEnd();
#ifdef AA_GLES2
    sr_GLES2SetGlow( 0 );
#endif
    glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    glDepthMask( GL_TRUE );
    if ( cull )
        glEnable( GL_CULL_FACE );
    if ( lighting )
        glEnable( GL_LIGHTING );
    if ( texture )
        glEnable( GL_TEXTURE_2D );
    if ( !depth )
        glDisable( GL_DEPTH_TEST );
}

void gExplosion::Render(const eCamera *cam){
    // style 1 is drawn over the finished world (RenderAfterWorld)
    if ( sg_explosionStyle == 1 )
        return;
#ifdef USE_PARTICLES
    if (sg_crashExplosion){
        theExplosion->Render(cam);
    }
#else
    if (sg_crashExplosion){
        REAL a1=(lastTime-createTime)+.01f;//+.2;
        REAL e=a1-1;

        if (e<0) e=0;

        REAL fade=(2-a1);
        if (fade<0) fade=0;
        if (fade>1) fade=1;

        a1*=100*sg_explosionRayLength;
        e*=100*sg_explosionRayLength;

        ModelMatrix();
        glPushMatrix();
        glTranslatef(pos.x,pos.y,0);

        //glDisable(GL_TEXTURE);
        glDisable(GL_TEXTURE_2D);

        glColor4f(explosion_r,explosion_g,explosion_b,fade);
        BeginLines();
        for (int i=expvec.Len()-1;i>=0;i--){
            glVertex3f(a1*expvec[i].x[0],a1*expvec[i].x[1],a1*expvec[i].x[2]);
            glVertex3f( e*expvec[i].x[0], e*expvec[i].x[1], e*expvec[i].x[2]);
        }
        RenderEnd();
        glPopMatrix();
    }
    /*
    if(sr_alphaBlend)
    for(int i=2;i>=0;i--){
    REAL age=a1-i*.1;
    if (0<age && age<.5){
    REAL alpha=(3-i)*.5*(1-age*2)*(1-age*2);
    glColor4f(r,g,b,alpha);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glTranslatef(pos.x,pos.y,age*pow((age+1),3)*(age+.5)*100);
    y

    GLUquadricObj* q= gluNewQuadric();

    gluSphere(q,(age*pow((age+1),3)*(age+.5))*100,5,5);

    gluDeleteQuadric( q );

    glPopMatrix();
    }
    }
    */
#endif
}

void gExplosion::Render2D(eCoord scale) const {
#ifndef DEDICATED
    if(sg_crashExplosionHud){
        REAL a1=(lastTime-createTime)+.01f;//+.2;
        REAL e=a1-1;

        if (e<0) e=0;

        REAL fade=(2-a1);
        if (fade<0) fade=0;
        if (fade>1) fade=1;

        a1*=100;
        e*=100;

        ModelMatrix();
        glPushMatrix();
        glTranslatef(pos.x,pos.y,0);

        glDisable(GL_TEXTURE_2D);

        glColor4f(explosion_r,explosion_g,explosion_b,fade);
        BeginLines();
        for(int i=expvec.Len()-1;i>=0;i--){
            glVertex2f(a1*expvec[i].x[0],a1*expvec[i].x[1]);
            glVertex2f( e*expvec[i].x[0], e*expvec[i].x[1]);
        }
        RenderEnd();
        glPopMatrix();
    }
#endif
}

void gExplosion::SoundMix(Uint8 *dest,unsigned int len,
                          int viewer,REAL rvol,REAL lvol){
    sound.Mix(dest,len,viewer,rvol*4,lvol*4);
}
#endif

void gExplosion::OnRemoveFromGame()
{
    // remove from list to avoid costy checks whenever a new wall appears
    sg_Explosions.Remove( this, listID );

    // delegate to base
    eReferencableGameObject::OnRemoveFromGame();
}

