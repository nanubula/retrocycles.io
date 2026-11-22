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

#include "cockpit/cRectangle.h"

#ifndef DEDICATED
#include "rRender.h"
#include "rGL.h"
#endif

namespace cWidget {

bool Rectangle::Process(cXmlNode cur) {
    if (
        WithSingleData  ::Process(cur) ||
        WithBackground  ::Process(cur) ||
        WithForeground  ::Process(cur) ||
        WithCoordinates ::Process(cur))
        return true;
    else {
        DisplayError(cur);
        return false;
    }
}

void Rectangle::Render() {
#ifndef DEDICATED
    float val=m_data.GetVal().GetFloat();
    float min=m_data.GetMin().GetFloat();
    float max=m_data.GetMax().GetFloat();
    float where = (val-min)/(max-min);

    const eCoord edge1(eCoord(m_position.x-m_size.x, m_position.y+m_size.y));
    const eCoord edge2(eCoord(m_position.x+m_size.x, m_position.y-m_size.y));

    m_foreground.SetGradientEdges(edge1, edge2);
    m_background.SetGradientEdges(edge1, edge2);

    m_foreground.SetValue(where);
    m_background.SetValue(where);

    m_background.BeginDraw();
    m_background.DrawRect(edge1, edge2);
#endif
}

}
