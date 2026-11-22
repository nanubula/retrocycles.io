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

#ifndef gMenus_H
#define gMenus_H

#include "uMenu.h"

extern void  sg_PlayerMenu();
extern uMenu sg_screenMenu;
void         sg_ConsoleInput(); // let the player enter one line of console input
#if defined( AA_PAGE_HOST ) && defined( AA_DESKTOP_TEST_BUILD )
//! a test opens the console line with `text` in it and the cursor at `cursor`, and closes it unrun after `seconds`
//! (windowed pictures with no key press)
void         sg_TestConsoleLine( tString const & text, int cursor, double seconds );
#endif

#endif
