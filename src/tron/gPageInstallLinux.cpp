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

/* The install screen of the Linux client: the page needs the distro's WebKitGTK (4.1, or 4.0 on older systems),
   and where it is missing the game says what to install, in its own classic menus, and plays classic until then. It
   comes once by itself (INTERFACE_PAGE_NOTICE, gBrowserDesktop.cpp); after that "Retrocycles menus" in the main menu
   brings it back. "Try again" looks for the library again; found, the page starts (gArmagetron.cpp). */

#include "gPageHost.h"

#if defined( __linux__ ) && defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )

#include "gPageHostLinux.h"
#include "tConsole.h"
#include "tLocale.h"
#include "uMenu.h"

#include <cstdio>

static bool sg_retryWanted = false;

namespace
{
class gRetryItem : public uMenuItemAction
{
public:
    gRetryItem( uMenu * menu, tOutput const & help, bool & found )
        : uMenuItemAction( menu, tOutput( "$desktop_page_install_retry_text" ), help ), found_( found ) {}

    void Enter() override
    {
        gPageHostLinuxCheckAgain();
        std::string why;
        if ( gPageHostAvailable( why ) )
        {
            found_ = true;
            menu->Exit();
            return;
        }
        tOutput text;
        text.SetTemplateParameter( 1, why.c_str() );
        text << "$desktop_page_install_still_missing";
        uMenu::Message( tOutput( "$desktop_page_install_title" ), text, 20 );
    }
private:
    bool & found_;
};

class gCopyItem : public uMenuItemAction
{
public:
    gCopyItem( uMenu * menu, std::string const & command )
        : uMenuItemAction( menu, tOutput( "$desktop_page_install_copy_text" ), tOutput( "$desktop_page_install_copy_help", command.c_str() ) ), command_( command ) {}

    void Enter() override
    {
        gPageHostLinuxCopy( command_ );
        con << tOutput( "$desktop_page_install_copied", command_.c_str() );
    }
private:
    std::string command_;
};

class gOthersItem : public uMenuItemAction
{
public:
    explicit gOthersItem( uMenu * menu )
        : uMenuItemAction( menu, tOutput( "$desktop_page_install_others_text" ), tOutput( "$desktop_page_install_others_help" ) ) {}

    void Enter() override
    {
        std::string const commands = gPageWireInstallCommands();
        uMenu::Message( tOutput( "$desktop_page_install_title" ), tOutput( "$desktop_page_install_others", commands.c_str() ), 120 );
    }
};

// the main menu's item while the library is missing
class gScreenItem : public uMenuItemAction
{
public:
    explicit gScreenItem( uMenu * menu )
        : uMenuItemAction( menu, tOutput( "$desktop_page_install_menu_text" ), tOutput( "$desktop_page_install_menu_help" ) ) {}

    void Enter() override
    {
        if ( gPageHostLinuxInstallScreen() )
        {
            sg_retryWanted = true;
            menu->Exit();
        }
    }
};
}

bool gPageHostLinuxInstallScreen()
{
    std::string const command = gPageHostLinuxInstallCommand();
    std::string const missing = gPageHostLinuxMissingName();
    // for a player who started the game from a terminal
    printf( "NATIVE: the Retrocycles menus need WebKitGTK (%s is missing): %s\n", missing.c_str(),
            command.empty() ? "install it from your distribution" : command.c_str() );
    fflush( stdout );

    bool found = false;
    // the items run bottom up: Try again comes first
    uMenu menu( tOutput( "$desktop_page_install_title" ), false );
    uMenuItemExit classic( &menu, tOutput( "$desktop_page_install_classic_text" ), tOutput( "$desktop_page_install_classic_help" ) );
    gOthersItem others( &menu );
    gCopyItem * copy = command.empty() ? NULL : new gCopyItem( &menu, command );
    tOutput help;
    help.SetTemplateParameter( 1, missing.c_str() );
    if ( command.empty() )
        help << "$desktop_page_install_text_other";
    else
    {
        help.SetTemplateParameter( 2, command.c_str() );
        help << "$desktop_page_install_text";
    }
    gRetryItem retry( &menu, help, found );
    menu.Enter();
    delete copy;
    return found;
}

uMenuItem * gPageHostLinuxMenuItem( uMenu * menu )
{
    if ( !gPageHostLinuxLibraryMissing() )
        return NULL;
    return new gScreenItem( menu );
}

bool gPageHostLinuxRetryWanted()
{
    bool const wanted = sg_retryWanted;
    sg_retryWanted = false;
    return wanted;
}

#endif
