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

// What a client says of its player's own camera, for the room's game record. This file is
// the protocol only, with no game code and no network, so the tests link it alone.
//
// The client announces "camera" in its capabilities (381). A room with CAMERA_REPORT 1 then asks it with 390
// camera_request; only after that does the client send 389 camera_report, one message per local player, about every
// period while the player's cycle lives, and once at its death and at the round's end. A stock server never gets 389;
// a stock client never gets 390. Each message is one byte string (u16 length, then the bytes two to a short, as the
// other byte messages of this game).
//
// 390, server to client: u8 version (1 or 2), u16 period in ms (0: stop and drop what is held), u8 poses per second at
// most; version 2 then u8 flags (bit 0: the inputs too). A room sends version 2 only with CAMERA_REPORT_INPUT 1 and only
// to a client that announces "camera_input" as well; every other client gets version 1, as before.
//
// 389, client to server, in the version of the room's request: u8 version, u16 the player's network id, f32 the first
// view's game time t0, u8 count, then per view: u16 ms after t0, u8 kind (gRecord::ViewKind), then by kind:
//   key: u8 key (bits 0-5) | the key event's own time (bit 6) | down (bit 7)
//   mode: u8 view mode
//   setting: u8 setting, f32 value
//   pose: 3 x i24 eye x, y, z in 1/64 unit, u16 yaw in 1/65536 of a turn, i16 pitch in 1/10000 radian, u16 fov in
//         1/100 degree
//   version 2 only, and only when the request asked for the inputs:
//   input: u8 action (bits 0-2: gRecord::ViewAction, turns, brakes and glances) | taken (bit 5) | the key event's own
//          time (bit 6) | down (bit 7), u8 slot (0 up, 255 none), u8 device (bits 0-2) | trust (bits 4-5)
//   binding: u8 action, u8 slot (255: the action has none), u8 slots, u8 device, u8 row, u8 col
// A decoder takes a message whole or not at all: a wrong version, length, kind, key, setting or number is bad input.
//
// The client says this of itself.

#ifndef ArmageTron_gViewReport_H
#define ArmageTron_gViewReport_H

#include "gRecordFormat.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

unsigned short const gVIEW_REPORT_DESCRIPTOR = 389;
unsigned short const gVIEW_REQUEST_DESCRIPTOR = 390;

//! the capability a client announces (381) when it can send camera reports
char const * const gVIEW_CAPABILITY = "camera";
//! the capability a client announces as well when it takes a version 2 request (the inputs)
char const * const gVIEW_INPUT_CAPABILITY = "camera_input";

namespace gView
{
enum
{
    kVersion = 1,               //!< the camera only
    kVersionInput = 2,          //!< and the inputs, when the request asks
    kFlagInputs = 1,            //!< request flag: send the inputs
    kMaxSlots = 16,             //!< bindings of one action, at most
    kMaxReportBytes = 1200,     //!< one report, at most: one packet
    kMaxViews = 60,             //!< views in one report
    kMaxPoseRate = 10,          //!< poses per second, at most
    kMinPeriodMs = 100,         //!< the shortest period a client keeps
    kMaxPeriodMs = 5000,
    kMaxHeld = 600,             //!< views a client holds; past it the oldest go
};

struct Request
{
    uint16_t periodMs = 250;    //!< 0: stop
    uint8_t poseRate = kMaxPoseRate;
    uint8_t version = kVersion; //!< kVersion: exactly the bytes of version 1
    uint8_t flags = 0;          //!< version 2: kFlagInputs
};

void EncodeRequest( Request const & r, std::vector< uint8_t > & out );
//! false for bad input; a period or rate past the limits is brought inside them
bool DecodeRequest( uint8_t const * data, size_t size, Request & r );

struct Report
{
    uint8_t version = kVersion; //!< version 1 has no input or binding views
    uint16_t player = 0;        //!< the player's network id
    std::vector< gRecord::View > views;
};

//! The report as a message's bytes. Views go in as they are quantised (the record keeps what the room got). False if
//! there are none, too many, or they span more than 65 seconds, or a number cannot be sent, or the version cannot say a kind.
bool EncodeReport( Report const & r, std::vector< uint8_t > & out );
//! The views of a message, each with the report's player. False for bad input (then nothing is taken).
bool DecodeReport( uint8_t const * data, size_t size, Report & r );

//! The place of a key on the keyboard from its USB HID usage (= SDL scancode): row and column (gRecord::ViewRow). False
//! for a key with no place here (row and col then 255).
bool KeyPlace( int usage, uint8_t & row, uint8_t & col );
//! the USB HID usage of a browser's KeyboardEvent.code (the physical key); -1 if none known
int UsageOfCode( char const * code );

//! The room's limit on one connection's reports: messages and views per second, with a short burst.
class RateLimit
{
public:
    RateLimit( double messages = 8, double views = 150 ): messageRate_( messages ), viewRate_( views ) {}
    //! a report of this many views comes at time now (seconds): true if it may be kept
    bool Allow( double now, size_t views );
    void Reset() { started_ = false; }

private:
    double messageRate_, viewRate_;
    double messages_ = 0, views_ = 0, last_ = 0;
    bool started_ = false;
};

//! Keeps a pose only if it changed past a small step and the last kept one is old enough.
class PoseFilter
{
public:
    //! true: keep this pose (now: seconds of any steady clock)
    bool Want( gRecord::View const & pose, double now, int perSecond );
    void Reset() { have_ = false; }

private:
    gRecord::View last_;
    double lastTime_ = 0;
    bool have_ = false;
};

//! A client's side for one local player: what it holds until the next report. Nothing is held before a request.
class Collector
{
public:
    //! a request came (390); a period of 0 stops: nothing more is held, and what was held goes
    void SetRequest( Request const & r );
    //! a new connection or a new player: off, nothing held
    void Reset();
    bool On() const { return request_.periodMs > 0; }
    uint8_t PoseRate() const { return request_.poseRate; }
    //! the room asked for the inputs (version 2): input and binding views are kept, else they are not
    bool InputsWanted() const { return On() && request_.version >= kVersionInput && ( request_.flags & kFlagInputs ); }

    //! a key, mode, setting, input or binding; kept while On (inputs and bindings: while InputsWanted)
    void Add( gRecord::View const & v );
    //! a pose; kept while On, at most PoseRate() a second and when it changed
    void AddPose( gRecord::View const & v, double now );

    size_t Held() const { return held_.size(); }
    unsigned long long Lost() const { return lost_; }

    //! whether a report should go now: there is something, and a period went by since the last (force: at once)
    bool Due( double now, bool force ) const;
    //! the next report's bytes, the oldest views first; false if none. What does not fit stays for the next.
    bool Take( uint16_t player, double now, std::vector< uint8_t > & out );

private:
    Request request_ { 0, 0 };
    std::deque< gRecord::View > held_;
    PoseFilter poses_;
    double lastSent_ = -1e9;
    unsigned long long lost_ = 0;
};
}

#endif
