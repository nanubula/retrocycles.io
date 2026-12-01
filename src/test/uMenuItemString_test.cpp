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

// The game's text fields (uMenuItemString: the chat and console lines, the classic menus' fields): select all, the
// selection with Shift, copy, cut and paste, as a page's field has them.

#include "doctest.h"
#include "uMenu.h"

#include <cstring>

#ifndef DEDICATED

namespace
{
std::string sg_clipboard;
std::string ClipboardRead() { return sg_clipboard; }
void ClipboardWrite( std::string const & utf8 ) { sg_clipboard = utf8; }

// the clipboard of the test, and SDL's again after it
struct Clipboard
{
    std::string ( *read )();
    void ( *write )( std::string const & );
    Clipboard(): read( su_clipboardRead ), write( su_clipboardWrite )
    {
        su_clipboardRead = &ClipboardRead;
        su_clipboardWrite = &ClipboardWrite;
        sg_clipboard.clear();
    }
    ~Clipboard()
    {
        su_clipboardRead = read;
        su_clipboardWrite = write;
    }
};

class Field: public uMenuItemString
{
public:
    Field( uMenu * menu, tString & text, int maxLength = 1024 ): uMenuItemString( menu, "", "", text, maxLength ) {}
    int Cursor() const { return cursorPos; }
    int SelectFrom() const { return selectFrom_; }
    void SetCursor( int at ) { cursorPos = at; }
    std::string Text() const { return std::string( static_cast< char const * >( *content ) ); }
};

class Password: public Field
{
public:
    Password( uMenu * menu, tString & text ): Field( menu, text ) {}
    virtual bool Copyable() const { return false; }
};

SDL_Event Key( int sym, int mod = 0, int unicode = 0 )
{
    SDL_Event e;
    memset( &e, 0, sizeof( e ) );
    e.type = SDL_KEYDOWN;
    e.key.keysym.sym = sym;
    e.key.keysym.mod = mod;
    sr_SetKeysymUnicode( e.key.keysym, unicode );
    return e;
}

bool Press( uMenuItemString & field, int sym, int mod = 0, int unicode = 0 )
{
    SDL_Event e = Key( sym, mod, unicode );
    return field.Event( e );
}

#if defined( MACOSX )
int const COMMAND = KMOD_LGUI;
#else
int const COMMAND = KMOD_LCTRL;
#endif
}

TEST_CASE( "uMenuItemString: select all, copy, cut and paste" )
{
    Clipboard clipboard;
    uMenu menu( "", false );
    tString text( "hello there" );
    Field field( &menu, text );
    CHECK( field.Cursor() == 11 );

    SUBCASE( "select all and copy: the field stays, the clipboard has it all" )
    {
        CHECK( Press( field, SDLK_a, COMMAND ) );
        CHECK( field.SelectFrom() == 0 );
        CHECK( field.Cursor() == 11 );
        CHECK( Press( field, SDLK_c, COMMAND ) );
        CHECK( sg_clipboard == "hello there" );
        CHECK( field.Text() == "hello there" );
    }
    SUBCASE( "select all and a letter: the letter in place of all" )
    {
        Press( field, SDLK_a, COMMAND );
        CHECK( Press( field, 'x', 0, 'x' ) );
        CHECK( field.Text() == "x" );
        CHECK( field.Cursor() == 1 );
        CHECK( field.SelectFrom() == -1 );
    }
    SUBCASE( "cut: the selection to the clipboard and out of the field" )
    {
        field.SetCursor( 5 );
        CHECK( Press( field, SDLK_RIGHT, KMOD_LSHIFT ) );
        Press( field, SDLK_END, KMOD_LSHIFT );
        CHECK( field.SelectFrom() == 5 );
        CHECK( field.Cursor() == 11 );
        CHECK( Press( field, SDLK_x, COMMAND ) );
        CHECK( sg_clipboard == " there" );
        CHECK( field.Text() == "hello" );
        CHECK( field.Cursor() == 5 );
    }
    SUBCASE( "paste at the cursor, in place of the selection, on one line" )
    {
        sg_clipboard = "big\r\nworld";
        field.SetCursor( 6 );
        Press( field, SDLK_END, KMOD_LSHIFT );
        CHECK( Press( field, SDLK_v, COMMAND ) );
        CHECK( field.Text() == "hello big world" );
        CHECK( field.Cursor() == 15 );
        // Shift+Insert pastes too
        CHECK( Press( field, SDLK_INSERT, KMOD_LSHIFT ) );
        CHECK( field.Text() == "hello big worldbig world" );
    }
    SUBCASE( "paste: UTF-8 to the field's Latin-1, what it cannot hold left out" )
    {
        sg_clipboard = "caf\xc3\xa9 \xe4\xbd\xa0";
        Press( field, SDLK_a, COMMAND );
        Press( field, SDLK_v, COMMAND );
        CHECK( field.Text() == "caf\xe9 " );
        // and Latin-1 back to UTF-8 on copy
        Press( field, SDLK_a, COMMAND );
        Press( field, SDLK_c, COMMAND );
        CHECK( sg_clipboard == "caf\xc3\xa9 " );
    }
    SUBCASE( "paste: never past the field's length" )
    {
        tString shortText( "ab" );
        Field small( &menu, shortText, 5 );
        sg_clipboard = "123456";
        Press( small, SDLK_v, COMMAND );
        CHECK( small.Text() == "ab12" );
    }
    SUBCASE( "copy with nothing selected: nothing changes, and the key is the field's" )
    {
        sg_clipboard = "before";
        CHECK( Press( field, SDLK_c, COMMAND ) );
        CHECK( sg_clipboard == "before" );
    }
    SUBCASE( "a password never goes to the clipboard" )
    {
        tString secret( "secret" );
        Password password( &menu, secret );
        Press( password, SDLK_a, COMMAND );
        CHECK( Press( password, SDLK_c, COMMAND ) );
        CHECK( Press( password, SDLK_x, COMMAND ) );
        CHECK( sg_clipboard.empty() );
        CHECK( password.Text() == "secret" );
    }
}

TEST_CASE( "uMenuItemString: the selection with Shift and the moves" )
{
    Clipboard clipboard;
    uMenu menu( "", false );
    tString text( "one two" );
    Field field( &menu, text );

    SUBCASE( "Shift+Left selects, Left without Shift goes to its start" )
    {
        Press( field, SDLK_LEFT, KMOD_LSHIFT );
        Press( field, SDLK_LEFT, KMOD_LSHIFT );
        CHECK( field.SelectFrom() == 7 );
        CHECK( field.Cursor() == 5 );
        Press( field, SDLK_LEFT );
        CHECK( field.Cursor() == 5 );
        CHECK( field.SelectFrom() == -1 );
    }
    SUBCASE( "Right without Shift goes to the selection's end" )
    {
        Press( field, SDLK_HOME, KMOD_LSHIFT );
        CHECK( field.Cursor() == 0 );
        Press( field, SDLK_RIGHT );
        CHECK( field.Cursor() == 7 );
        CHECK( field.SelectFrom() == -1 );
    }
    SUBCASE( "back to where it began: no selection" )
    {
        Press( field, SDLK_LEFT, KMOD_LSHIFT );
        Press( field, SDLK_RIGHT, KMOD_LSHIFT );
        CHECK( field.SelectFrom() == -1 );
    }
    SUBCASE( "Backspace and Delete take the selection only" )
    {
        Press( field, SDLK_LEFT, KMOD_LSHIFT );
        Press( field, SDLK_LEFT, KMOD_LSHIFT );
        Press( field, SDLK_BACKSPACE );
        CHECK( field.Text() == "one t" );
        CHECK( field.Cursor() == 5 );
        field.SetCursor( 0 );
        Press( field, SDLK_RIGHT, KMOD_LSHIFT );
        Press( field, SDLK_DELETE );
        CHECK( field.Text() == "ne t" );
        CHECK( field.Cursor() == 0 );
    }
    SUBCASE( "Shift+Delete with nothing selected deletes as before" )
    {
        field.SetCursor( 0 );
        Press( field, SDLK_DELETE, KMOD_LSHIFT );
        CHECK( field.Text() == "ne two" );
    }
    SUBCASE( "a selection the field no longer has (the history changed the text) goes" )
    {
        Press( field, SDLK_LEFT, KMOD_LSHIFT );
        Press( field, SDLK_LEFT, KMOD_LSHIFT );
        text = "x";
        text[1] = 0;
        field.SetCursor( 1 );
        Press( field, 'y', 0, 'y' );
        CHECK( field.Text() == "xy" );
        CHECK( field.SelectFrom() == -1 );
    }
#if !defined( MACOSX )
    SUBCASE( "Ctrl+Shift+Left selects a word" )
    {
        Press( field, SDLK_LEFT, KMOD_LSHIFT | KMOD_LCTRL );
        CHECK( field.SelectFrom() == 7 );
        CHECK( field.Cursor() == 4 );
        Press( field, SDLK_c, KMOD_LCTRL );
        CHECK( sg_clipboard == "two" );
    }
    SUBCASE( "AltGr (Ctrl+Alt) is no clipboard key" )
    {
        sg_clipboard = "zz";
        CHECK( !Press( field, SDLK_v, KMOD_LCTRL | KMOD_RALT ) );
        CHECK( field.Text() == "one two" );
    }
#endif
}

#endif
