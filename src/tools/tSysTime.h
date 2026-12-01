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

#ifndef ArmageTron_SysTime_H
#define ArmageTron_SysTime_H

bool tTimerIsAccurate();                      //! returns true if a timer with more than millisecond accuracy is available
double tSysTimeFloat();                       //! returns the current frame's time ( from the playback )
double tRealSysTimeFloat();                   //! returns the current frame's time ( from the real system )
void tAdvanceFrame( int usecdelay = 0);       //! andvances one frame: updates the system time
void tDelay( int usecdelay );                 //! delays for the specified number of microseconds
void tDelayForce( int usecdelay );            //! delays for the specified number of microseconds, even when playing back
void tMockAdvanceFrame(double seconds);       //! for automated tests: pretend the given number of seconds passed
//! the clock held (a clip's video, drawn frame by frame): tSysTimeFloat and tRealSysTimeFloat move only by
//! tSysTimeHoldStep. Let go, it goes on from where it stood, whatever time passed meanwhile
void tSysTimeHold( bool hold );
void tSysTimeHoldStep( double seconds );
bool tSysTimeHeld();

//! the clock jumps the frame clocks caught (a step back, or more than 10 s on): how many, and the last one in seconds
void tSysTimeJumps( int & count, double & last );
//! the OS clock as read, without the frame clocks' jump guard
double tRawSysTimeFloat();
//! test builds: moves the OS clock as every clock here reads it by this many seconds (a jump, for the clock tests)
void tSysTimeTestSkew( double seconds );

#endif
