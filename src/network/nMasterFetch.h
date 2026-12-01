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

#ifndef ArmageTron_NMASTERFETCH_H
#define ArmageTron_NMASTERFETCH_H

/* The master server's list without a wait in the frame (the desktop client, nServerInfo::GetFromMasterStart/Poll): which
   master is asked, what step it is at, and when a step gives up. No network here: nServerInfo does the steps and tells the
   plan what happened.

   A master's steps: the host name's lookup (on a worker thread), the login, the two syncs after it, the list. A lookup or a
   login that fails or takes too long goes on to the next master; a master that refuses the login ends it (as
   GetFromMasterBegin). The list step ends when the master closes the connection or after its wait: what came is kept. */

class nMasterFetchPlan
{
public:
    enum Step
    {
        Step_Resolve,
        Step_Login,
        Step_Sync,
        Step_List,
        Step_Done
    };

    enum Result
    {
        Result_Busy,     //!< not done yet
        Result_Listed,   //!< a master sent its list
        Result_NoAnswer, //!< no master answered
        Result_Denied    //!< a master refused the login
    };

    //! the longest each step waits, in seconds (the stock login waits 5 s, the list 60 s)
    double resolveWait = 4, loginWait = 5, syncWait = 10, listWait = 60;

    //! begins with the first of this many masters; none: done, no answer
    void Start( int masters, double now )
    {
        masters_ = masters;
        index_ = 0;
        result_ = Result_Busy;
        if ( masters_ <= 0 )
            Finish( Result_NoAnswer );
        else
            Enter( Step_Resolve, now );
    }

    Step GetStep() const { return step_; }
    Result GetResult() const { return result_; }
    //! the master asked now, 0 to masters - 1
    int Master() const { return index_; }
    bool Done() const { return step_ == Step_Done; }

    //! the current step waited too long
    bool Late( double now ) const { return step_ != Step_Done && now >= deadline_; }

    //! the lookup is over: an address, or none
    void Resolved( bool ok, double now )
    {
        if ( step_ != Step_Resolve )
            return;
        if ( ok )
            Enter( Step_Login, now );
        else
            NextMaster( now );
    }

    //! the login is over: accepted, refused, or no answer
    enum Login
    {
        Login_Accepted,
        Login_Refused,
        Login_NoAnswer
    };
    void LoggedIn( Login login, double now )
    {
        if ( step_ != Step_Login )
            return;
        if ( login == Login_Accepted )
            Enter( Step_Sync, now );
        else if ( login == Login_Refused )
            Finish( Result_Denied );
        else
            NextMaster( now );
    }

    //! the syncs are over (or waited too long): the list is asked for
    void Synced( double now )
    {
        if ( step_ == Step_Sync )
            Enter( Step_List, now );
    }

    //! the master closed the connection, or the list waited too long: what came is the list
    void Listed()
    {
        if ( step_ == Step_List )
            Finish( Result_Listed );
    }

    //! what a late step does: the lookup and the login go on to the next master, the syncs to the list, the list ends
    void GiveUp( double now )
    {
        switch ( step_ )
        {
        case Step_Resolve:
        case Step_Login:
            NextMaster( now );
            break;
        case Step_Sync:
            Synced( now );
            break;
        case Step_List:
            Listed();
            break;
        case Step_Done:
            break;
        }
    }

private:
    void Enter( Step step, double now )
    {
        step_ = step;
        double const wait = step == Step_Resolve ? resolveWait : step == Step_Login ? loginWait : step == Step_Sync ? syncWait : listWait;
        deadline_ = now + wait;
    }

    void NextMaster( double now )
    {
        if ( ++index_ >= masters_ )
            Finish( Result_NoAnswer );
        else
            Enter( Step_Resolve, now );
    }

    void Finish( Result result )
    {
        step_ = Step_Done;
        result_ = result;
    }

    int masters_ = 0, index_ = 0;
    Step step_ = Step_Done;
    Result result_ = Result_NoAnswer;
    double deadline_ = 0;
};

#endif
