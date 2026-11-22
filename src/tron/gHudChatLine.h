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

#ifndef ArmageTron_HUD_CHAT_LINE_H
#define ArmageTron_HUD_CHAT_LINE_H

// The chat line being typed, as the game draws it in the page's look (gHudChat.cpp): the page's open chat line
// (web/page/src/components/ChatOverlay.tsx lineKey, the well of styles/chat.css) in C++. The key before the text, its
// colour, the key cut to its room, and the text's scroll in its field. No game code and no GL, so it is tested alone
// (src/test/gHudChatLine_test.cpp).

#include <functional>
#include <string>
#include <vector>

//! what the line will do, from what is typed so far (ChatOverlay.tsx LineKey). setting: the console line
enum gLineKeyKind { gLineKey_Say, gLineKey_Team, gLineKey_To, gLineKey_Whisper, gLineKey_Reply, gLineKey_Mute, gLineKey_Unmute, gLineKey_Command, gLineKey_Setting };

struct gLineKey
{
    gLineKeyKind kind;
    std::string to; // gLineKey_To: the addressee, "_" as blanks
};

//! the key of `draft` (Latin-1): a chat line's from its command (/t, /team, /msg name, /w name, /r, /mute, /unmute, any
//! other /...), the console line's always setting (the classic console runs every line as a setting)
gLineKey gLineKeyOf( std::string const & draft, bool console );

//! the colour of the key and the text, 0xRRGGBB (chat.css .chat-well.is-say, is-team, is-whisper; ink otherwise)
int gLineColour( gLineKeyKind kind );

//! `text` cut to `width` as the browser's text-overflow: ellipsis cuts it, "..." standing for the ellipsis the fonts
//! lack. `advance` gives a character's advance
std::string gLineFit( std::string const & text, float width, std::function< float( unsigned char c ) > const & advance );

//! the text's left end in its field after the caret moved: the field scrolls as little as shows the caret (at `caret`,
//! `caretWidth` wide, from the text's left end), and never past the text's end with the caret after it
float gLineScroll( float scroll, float caret, float caretWidth, float textWidth, float fieldWidth );

//! where the caret can stand: the left end of each character of `text`, and its right end last
std::vector< float > gLineStops( std::string const & text, std::function< float( unsigned char c ) > const & advance );

//! the text as the line draws it: a character the fonts lack (127..159) as "?", the no-break space as a blank; the
//! text typed stays as it is
std::string gLineShown( std::string const & text );

#endif
