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

#ifndef ArmageTron_gDesktopTaskbar_H
#define ArmageTron_gDesktopTaskbar_H

/* The Windows taskbar's view of an installed desktop client (gDesktopTaskbar.cpp). Elsewhere, and in a build from source
   (no app\release.txt), it does nothing.

   The player starts the launcher (<install>\Retrocycles.exe), which starts app\armagetronad.exe with --datadir data
   --configdir config. Without a taskbar ID of its own, so "Pin to taskbar" on its running window
   pinned app\armagetronad.exe without arguments: from that pin the game found no data folder and stopped at the language
   check ("Language British English not found"), and it skipped the launcher's updates. Now:
   - the game's process and window carry one taskbar ID (GDESKTOP_TASKBAR_ID), and the window names the launcher as the
     program to pin and start again (System.AppUserModel.RelaunchCommand);
   - a start with no argument at all (a pin made before) starts the launcher and ends; a start with arguments of its own
     (--version, a test run) is left alone. */

#define GDESKTOP_TASKBAR_ID "Retrocycles.Desktop"

//! first thing in main(): true if this start went on through the launcher, and main() ends
bool gDesktopTaskbarEarly( int argc, char ** argv );

#endif
