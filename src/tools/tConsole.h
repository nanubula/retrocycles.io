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

#ifndef ArmageTron_consoleBase_H
#define ArmageTron_consoleBase_H

#include "tString.h"
#include "defs.h"
#include "tLinkedList.h"
#include <deque>
#include <mutex>
#include <string>
#include <vector>

class tOutput;

//! filter for console messages
class tConsoleFilter: public tListItem< tConsoleFilter >
{
public:
    tConsoleFilter();
    ~tConsoleFilter();

    //! filter an output line
    inline void FilterLine( tString& line )
    {
        DoFilterLine( line );
    }

    //! filter a localizable output paramenter
    inline void FilterElement( tString& element )
    {
        DoFilterElement( element );
    }

    inline int GetPriority() const
    {
        return DoGetPriority();
    }
private:
    // the functions that do the real work
    virtual void DoFilterLine	( tString& line 	);		//!< filter an output line
    virtual void DoFilterElement( tString& element 	);		//!< filter a localizable output paramenter

    virtual int DoGetPriority() const;						//!< return filter priority
};

// console class logging various messages
class tConsole
{
public:
    // callback for messages the user should read
    typedef bool MessageCallback(const tOutput& message, const tOutput& interpretation, REAL timeout);

    // idle callback; called from various spots when the progam is waiting.
    // return true if the waiting should be aborted, parameter is true if input should
    // actually be processed
    typedef bool IdleCallback( bool );

    virtual ~tConsole();

    tConsole & Print(tString const & s);

    template<class T> tConsole & operator<<(const T&x){
        tColoredString s;
        s << x;
        return Print(s);
    }

    void CenterDisplay(tString s,REAL timeout=5,REAL r=1,REAL g=1,REAL b=1);

    // give a message to the user
    static bool Message(const tOutput& message, const tOutput& interpetation, REAL timeout = -1);

    // idle around a bit (return value true: abort whatever you're doing),
    // input value determines whether input is actually processed
    static bool Idle( bool processInput );

    virtual tString ColorString(REAL r, REAL g, REAL b) const;

    static void RegisterMessageCallback(MessageCallback *callback);
    static void RegisterIdleCallback(IdleCallback *callback);

#ifdef AA_PAGE_HOST
    // browser build: every finished line (color codes included, trailing
    // newline stripped) also goes to this callback, for the page's event stream
    typedef void LineCallback(tString const & line);
    static void RegisterLineCallback(LineCallback *callback);

    // browser build: a diagnostic line, "BROWSER: " + line, to stdout (the page's
    // browser console); on the in-game console as well
    // only with BROWSER_CONSOLE_LOG 1 (local, not saved)
    static void BrowserLog(std::string const & line);
#endif

    // a diagnostic line, "<prefix>: " + line, to stdout (the browser build's page records it, web/page/src/bugs) and to
    // the recent lines (tRecentLines). For what a bug report needs to tell: MENU: (uMenu), HUD: (gHud), never each frame
    static void DiagnosticLine(char const * prefix, std::string const & line);

protected:
    static void RegisterBetterConsole(tConsole *better);

private:
    static tConsole *s_betterConsole;

    void PrintLine(tString const & s, int repetitions);
    virtual tConsole & DoPrint(const tString& s);
    virtual void DoCenterDisplay(const tString& s,REAL timeout=5,REAL r=1,REAL g=1,REAL b=1);
};

extern tConsole con;

//! The engine's recent lines for a bug report: the last 3000 lines of the last 5 minutes, in memory only. The
//! desktop client keeps the console's lines and the diagnostic lines here, and gives them to its page when the player
//! reports a problem (src/tron/gBrowserDesktop.cpp host_bug_info); the browser build's page keeps its own. A player's
//! chat line is kept as "[chat line]" only, and the values of secrets in a URL's query (a ticket, a token) are removed.
class tRecentLines
{
public:
    struct Line
    {
        double at;          //!< wall clock time, ms since 1970
        std::string text;   //!< without colour codes, at most MAX_TEXT bytes
    };

    static constexpr size_t MAX_LINES = 3000;
    static constexpr size_t MAX_TEXT = 500;
    static constexpr double MAX_AGE_MS = 5 * 60 * 1000;

    //! on: kept; off: every Add is a no-op
    explicit tRecentLines( bool on = true ): on_( on ) {}

    //! one line; chat: a player's chat line, kept as "[chat line]". at < 0: now
    void Add( std::string const & text, bool chat = false, double at = -1 );
    //! a player's chat line as the chat hook has it (with or without colour codes): its console copies are chat lines,
    //! also a copy the console holds back and prints later with " (N times)" after it, however late. The last
    //! CHATS_KEPT different lines are kept, a repeat moved to the end, none aged out
    void NoteChat( std::string const & line );
    //! a console line: a chat line NoteChat() named, the room's direct message in the whisper's colour ("[from name]
    //! text", "[to name] text") or the copy of the player's own private message ("<own name> --> other: text")
    void AddConsole( tString const & line, double at = -1 );
    //! the names of the players on this computer (the copy of a private message starts with one of them)
    typedef std::vector< std::string > NamesSource();
    void SetOwnNames( NamesSource * names );
    static constexpr size_t CHATS_KEPT = 50;
    //! oldest first, none older than MAX_AGE_MS before now (now < 0: the clock's)
    std::vector< Line > Lines( double now = -1 ) const;
    void Clear();

    //! the text with the values of secrets removed, as the page's bugs/recorder.ts scrubSecrets: a parameter whose name
    //! IsSecretName, in a URL's query or fragment (also URL-encoded), as a JSON member, or as name=value at the start or
    //! after a blank (there not the bare key or code: the engine's own "key=Escape"). "?ticket=abc&x=1" ->
    //! "?ticket=[removed]&x=1". One pass by hand, linear in the text's length, nothing recursive
    static std::string Scrub( std::string const & text );
    //! a parameter's name is a secret's: one of its parts (split on _ - . and camelCase) is key, secret, session, signature, sig,
    //! pass, password, auth, otp, ticket or code, or it ends in token. bare (name=value after a blank): not key or code
    static bool IsSecretName( std::string const & name, bool bare );

    //! the lines the desktop client keeps; one that keeps none in every other build
    static tRecentLines & Engine();
private:
    bool const on_;
    std::deque< Line > lines_;
    std::deque< std::string > chats_;
    NamesSource * ownNames_ = nullptr;
    mutable std::mutex mutex_;
    void Trim( double now );
};

#endif
