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

// The desktop client's choice for the chat, the score table and the HUD in a game (INTERFACE_CHAT, INTERFACE_SCORES,
// The names this viewer sees in a network game for other players instead of the names they set: the page's "tronstats
// nicknames" setting (SHOWN_NAMES, web/wasm/API.md). Only what this client draws changes: the name tags, the console and
// its chat, the centre messages, the score table, the HUD, the kill feed, the menus. Whatever reads lines or
// names (the page's hooks, the sorters, /r, the recordings, the logs) gets the real ones, and so does the server: a nickname
// typed after /msg, /invite and the like goes out as the player's real name (eShownNamesCommand).
#ifndef ArmageTron_eShownNames_H
#define ArmageTron_eShownNames_H

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "tString.h"

class ePlayerNetID;
class eTeam;

// ---- no game code: the rules -----------------------------------------------------------------------------------------

//! SHOWN_NAMES's entries "<network id>=<name>" split by ";"
std::map< unsigned short, std::string > eShownNamesParse( std::string const & config );

//! players' plain names -> the nickname shown for it; an empty one: the player shows as they are. (Known names count too:
//! "Northman13" is never read as "Northman" and a rest)
typedef std::map< std::string, std::string > eShownNamesTable;

//! a line as it shows: each player's name in it in place of which another one shows. All are read from the line as it came,
//! in one go: two players may use each other's nicknames. A name counts where the game writes one: between colour codes,
//! or in the few server lines that have it plain (a login, a wish to join a team, a wait for a chatting player). A
//! nickname takes the name's first colour. What a player wrote (after "name: " and "name --> other: ") stays as written
std::string eShownNamesLine( std::string const & line, eShownNamesTable const & names );

//! a vote's text or details in the voting menu as it shows: "Kick wolf" -> "Kick falconer13 (wolf)", as the kick menu names
//! players. The same for the text of a vote in a line (`Poll "Kick wolf" submitted by dino.`: eShownNamesLine)
std::string eShownNamesVote( std::string const & text, eShownNamesTable const & names );

//! a team's name as it shows: a team named after a player ("wolf", "wolf's team") has the nickname
std::string eShownNamesTeam( std::string const & team, eShownNamesTable const & names );

//! another player of the room: the name the room uses, and the nickname shown for it (empty: shown as they are)
struct eShownNamesPlayer
{
    std::string name, nick;
};

//! a name as the server compares it (ePlayerNetID::FilterName: case, blanks as underscores)
typedef std::function< std::string( std::string const & name ) > eShownNamesKey;

enum eShownNamesFound
{
    eShownNames_None, // no player for the word, or no such command: the line goes out as typed
    eShownNames_One,
    eShownNames_Many  // more than one fits: a private message never goes to a guess
};

//! the players a typed word means, as indices in `found`. The name on the screen counts first, whole; then the room's name,
//! whole (both when it is also a part of another player's name on the screen); then a part of a name on the screen; then a part of a room's name. Of two who show the same name it is the one
//! really called so
eShownNamesFound eShownNamesFind( std::vector< eShownNamesPlayer > const & players, std::string const & word, eShownNamesKey const & key, std::vector< size_t > & found );

//! the name to type for a player: the one on the screen, the room's when another player shows the same
std::string eShownNamesTyped( std::vector< eShownNamesPlayer > const & players, size_t player, eShownNamesKey const & key );

//! where a typed line has a player's name: [begin, end) in it. Empty right after the blank where one starts
struct eShownNamesSlot
{
    size_t begin, end;
};

//! the players' names a chat command takes (ours and the sty+ct servers'): the word after /msg, /w, /invite, /uninvite, /op,
//! /deop, /rtfm, /teach, /report, /f, /friend, /pass and /kick; two words after /sub and /substitute; the rest of the line
//! after "/vote kick" (suspend, silence, voice); the word after "/admin KICK" and the other settings that act on a player.
//! Any other line: none
std::vector< eShownNamesSlot > eShownNamesSlots( std::string const & line );

//! a typed command that names a player (eShownNamesSlots), for the server, which knows the room's names only. One: `out` is
//! the line with the room's name (one word, se_ChatCommandName's form). Many: `out` is the names to choose from. A number
//! after /admin is a player's id there: as typed
eShownNamesFound eShownNamesCommand( std::string const & typed, std::vector< eShownNamesPlayer > const & players, eShownNamesKey const & key, std::string & out );

// ---- the game's players now ------------------------------------------------------------------------------------------

//! the nickname shown for this player; false: none
bool se_ShownNick( ePlayerNetID const * p, std::string & nick );

//! the nickname shown for a plain name in a line, also of a player who left; false: none
bool se_ShownNick( std::string const & name, std::string & nick );

//! the player's plain name as it shows
tString se_ShownName( ePlayerNetID const * p );

//! the player's name as it shows in its colours, a nickname at most `max` characters long (0: any)
tColoredString se_ShownColoredName( ePlayerNetID const * p, size_t max = 0 );

//! for a menu that acts on a player: "nickname (name)", else the name. The server uses the real name
tString se_ShownNameAndReal( ePlayerNetID const * p );

//! the team's name as it shows, colour codes left out when a nickname is in it
tString se_ShownTeamName( eTeam const * team );

//! a line for the console or a centre message as it shows
tString se_ShownLine( tString const & line );

//! the other players of the room; false: no other name shows for any of them
bool se_ShownPlayers( std::vector< eShownNamesPlayer > & players );

//! a player's name as the server compares it
std::string se_ShownKey( std::string const & name );

//! a vote's text or details for the voting menu as it shows
tString se_ShownVote( tString const & text );

//! goes up when a shown name changes: a drawing kept in a display list is made again
int se_ShownNamesRevision();

#endif
