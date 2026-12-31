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

#ifndef ArmageTron_HUD_SUGGEST_H
#define ArmageTron_HUD_SUGGEST_H

// The settings the console line suggests while its first word is typed, and the players' names the chat line suggests
// while a name after /msg, /invite and the like is typed (the desktop client's INTERFACE_CHAT 2, drawn by gHudChat.cpp): which names
// fit what is typed, in which order, which one is selected, and the line after Tab completes it. No game code and no GL,
// so it is tested alone (src/test/gHudSuggest_test.cpp).

#include <functional>
#include <string>
#include <vector>

//! the first word of the console line and where the cursor stands to it
struct gSuggestWord
{
    enum Place
    {
        None, // no word, or the cursor before it
        In,   // the cursor in the word or right after it
        Past  // the cursor after a blank behind the word (the value is typed)
    };
    std::string word;   // as typed
    size_t begin, end;  // where it stands in the line
    Place place;
};

//! the first word of `line` (blanks before it are skipped, as the console skips them) and the cursor's place to it
gSuggestWord gSuggestWordOf( std::string const & line, int cursor );

//! the chat line's player name: the word after /msg, /invite and the other commands that take one
//! (engine/eShownNames.h eShownNamesSlots), and the cursor's place to it.
//! Right after the blank the word is empty, there. Any other line: no word, None
gSuggestWord gSuggestNameWordOf( std::string const & line, int cursor );

//! settings never suggested: the stored passwords and the secrets (their values are no one's to read on screen)
bool gSuggestHidden( std::string const & name );

//! where `word` stands in `name`, case ignored (std::string::npos: nowhere)
size_t gSuggestFind( std::string const & name, std::string const & word );

//! the names that fit `word`, case ignored: those that start with it, alphabetical, then those that contain it,
//! alphabetical. An empty word fits none
std::vector< std::string > gSuggestMatch( std::vector< std::string > const & names, std::string const & word );

//! `line` with its first word replaced by `name` and one blank after it, the rest of the line kept after that blank;
//! `cursor` is set after the blank. The line stays shorter than `maxLength`
std::string gSuggestComplete( std::string const & line, gSuggestWord const & word, std::string const & name, int & cursor, size_t maxLength );

//! `selected` moved by `step` among `count`, wrapping round
int gSuggestStep( int selected, int count, int step );

//! the rows a list of `count` names shows with `selected` in view, at most `most` rows: `first` the first name shown,
//! `shown` how many, `more` how many are not shown (the last row then says so instead of a name)
struct gSuggestRows
{
    size_t first, shown, more;
};
gSuggestRows gSuggestRowsOf( size_t count, int selected, size_t most );

//! the suggestions of one console line while it is open: Update it with the line as it changes, give it the keys
class gSuggest
{
public:
    //! what shows under the line
    enum Show
    {
        Nothing,
        List, // the names that fit the first word
        One   // the setting the first word names, while its value is typed
    };
    //! the keys the suggestions take while the list shows
    enum Key
    {
        Next, // Tab: completes the selected name, then the next one
        Back, // Shift+Tab: the one before
        Up,   // the selection up
        Down  // the selection down
    };
    typedef std::function< std::vector< std::string >( std::string const & word ) > Matcher;
    //! the word the names are for: gSuggestWordOf (settings), gSuggestNameWordOf (players)
    typedef gSuggestWord ( *WordOf )( std::string const & line, int cursor );

    //! `one` false: nothing shows while the value is typed (the players' names have none)
    explicit gSuggest( Matcher const & match, WordOf wordOf = &gSuggestWordOf, bool one = true );

    //! the line as it is now: the matches are made again only when the first word changes. Returns true when what
    //! shows changed
    bool Update( std::string const & line, int cursor );

    //! a key: true when it was taken, `line` and `cursor` then changed by a completion. Up and Down are taken only
    //! when `browsing` is false (the player is not stepping through the history)
    bool Press( Key key, bool browsing, std::string & line, int & cursor, size_t maxLength );

    Show Showing() const;
    //! the word the matches are of, upper case
    std::string const & Word() const { return stem_; }
    std::vector< std::string > const & Matches() const { return matches_; }
    int Selected() const { return selected_; }
    //! the name One shows
    std::string const & Exact() const { return exact_; }
    //! counts up whenever what shows changes: the drawing is made again then
    int Version() const { return version_; }

private:
    void Complete( std::string & line, int & cursor, size_t maxLength );

    Matcher match_;
    WordOf wordOf_;
    bool one_;
    std::string stem_, exact_;
    std::vector< std::string > matches_;
    int selected_;
    gSuggestWord::Place place_;
    // the line and cursor a completion made: while they stay, Tab goes on to the next name
    std::string completed_;
    int completedCursor_;
    bool cycling_;
    // the last line seen
    std::string line_;
    int cursor_;
    int version_;
};

#endif
