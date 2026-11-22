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

#include "cockpit/cGradient.h"

#ifndef DEDICATED
#include "rRender.h"
#include "rGL.h"
#endif

cGradient::cGradient() : m_dir(value), m_at(0) {
}

void cGradient::SetGradientEdges(eCoord const &edge1, eCoord const &edge2) {
    m_origin.x = edge1.x < edge2.x ? edge1.x : edge2.x;
    m_dimensions.x = edge1.x < edge2.x ? edge2.x - edge1.x : edge1.x - edge2.x;
    m_origin.y = edge1.y < edge2.y ? edge1.y : edge2.y;
    m_dimensions.y = edge1.y < edge2.y ? edge2.y - edge1.y : edge1.y - edge2.y;
}

float cGradient::GetGradientPt(eCoord const &where) const {
    float ret = 0;
    switch (m_dir) {
    case horizontal:
        ret = (where.x - m_origin.x) / m_dimensions.x;
        break;
    case vertical:
        ret = (where.y - m_origin.y) / m_dimensions.y;
        break;
    default:
        ret = m_at;
        break;
    }
    if (!(ret > 0.)) ret = 0.;
    if (ret > 1.) ret = 1.;
    return ret;
}

tColor cGradient::GetColor(float where) const {
    if (empty()) return tColor(1, 1, 1, 1);
    if (begin()->first >= where) return begin()->second;
    const_iterator lower = begin(), upper = begin();
    bool found = false;
    for (const_iterator i = begin(), j = ++begin(); j != end(); ++i, ++j) {
        if (j->first >= where) {
            lower = i;
            upper = j;
            found = true;
            break;
        }
    }
    if (!found) return rbegin()->second;
    float diff = upper->first - lower->first;
    float pos = where - lower->first;
    tColor const &c1 = lower->second;
    tColor const &c2 = upper->second;
    return tColor(c1.r_ * (diff - pos) / diff + c2.r_ * pos / diff,
                  c1.g_ * (diff - pos) / diff + c2.g_ * pos / diff,
                  c1.b_ * (diff - pos) / diff + c2.b_ * pos / diff,
                  c1.a_ * (diff - pos) / diff + c2.a_ * pos / diff);
}

void cGradient::DrawAt(eCoord const &where) {
#ifndef DEDICATED
    tColor c = GetColor(GetGradientPt(where));
    Color(c.r_, c.g_, c.b_, c.a_);
#endif
}

void cGradient::DrawAtomicRect(eCoord const &edge1, eCoord const &edge2) {
    DrawPoint(edge1);
    DrawPoint(eCoord(edge1.x, edge2.y));
    DrawPoint(edge2);
    DrawPoint(eCoord(edge2.x, edge1.y));
}

void cGradient::DrawRect(eCoord const &edge1, eCoord const &edge2) {
#ifndef DEDICATED
    REAL eCoord::*x; // right for horizontal gradients; vertical ones swap the two
    REAL eCoord::*y;
    BeginDraw();
    BeginQuads();
    switch (m_dir) {
    case horizontal:
        x = &eCoord::x;
        y = &eCoord::y;
        break;
    case vertical:
        x = &eCoord::y;
        y = &eCoord::x;
        break;
    default:
        DrawAtomicRect(edge1, edge2);
        RenderEnd();
        return;
    }
    eCoord const &left = (edge1.*x < edge2.*x) ? edge1 : edge2;
    eCoord const &right = (edge1.*x < edge2.*x) ? edge2 : edge1;
    float min = GetGradientPt(left);
    float max = GetGradientPt(right);
    iterator i = upper_bound(min);
    REAL last = left.*x;
    for (; i != end() && i->first < max; ++i) {
        float newpt = i->first - min;
        REAL newx = newpt * m_dimensions.*x + m_origin.*x;
        eCoord todraw1, todraw2;
        todraw1.*x = last;
        todraw2.*x = newx;
        todraw1.*y = left.*y;
        todraw2.*y = right.*y;
        DrawAtomicRect(todraw1, todraw2);
        last = newx;
    }
    eCoord todraw;
    todraw.*x = last;
    todraw.*y = left.*y;
    DrawAtomicRect(todraw, right);
    RenderEnd();
#endif
}

void cGradient::BeginDraw() {
#ifndef DEDICATED
    glDisable(GL_TEXTURE_2D);
#endif
}

void cGradient::DrawPoint(eCoord const &where) {
#ifndef DEDICATED
    DrawAt(where);
    Vertex(where.x, where.y);
#endif
}
