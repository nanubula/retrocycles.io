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
Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.

***************************************************************************

*/

#include "cockpit/cLabel.h"

#include <numeric>

namespace cWidget {

bool Label::Process(cXmlNode cur) {
    if (
        WithTable       ::Process(cur) ||
        WithCoordinates ::Process(cur) ||
        WithCaption     ::Process(cur))
        return true;
    else {
        DisplayError(cur);
        return false;
    }
}

void Label::Render()
{
    std::deque<std::deque<tString> > contents;
    unsigned maxlen = 0;
    for(auto i = m_table.begin(); i!=m_table.end(); ++i) {
        if(i->size() > maxlen) maxlen = i->size();
    }
    std::deque<float> coloumns(maxlen, 0.); //max widths
    for(auto i = m_table.begin(); i!=m_table.end(); ++i) {
        contents.push_back(std::deque<tString>());
        auto m = coloumns.begin();
        for(auto j = i->begin(); j!=i->end(); ++j, ++m) {
            tString result;
            for(auto k = j->begin(); k!=j->end(); ++k) {
                result += k->GetVal().GetString();
            }
            float size = TextLength(result, m_size.y);
            if(size > *m) {
                *m = size;
            }
            contents.back().push_back(result);
        }
    }
    if(m_captionloc != off) {
        int height = m_table.size();
        float width = std::accumulate(coloumns.begin(), coloumns.end(), float()) + (maxlen - 1)*m_size.x;

        eCoord captionloc(m_position.x + (width-TextLength(m_caption, m_size.y))/2., 0);
        if(m_captionloc == top) {
            captionloc.y = m_position.y + m_size.y;
        } else {
            captionloc.y = m_position.y - height*m_size.y;
        }
        TextLine(captionloc.x, captionloc.y, m_size.y, m_caption);
    }

    eCoord pos(0.,m_position.y);
    //now displaying the results
    for(auto i = contents.begin(); i != contents.end(); ++i) {
        pos.x = m_position.x;
        auto m = coloumns.begin();
        for(auto j = i->begin(); j != i->end(); ++j, ++m) {
            TextLine(pos.x, pos.y, m_size.y, *j);
            pos.x += *m+m_size.x;
        }
        pos.y -= m_size.y;
    }
}

}
