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

#ifndef ArmageTron_HUD_FEED_H
#define ArmageTron_HUD_FEED_H

class tString;
class ePlayerNetID;

//! The game feed drawn by the game, with the MODERN HUD it draws (gHudModern.h), and with the classic HUD when the
//! player turns it on (HUD_KILL_FEED_CLASSIC): the page's feed
//! (web/page/src/components/GameFeed.tsx, styles/hud.css .feed) with the same measures, colours and words. The room's
//! events (kills, crashes, bases, zones, rounds: gHudFeedSort.h) at the top right, the newest on top, at most 5, each
//! gone 8 seconds after it came. The lines come from the console, as the page's do, so any server's work. While the
//! feed is up the console at the top left leaves them out (rConsole::s_quietLine); its scrolled back and full
//! screen views keep them.

//! the feed is chosen (HUD_KILL_FEED): off, its events show in the chat lines, or on the console
bool gHudFeedOn();

//! the feed is drawn now: the MODERN HUD with HUD_KILL_FEED on, or the classic HUD (0.2.9 or 0.4) with
//! HUD_KILL_FEED_CLASSIC on (off by default). The desktop client only
bool gHudFeedActive();

//! the feed is up: drawn in the last second (the game's chat lines, gHudChat.cpp, leave its events out then)
bool gHudFeedUp();

//! a chat line as the chat hook gets it (ePlayer.cpp se_browserChatHook): its copy on the console is no event
void gHudFeedChat( tString const & line );

//! no session (gBrowserApi.cpp, every frame out of a room or a local game): the lines go, so the home screen's
//! backdrop does not show them and the next game does not start with them
void gHudFeedClear();

//! the colour a rider's cycle is drawn in, 0xRRGGBB (ePlayerNetID::Color: in a team the player's own blended with the
//! team's): the feed's names, the score table's rows and the page's (gBrowserApi.cpp PlayerJson drawColor)
int gHudDrawColour( ePlayerNetID const * p );

//! draws the feed in the whole window, `width` x `height` pixels, in the window's -1..1 coordinates
void gHudFeedDraw( int width, int height );

#endif
