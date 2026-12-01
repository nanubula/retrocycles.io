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

#include "cockpit/cXml.h"
#include "cockpit/cCockpitFiles.h"

#include <libxml/parser.h>
#include <libxml/tree.h>

#include <cstdlib>
#include <cstring>
#include <string>

tString cXmlNode::GetName() const {
    if (!m_node || !m_node->name) return tString();
    return tString(reinterpret_cast<char const *>(m_node->name));
}

bool cXmlNode::IsOfType(char const *name) const {
    return m_node && m_node->name && !xmlStrcmp(m_node->name, reinterpret_cast<xmlChar const *>(name));
}

bool cXmlNode::HasProp(char const *name) const {
    return m_node && xmlHasProp(m_node, reinterpret_cast<xmlChar const *>(name));
}

tString cXmlNode::GetProp(char const *name) const {
    if (!m_node || m_node->type != XML_ELEMENT_NODE) return tString();
    xmlChar *value = xmlGetProp(m_node, reinterpret_cast<xmlChar const *>(name));
    if (!value) return tString();
    tString ret(reinterpret_cast<char const *>(value));
    xmlFree(value);
    return ret;
}

bool cXmlNode::GetPropBool(char const *name) const {
    return GetProp(name) == "true";
}

void cXmlNode::GetProp(char const *name, int &value) const {
    if (!HasProp(name)) return;
    value = std::atoi(static_cast<char const *>(GetProp(name)));
}

// a value that is no finite number leaves the default
void cXmlNode::GetProp(char const *name, float &value) const {
    if (!HasProp(name)) return;
    float const read = static_cast<float>(std::atof(static_cast<char const *>(GetProp(name))));
    if (std::isfinite(read)) value = read;
}

cXmlNode cXmlNode::GetFirstChild() const {
    return cXmlNode(m_node ? m_node->children : 0);
}

cXmlNode &cXmlNode::operator++() {
    if (m_node) m_node = m_node->next;
    return *this;
}

cXmlDocument::~cXmlDocument() {
    if (m_doc) xmlFreeDoc(m_doc);
}

// the file's SYSTEM reference to its DTD gives way to the DTD itself, so nothing is read from disk
static std::string WithDtd(char const *text) {
    std::string doc(text);
    size_t const start = doc.find("<!DOCTYPE");
    size_t const end = start == std::string::npos ? std::string::npos : doc.find('>', start);
    std::string const subset = std::string("<!DOCTYPE Resource [\n") + cCockpitDtd() + "]>";
    if (end == std::string::npos) {
        size_t const declaration = doc.find("?>");
        size_t const at = declaration == std::string::npos ? 0 : declaration + 2;
        doc.insert(at, "\n" + subset + "\n");
    } else {
        doc.replace(start, end + 1 - start, subset);
    }
    return doc;
}

static bool ReadDocument(xmlDoc *&doc, tString &error, char const *text, char const *name, bool validate) {
    if (doc) xmlFreeDoc(doc);
    doc = 0;
    error = tString();
    std::string const full = WithDtd(text);
    xmlParserCtxtPtr ctxt = xmlNewParserCtxt();
    if (!ctxt) {
        error = "no parser";
        return false;
    }
    int options = XML_PARSE_DTDATTR | XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING;
    if (validate) options |= XML_PARSE_DTDVALID;
    doc = xmlCtxtReadMemory(ctxt, full.c_str(), static_cast<int>(full.size()), name, NULL, options);
    bool ok = doc != 0 && (!validate || ctxt->valid);
    if (!ok) {
        xmlError const *last = xmlCtxtGetLastError(ctxt);
        error = last && last->message ? tString(last->message) : tString("not readable");
    }
    xmlFreeParserCtxt(ctxt);
    if (!ok && doc) {
        xmlFreeDoc(doc);
        doc = 0;
    }
    return ok;
}

bool cXmlDocument::Read(char const *text, char const *name) {
    return ReadDocument(m_doc, m_error, text, name, false);
}

bool cXmlDocument::ReadValid(char const *text, char const *name) {
    return ReadDocument(m_doc, m_error, text, name, true);
}

cXmlNode cXmlDocument::Root() const {
    return cXmlNode(m_doc ? xmlDocGetRootElement(m_doc) : 0);
}
