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

#ifndef ArmageTron_HUD_CHAT_SORT_H
#define ArmageTron_HUD_CHAT_SORT_H

// The chat lines' sorter and layout, for the chat the game draws (gHudChat.cpp): the page's chat overlay at rest
// (web/page/src/chat/sort.ts, components/ChatOverlay.tsx, styles/chat.css) in C++. A chat or console line in, a line of
// the overlay out; the lines shown at rest; each line as spans of one style and colour, as the page sets them; the
// spans wrapped into rows as the browser wraps them. No game code and no GL, so it is tested alone
// (src/test/gHudChatSort_test.cpp).

#include "gHudFeedSort.h"

#include <functional>
#include <string>
#include <vector>

//! say: public chat; team: to the team (or the spectators, or another team); whisper: /msg; event: deaths, bases,
//! rounds (gHudFeedSort.h); presence: joins, leaves, renames; server: any other line the room printed (sort.ts ChatKind)
enum gChatKind { gChat_Say, gChat_Team, gChat_Whisper, gChat_Event, gChat_Presence, gChat_Server };

//! a line of the overlay (sort.ts ChatEntry)
struct gChatLine
{
    gChatKind kind;
    std::string name;                 // say, team, whisper: the speaker, plain
    std::vector< gFeedRun > nameRuns; // the speaker's name in its colours
    bool local;                       // the speaker is the player at this keyboard
    bool me;                          // say: a /me line ("* name text *"), drawn as it is, with no "name: "
    std::string to;                   // team: "team", "spectators" or another team; whisper: the other player
    std::vector< gFeedRun > toRuns;   // whisper: the other player's name in its colours
    std::vector< gFeedRun > message;  // say, team, whisper, server: the text in its colours
    gFeedEvent event;                 // event, presence: the parts and the points
    double at;                        // when it came, in seconds
    int id;                           // given by gChatAppend: the drawing is rebuilt when the lines shown change

    gChatLine(): kind( gChat_Server ), local( false ), me( false ), at( 0 ), id( 0 ) {}
};

//! a chat line as the chat hook gets it ("name: text" with its colour codes) and its sender's plain name (empty when
//! none) as a say, team or whisper line (sort.ts sortChat)
void gChatSortChat( std::string const & line, std::string const & name, bool local, double at, gChatLine & out );

//! a direct message as an official room prints it to a desktop player (gPlatformSocial.cpp Deliver and Answer), in
//! the whisper's pink: "[from name] text", "[from name @ room] text", or "[to name] text" for the player's own on its
//! way. True fills `out` as a whisper, so CHAT_ONLY_WHEN_TYPING hides it as the players' chat (sort.ts sortRoomDirect)
bool gChatSortDirect( std::string const & line, double at, gChatLine & out );

//! a sty+ct room's copy of a local player's own /msg, which it prints to the sender's console ("name --> other: text",
//! sty+ct se_ChatMsg) where this fork's rooms send it as chat: true fills `out` as that whisper, sent (local), so it
//! shows in the whisper's pink as the chat copy does. `names`: the local players' plain names (sort.ts sortEcho)
bool gChatSortEcho( std::string const & line, std::vector< std::string > const & names, double at, gChatLine & out );

//! a console line as an event, a presence or a server line; false for the game's bookkeeping, which the overlay leaves
//! out (sort.ts sortConsole). `events` false: the line is known to be no event (gFeedSort said so)
bool gChatSortConsole( std::string const & line, double at, gChatLine & out, bool events = true );

//! an event as a line (the event already sorted by gFeedSort)
gChatLine gChatOfEvent( gFeedEvent const & event );

//! the lines with one more, at most `keep` of them: the victim's side of a kill goes into that kill (sort.ts
//! appendEntry)
void gChatAppend( std::vector< gChatLine > & list, gChatLine const & line, size_t keep );

//! the lines shown at rest, oldest first: the newest `count` that came less than `life` seconds before `now` (a team
//! line `teamLife`, when it is longer), the events left out when `events` is false (the game feed shows them;
//! ChatOverlay.tsx restAll, chatShown) and the players' chat (say, team, whisper) when `chat` is false
//! (CHAT_ONLY_WHEN_TYPING: the server's lines, the votes and the events still show)
std::vector< size_t > gChatAtRest( std::vector< gChatLine > const & list, double now, double life, size_t count, bool events, double teamLife = 0, bool chat = true );

//! the console's scroll keys at rest page through the kept lines as the classic console's do (rConsole::Scroll): `from`
//! is the id of the oldest line held on screen (0: not paged back, the newest lines as they come and go), and the lines
//! up to `putAway` stay off at rest (a PageDown at the newest page or at rest put them away, as the classic console's
//! does)
struct gChatPaging
{
    int from = 0;
    int putAway = 0;
};

//! the lines the scroll keys page through: every kept line, the events left out when `events` is false (ChatOverlay.tsx
//! restAll)
std::vector< size_t > gChatPageable( std::vector< gChatLine > const & list, bool events );

//! a scroll key: `dir` -1 the oldest line held `step` lines older, 1 `step` lines newer (past the newest line, or at
//! rest, the lines go away), 0 back to the newest. `pageable` from gChatPageable, `shown` the lines at rest on screen
//! now: the first PageUp starts from the oldest of them, as the classic console's moves its top line 10 back
void gChatPage( gChatPaging & paging, std::vector< gChatLine > const & list, std::vector< size_t > const & pageable, size_t shown, size_t step, int dir );

//! the lines held on screen, oldest first (indices into list): from the oldest one held, at most `count`, so the chat
//! grows taller paged back and shorter near the newest line, as the classic console does; empty when not paged back
std::vector< size_t > gChatHeld( gChatPaging const & paging, std::vector< gChatLine > const & list, std::vector< size_t > const & pageable, size_t count );

//! a player's chat line: say, team or whisper (onlyWhenTyping.ts isPlayerChat)
bool gChatIsPlayerChat( gChatKind kind );

//! the line being typed shows as the game draws it (gHudChat.cpp): it opened `grace` seconds ago or less (its first
//! frames), or the game drew it `stale` seconds ago or less. false: the classic line stands in for it (never
//! a chat line that took the keys and sent, with nothing drawn). `drawnAt` < 0: not drawn yet
bool gChatLineShown( double openedAt, double drawnAt, double now, double grace = .5, double stale = .5 );

//! for a bug report, what the chat drew (gHudChat.cpp): "drawn lines=N typing=0|1", or "skipped reason=R
//! typing=0|1" when the lines were not drawn. Never the lines' text
struct gChatDrawNote
{
    std::string reason; //!< the reason last written, "" for drawn
    bool typing = false;
    bool noted = false;
    double at = -1;     //!< when it was written

    //! the line to write: when the reason or typing changed and the last line is half a second old (a state that
    //! changes each frame writes once in that time, the state it ends in last), else empty. `reason` NULL: drawn
    std::string Note( char const * reason, size_t lines, bool typing, double now );
};

//! how a span is set: the page's font and weight (chat.css)
enum gChatStyle
{
    gChatStyle_Words,      // Overpass 400: what was written, the server's lines
    gChatStyle_Strong,     // Overpass 600: a whisper's label ([to name])
    gChatStyle_Tag,        // Akshar 600 caps at .8 of the line, dark on a block of the span's colour: team chat's label (TEAM)
    gChatStyle_Name,       // Overpass 600, .01em: the speaker
    gChatStyle_EventWords, // Akshar 400: an event's or a presence's words
    gChatStyle_EventName,  // Akshar 500: a name in them
    gChatStyle_Points,     // Akshar 600, tabular: the points granted
    gChatStyle_Loss        // Akshar 500, tabular: the points lost
};

//! a stretch of a line in one style and colour
struct gChatSpan
{
    std::string text; // Latin-1, the minus sign as 0x7f
    int colour;       // 0xRRGGBB, the readable lift done
    gChatStyle style;
    float spacing;    // the letter spacing, in ems
    bool margin;      // the points' margin before it (chat.css .chat-points, 4 u)
};

//! the page's colours (styles/faces.css, chat.css)
int const gChatInk = 0xf2f4f7, gChatInkRest = 0xb3bfcf, gChatInkQuiet = 0x8995a6;
int const gChatSay = 0xffff7f, gChatTeam = 0x8fe9ff, gChatWhisper = 0xff8cff;
//! the selection's ground (page.css ::selection: --trail, black letters)
int const gChatTrail = 0x2fd3ff;

//! the line's font size in the page's unit u: chat 20, events 19, presences and the server's lines 17
int gChatSize( gChatKind kind );

//! the line with other names for its players (engine/eShownNames.h): the speaker, the one spoken to and the names in an
//! event, each in its first colour (nicknames.ts shownRuns). `nick` gives a plain name's, false for none. The words stay
gChatLine gChatShown( gChatLine const & line, std::function< bool( std::string const & name, std::string & nick ) > const & nick );

//! the line as the page sets it at rest (ChatOverlay.tsx Line): the label, the name, the words, the points
std::vector< gChatSpan > gChatSpans( gChatLine const & line );

//! a piece of a row: the span it is from, its text and where it starts, from the row's left
struct gChatPlaced
{
    size_t span;
    std::string text;
    float x;
};

//! a row of a wrapped line and its width
struct gChatRow
{
    std::vector< gChatPlaced > pieces;
    float width;
};

//! the spans as the browser wraps them in `width`: runs of blanks fold to one, a row breaks at the last blank that
//! fits and a word longer than a row anywhere (overflow-wrap: anywhere); a row's blanks at its ends go. `advance`
//! gives a character's advance in a span, `margin` the width of a span's margin
std::vector< gChatRow > gChatWrap( std::vector< gChatSpan > const & spans, float width, std::function< float( size_t span, unsigned char c ) > const & advance, float margin );

#endif
