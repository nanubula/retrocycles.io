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

//! @file
//! @brief the colours of a cockpit widget: one colour, a gradient, or a colour picked by a value (0.4's rGradient)

#ifndef ARMAGETRON_CGRADIENT_H
#define ARMAGETRON_CGRADIENT_H

#include "eCoord.h"
#include "tColor.h"
#include <map>

class cGradient : public std::map<float, tColor> {
    int m_dir;            //!< the direction the gradient is laid in
    float m_at;           //!< current value, used when m_dir == value
    eCoord m_origin;      //!< bottom-left point of the gradient
    eCoord m_dimensions;  //!< width and height of it

    float GetGradientPt(eCoord const &where) const; //!< x, y or m_at as the direction wants
    tColor GetColor(float where) const;             //!< the colour at a point of the gradient
public:
    cGradient();

    enum direction {
        horizontal, //!< from the left to the right
        vertical,   //!< from the bottom to the top
        value       //!< one colour, chosen by SetValue()
    };
    void SetDir(direction dir) { m_dir = dir; }
    void SetValue(float at) { m_at = at; } //!< 1 is the maximum, 0 the minimum
    void SetGradientEdges(eCoord const &edge1, eCoord const &edge2);

    void DrawAt(eCoord const &where);                                    //!< sets the colour for a point
    void DrawAtomicRect(eCoord const &edge1, eCoord const &edge2);       //!< four corners, each with its colour
    void DrawRect(eCoord const &edge1, eCoord const &edge2);             //!< a rectangle, split at the gradient's colours
    void DrawPoint(eCoord const &where);                                 //!< a vertex with its colour
    void BeginDraw();                                                    //!< the GL state for drawing with it
};

#endif
