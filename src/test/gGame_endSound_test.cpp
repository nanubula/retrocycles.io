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

// The sound at a game's end (gGame.cpp sg_EnterGameEndSound): "with the home reel on, the main menu to Settings plays
// a quarter second of sound". The reel is a replay with its sound off; its end turned the sound on and played the
// extro before the replay took its mute away, and nothing paused it until the menu's scene. A game or a replay with
// its sound on still ends with the sound on.

#include "doctest.h"
#include "eSound.h"
#include "gGame.h"

// se_SoundDevicePaused tells the wanted pause here; an SDL3 client asks its device, which a test does not open
#if defined( DEDICATED ) || !SDL_VERSION_ATLEAST( 3, 0, 0 )

namespace
{
bool Muted() { return true; }
bool NotMuted() { return false; }

struct EffectsMutedHook
{
    bool ( *saved )() = se_effectsMuted;
    explicit EffectsMutedHook( bool ( *muted )() ) { se_effectsMuted = muted; }
    ~EffectsMutedHook() { se_effectsMuted = saved; }
};
}

TEST_CASE( "sg_EnterGameEndSound: a replay with its sound off ends with the sound paused" )
{
    sg_SoundPauseScene( false );
    {
        // the reel's rounds ran with the sound on (the round state's sg_SoundPause), its effects muted
        EffectsMutedHook hook( &NotMuted );
        CHECK( sg_EnterGameEndSound() );
        CHECK( !se_SoundDevicePaused() );
    }
    {
        EffectsMutedHook hook( &Muted );
        CHECK( !sg_EnterGameEndSound() );
        CHECK( se_SoundDevicePaused() );
    }
    {
        // a game, or a replay with REPLAY_SOUND 1: on again
        EffectsMutedHook hook( &NotMuted );
        CHECK( sg_EnterGameEndSound() );
        CHECK( !se_SoundDevicePaused() );
    }
    {
        EffectsMutedHook hook( 0 );
        CHECK( sg_EnterGameEndSound() );
        CHECK( !se_SoundDevicePaused() );
    }
}

#endif
