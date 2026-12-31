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

#ifndef ArmageTron_TIMER_H
#define ArmageTron_TIMER_H

//#include <time>
#include "tSysTime.h"
#include "nNetObject.h"

class eFPSCounter;

class eTimer:public nNetObject{
public:
    REAL speed; // the time acceleration

    eTimer();
    eTimer(nMessage &m);
    virtual ~eTimer();
    virtual void WriteSync(nMessage &m);
    virtual void ReadSync(nMessage &m);
    virtual nDescriptor &CreatorDescriptor() const;

    REAL Time();
    REAL TimeNoSync(){return REAL(Time()+(tSysTimeFloat()-lastTime_)*speed);}

    void pause(bool p);

    void SyncTime();
    void Reset(REAL t=0);
    //! a break in the client's clock: the next sync starts the estimate again, and the one waiting is dropped
    void Resync(){ resync_ = true; sync_ = false; }

    // best FPS value for UI display (currently: same as StableFPS())
    int FPS() const noexcept;
    // the most recent measure of FPS
    REAL LastFPS() const noexcept;
    // a stabilized measure of FPS, not changing as often as LastFPS
    int StableFPS() const noexcept;

    REAL AverageFrameTime() const noexcept { return averageSpf_.GetAverage(); }
    REAL FrameTime() const noexcept { return spf_; }

    bool IsSynced() const; //!< returns whether the timer is synced sufficiently well to allow rendering

    //! the client's estimate of the server's clock, for the timer's tests
    struct Diag
    {
        REAL offset;          //!< startTimeOffset_'s average: where the syncs put the start
        REAL offsetVariance;  //!< its expected variance
        REAL smoothedOffset;  //!< the offset in use (startTimeSmoothedOffset_)
        REAL drift;           //!< the clock rate correction (startTimeDrift_'s average); the game clock runs at speed + drift
        REAL lastRemoteTime;  //!< the server's time in the last sync, with the ping added
        REAL lastSyncOffset;  //!< the start that sync gave alone
        int syncs;            //!< syncs processed so far
    };
    Diag GetDiag() const;

    //! a sync from the server, as ReadSync takes it (for the tests)
    void TestReceiveSync( REAL remoteTime, REAL remoteSpeed ){ remoteCurrentTime_ = remoteTime; remoteSpeed_ = remoteSpeed; sync_ = true; }
    //! the start a client's timer has (eTimer(nMessage&)), and a client's handling of its own clock, for the tests
    void TestClientStart(){ lastStartTime_ = lastRemoteTime_ = 0; startTimeDrift_.Reset(); startTimeDrift_.Add( 0, 10000 ); testClient_ = true; }

private:
    mutable double creationSystemTime_; //!< the rough system time this timer was created at
    double smoothedSystemTime_;         //!< the smoothed system time
    double startTime_;                  //!< when was the last game started?
    nAverager startTimeOffset_;         //!< the smoothed average of this averager is added to the start time on the client
    nAverager  startTimeDrift_;         //!< drift of effective start time
    REAL startTimeSmoothedOffset_;      //!< the smoothed average of startTimeOffset_
    nAverager qualityTester_;           //!< averager that tells us about the quality of the sync messages
    
    REAL lastStartTime_;                //!< last received start time
    REAL lastRemoteTime_;               //!< last received time

    // TIMER_SYNC_PING_LIVE: startTimeOffset_ averages the offsets without the ping share (the time ProcessSync adds
    // to the server's stamp for the trip). The share of the latest sync is applied when the average is used, so a
    // new ping estimate moves the clock at once.
    REAL pingShare_ = 0;
    REAL OffsetAverage() const { return startTimeOffset_.GetAverage() - pingShare_; }
    REAL lastRawStartTime_ = 0;         //!< the start the last sync gave without the ping (the clock rate)
    REAL lastRawRemoteTime_ = 0;        //!< the last received time without the ping
    bool rateBase_ = false;             //!< the last sync was measured on the start time of now (not from before a Reset)
    int syncCount_ = 0;                 //!< syncs processed (GetDiag)
    bool resync_ = false;               //!< the client's clock had a break: the next sync starts the estimate again
    int clockJumps_ = 0;                //!< the clock jumps tSysTime had caught at the last SyncTime
    bool testClient_ = false;           //!< TestClientStart

    bool sync_;                         //!< is a sync ready to process?
    REAL remoteCurrentTime_, remoteSpeed_; //!< if so, the sync data
    void ProcessSync();                 //!< processes the sync data

    // the current game time is always smoothedSystemTime_ - ( startTime_ + startTimeSmoothedOffset_ ).

    REAL spf_;               //!< last frame time
    nAverager averageSpf_;   //!< averager over seconds per frame

    double lastTime_;        //!< the smoothed system time of the last update
    double nextSync_;        //!< system time of the next sync to the clients

    std::unique_ptr<eFPSCounter> fpsCounter_; //!< the private implementation of a precise FPS counter
};

REAL se_GameTime();
REAL se_GameTimeNoSync();
void se_SyncGameTimer();

void se_ResetGameTimer(REAL t=0);
void se_MakeGameTimer();
void se_KillGameTimer();

enum eTimerPauseSource
{
    eTIMER_PAUSE_BUTTON = 1, // the dedicated pause button
    eTIMER_PAUSE_MENU = 2, // pause from opening the menu
    eTIMER_PAUSE_INACTIVE = 4, // pause from losing application focus
    eTIMER_PAUSE_GAME = 8, // pause by game control flow
    eTIMER_PAUSE_NONE = 0
};

void se_PauseGameTimer(bool p, eTimerPauseSource source);

//! the client's loop runs from a slow background timer (a hidden browser tab) or at full rate again. Its frames while
//! hidden are no measure of its frame time, and the acks it reads then waited for the tick: no ping samples. Its return
//! is a break in its clock (eTimer::Resync), and the lag compensation starts again
void se_ClientHidden( bool hidden );

REAL se_PredictTime() noexcept;
REAL se_AverageFrameTime() noexcept;
int se_FPS() noexcept;

extern eTimer *se_mainGameTimer;
#endif


