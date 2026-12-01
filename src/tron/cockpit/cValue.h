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
//! @brief the values the cockpit shows: numbers, text, game data and the sums and conditions of the cockpit files
//!
//! The 0.4 cockpit's value classes (tools/values in 0.4) with what the cockpit files use: the same
//! formatting (precision, minimal width, fill character) and the same comparison and number rules.

#ifndef ARMAGETRON_CVALUE_H
#define ARMAGETRON_CVALUE_H

#include "tString.h"
#include <functional>
#include <memory>

namespace cValue {

//! a value in its own type: nothing (a source that has no value here), a whole number, a number or text
struct Variant {
    enum Type { None, Int, Float, String };
    Type type;
    int i;
    float f;
    tString s;

    Variant() : type(None), i(0), f(0) {}
    Variant(int v) : type(Int), i(v), f(0) {}
    Variant(float v) : type(Float), i(0), f(v) {}
    Variant(tString const &v) : type(String), i(0), f(0), s(v) {}
};

class Base;
typedef std::shared_ptr<Base> BasePtr;

//! the comparisons of a Conditional
enum Op { LT, LE, EQ, NE, GE, GT };

//! a value: keeps the settings for its text (precision, minimal width, fill character)
class Base {
    int m_precision;
    int m_minsize;
    char m_fill;
protected:
    //! the variant as text with the settings of this value or of other
    tString Output(Variant const &v, Base const *other = 0) const;
    //! compares v (the left side) with other as v's type wants it
    static bool CompareVariant(Variant const &v, Op op, Base const &other);
public:
    Base() : m_precision(1), m_minsize(0), m_fill('0') {}
    virtual ~Base() {}

    virtual Variant GetValue() const { return Variant(tString()); }
    virtual int GetInt() const;
    virtual float GetFloat() const;
    virtual tString GetString(Base const *other = 0) const;
    //! a plain value compares by its type; an expression (a sum, a comparison) compares false
    virtual bool Compare(Op op, Base const &other) const { return false; }

    // HUD files give these: digits after the point 0..9, width 0..64 characters
    void SetPrecision(int precision) { m_precision = precision < 0 ? 0 : precision > 9 ? 9 : precision; }
    void SetMinsize(int minsize) { m_minsize = minsize < 0 ? 0 : minsize > 64 ? 64 : minsize; }
    void SetFill(char fill) { m_fill = fill; }
};

class Int : public Base {
    int m_value;
public:
    Int(int value) : m_value(value) {}
    Variant GetValue() const { return Variant(m_value); }
    int GetInt() const { return m_value; }
    float GetFloat() const { return static_cast<float>(m_value); }
    tString GetString(Base const *other = 0) const { return Output(GetValue(), other); }
    bool Compare(Op op, Base const &other) const { return CompareVariant(GetValue(), op, other); }
};

class Float : public Base {
    float m_value;
public:
    Float(float value) : m_value(value) {}
    Variant GetValue() const { return Variant(m_value); }
    int GetInt() const { return static_cast<int>(m_value); }
    float GetFloat() const { return m_value; }
    tString GetString(Base const *other = 0) const { return Output(GetValue(), other); }
    bool Compare(Op op, Base const &other) const { return CompareVariant(GetValue(), op, other); }
};

class String : public Base {
    tString m_value;
public:
    String(tString const &value) : m_value(value) {}
    Variant GetValue() const { return Variant(m_value); }
    tString GetString(Base const *other = 0) const { return Output(GetValue(), other); }
    bool Compare(Op op, Base const &other) const { return CompareVariant(GetValue(), op, other); }
};

//! game data: asks its source on every use
class Callback : public Base {
public:
    typedef std::function<Variant()> Source;
private:
    Source m_source;
public:
    Callback(Source const &source) : m_source(source) {}
    Variant GetValue() const { return m_source(); }
    int GetInt() const;
    float GetFloat() const;
    tString GetString(Base const *other = 0) const;
    bool Compare(Op op, Base const &other) const { return CompareVariant(GetValue(), op, other); }
};

//! the arithmetic of a Math element
class Arithmetic : public Base {
public:
    enum Kind { Sum, Difference, Product, Quotient, Power, Root };
    Arithmetic(Kind kind, BasePtr lvalue, BasePtr rvalue) : m_kind(kind), m_lvalue(lvalue), m_rvalue(rvalue) {}
    Variant GetValue() const;
private:
    Kind m_kind;
    BasePtr m_lvalue, m_rvalue;
};

//! a comparison: 1 when it holds, else 0
class Comparison : public Base {
    Op m_op;
    BasePtr m_lvalue, m_rvalue;
public:
    Comparison(Op op, BasePtr lvalue, BasePtr rvalue) : m_op(op), m_lvalue(lvalue), m_rvalue(rvalue) {}
    Variant GetValue() const;
};

//! the value of a Conditional: one of two values, by the truth of a comparison
class Condition : public Base {
    BasePtr m_condition, m_true, m_false;
    Base const &Chosen() const;
public:
    Condition(BasePtr condition, BasePtr truevalue, BasePtr falsevalue)
        : m_condition(condition), m_true(truevalue), m_false(falsevalue) {}
    Variant GetValue() const { return Chosen().GetValue(); }
    int GetInt() const { return Chosen().GetInt(); }
    float GetFloat() const { return Chosen().GetFloat(); }
    tString GetString(Base const *other = 0) const { return Chosen().GetString(other); }
    bool Compare(Op op, Base const &other) const { return Chosen().Compare(op, other); }
};

//! value, minimum and maximum of a DataSet
class Set {
    BasePtr m_val, m_min, m_max;
public:
    Set();
    explicit Set(BasePtr val);
    Set(BasePtr val, BasePtr min, BasePtr max) : m_val(val), m_min(min), m_max(max) {}
    Base const &GetVal() const { return *m_val; }
    Base const &GetMin() const { return *m_min; }
    Base const &GetMax() const { return *m_max; }
};

//! a whole text as a whole number or a number (as 0.4 converts text); false if it is not one
bool ParseInt(tString const &text, int &value);
bool ParseFloat(tString const &text, float &value);

}

#endif
