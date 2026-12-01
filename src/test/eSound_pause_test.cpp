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

// The sound device opened again (SOUND_QUALITY off and on, eSound.cpp se_SoundInit) keeps the pause the game asked for:
// in a silent menu (the attract scene's cycles) it stays paused. Before, it always started to play. SDL's dummy audio
// driver, so no sound card is needed.

#include "doctest.h"
#include "eSound.h"
#include "tConfiguration.h"

#include <sstream>

#if !defined( DEDICATED ) && SDL_VERSION_ATLEAST( 3, 0, 0 )

namespace
{
void SetConf( char const * line )
{
    tCurrentAccessLevel level( tAccessLevel_Owner, true );
    std::istringstream s( line );
    tConfItemBase::LoadLine( s );
}

//! the sound turned off and on, as the page's setting does it (gBrowserApi.cpp aa_set_config)
void OffAndOn()
{
    SetConf( "SOUND_QUALITY 0" );
    se_SoundExit();
    se_SoundInit();
    SetConf( "SOUND_QUALITY 2" );
    se_SoundExit();
    se_SoundInit();
}
}

TEST_CASE( "se_SoundInit: a device opened again keeps the game's pause" )
{
    SDL_SetHint( SDL_HINT_AUDIO_DRIVER, "dummy" );
    // SDL2's answer through sdl3compat.h: below 0 is a failure
    if ( SDL_InitSubSystem( SDL_INIT_AUDIO ) < 0 )
    {
        MESSAGE( "no SDL audio here: skipped" );
        return;
    }
    bool const firstUse = st_FirstUse;
    st_FirstUse = false; // no config file is written
    SetConf( "SOUND_QUALITY 2" );
    se_SoundInit();

    // the dummy device is open and plays
    REQUIRE( !se_SoundDevicePaused() );

    SUBCASE( "paused (a silent menu): still paused" )
    {
        se_SoundPause( true );
        CHECK( se_SoundDevicePaused() );
        OffAndOn();
        CHECK( se_SoundDevicePaused() );
        // and it plays again when the game asks
        se_SoundPause( false );
        CHECK( !se_SoundDevicePaused() );
    }
    SUBCASE( "playing (a game): plays again" )
    {
        se_SoundPause( false );
        OffAndOn();
        CHECK( !se_SoundDevicePaused() );
    }

    se_SoundPause( false );
    se_SoundExit();
    SDL_QuitSubSystem( SDL_INIT_AUDIO );
    st_FirstUse = firstUse;
}

#endif
