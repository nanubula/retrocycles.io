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

#include "cockpit/cGauges.h"

#ifndef DEDICATED
#include "rRender.h"
#include "rGL.h"
#endif

#include <cmath>

namespace cWidget {

bool BarGauge::Process(cXmlNode cur) {
    if (
        WithAngles      ::Process(cur) ||
        WithSingleData  ::Process(cur) ||
        WithBackground  ::Process(cur) ||
        WithForeground  ::Process(cur) ||
        WithLineColor   ::Process(cur) ||
        WithCoordinates ::Process(cur) ||
        WithCaption     ::Process(cur) ||
        WithShowSettings::Process(cur) ||
        WithReverse     ::Process(cur))
        return true;
    else {
        DisplayError(cur);
        return false;
    }
}

void BarGauge::RenderMinMax(cValue::Base const &min_s, cValue::Base const &max_s) {
    //Max and min
    if((m_showmin && !m_reverse) || (m_showmax && m_reverse))
        DisplayText(
            m_position.x-m_size.x, m_position.y-.15*TextBase(),
            .24*TextBase(),
            (m_reverse?max_s:min_s).GetString());
    if((m_showmax && !m_reverse) || (m_showmin && m_reverse))
        DisplayText( m_position.x+m_size.x, m_position.y-.15*TextBase(),
                     .24*TextBase(),
                     (m_reverse?min_s:max_s).GetString());
}

void BarGauge::RenderCaption(void) {
    if ( m_captionloc != off ) {
        const float y=(m_captionloc==top ? m_position.y+m_size.y+.2*TextBase() : m_position.y-.15*TextBase());
        DisplayText(m_position.x,y,.24*TextBase(),m_caption);
    }
}

void VerticalBarGauge::RenderCaption(void) {
    if ( m_captionloc != off ) {
        const float y=
            (m_captionloc==top ?
             m_position.y+1.2*m_size.y :
             m_position.y-1.2*m_size.y);
        DisplayText(m_position.x,y,.24*m_size.y,m_caption);
    }
}

void BarGauge::Render() {
#ifndef DEDICATED
    glDisable(GL_TEXTURE_2D);

    const cValue::Base &val_s = m_data.GetVal();
    const cValue::Base &min_s = m_data.GetMin();
    const cValue::Base &max_s = m_data.GetMax();

    float min = min_s.GetFloat();
    float max = max_s.GetFloat();
    float val = val_s.GetFloat();

    if (val > max) val = max;
    if (val < min) val = min;
    if (min >= max) return;

    RenderGraph(min, max, val,m_reverse?-1.:1., val_s);

    RenderMinMax(min_s, max_s);
    RenderCaption();
#endif
}

void BarGauge::RenderGraph(float min, float max, float val, float factor, cValue::Base const &val_s) {
#ifndef DEDICATED
    float x= factor * ((val-min)/(max-min)*2. - 1.);
    float y= (x+1.)/2.;

    const eCoord edge1(eCoord(m_position.x-m_size.x, m_position.y));
    const eCoord edge2(eCoord(m_position.x+m_size.x, m_position.y+m_size.y));

    cGradient &left = (factor < .0) ? m_background : m_foreground;
    cGradient &right = (factor < .0) ? m_foreground : m_background;

    left.SetGradientEdges(edge1, edge2);
    right.SetGradientEdges(edge1, edge2);
    m_line_color.SetGradientEdges(edge1, edge2);

    left.SetValue(y);
    right.SetValue(y);
    m_line_color.SetValue(y);

    right.DrawRect(
        eCoord(m_size.x*x+m_position.x, m_position.y),
        eCoord(m_size.x+m_position.x, m_position.y+m_size.y));

    left.DrawRect(
        eCoord(m_size.x*x+m_position.x, m_position.y),
        eCoord(m_position.x-m_size.x, m_position.y+m_size.y));

    m_line_color.BeginDraw();
    BeginLines();
    m_line_color.DrawPoint(eCoord(m_size.x*x+m_position.x,m_position.y));
    m_line_color.DrawPoint(eCoord(m_size.x*x+m_position.x,m_size.y+m_position.y));
    RenderEnd();

    //Value
    if(m_showvalue)
        DisplayText( m_position.x, m_position.y+.20*TextBase(), .24*TextBase(), val_s.GetString());
#endif
}


void VerticalBarGauge::RenderGraph(float min, float max, float val, float factor, cValue::Base const &val_s) {
#ifndef DEDICATED
    float x= factor * ((val-min)/(max-min)*2. - 1.);
    float y= (x+1.)/2.;

    const eCoord edge1(eCoord(m_position.x-m_size.x, m_position.y-m_size.y));
    const eCoord edge2(eCoord(m_position.x+m_size.x, m_position.y+m_size.y));

    m_foreground.SetGradientEdges(edge1, edge2);
    m_background.SetGradientEdges(edge1, edge2);
    m_line_color.SetGradientEdges(edge1, edge2);

    m_foreground.SetValue(y);
    m_background.SetValue(y);
    m_line_color.SetValue(y);

    m_background.DrawRect(
        eCoord(m_position.x+m_size.x, m_position.y+m_size.y*x),
        eCoord(m_position.x-m_size.x, m_position.y+m_size.y));

    m_foreground.DrawRect(
        eCoord(m_position.x+m_size.x, m_position.y-m_size.y),
        eCoord(m_position.x-m_size.x, m_position.y+m_size.y*x));

    m_line_color.BeginDraw();
    BeginLines();
    m_line_color.DrawPoint(eCoord(m_position.x+m_size.x,m_position.y+m_size.y*x));
    m_line_color.DrawPoint(eCoord(m_position.x-m_size.x,m_position.y+m_size.y*x));
    RenderEnd();

    //Value
    if(m_showvalue)
        DisplayText( m_position.x, m_position.y, .05*m_size.y, val_s.GetString());
#endif
}


void NeedleGauge::RenderGraph(float min, float max, float val, float factor, cValue::Base const &val_s) {
#ifndef DEDICATED
    float x, y;
    float t = m_reverse ? (val - max) / (min - max) : (val - min) / (max - min);
    float a = m_angle_min * (1 - t) + m_angle_max * t;
    x= cos(a);
    y= sin(a);

    BeginLines();
    m_foreground.SetValue((factor * ((val-min)/(max-min)*2. - 1.)+1.)/2.);
    m_foreground.DrawAt(eCoord(0.,0.));
    Vertex(-.1*x*m_size.x+m_position.x,.1*y*m_size.y+m_position.y,0);
    Vertex(-x*m_size.x+m_position.x,y*m_size.y+m_position.y,0);
    RenderEnd();

    if(m_showvalue)
        DisplayText( -x*1.45*m_size.x+m_position.x, y*1.35*m_size.y+m_position.y,
                     .2*TextBase(),
                     val_s.GetString());
#endif
}

}
