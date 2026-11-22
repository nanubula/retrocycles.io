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

#include "cockpit/cValue.h"

#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <sstream>

namespace cValue {

bool ParseInt(tString const &text, int &value) {
    char const *start = static_cast<char const *>(text);
    if (!*start) return false;
    char *end = 0;
    errno = 0;
    long v = std::strtol(start, &end, 10);
    if (*end || errno) return false;
    value = static_cast<int>(v);
    return true;
}

bool ParseFloat(tString const &text, float &value) {
    char const *start = static_cast<char const *>(text);
    if (!*start) return false;
    char *end = 0;
    double v = std::strtod(start, &end);
    if (*end) return false;
    value = static_cast<float>(v);
    return true;
}

tString Base::Output(Variant const &v, Base const *other) const {
    if (other == 0) other = this;
    std::ostringstream buf;
    buf << std::setfill(other->m_fill) << std::setw(other->m_minsize) << std::fixed << std::setprecision(other->m_precision);
    switch (v.type) {
    case Variant::Int: buf << v.i; break;
    case Variant::Float: buf << v.f; break;
    case Variant::String: buf << v.s; break;
    case Variant::None: return tString();
    }
    return tString(buf.str().c_str());
}

// a number given as text converts only if all of it is the number; a fraction is no whole number
int Base::GetInt() const {
    Variant v = GetValue();
    switch (v.type) {
    case Variant::Int: return v.i;
    case Variant::Float: return v.f == std::floor(v.f) ? static_cast<int>(v.f) : 0;
    case Variant::String: { int i = 0; return ParseInt(v.s, i) ? i : 0; }
    case Variant::None: break;
    }
    return 0;
}

float Base::GetFloat() const {
    Variant v = GetValue();
    switch (v.type) {
    case Variant::Int: return static_cast<float>(v.i);
    case Variant::Float: return v.f;
    case Variant::String: { float f = 0; return ParseFloat(v.s, f) ? f : 0; }
    case Variant::None: break;
    }
    return 0;
}

// text stays as it is; a number gets this value's formatting
tString Base::GetString(Base const *other) const {
    Variant v = GetValue();
    if (v.type == Variant::String) return v.s;
    return Output(v, other);
}

template<typename T> static bool Holds(T a, Op op, T b) {
    switch (op) {
    case LT: return a < b;
    case LE: return a <= b;
    case EQ: return a == b;
    case NE: return a != b;
    case GE: return a >= b;
    case GT: return a > b;
    }
    return false;
}

bool Base::CompareVariant(Variant const &v, Op op, Base const &other) {
    switch (v.type) {
    case Variant::Int: return Holds(v.i, op, other.GetInt());
    case Variant::Float: return Holds(v.f, op, other.GetFloat());
    case Variant::String: return Holds(v.s, op, other.GetString());
    case Variant::None: break;
    }
    return false;
}

// game data with no value here (for example, a cycle's value in the top viewport) has no text and is 0
int Callback::GetInt() const {
    Variant v = GetValue();
    if (v.type == Variant::Int) return v.i;
    if (v.type == Variant::Float) return static_cast<int>(v.f);
    return String(v.s).GetInt();
}

float Callback::GetFloat() const {
    Variant v = GetValue();
    if (v.type == Variant::Int) return static_cast<float>(v.i);
    if (v.type == Variant::Float) return v.f;
    return String(v.s).GetFloat();
}

tString Callback::GetString(Base const *other) const {
    return Output(GetValue(), other == 0 ? this : other);
}

Variant Arithmetic::GetValue() const {
    Variant l = m_lvalue->GetValue(), r = m_rvalue->GetValue();
    bool ints = l.type == Variant::Int && r.type == Variant::Int;
    switch (m_kind) {
    case Sum:
        if (ints) return Variant(l.i + r.i);
        return Variant(m_lvalue->GetFloat() + m_rvalue->GetFloat());
    case Difference:
        if (ints) return Variant(l.i - r.i);
        return Variant(m_lvalue->GetFloat() - m_rvalue->GetFloat());
    case Product:
        if (ints) return Variant(l.i * r.i);
        return Variant(m_lvalue->GetFloat() * m_rvalue->GetFloat());
    case Quotient:
        return Variant(m_lvalue->GetFloat() / m_rvalue->GetFloat());
    case Power:
        return Variant(static_cast<float>(std::pow(m_lvalue->GetFloat(), m_rvalue->GetFloat())));
    case Root:
        return Variant(static_cast<float>(std::pow(m_lvalue->GetFloat(), 1 / m_rvalue->GetFloat())));
    }
    return Variant();
}

Variant Comparison::GetValue() const {
    if (m_op == NE) return Variant(m_lvalue->Compare(EQ, *m_rvalue) ? 0 : 1);
    return Variant(m_lvalue->Compare(m_op, *m_rvalue) ? 1 : 0);
}

// true only for a value that reads as 1
Base const &Condition::Chosen() const {
    return m_condition->GetString() == "1" ? *m_true : *m_false;
}

Set::Set() : m_val(new Base), m_min(new Base), m_max(new Base) {}
Set::Set(BasePtr val) : m_val(val), m_min(new Base), m_max(new Base) {}

}
