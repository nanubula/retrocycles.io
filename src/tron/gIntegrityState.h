#ifndef ArmageTron_GINTEGRITYSTATE_H
#define ArmageTron_GINTEGRITYSTATE_H

// The list of game state values a challenge can ask for (L3). This list is all it can see of the live game: the player's own
// cycle and a few settings that the server sends to every client. It is filled on the game thread, before the check starts, and the worker only
// reads the copy. A change to the list is a change to the protocol.

#include <cstdint>

#include "gIntegrityProtocol.h"

enum gIntegritySlot
{
    gSLOT_VERSION = 0,   //!< this list's version
    gSLOT_HAS_CYCLE,     //!< 1: the player has a living cycle. Then the next seven values mean something; else they are 0.
    gSLOT_X,             //!< position, times 16
    gSLOT_Y,
    gSLOT_DIR_X,         //!< direction, times 1024
    gSLOT_DIR_Y,
    gSLOT_SPEED,         //!< times 16
    gSLOT_RUBBER,        //!< times 16
    gSLOT_BRAKING,       //!< 0 or 1
    gSLOT_CYCLE_SPEED,   //!< the setting of that name, times 1024, from here on
    gSLOT_CYCLE_RUBBER,
    gSLOT_CYCLE_WALLS_LENGTH,
    gSLOT_CAMERA_FORBID_SMART,
    gSLOT_CAMERA_FORBID_FREE,
    gSLOT_CAMERA_FORBID_IN,
    gSLOT_CAMERA_FORBID_CUSTOM,
    gSLOT_COUNT
};
static_assert( gSLOT_COUNT == gINTEGRITY_SLOTS, "the protocol offers this many values" );

//! The values for the player that network user "owner" controls. The client passes -1: its own first player.
void gIntegrityFillSlots( int owner, int32_t slots[ gINTEGRITY_SLOTS ] );

#endif
