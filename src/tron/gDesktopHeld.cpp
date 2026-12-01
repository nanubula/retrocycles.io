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

#include "gDesktopHeld.h"

#include <algorithm>

bool gDesktopHeld::Add( std::string const & id, std::string const & json )
{
    if ( json.size() > maxBytes_ || maxCount_ == 0 )
        return false;
    Take( { id } );
    while ( !items_.empty() && ( items_.size() >= maxCount_ || bytes_ + json.size() > maxBytes_ ) )
    {
        bytes_ -= items_.front().json.size();
        items_.pop_front();
        ++dropped_;
    }
    Item item;
    item.id = id;
    item.json = json;
    items_.push_back( item );
    bytes_ += json.size();
    return true;
}

void gDesktopHeld::Take( std::vector< std::string > const & ids )
{
    for ( auto i = items_.begin(); i != items_.end(); )
    {
        if ( std::find( ids.begin(), ids.end(), i->id ) != ids.end() )
        {
            bytes_ -= i->json.size();
            i = items_.erase( i );
        }
        else
            ++i;
    }
}

void gDesktopHeld::Unsent()
{
    for ( Item & item : items_ )
        item.sent = false;
}
