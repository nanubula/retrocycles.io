/*

*************************************************************************

ArmageTron -- Just another Tron Lightcycle Game in 3D.
Copyright (C) 2005  by 
and the AA DevTeam (see the file AUTHORS(.txt) in the main source directory)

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

#ifndef ArmageTron_LAGCOMPENSATION_H
#define ArmageTron_LAGCOMPENSATION_H

#include "defs.h"

class nVersionFeature;

//! class for lag compensation functions in the game code
class eLag
{
public:
    //! call on the server: report that a client is lagging
    static void Report( int client, REAL lag );

    //! call on the server: ask for lag credit to backdate received commands
    static REAL TakeCredit( int client, REAL lag );

    //! call on the server: ask how much lag credit is left
    static REAL Credit( int client );

    //! call on the server: gives the amount of lag that is always tolerated without using up credit
    static REAL Threshold();

    //! call on the client: returns the amount of lag that is currently to be compensated by the game code
    static REAL Current();

    //! call on the client: advance time
    static void Timestep( REAL dt );

    //! call on the client: forget the lag reported so far (the return from a hidden browser tab)
    static void ResetClient();

    //! the version feature telling whether this is supported
    static nVersionFeature const & Feature();
};

class nServerLag;

//! One client's lag credit outside a server's connections, by the rules of a server's (eLag::TakeCredit,
//! eLag::Credit): a replay's drop in judge (gReplayWhatIf.cpp). Its clock is the caller's (seconds), not the system's.
//! The spread of the lags asked for is the one a server keeps for all its clients (a client process has no other use
//! for it); Reset sets it as a server that has just started has it.
class eLagPool
{
public:
    eLagPool();
    ~eLagPool();
    //! the credit a new client of a server has, at this time; spread: the most credit it gives at once (the spread of
    //! the lags the server has seen; 0: none seen yet, as a server that has just started)
    void Reset( double time, REAL spread );
    //! as eLag::TakeCredit
    REAL TakeCredit( REAL lag, double time );
    //! as eLag::Credit
    REAL Credit() const;
private:
    eLagPool( eLagPool const & );
    eLagPool & operator=( eLagPool const & );
    nServerLag * lag_;
};

#endif
