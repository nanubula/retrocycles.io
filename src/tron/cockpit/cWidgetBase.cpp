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

#include "cockpit/cWidgetBase.h"
#include "cockpit/cCockpit.h"
#include "tError.h"
#include "tConsole.h"

#ifndef DEDICATED
#include "rFont.h"
#endif

#include <cstring>
#include <typeinfo>

namespace cWidget {

//! Prints an error message to the console.
//!
//! This should be called by derived classes if parsing a setting fails.
//! @param cur the node that's being attempted to parse
void Base::DisplayError(cXmlNode cur) {
    if(!m_ParsingTemplate) {
        tERR_WARN("Element of type '" << cur.GetName() << "' not processable in this context: '" << typeid(*this).name() << "'");
    }
}

//! This needs to be overwritten if the derived class has anyting to parse or can be derived from.
bool Base::Process(cXmlNode cur) {
    return false;
}

WithCoordinates::WithCoordinates() : m_originalPosition(0,0), m_originalSize(1,1), m_position(0,0), m_size(1,1), m_factor(1)
{}

bool WithCoordinates::Process(cXmlNode cur) {
    if(cur.IsOfType("Position")) {
        float x = 0, y = 0;
        cur.GetProp("x", x);
        cur.GetProp("y", y);
        m_position = m_position + eCoord(x, y);
        m_originalPosition = m_position;
        return true;
    }
    if(cur.IsOfType("Size")) {
        float x = 0, y = 0;
        cur.GetProp("width", x);
        cur.GetProp("height", y);
        m_size.x *= x;
        m_size.y *= y;
        m_originalSize = m_size;
        return true;
    }
    return Base::Process(cur);
}

//!@arg factor the factor to multiply with
void WithCoordinates::SetFactor(float factor) {
    m_position.y = (m_originalPosition.y + 1.) * factor - 1.;
    m_size.y = m_originalSize.y * factor;
    m_factor = factor;
}

bool WithDataFunctions::Process(cXmlNode cur) {
    return Base::Process(cur);
}

//! @param cur the node to be parsed as DataSet
//! @return the resulting data set
cValue::Set WithDataFunctions::ProcessDataSet(cXmlNode cur) {
    cValue::BasePtr
    value(new cValue::Base()),
    minimum(new cValue::Base()),
    maximum(new cValue::Base());
    for (cur = cur.GetFirstChild(); cur; ++cur) {
        cValue::Base *newvalue = 0;
        if(cur.IsOfType("AtomicData")) {
            newvalue = ProcessAtomicData(cur);
        } else if(cur.IsOfType("Conditional")) {
            newvalue = ProcessConditional(cur);
        } else if(cur.IsOfType("Math")) {
            newvalue = ProcessMath(cur);
        }
        if(newvalue != 0) {
            tString field = cur.GetProp("field");
            if(field == "source") {
                value = cValue::BasePtr(newvalue);
            } else if(field=="minimum") {
                minimum = cValue::BasePtr(newvalue);
            } else if(field=="maximum") {
                maximum = cValue::BasePtr(newvalue);
            } else {
                delete newvalue;
            }
        }
    }
    return cValue::Set(value, minimum, maximum);
}

cValue::Base *WithDataFunctions::ProcessMath(cXmlNode cur) {
    cValue::BasePtr lvalue(ProcessDataSource(cur.GetProp("lvalue")));
    cValue::BasePtr rvalue(ProcessDataSource(cur.GetProp("rvalue")));

    for (cXmlNode child = cur.GetFirstChild(); child; ++child) {
        if(child.IsOfType("RValue")) {
            rvalue = cValue::BasePtr(ProcessConditionalCore(child));
        } else if(child.IsOfType("LValue")) {
            lvalue = cValue::BasePtr(ProcessConditionalCore(child));
        }
    }

    tString type = cur.GetProp("type");
    cValue::Arithmetic::Kind kind = cValue::Arithmetic::Sum;
    if (type == "sum")
        kind = cValue::Arithmetic::Sum;
    else if (type == "difference")
        kind = cValue::Arithmetic::Difference;
    else if (type == "product")
        kind = cValue::Arithmetic::Product;
    else if (type == "quotient")
        kind = cValue::Arithmetic::Quotient;
    else if (type == "power")
        kind = cValue::Arithmetic::Power;
    else if (type == "root")
        kind = cValue::Arithmetic::Root;
    else
        tERR_WARN("Type '" << type << "' unknown!");
    cValue::Base *val = new cValue::Arithmetic(kind, lvalue, rvalue);
    ProcessDataTags(cur, *val);
    return val;
}

// a lower case copy
static tString sc_Lower(tString text) {
    tToLower(text);
    return text;
}

cValue::Base *WithDataFunctions::ProcessConditional(cXmlNode cur) {
    cValue::BasePtr lvalue(ProcessDataSource(cur.GetProp("lvalue")));
    cValue::BasePtr rvalue(ProcessDataSource(cur.GetProp("rvalue")));
    cValue::BasePtr truevalue(new cValue::Base), falsevalue(new cValue::Base);

    tString oper = sc_Lower(cur.GetProp("operator"));
    cValue::Op op = cValue::EQ;
    if (oper == "lt") op = cValue::LT;
    else if (oper == "le") op = cValue::LE;
    else if (oper == "eq") op = cValue::EQ;
    else if (oper == "ne") op = cValue::NE;
    else if (oper == "ge") op = cValue::GE;
    else if (oper == "gt") op = cValue::GT;
    else
        tERR_WARN("Operator '" << oper << "' unknown!");
    cValue::BasePtr condition(new cValue::Comparison(op, lvalue, rvalue));

    for (cur = cur.GetFirstChild(); cur; ++cur) {
        if(cur.IsOfType("IfTrue")) {
            truevalue = cValue::BasePtr(ProcessConditionalCore(cur));
        } else if(cur.IsOfType("IfFalse")) {
            falsevalue = cValue::BasePtr(ProcessConditionalCore(cur));
        }
    }

    return new cValue::Condition(condition, truevalue, falsevalue);
}

cValue::Base *WithDataFunctions::ProcessConditionalCore(cXmlNode cur) {
    for (cur = cur.GetFirstChild(); cur; ++cur) {
        if(cur.IsOfType("AtomicData")) {
            return ProcessAtomicData(cur);
        }
        if(cur.IsOfType("Conditional")) {
            return ProcessConditional(cur);
        }
        if(cur.IsOfType("Math")) {
            return ProcessMath(cur);
        }
    }
    tERR_WARN("IfTrue or IfFalse node doesn't contain an AtomicData or Conditional node")
    return new cValue::Base();
}

cValue::Base *WithDataFunctions::ProcessAtomicData(cXmlNode cur) {
    cValue::Base *ret = ProcessDataSource(cur.GetProp("source"));
    ProcessDataTags(cur, *ret);
    return ret;
}

void WithDataFunctions::ProcessDataTags(cXmlNode cur, cValue::Base &data) {
    int precision = 1, minwidth = 0;
    cur.GetProp("precision", precision);
    cur.GetProp("minwidth", minwidth);
    tString fill = cur.GetProp("fill");
    if(std::strlen(fill) != 1) {
        tERR_WARN("Attribute 'fill' has to have a length of 1!");
        fill = "!";
    }
    data.SetPrecision(precision);
    data.SetMinsize(minwidth);
    data.SetFill(fill[0]);
}

cValue::Base *WithDataFunctions::ProcessDataSource(tString const &data) {
    // A color code by itself is convertible to a float, so check for that
    // first.
    if ( data.StartsWith( "0x" ) )
        return new cValue::String( data );

    //is it an integer?
    int val_int;
    if(cValue::ParseInt(data, val_int)) return new cValue::Int(val_int);
    //is it a float
    float val_float;
    if(cValue::ParseFloat(data, val_float)) return new cValue::Float(val_float);

#ifndef DEDICATED
    //is it one of the game's data sources?
    cValue::Callback::Source source;
    if(m_Cockpit && m_Cockpit->Source(sc_Lower(data), source)) {
        if(!source) return new cValue::Base();
        return new cValue::Callback(source);
    }
#endif

    //this has to be a string then.
    return new cValue::String(data);
}

bool WithSingleData::Process(cXmlNode cur) {
    if(cur.IsOfType("DataSet")) {
        m_data = ProcessDataSet(cur);
        return true;
    }
    return WithDataFunctions::Process(cur);
}

bool WithIdData::Process(cXmlNode cur) {
    if(cur.IsOfType("DataSet")) {
        tString id = cur.GetProp("id");
        if(!*static_cast<char const *>(id)) {
            tERR_WARN("Empty or no id tag where needed!");
            return true;
        }
        m_data[id] = ProcessDataSet(cur);
        return true;
    }
    return WithDataFunctions::Process(cur);
}

bool WithTable::Process(cXmlNode cur) {
    if(cur.IsOfType("Face")) {
        ProcessCore(cur);
        return true;
    }
    return WithIdData::Process(cur);
}

void WithTable::ProcessCore(cXmlNode cur) {
    for (cur = cur.GetFirstChild(); cur; ++cur) {
        if(cur.IsOfType("Table")) {
            ProcessTable(cur);
            return;
        }
    }
}

void WithTable::ProcessTable(cXmlNode cur) {
    for (cur = cur.GetFirstChild(); cur; ++cur) {
        if(cur.IsOfType("Row")) {
            m_table.push_back(std::deque<std::deque<cValue::Set> >());
            ProcessRow(cur);
        }
    }
}

void WithTable::ProcessRow(cXmlNode cur) {
    for (cur = cur.GetFirstChild(); cur; ++cur) {
        if(cur.IsOfType("Cell")) {
            m_table.back().push_back(std::deque<cValue::Set>());
            ProcessCell(cur);
        }
    }
}

void WithTable::ProcessCell(cXmlNode cur) {
    for (cur = cur.GetFirstChild(); cur; ++cur) {
        if(cur.IsOfType("Text")) {
            cValue::BasePtr a(new cValue::String(cur.GetProp("value")));
            m_table.back().back().push_back(cValue::Set(a));
        } else if(cur.IsOfType("GameData")) {
            std::map<tString, cValue::Set>::iterator iter;
            if((iter = m_data.find(cur.GetProp("data"))) != m_data.end()) {
                m_table.back().back().push_back(iter->second);
            } else {
                tERR_WARN("Id '" << cur.GetProp("data") << "' undefined!");
            }
        }
    }
}

bool WithColorFunctions::Process(cXmlNode cur) {
    return Base::Process(cur);
}

cGradient WithColorFunctions::ProcessGradient(cXmlNode cur) {
    cGradient ret;
    for (cur = cur.GetFirstChild(); cur; ++cur) {
        if(cur.IsOfType("Solid")) {
            ProcessGradientCore(cur, ret);
        } else if(cur.IsOfType("Gradient")) {
            tString orientation = cur.GetProp("orientation");
            if(orientation == "horizontal") {
                ret.SetDir(cGradient::horizontal);
            } else if(orientation == "vertical") {
                ret.SetDir(cGradient::vertical);
            } else if(orientation == "value") {
                ret.SetDir(cGradient::value);
            } else {
                tERR_WARN("Gradient orientation '" << orientation << "' unknown!");
            }
            ProcessGradientCore(cur, ret);
        }
    }
    return ret;
}

void WithColorFunctions::ProcessGradientCore(cXmlNode cur, cGradient &gradient) {
    for (cur = cur.GetFirstChild(); cur; ++cur) {
        if(cur.IsOfType("Color")) {
            float r = 0, g = 0, b = 0, a = 0, at = 0;
            cur.GetProp("r", r);
            cur.GetProp("g", g);
            cur.GetProp("b", b);
            cur.GetProp("alpha", a);
            cur.GetProp("at", at);
            gradient[at] = tColor(r, g, b, a);
        }
    }
}

bool WithForeground::Process(cXmlNode cur) {
    if(cur.IsOfType("Foreground")) {
        m_foreground = ProcessGradient(cur);
        return true;
    }
    return WithColorFunctions::Process(cur);
}

bool WithBackground::Process(cXmlNode cur) {
    if(cur.IsOfType("Background")) {
        m_background = ProcessGradient(cur);
        m_bg_defined = true;
        return true;
    }
    return WithColorFunctions::Process(cur);
}

bool WithLineColor::Process(cXmlNode cur) {
    if(cur.IsOfType("LineColor")) {
        m_line_color = ProcessGradient(cur);
        return true;
    }
    return WithColorFunctions::Process(cur);
}

bool WithCaption::Process(cXmlNode cur) {
    if(cur.IsOfType("Caption")) {
        ProcessCaption(cur);
        return true;
    }
    return Base::Process(cur);
}

void WithCaption::ProcessCaption(cXmlNode cur) {
    ProcessCaptionLocation(cur);
    for (cur = cur.GetFirstChild(); cur; ++cur) {
        if(cur.IsOfType("Text")) {
            m_caption = cur.GetProp("value");
        }
    }
}

void WithCaption::ProcessCaptionLocation(cXmlNode cur) {
    tString location = cur.GetProp("location");
    if(location == "top") {
        m_captionloc = top;
    } else if(location == "bottom") {
        m_captionloc = bottom;
    } else if(location == "off") {
        m_captionloc = off;
    } else {
        tERR_WARN("Location '" << location << "' unknown!");
        m_captionloc = bottom;
    }
}

bool WithReverse::Process(cXmlNode cur) {
    if(cur.IsOfType("Reverse")) {
        m_reverse = cur.GetPropBool("value");
        return true;
    }
    return Base::Process(cur);
}

bool WithAngles::Process(cXmlNode cur) {
    if(cur.IsOfType("Angles")) {
        cur.GetProp("min", m_angle_min);
        cur.GetProp("max", m_angle_max);
        m_angle_min *= M_PI / 180.;
        m_angle_max *= M_PI / 180.;
        return true;
    }
    return Base::Process(cur);
}

bool WithShowSettings::Process(cXmlNode cur) {
    if(cur.IsOfType("ShowMinimum")) {
        m_showmin = cur.GetPropBool("value");
        return true;
    }
    if(cur.IsOfType("ShowMaximum")) {
        m_showmax = cur.GetPropBool("value");
        return true;
    }
    if(cur.IsOfType("ShowCurrent")) {
        m_showvalue = cur.GetPropBool("value");
        return true;
    }
    return Base::Process(cur);
}

// the game's font has square pixels in the cockpit's viewport: a character is half as wide as high
static REAL const sc_charAspect = .5; // rCWIDTH_NORMAL / rCHEIGHT_NORMAL

static int TextColumns(tString const &text) {
    int len = 0;
    for (char const *c = static_cast<char const *>(text); *c; ++c) {
        if (c[0] == '0' && c[1] == 'x') {
            int i = 2;
            while (i < 8 && c[i]) ++i;
            if (i == 8) {
                c += 7;
                continue;
            }
        }
        ++len;
    }
    return len;
}

REAL TextLength(tString const &text, REAL h) {
#ifndef DEDICATED
    // TrueType text by its own width, as TextLine draws it
    if (rTextField::SmoothFont())
        return rTextField::TextWidth(text, h * sc_charAspect, h);
#endif
    return TextColumns(text) * h * sc_charAspect;
}

void DisplayText(REAL x, REAL y, REAL h, char const *text, int center) {
#ifndef DEDICATED
    ::DisplayText(x, y, h * sc_charAspect, h, text, center);
#endif
}

void TextLine(REAL x, REAL y, REAL h, tString const &text) {
#ifndef DEDICATED
    rTextField c(x, y, h * sc_charAspect, h);
    c.SetWidth(10000);
    c << text;
#endif
}

}
