/*

*************************************************************************

ArmageTron -- Just another Tron Lightcycle Game in 3D.
Copyright (C) 2000  Manuel Moos (manuel@moosnet.de)

**************************************************************************

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
  
***************************************************************************

*/

#ifndef ArmageTron_CONSOLE_H
#define ArmageTron_CONSOLE_H

#include "defs.h"
#include "tString.h"
#include "tConsole.h"
#include "tCallback.h"
#include <vector>


extern REAL rCWIDTH_CON;
extern REAL rCHEIGHT_CON;
//! CHAT_LAYER: how dark the band behind the console lines is, and how far the menus darken the game behind them (0: none)
extern float sr_chatLayer;

class rConsole:public tConsole{
    tArray<tString> lines;
    // per line: quietLine (s_quietLine took it) and chatLine (it came while s_printingChat was on)
    enum { quietLine = 1, chatLine = 2 };
    std::vector<char> quiet;
    //! left out at rest: a line s_quietLine took, and a chat line while s_chatHidden says so
    bool Quiet(int i) const;
    //! the lines in [from, to) the console shows now
    int Shown(int from, int to) const;

    int currentTop; // the line currently at top of the screen
    int currentIn;  // the line currently written into

    double lastTimeout; // the time the last message dissapeared
    double lastCustomTimeout; // the time the last custom key was pressed
    bool holding; // Hold(true): no line times out

    // the following Variables are only of interest in non-fullscreen mode:
    int height; // the maximum height of the console in lines
    REAL timeout;  // the time until one message dissapears

    static int MaxHeight(); // max height

    void DisplayAtNewline();
public:
    bool fullscreen; // should the con be displayed fullscreen or
    // be limited to the upper edge of the screen?

    bool autoDisplayAtSwap; // do we need to call GL_Display manually?
    bool autoDisplayAtNewline;

    rConsole();

    int Height();
    REAL Timeout();

    void SetHeight(int h,bool stop_scroll=true);
    void SetTimeout(REAL to);

    void Render();

    //  rConsole & operator<<(const tString &s);
    virtual tConsole & DoPrint( const tString& s );

    //! scrolls up or down
    void Scroll(int dir);

    //! moves to the end, showing the last lines
    void End(int last);

    //! paged back (ScrolledBack, 10 lines or more from the newest): back to the lines at rest, as the scroll key down past
    //! the newest line goes; returns whether it was paged back
    bool ScrollBackEnd();

    virtual void DoCenterDisplay(const tString &s,REAL timeout=2,REAL r=1,REAL g=1,REAL b=1);

    virtual tString ColorString(REAL r, REAL g, REAL b) const;

    //! returns whether a center display is currently in progress
    static bool CenterDisplayActive();

    //! the console at rest: not full screen, not scrolled back by the player lately
    bool AtRest() const;

    //! the player scrolled the console back lately (the scroll keys)
    bool ScrolledBack() const;

    //! asked at each drawing: true while the console at rest leaves out its chat lines (the chat shows only while a
    //! line is typed: CHAT_ONLY_WHEN_TYPING, engine/ePlayer.cpp se_ChatHidden). The other lines (kills, server and
    //! admin messages, votes) still show. NULL: the chat lines show
    static bool (*s_chatHidden)();

    //! asked at each drawing: true while the console draws no line unless the player scrolled it back (the desktop
    //! client's chat that is not the classic one, tron/gBrowserDesktop.cpp). NULL: TEXT_OUT alone decides
    static bool (*s_linesHidden)();

    //! on while a chat line of a player goes to the console (engine/ePlayer.cpp): the lines that end then are chat lines
    static bool s_printingChat;

    //! asked for each line that ends: true makes it a chat line too (a direct message the room prints,
    //! tron/gHudFeed.cpp). NULL: only s_printingChat makes chat lines
    static bool (*s_chatLine)(tString const & line);

    //! true: the newest lines come back, as many as the console at rest shows (also the ones that went while hidden),
    //! and no line goes until Hold(false)
    void Hold(bool hold);

    //! asked for every line as it comes (with its colour codes and its newline): true leaves it out of the console at
    //! rest, where something else shows it (the game feed, tron/gHudFeed.cpp; the chat lines, tron/gHudChat.cpp). NULL:
    //! every line shows
    static bool (*s_quietLine)(tString const & line);

    //! a line as the console shows it, asked once it is whole and the others above have read it as it came, and for each
    //! centre message (the viewer's own names for the players, engine/eShownNames.h). NULL: as it came
    static tString (*s_shownLine)(tString const & line);
};


extern rConsole sr_con; // where all the output is directed to

#ifdef DEDICATED
void sr_Read_stdin();
#endif

// passes ladderlog output to external scripts
void sr_InputForScripts( char const * input );

class rForceTextCallback:public tCallbackOr{
public:
    rForceTextCallback(BOOLRETFUNC *f);
    static bool ForceText();
};

class rSmallConsoleCallback:public tCallbackOr{
public:
    rSmallConsoleCallback(BOOLRETFUNC *f);
    static bool SmallColsole();
};

class rCenterDisplayCallback:public tCallback{
public:
    rCenterDisplayCallback(VOIDFUNC *f);
    static void CenterDisplay();
};

// if one of those callbacks returns true, auto display at newline is disabled.
class rNoAutoDisplayAtNewlineCallback:public tCallbackOr{
public:
    rNoAutoDisplayAtNewlineCallback(BOOLRETFUNC *f);
    static bool NoAutoDisplayAtNewline();
};

#endif
