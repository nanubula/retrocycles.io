#ifndef ArmageTron_GINTEGRITYINPUT_H
#define ArmageTron_GINTEGRITYINPUT_H

// The counts of an input report (gIntegrityProtocol.h, message 388). Only while a room with a good signed hello asks for them: then the presses of
// the player's own turn and brake keys (as bound: CYCLE_TURN_LEFT, CYCLE_TURN_RIGHT, CYCLE_BRAKE, CYCLE_BRAKE_TOGGLE), by the origin the system gave
// each one (rKeyOrigin.h), and how long each was held. Nothing about which key it was, other keys, text, chat, the mouse or other programs.
// Nothing is kept or counted at any other time, and nothing goes to a file.

#include "gIntegrityProtocol.h"

//! the key observer of the game's input (su_keyObserver); the program start calls it
void gIntegrityInputStart();
//! on: count from now on. off: stop, and forget all counts
void gIntegrityInputCollect( bool on );
//! the counts since the last take, into report (all but seq and signature), and a new interval begins. now: tSysTimeFloat
void gIntegrityInputTake( gIntegrityInputReport & report, double now );

#endif
