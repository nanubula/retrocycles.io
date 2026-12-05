// The client's side of the camera reports (gViewReport.h): what the player's own camera does (eCamera's view
// sink: glance and camera keys, view mode, camera settings, pose) goes to the room in 389 camera_report, but only after the
// room asked on this connection with 390 camera_request, and only while the player's own cycle lives (at most every
// period, and once at its death and at the round's end). The client announces "camera" (381, gBrowserApi.cpp).
//
// The same views go into the client's own recording (gRecordLocal.h) with RECORD_LOCAL_VIEW 1 (off by default): a view
// file beside the round's file, never uploaded yet.
//
// A camera key's time is the key event's own time (su_KeyEventAge: SDL3's timestamp on the desktop, the browser's
// KeyboardEvent.timeStamp in the page) as the client's game time; without one, the frame's game time (the view says which).
//
// When the room asks for the inputs too (request version 2, CAMERA_REPORT_INPUT), each turn and brake command of the
// player's cycle and each glance key goes as well, press and release: which of the action's bindings made it
// (su_ActiveKeySym; none for the page's aa.turn() or any other command no key made), the device, and where the system
// says the key came from (desktop: rKeyOrigin.h; page: KeyboardEvent.isTrusted). With the first views of each life, and
// at each change, all the bindings of the turns, brakes and glances go: per binding the device and, for a key, its
// place on the keyboard from the physical key (SDL scancode, KeyboardEvent.code), never its name. Never into the
// client's own recording.

#ifndef ArmageTron_gViewCapture_H
#define ArmageTron_gViewCapture_H

class ePlayerNetID;

namespace gViewCapture
{
//! once a frame of the game (gGame::GameLoop): sends what is due
void Frame();
//! the round left play: what is held goes now
void RoundEnd();
//! the cycle of this player took a turn or brake command, or not (gCycle::Act): action gRecord::ViewAction (0-3), down: a press
void Input( ePlayerNetID const * player, int action, bool down, bool taken );
}

#endif
