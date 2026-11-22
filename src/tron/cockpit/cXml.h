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
//! @brief reading a cockpit file that comes with the game: the nodes, with the cockpit DTD's default attributes

#ifndef ARMAGETRON_CXML_H
#define ARMAGETRON_CXML_H

#include "tString.h"

struct _xmlNode;
struct _xmlDoc;

//! a node of a cockpit file, as 0.4's tXmlParser::node
class cXmlNode {
    _xmlNode *m_node;
public:
    cXmlNode(_xmlNode *node = 0) : m_node(node) {}

    tString GetName() const; //!< the element's name; "text" and "comment" for those nodes
    bool IsOfType(char const *name) const;
    bool HasProp(char const *name) const;
    tString GetProp(char const *name) const; //!< the attribute, or its default; "" if neither
    bool GetPropBool(char const *name) const; //!< true for "true"
    //! sets value to the attribute as a number; leaves it alone if there is none
    void GetProp(char const *name, int &value) const;
    void GetProp(char const *name, float &value) const;

    cXmlNode GetFirstChild() const;
    cXmlNode &operator++(); //!< the next sibling
    explicit operator bool() const { return m_node != 0; }
};

//! one cockpit file, read from the program's own copy
class cXmlDocument {
    _xmlDoc *m_doc;
    tString m_error;
    cXmlDocument(cXmlDocument const &);
    cXmlDocument &operator=(cXmlDocument const &);
public:
    cXmlDocument() : m_doc(0) {}
    ~cXmlDocument();

    //! reads text (a cockpit file) with the cockpit DTD; false and Error() if it is not well formed
    bool Read(char const *text, char const *name);
    //! the same, and checks it against the DTD
    bool ReadValid(char const *text, char const *name);
    tString const &Error() const { return m_error; }
    cXmlNode Root() const; //!< the Resource element
};

#endif
