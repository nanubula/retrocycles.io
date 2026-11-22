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

#ifndef ARMAGETRON_CGAUGES_H
#define ARMAGETRON_CGAUGES_H

#include "cockpit/cWidgetBase.h"

namespace cWidget {

class BarGauge : public WithSingleData, public WithBackground, public WithForeground, public WithLineColor, public WithCoordinates, public WithShowSettings, public WithCaption, public WithReverse, public WithAngles {
public:
    virtual ~BarGauge() { }; //!< Do- nothing destructor
    void Render(); //!< Renders the gauge
    virtual bool Process(cXmlNode cur); //!< Passes on to all Process() functions of the base classes and calls Base::DisplayError() on failure
protected:
    virtual void RenderGraph(float min, float max, float val, float factor, cValue::Base const &val_s); //!< Renders the Background, bar and current value (if enabled)
    virtual void RenderMinMax(cValue::Base const &min_s, cValue::Base const &max_s); //!< Renders the minimum and maximum values (if enabled)
    virtual void RenderCaption(void); //!< Renders the caption (if enabled)
};

class VerticalBarGauge : public BarGauge {
public:
    virtual ~VerticalBarGauge() { }; //!< Do- nothing destructor
protected:
    virtual void RenderGraph(float min, float max, float val, float factor, cValue::Base const &val_s); //!< Renders the Background, bar and current value (if enabled)
    void RenderCaption(void);
};

class NeedleGauge : public BarGauge {
public:
    virtual ~NeedleGauge() { }; //!< Do- nothing destructor
protected:
    virtual void RenderGraph(float min, float max, float val, float factor, cValue::Base const &val_s); //!< Renders the needle and current value (if enabled)
};

}

#endif
