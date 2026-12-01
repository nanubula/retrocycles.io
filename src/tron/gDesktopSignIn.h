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

#ifndef ArmageTron_GDESKTOPSIGNIN_H
#define ArmageTron_GDESKTOPSIGNIN_H

/* The way back from the player's browser to the desktop client (RFC 8252): one socket on 127.0.0.1 only, for one
   sign-in and five minutes at most, closed at the first valid answer. The player's browser arrives at /callback?code=...&state=...; a request whose state is not this
   attempt's gets a 400 and the wait goes on, so a page that guesses at local ports can neither sign anyone in nor end the attempt.
   Nothing here blocks: the frame calls Poll(). No code or state is ever logged. */

#include <string>
#include <vector>

//! the origin of an http or https URL, as "scheme://host[:port]" in lower case (the default port left out); "" for
//! another scheme, a URL with user info, or one without a host
std::string gDesktopSignInOrigin( std::string const & url );

class gDesktopSignInListener
{
public:
    enum Result
    {
        Off,       //!< not started, or stopped
        Waiting,   //!< the socket is open, nothing valid came yet
        GotCode,   //!< Code() holds what the browser brought; the socket is closed
        Cancelled, //!< the browser's page said the player gave up (with the right state); the socket is closed
        TimedOut,  //!< the time is over; the socket is closed
        Failed     //!< no socket could be opened
    };

    gDesktopSignInListener();
    ~gDesktopSignInListener();

    //! opens the socket; state is what the callback must bring, seconds how long it may take; now is any clock in seconds
    bool Start( std::string const & state, double seconds, double now );
    //! accepts and reads what came since the last call
    void Poll( double now );
    //! closes every socket; Result() is Off afterwards
    void Stop();

    Result GetResult() const { return result_; }
    int Port() const { return port_; }
    std::string const & Code() const { return code_; }
    //! requests refused for a wrong state, wrong host or wrong path: a count for tests, never what they said
    int Refused() const { return refused_; }

    //! the state and code of a request line "GET /callback?... HTTP/1.1"; false for anything else
    static bool ParseRequestLine( std::string const & line, std::string & code, std::string & state, std::string & error );
    //! is this request's Host header exactly 127.0.0.1:port? (a DNS rebinding page would name its own host)
    static bool HostMatches( std::string const & request, int port );
    //! equal, in a time that does not depend on where they differ
    static bool SameSecret( std::string const & a, std::string const & b );

private:
    struct Connection
    {
        long long socket;
        std::string request;
        double since;
    };

    void Close( bool keepResult );
    void Answer( Connection & connection, int status, char const * body );
    void Handle( Connection & connection, std::string const & request );

    Result result_;
    long long listen_;
    int port_;
    int refused_;
    double until_;
    std::string state_;
    std::string code_;
    std::vector< Connection > connections_;
};

#endif
