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

#ifndef ArmageTron_HUD_FEED_SORT_H
#define ArmageTron_HUD_FEED_SORT_H

// The game feed's sorter: the page's event lines (web/page/src/chat/sort.ts, kind "event") in C++, for the feed the
// game draws (gHudFeed.cpp). A console line in, the event it tells of out: its parts (the names cut out of the line
// in their colours, the page's English words between them), the points it granted and who went down. No game code
// and no GL, so it is tested alone (src/test/gHudFeedSort_test.cpp).

#include <string>
#include <vector>

//! a stretch of a name in one colour: 0xRRGGBB from a code, or -1 for the line's own colour
struct gFeedRun
{
    std::string text;
    int colour;
};

//! a piece of an event line: a player's or team's name (with its colours), or the words between
struct gFeedPart
{
    std::string text;
    bool name;
    std::vector< gFeedRun > runs;
};

//! an event line (sort.ts ChatEntry of kind "event")
struct gFeedEvent
{
    std::vector< gFeedPart > parts;
    bool hasPoints, hasVictimPoints;
    int points;       // the points it granted, negative when lost
    int victimPoints; // a kill: the points its victim lost, folded in from the game's next line (gFeedAppend)
    std::string victim, fault, death; // plain names; empty when the line has none (sort.ts victim, fault, death)
    double at;        // when it came, in seconds
    int id;           // given by gFeedAppend: the feed's drawing is rebuilt when the lines it shows change

    gFeedEvent(): hasPoints( false ), hasVictimPoints( false ), points( 0 ), victimPoints( 0 ), at( 0 ), id( 0 ) {}

    //! the rider who went down: the kill's victim, the crash's rider, the one who lost points for it (hudSides.ts)
    std::string const & Victim() const { return !victim.empty() ? victim : !death.empty() ? death : fault; }
};

//! the line without its colour codes (0xRRGGBB, 0xRESETT)
std::string gFeedStripCodes( std::string const & raw );

//! the line as runs of one colour each; text before any code has the line's colour
std::vector< gFeedRun > gFeedRuns( std::string const & raw );

//! the raw stretch of a line that covers plain characters [start, end) with the codes inside it (sort.ts rawRange)
std::string gFeedRawRange( std::string const & raw, size_t start, size_t end = std::string::npos );

//! The longest line (its text without colour codes and blanks at the start) the sorters' patterns read. A longer line is no
//! event, and the chat shows it as a plain server line: libstdc++'s std::regex recurses once a character, so a server
//! line of thousands of characters used up the main thread's stack.
size_t const gFeedSortMaxText = 512;

//! a console line (colour codes in it) as an event; false when it is no event
bool gFeedSort( std::string const & line, double at, gFeedEvent & event );

//! the feed's lines with one more, at most `keep` of them: the victim's side of a kill goes into that kill as its
//! victimPoints instead of a line of its own (sort.ts appendEntry)
void gFeedAppend( std::vector< gFeedEvent > & list, gFeedEvent const & event, size_t keep );

//! the points as the page writes them: "+3", "-2"
std::string gFeedPointsText( int points );

//! the game's 0..15 colour channel as 0..255
int gFeedChannel15( int value );

//! a colour as the page draws a name on the feed's dark strip (ChatOverlay.tsx readable): a near-black one is lifted
//! toward the ink just enough to be read, any other is kept
int gFeedReadable( int rgb );

#endif
