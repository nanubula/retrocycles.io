/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

// What a player's own camera reports (eCamera::viewSink): each camera key once down and once up, the glance keys
// also under the glance of 0.4 (CAMERA_GLANCE_MODE 0), nothing while the sink does not want it, and nothing in a replay.

#include "doctest.h"
#include "eCamera.h"
#include "eGameObject.h"
#include "eGrid.h"
#include "eAdvWall.h"
#include "gWall.h"
#include "ePlayer.h"
#include "rViewport.h"
#include "tConfiguration.h"

#include <sstream>
#include <vector>



namespace
{
void SetConf( char const * line )
{
    tCurrentAccessLevel level( tAccessLevel_Owner, true );
    std::istringstream s( line );
    tConfItemBase::LoadLine( s );
}

struct KeySeen
{
    int key;
    bool down;
};

class FakeSink: public eCameraViewSink
{
public:
    bool want = true;
    std::vector< KeySeen > keys;
    std::vector< int > modes;
    int settings = 0, poses = 0;

    bool Wanted( ePlayer const * ) override { return want; }
    void Key( ePlayer const *, int key, bool down ) override { keys.push_back( KeySeen{ key, down } ); }
    void Mode( ePlayer const *, int mode ) override { modes.push_back( mode ); }
    void Setting( ePlayer const *, int, float ) override { ++settings; }
    void Pose( ePlayer const *, float, float, float, float, float, float ) override { ++poses; }
};

class ViewCycle: public eStackGameObject
{
public:
    ViewCycle( eGrid * grid, eCoord const & p, eCoord const & d, eFace * face ): eStackGameObject( grid, p, d, face ) {}
    bool Alive() const override { return true; }
    void Kill() override {}
    REAL Speed() const override { return 10; }
};

class ViewCamera: public eCamera
{
public:
    ViewCamera( eGrid * grid, rViewport * vp ): eCamera( grid, vp, nullptr, Player(), CAMERA_SMART ) {}

    // the first local player, starting with the smart camera
    static ePlayer * Player()
    {
        ePlayer * p = ePlayer::PlayerConfig( 0 );
        p->startCamera = CAMERA_SMART;
        return p;
    }

    void GlanceBack( REAL x ) { Act( &se_glanceBack, x ); }
    void GlanceLeft( REAL x ) { Act( &se_glanceLeft, x ); }
    void ZoomIn( REAL x ) { Act( &se_zoomIn, x ); }
    void LookUp( REAL x ) { Act( &se_lookUp, x ); }
    void Switch( REAL x ) { Act( &se_switchView, x ); }
    void Turn() { Act( reinterpret_cast< uActionCamera * >( &eGameObject::se_turnLeft ), 1 ); }
};

struct ViewWorld
{
    tJUST_CONTROLLED_PTR< eGrid > grid;
    rViewport viewport;
    ViewCycle * cycle;
    ViewCamera * camera;
    FakeSink sink;

    ViewWorld(): viewport( 0, 0, 1, 1 )
    {
        grid = new eGrid();
        grid->Create();
        eCoord const corners[] = { eCoord( -500, -500 ), eCoord( 500, -500 ), eCoord( 500, 500 ), eCoord( -500, 500 ) };
        ePoint * p = grid->Insert( corners[0] );
        for ( int i = 1; i <= 4; ++i )
        {
            tJUST_CONTROLLED_PTR< gWallRim > rim = tNEW( gWallRim )( grid, 4 );
            p = grid->DrawLine( p, corners[ i % 4 ], rim, 0 );
        }
        eWallRim::UpdateBounds();
        eCoord start( 0, 0 );
        cycle = new ViewCycle( grid, start, eCoord( 1, 0 ), grid->FindSurroundingFace( start ) );
        grid->AddGameObjectInteresting( cycle );
        camera = new ViewCamera( grid, &viewport );
        eCamera::viewSink = &sink;
    }

    ~ViewWorld()
    {
        eCamera::viewSink = 0;
        delete camera;
        grid->RemoveGameObjectInteresting( cycle );
        delete cycle;
        grid->Clear();
        eWallRim::UpdateBounds();
    }
};
}

TEST_CASE( "eCamera view: each camera key is told once down and once up" )
{
    ViewWorld w;
    w.camera->GlanceBack( 1 );
    w.camera->GlanceBack( 1 );
    w.camera->GlanceBack( 0 );
    // an analog key comes every frame while held, and negative when it goes up
    w.camera->LookUp( .016f );
    w.camera->LookUp( .016f );
    w.camera->LookUp( -.016f );
    w.camera->ZoomIn( 1 );
    w.camera->ZoomIn( -1 );
    // a turn key is not a camera key
    w.camera->Turn();
    REQUIRE( w.sink.keys.size() == 6 );
    CHECK( w.sink.keys[0].key == 1 );   // gRecord::ViewKey_GlanceBack
    CHECK( w.sink.keys[0].down );
    CHECK( w.sink.keys[1].key == 1 );
    CHECK( !w.sink.keys[1].down );
    CHECK( w.sink.keys[2].key == 9 );   // ViewKey_LookUp
    CHECK( w.sink.keys[3].key == 9 );
    CHECK( !w.sink.keys[3].down );
    CHECK( w.sink.keys[4].key == 5 );   // ViewKey_ZoomIn
    CHECK( w.sink.keys[5].key == 5 );
}

TEST_CASE( "eCamera view: the glance of 0.4 is told the same way" )
{
    SetConf( "CAMERA_GLANCE_MODE 0" );
    {
        ViewWorld w;
        w.camera->GlanceLeft( 1 );
        w.camera->GlanceLeft( 0 );
        w.camera->Switch( 1 );
        w.camera->Switch( 0 );
        REQUIRE( w.sink.keys.size() == 4 );
        CHECK( w.sink.keys[0].key == 3 );   // ViewKey_GlanceLeft
        CHECK( w.sink.keys[0].down );
        CHECK( !w.sink.keys[1].down );
        CHECK( w.sink.keys[2].key == 4 );   // ViewKey_SwitchView
    }
    SetConf( "CAMERA_GLANCE_MODE -1" );
}

TEST_CASE( "eCamera view: nothing while not wanted, nothing in a replay; a key held then is not told again" )
{
    ViewWorld w;
    w.sink.want = false;
    w.camera->GlanceBack( 1 );
    CHECK( w.sink.keys.empty() );
    w.sink.want = true;
    // it went down while not wanted: its release is told, a second down is not new
    w.camera->GlanceBack( 1 );
    w.camera->GlanceBack( 0 );
    REQUIRE( w.sink.keys.size() == 1 );
    CHECK( !w.sink.keys[0].down );

    se_replayMode = true;
    w.camera->GlanceBack( 1 );
    w.camera->GlanceBack( 0 );
    se_replayMode = false;
    CHECK( w.sink.keys.size() == 1 );
}
