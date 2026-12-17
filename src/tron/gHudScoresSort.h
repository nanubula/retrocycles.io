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

#ifndef ArmageTron_HUD_SCORES_SORT_H
#define ArmageTron_HUD_SCORES_SORT_H

// The score table's order and layout, for the table the game draws (gHudScores.cpp): the page's scoreboard on its MATCH
// tab (web/page/src/components/Scoreboard.tsx MatchView, styles/boards.css, the desktop window's rules) in C++. The
// players in, the groups in the page's order, then every rectangle and every run of text in the window's pixels, placed
// as the browser places the page's table. No game code and no GL, so it is tested alone
// (src/test/gHudScoresSort_test.cpp).

#include <functional>
#include <string>
#include <vector>

//! a player as the table reads it (gBrowserApi.cpp PlayerJson's fields)
struct gScoreEntry
{
    int id;
    std::string name;      // plain, Latin-1
    int r, g, b;           // the game's 0..15 colour
    int drawRgb;           // 0xRRGGBB, the colour its cycle is drawn in (ePlayerNetID::Color: in a team the player's own
                           // blended with the team's); -1: none, the swatch and the name take r, g, b and the team's
    int score;
    bool hasTeam;
    int teamId;
    std::string teamName;  // plain, Latin-1
    int teamR, teamG, teamB; // the team's own 0..15 colour
    int teamScore;         // the team's own score (in Fortress also round wins and the zone)
    int teamMax;           // the most players the team takes (eTeam::MaxPlayers); more than 1: a team game
    int deaths;            // the deaths this client saw
    int ping;              // ms
    bool local, bot, alive, spectating;

    gScoreEntry(): id( 0 ), r( 15 ), g( 15 ), b( 15 ), drawRgb( -1 ), score( 0 ), hasTeam( false ), teamId( 0 ), teamR( 15 ), teamG( 15 ), teamB( 15 ), teamScore( 0 ), teamMax( 1 ), deaths( 0 ), ping( 0 ), local( false ), bot( false ), alive( true ), spectating( false ) {}

    bool operator==( gScoreEntry const & o ) const;
};

//! everything the table shows: the room's name and the players. The drawing is made again when it changes
struct gScoreTable
{
    std::string room;
    std::vector< gScoreEntry > players;

    bool operator==( gScoreTable const & o ) const { return room == o.room && players == o.players; }
};

//! a group of rows: a team with its head, or everyone (not a team game and no team has more than one player)
struct gScoreGroup
{
    bool team;
    std::string name;              // the team's name
    int r, g, b;                   // the team's swatch: the team's own colour (a player with no team: theirs)
    int score;                     // the team's score
    std::vector< size_t > players; // into the table's players, best first
};

//! the page's groups (MatchView): the spectators left out; split by team in a team game (a team takes more than one
//! player: teamMax), else only when a team has more than one player, the teams best first; in each group the players by
//! score, then by name. Split, every team of a team game has a head, a team of one too; a player on no team (and outside
//! a team game a player alone on a team) is a group of one with no head, placed by their own score among the teams' scores
std::vector< gScoreGroup > gScoreGroups( std::vector< gScoreEntry > const & players );

//! the most players a team takes as the tables read it (teamMax, aa.getTeams maxPlayers): the game's (eTeam::MaxPlayers);
//! in a replay the players the team has, as the record made it (its teams are local ones, gReplay.cpp TeamFor, with the
//! local TEAM_MAX_PLAYERS, not the recording room's: a free-for-all had a head over every player)
int gScoreTeamMax( int maxPlayers, int members, bool replay );

//! a before b in the page's name order (localeCompare: letters without case first, then lower case first)
bool gScoreNameBefore( std::string const & a, std::string const & b );

//! text-transform: uppercase on Latin-1 text
std::string gScoreUpper( std::string const & text );  // also the Esc menu's Polish letters (gMenuWord)

//! the text without its colour codes (0xRRGGBB)
std::string gScoreStripColours( std::string const & text );

//! UTF-8 text as Latin-1; a character Latin-1 has not becomes "?"
std::string gScoreLatin1( std::string const & utf8 );

//! the words of the table, as the language says them (gHudScores.cpp reads them from the language files)
struct gScoreWords
{
    std::string match, player, score, deaths, ping, you, bot, onePlayer, players;

    gScoreWords(): match( "match" ), player( "player" ), score( "score" ), deaths( "deaths" ), ping( "ping" ), you( "you" ), bot( "bot" ), onePlayer( "player" ), players( "players" ) {}
};

//! a run of text in one size and face, placed: its left end at x and its baseline; `clip`: no letter past it
struct gScoreText
{
    std::string text;
    float size, spacing;   // the font size in pixels, the letter spacing in ems
    bool bold, tabular;    // Akshar SemiBold (else Regular); every digit in the widest digit's place
    float x, baseline;
    int rgb;               // 0xRRGGBB
    float alpha;
    float clip;
};

struct gScoreRect
{
    float x, y, w, h;
    int rgb;
    float alpha;
};

//! the whole table in the window's pixels, the origin at its top left: draw the rects in order, then the texts. Nothing
//! shows outside clipTop..clipBottom (the window's own scroll box, overflow hidden)
struct gScoreLayout
{
    float x, y, w, h;
    float clipTop, clipBottom;
    std::vector< gScoreRect > rects;
    std::vector< gScoreText > texts;
};

//! Akshar's metrics as the browser takes them, in ems: its ascent and descent, and its x height (vertical-align: middle)
struct gScoreFontMetrics
{
    float ascent, descent, xHeight;
};

//! a run's width in pixels (its `text`, `size`, `spacing`, `bold` and `tabular`), letter spacing after every letter
typedef std::function< float( gScoreText const & ) > gScoreMeasure;

//! the page's --u for a window `width` wide (styles/faces.css)
float gScoreUnit( float width );

//! the table laid out in a `width` x `height` window
gScoreLayout gScoreLay( gScoreTable const & table, gScoreWords const & words, float width, float height, gScoreFontMetrics const & font, gScoreMeasure const & measure );

#endif
