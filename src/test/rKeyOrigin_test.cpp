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

// The pairs of key events and keyboard messages (render/rKeyOriginPairs): with SDL's raw keyboard the event comes from raw input,
// before or after its message, so each event takes the oldest waiting message of its key and direction. The message hook and
// SDL's events around it (rKeyOrigin.cpp, rSDL3.cpp) need Windows.

#include "doctest.h"
#include "rKeyOriginPairs.h"

namespace
{
uint64_t const ms = 1000000;
uint8_t const hardware = 0, injected = 1, other = 2, unknown = 3;
}

TEST_SUITE("rKeyOrigin pairs")
{
    TEST_CASE("the key of a message and the key of SDL's event agree")
    {
        // A (0x1E), Left (E0 4B), Right Ctrl (E0 1D)
        CHECK( sr_KeyOfEvent( 0x001E ) == sr_KeyOfMessage( 0x1E, false ) );
        CHECK( sr_KeyOfEvent( 0xE04B ) == sr_KeyOfMessage( 0x4B, true ) );
        CHECK( sr_KeyOfEvent( 0xE01D ) == sr_KeyOfMessage( 0x1D, true ) );
        // left and right Ctrl, keypad 4 and Left differ
        CHECK( sr_KeyOfEvent( 0x001D ) != sr_KeyOfEvent( 0xE01D ) );
        CHECK( sr_KeyOfMessage( 0x4B, false ) != sr_KeyOfMessage( 0x4B, true ) );
        // the on-screen keyboard's scan codes with the break bit
        CHECK( sr_KeyOfMessage( 0x9E, false ) == sr_KeyOfMessage( 0x1E, false ) );
        // Pause in raw input (E1 1D 45) is the message's 45, not extended
        CHECK( sr_KeyOfEvent( 0xE145 ) == sr_KeyOfMessage( 0x45, false ) );
    }

    TEST_CASE("an event after its message, and before it")
    {
        rKeyOriginPairs pairs;
        // the message first (without raw keyboard, or the raw event late)
        pairs.Message( 0x1E, true, hardware, 1000 * ms );
        CHECK( pairs.Take( 0x1E, true, 1001 * ms ) == hardware );
        // the raw event first: nothing to take yet; its message comes, and the next try takes it
        CHECK( pairs.Take( 0x1E, false, 1080 * ms ) == unknown );
        pairs.Message( 0x1E, false, injected, 1078 * ms );
        CHECK( pairs.Take( 0x1E, false, 1080 * ms ) == injected );
        CHECK( pairs.Waiting() == 0 );
    }

    TEST_CASE("only the same key and direction")
    {
        rKeyOriginPairs pairs;
        pairs.Message( 0x1E, true, injected, 1000 * ms );
        CHECK( pairs.Take( 0x1F, true, 1000 * ms ) == unknown );
        CHECK( pairs.Take( 0x1E, false, 1000 * ms ) == unknown );
        CHECK( pairs.Take( 0x9E, true, 1000 * ms ) == unknown );
        CHECK( pairs.Take( 0x1E, true, 1000 * ms ) == injected );
        // taken once
        CHECK( pairs.Take( 0x1E, true, 1000 * ms ) == unknown );
    }

    TEST_CASE("oldest first, and keys pressed together")
    {
        rKeyOriginPairs pairs;
        // A injected, then A from the keyboard, both waiting when the raw events come
        pairs.Message( 0x1E, true, injected, 1000 * ms );
        pairs.Message( 0x1E, false, injected, 1005 * ms );
        pairs.Message( 0x1E, true, hardware, 1010 * ms );
        pairs.Message( 0x4B, true, other, 1010 * ms );
        CHECK( pairs.Take( 0x1E, true, 1000 * ms ) == injected );
        CHECK( pairs.Take( 0x4B, true, 1010 * ms ) == other );
        CHECK( pairs.Take( 0x1E, false, 1005 * ms ) == injected );
        CHECK( pairs.Take( 0x1E, true, 1010 * ms ) == hardware );
        CHECK( pairs.Waiting() == 0 );
    }

    TEST_CASE("a message no event took goes after the window")
    {
        rKeyOriginPairs pairs;
        // AltGr's own left Ctrl message, which no raw event takes
        pairs.Message( 0x1D, true, injected, 1000 * ms );
        // a real left Ctrl press long after: not the old message's origin
        CHECK( pairs.Take( 0x1D, true, 1000 * ms + rKeyOriginPairs::window + 1 ) == unknown );
        CHECK( pairs.Waiting() == 0 );
        // inside the window it pairs
        pairs.Message( 0x1D, true, injected, 2000 * ms );
        CHECK( pairs.Take( 0x1D, true, 2000 * ms + rKeyOriginPairs::window ) == injected );
        // a message far after the event is not its message, and it stays for its own event
        pairs.Message( 0x1D, false, hardware, 3000 * ms );
        CHECK( pairs.Take( 0x1D, false, 2500 * ms ) == unknown );
        CHECK( pairs.Waiting() == 1 );
        CHECK( pairs.Take( 0x1D, false, 3001 * ms ) == hardware );
    }

    TEST_CASE("a press takes a repeat only when no other message waits")
    {
        rKeyOriginPairs pairs;
        // a held key's repeats; SDL let go of it (focus) and its next raw repeat is a press for SDL
        pairs.Message( 0x4B, true, hardware, 1000 * ms );
        pairs.Message( 0x4B, true, other, 1500 * ms, true );
        CHECK( pairs.Take( 0x4B, true, 1001 * ms ) == hardware );
        CHECK( pairs.Take( 0x4B, true, 1501 * ms ) == other );
        // a stale repeat before a new press: the press's own message wins
        pairs.Message( 0x4B, true, other, 2000 * ms, true );
        pairs.Message( 0x4B, false, hardware, 2010 * ms );
        pairs.Message( 0x4B, true, injected, 2050 * ms );
        CHECK( pairs.Take( 0x4B, false, 2010 * ms ) == hardware );
        CHECK( pairs.Take( 0x4B, true, 2050 * ms ) == injected );
    }

    TEST_CASE("bounded: the oldest message goes when all are waiting")
    {
        rKeyOriginPairs pairs;
        pairs.Message( 0x10, true, injected, 1000 * ms );
        for ( int i = 0; i < rKeyOriginPairs::size; ++i )
            pairs.Message( 0x11, true, hardware, 1000 * ms );
        CHECK( pairs.Waiting() == rKeyOriginPairs::size );
        CHECK( pairs.Take( 0x10, true, 1000 * ms ) == unknown );
        CHECK( pairs.Take( 0x11, true, 1000 * ms ) == hardware );
        CHECK( pairs.Waiting() == rKeyOriginPairs::size - 1 );
    }
}
