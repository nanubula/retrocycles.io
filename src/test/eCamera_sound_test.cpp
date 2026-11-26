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

// SOUND_SELF_FACTOR (eCamera.cpp): a camera mixes the sound of the object it follows, the player's own cycle, at that
// factor; the sound of the other objects stays as it was. Drives eCamera::SoundMix with two objects that keep the
// volumes they get.

#include "doctest.h"
#include "eCamera.h"
#include "eGameObject.h"
#include "eGrid.h"
#include "ePlayer.h"
#include "rViewport.h"
#include "tConfiguration.h"

#include <sstream>

// the server build mixes no sound
#ifndef DEDICATED

namespace
{
void SetConf( char const * line )
{
    tCurrentAccessLevel level( tAccessLevel_Owner, true );
    std::istringstream s( line );
    tConfItemBase::LoadLine( s );
}

class SoundObject : public eStackGameObject
{
public:
    SoundObject( eGrid * grid, eCoord const & p, eFace * face )
        : eStackGameObject( grid, p, eCoord( 1, 0 ), face )
    {
        AddToList();
    }
    ~SoundObject() { RemoveFromList(); }

    bool Alive() const override { return true; }
    void Kill() override {}
    void SoundMix( unsigned char *, unsigned int, int, REAL rvol, REAL lvol ) override
    {
        right = rvol;
        left = lvol;
    }

    REAL right = -1, left = -1;
};

class SoundCamera : public eCamera
{
public:
    SoundCamera( eGrid * grid, rViewport * vp )
        : eCamera( grid, vp, nullptr, ePlayer::PlayerConfig( 0 ), CAMERA_SMART )
    {
    }
};

struct SoundWorld
{
    tJUST_CONTROLLED_PTR< eGrid > grid;
    rViewport viewport;
    SoundObject * own;
    SoundObject * other;
    SoundCamera * camera;

    SoundWorld()
        : viewport( 0, 0, 1, 1 )
    {
        grid = new eGrid();
        grid->Create();
        eCoord const a( 0, 0 ), b( 3, 1 );
        own = new SoundObject( grid, a, grid->FindSurroundingFace( a ) );
        grid->AddGameObjectInteresting( own );
        other = new SoundObject( grid, b, grid->FindSurroundingFace( b ) );
        camera = new SoundCamera( grid, &viewport );
    }

    ~SoundWorld()
    {
        delete camera;
        grid->RemoveGameObjectInteresting( own );
        delete own;
        delete other;
        grid->Clear();
    }

    void Mix()
    {
        unsigned char buffer[ 16 ] = {};
        camera->SoundMix( buffer, sizeof( buffer ) );
    }
};
}

TEST_SUITE("eCamera sound")
{
    TEST_CASE("SOUND_SELF_FACTOR scales the followed object's sound only")
    {
        SoundWorld world;
        REQUIRE( world.camera->Center() == world.own );

        SetConf( "SOUND_SELF_FACTOR 1" );
        world.Mix();
        REAL const ownLeft = world.own->left, ownRight = world.own->right;
        REAL const otherLeft = world.other->left, otherRight = world.other->right;
        REQUIRE( ownLeft + ownRight > 0 );
        REQUIRE( otherLeft + otherRight > 0 );

        SetConf( "SOUND_SELF_FACTOR 0.25" );
        world.Mix();
        CHECK( world.own->left == doctest::Approx( ownLeft * 0.25 ) );
        CHECK( world.own->right == doctest::Approx( ownRight * 0.25 ) );
        CHECK( world.other->left == doctest::Approx( otherLeft ) );
        CHECK( world.other->right == doctest::Approx( otherRight ) );

        SetConf( "SOUND_SELF_FACTOR 0" );
        world.Mix();
        CHECK( world.own->left == 0 );
        CHECK( world.own->right == 0 );
        CHECK( world.other->left == doctest::Approx( otherLeft ) );

        // below 0 is silence, not a negative volume
        SetConf( "SOUND_SELF_FACTOR -2" );
        CHECK( se_SoundSelfFactor() == 0 );
        world.Mix();
        CHECK( world.own->left == 0 );

        SetConf( "SOUND_SELF_FACTOR 1" );
    }
}

#endif // DEDICATED
