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

#ifndef ArmageTron_gViewCapture_H
#define ArmageTron_gViewCapture_H

namespace gViewCapture
{
//! once a frame of the game (gGame::GameLoop): sends what is due
void Frame();
//! the round left play: what is held goes now
void RoundEnd();
}

#endif
