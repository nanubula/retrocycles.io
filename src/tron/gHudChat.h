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

#ifndef ArmageTron_HUD_CHAT_H
#define ArmageTron_HUD_CHAT_H

#include <string>
#include <vector>

class tString;
class ePlayerNetID;
struct gFeedEvent;

//! The chat lines drawn by the game (the desktop client's INTERFACE_CHAT 2): the page's chat overlay at rest
//! (web/page/src/components/ChatOverlay.tsx, styles/chat.css) with the same place, sizes, colours, strips and words.
//! The newest 8 lines of the last 12 seconds at the top left, the newest at the foot: chat, team chat, whispers, the
//! room's lines, joins and leaves, and the events while no game feed shows them (gHudFeed.h). The console at rest then
//! draws none of its lines (rConsole::s_quietLine); full screen it shows them all, and these lines step aside. The scroll
//! keys page through these lines (gHudChatScroll), not the console. The line being typed is the classic chat line,
//! drawn here in the page's look (gHudChatLineDraw).

//! true while these lines are the chosen chat (the desktop client's INTERFACE_CHAT 2)
bool gHudChatActive();

//! a chat line as the chat hook gets it (ePlayer.cpp se_browserChatHook): its sender and the line, colour codes in it
void gHudChatSay( ePlayerNetID * sender, tString const & line );

//! the local players' plain names (a sty+ct room's copy of their own /msg comes as a console line: gChatSortEcho)
std::vector< std::string > gHudChatLocalNames();

//! a console line that is no chat line's copy (gHudFeed.cpp's console hook): `event` is the line already sorted as an
//! event, NULL when it is none
void gHudChatConsole( std::string const & line, gFeedEvent const * event );

//! the console's scroll keys (MESS_UP/MESS_DOWN/MESS_END: `dir` -1, 1, 0) while these lines are the chat: they page
//! through the kept lines as the page's chat does (ChatOverlay.tsx page), held on screen 6 s after the last key; the
//! classic console does not scroll then (gBrowserApi.cpp, su_browserMessScrollHook)
void gHudChatScroll( int dir );

//! the lines are paged back by the scroll keys and still held (gHudChatScroll( 0 ) takes them back to the newest)
bool gHudChatPagedBack();

//! draws the lines in the whole window, `width` x `height` pixels, in the window's -1..1 coordinates
void gHudChatDraw( int width, int height );

//! true while the chat line or the console line is typed and these lines draw it (se_typedLineHook): the page's open
//! chat line (its well, chat.css .chat-well) under the lines, which then stay and show the events, as the page's open
//! panel does. Keys, history, sending and closing stay the classic line's
bool gHudChatTyping();

//! draws the line being typed, over the rest of the HUD; after gHudChatDraw in the same frame, which places the lines
void gHudChatLineDraw( int width, int height );

//! the console line drawn here shows the settings that fit its first word, the chat line the other players' names
//! after /msg and /w (gHudSuggest.h), and they take these keys while their list shows: `key` a gSuggest::Key (Tab, Shift+Tab, Up, Down), `browsing` while the line is from the history
//! (Up and Down are then the history's). `text` and `cursor` are the line's, changed by a completion that keeps under
//! `maxLength`. Returns true when the key was taken
bool gHudChatSuggestKey( int key, bool browsing, tString & text, int & cursor, int maxLength );

#endif
