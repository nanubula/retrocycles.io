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

#ifndef ArmageTron_GDESKTOPHELD_H
#define ArmageTron_GDESKTOPHELD_H

/* What the desktop client holds for its page while the page is closed in a game (DESKTOP_CLOSE_PAGE_IN_GAME,
   gBrowserDesktop.cpp): the rounds of its own recording (recordRound) and the clip key's marks. They stay in memory,
   each with an id, until the page says it took them (host_held_taken). The oldest go first when there are more than
   the count or the bytes allow. Nothing here knows the page: the tests run it alone (test/gDesktopHeld_test.cpp). */

#include <cstddef>
#include <deque>
#include <string>
#include <vector>

class gDesktopHeld
{
public:
    struct Item
    {
        std::string id;
        std::string json;
        bool sent = false; //!< posted to the page that runs now; not taken yet
    };

    gDesktopHeld( size_t maxCount, size_t maxBytes ) : maxCount_( maxCount ), maxBytes_( maxBytes ) {}

    //! keeps the item, after the oldest that leave no room for it; false: it alone is bigger than the bytes allow, and
    //! nothing changes. The same id again takes the place of the first
    bool Add( std::string const & id, std::string const & json );
    //! the items the page took go; ids it does not hold are left alone
    void Take( std::vector< std::string > const & ids );
    //! a new page: nothing was sent to it
    void Unsent();

    std::deque< Item > & Items() { return items_; }
    std::deque< Item > const & Items() const { return items_; }
    size_t Bytes() const { return bytes_; }
    int Dropped() const { return dropped_; } //!< items that went for room, all together

private:
    size_t maxCount_, maxBytes_;
    size_t bytes_ = 0;
    int dropped_ = 0;
    std::deque< Item > items_;
};

#endif
