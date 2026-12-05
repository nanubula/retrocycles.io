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

#include "cockpit/cCockpit.h"
#include "cockpit/cCockpitFiles.h"
#include "cockpit/cXml.h"
#include "nConfig.h"
#include "tConfiguration.h"
#include "tDirectories.h"
#include "tError.h"
#include "tConsole.h"
#include "tSettingsImport.h"

#ifndef DEDICATED
#include "cockpit/cGauges.h"
#include "cockpit/cLabel.h"
#include "cockpit/cMap.h"
#include "cockpit/cRectangle.h"
#include "cockpit/cWidgetBase.h"

#include "eCamera.h"
#include "eTeam.h"
#include "eTimer.h"
#include "ePlayer.h"
#include "gCycle.h"
#include "gHud.h"
#include "rGL.h"
#include "rRender.h"
#include "rScreen.h"
#include "rViewport.h"
#include "tSysTime.h"
#include "uInput.h"
#if defined(AA_PAGE_HOST) && !defined(__EMSCRIPTEN__)
#include "gBrowser.h"
#endif

#include <cmath>
#include <cstring>
#include <ctime>
#endif

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

// *******************************************************************************************
// the files and COCKPIT_FILE
// *******************************************************************************************

namespace {

struct ImportedFiles {
    bool read = false;
    tString folder;
    std::vector<tString> names;
};

ImportedFiles &TheImported() {
    static ImportedFiles files;
    return files;
}

std::string Lower(char const *text) {
    std::string lower(text);
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower;
}

// the text of a file of the cockpit folder; false if it is not there or too large
bool ReadImported(tString const &name, std::string &text) {
    std::string const path = std::string(static_cast<char const *>(cCockpitImportedFolder())) + "/" + static_cast<char const *>(name);
    std::ifstream in(path.c_str(), std::ios::in | std::ios::binary);
    if (!in.good())
        return false;
    std::vector<char> buffer(tSettingsImport::cockpitBytesMax + 1);
    in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
    std::streamsize const got = in.gcount();
    if (got <= 0 || got > tSettingsImport::cockpitBytesMax)
        return false;
    text.assign(buffer.data(), static_cast<size_t>(got));
    return true;
}

}

tString cCockpitImportedFolder() {
    tString const &userData = tDirectories::UserData();
    if (!*static_cast<char const *>(userData))
        return tString();
    tString folder(userData);
    folder << "/cockpits";
    return folder;
}

std::vector<tString> const &cCockpitImportedFileNames() {
    ImportedFiles &files = TheImported();
    tString const folder = cCockpitImportedFolder();
    if (!files.read || files.folder != folder) {
        files.read = true;
        files.folder = folder;
        files.names.clear();
#ifndef __EMSCRIPTEN__
        // the browser has no settings import and no files of the player's own
        if (*static_cast<char const *>(folder)) {
            // a name of a file that comes with the game is that file
            std::set<std::string> builtIn;
            for (tString const &name : cCockpitFileNames(false))
                builtIn.insert(Lower(static_cast<char const *>(name)));
            for (tSettingsImport::CockpitFile const &file : tSettingsImport::FindUserCockpits(static_cast<char const *>(folder)))
                if (!builtIn.count(Lower(file.name.c_str())))
                    files.names.push_back(tString(file.name.c_str()));
        }
#endif
    }
    return files.names;
}

void cCockpitImportedRefresh() {
    TheImported().read = false;
}

std::vector<tString> cCockpitFileNames(bool folder) {
    std::vector<tString> names;
    int count = 0;
    cCockpitFile const *files = cCockpitFiles(count);
    for (int i = 0; i < count; ++i)
        names.push_back(tString(files[i].name));
    if (folder)
        for (tString const &name : cCockpitImportedFileNames())
            names.push_back(name);
    return names;
}

// the listed name for name; "" when the list has none
static tString KnownFileName(tString const &name) {
    for (tString const &known : cCockpitFileNames())
        if (name == known)
            return name;
    std::string const lower = Lower(static_cast<char const *>(name));
    for (tString const &imported : cCockpitImportedFileNames())
        if (Lower(static_cast<char const *>(imported)) == lower)
            return imported;
    return tString();
}

tString cCockpitFileName(tString const &name) {
    if (!*static_cast<char const *>(name))
        return name;
    tString const known = KnownFileName(name);
    return *static_cast<char const *>(known) ? known : cCockpitFileNames().front();
}

tString cCockpitFileNameOrCopy(tString const &name) {
    if (!*static_cast<char const *>(name))
        return name;
    tString known = KnownFileName(name);
#ifndef __EMSCRIPTEN__
    if (*static_cast<char const *>(known))
        return known;
    std::string const text(static_cast<char const *>(name));
    std::string const folder(static_cast<char const *>(cCockpitImportedFolder()));
    if (tSettingsImport::IsCockpitPath(text)) {
        std::string copied;
        if (!tSettingsImport::CopyCockpitIn(text, folder, copied)) {
            tOutput o;
            o.SetTemplateParameter(1, name);
            o << "$cockpit_file_no_copy";
            con << o;
            return cCockpitFileNames().front();
        }
        cCockpitImportedRefresh();
        known = KnownFileName(tString(copied.c_str()));
    } else {
        // a file put in the folder after the list was read
        cCockpitImportedRefresh();
        known = KnownFileName(name);
    }
    if (!*static_cast<char const *>(known)) {
        tOutput o;
        o.SetTemplateParameter(1, name);
        o.SetTemplateParameter(2, folder.c_str());
        o << "$cockpit_file_missing";
        con << o;
    }
#endif
    return *static_cast<char const *>(known) ? known : cCockpitFileNames().front();
}

tString cCockpitFileTitle(tString const &name) {
    static char const *const titles[][2] = {
        { "Anonymous/standard-0.0.1.aacockpit.xml", "0.4 Standard" },
        { "AATeam/classic.aacockpit.xml", "0.4 Classic" },
    };
    for (auto const &title : titles)
        if (name == title[0])
            return tString(title[1]);
    return name;
}

static tString sc_cockpitFile;

tString cCockpitFileFromLine(std::string const &line) {
    static char const *const blanks = " \t\r\n";
    size_t const start = line.find_first_not_of(blanks);
    if (start == std::string::npos)
        return tString();
    std::string name = line.substr(start, line.find_last_not_of(blanks) - start + 1);
    char const quote = name[0];
    if (name.size() >= 2 && (quote == '"' || quote == '\'') && name.back() == quote) {
        std::string inner;
        for (size_t i = 1; i + 1 < name.size(); ++i) {
            char const next = name[i + 1];
            if (name[i] == '\\' && i + 2 < name.size() && (next == '"' || next == '\'' || next == '\\'))
                ++i;
            inner += name[i];
        }
        name = inner;
    }
    return tString(name.c_str());
}

std::string cCockpitFileLine(tString const &name) {
    std::string const text(static_cast<char const *>(name));
    if (text.find_first_of(" \t\r\n\"'\\") == std::string::npos)
        return text;
    std::string quoted = "\"";
    for (char const c : text) {
        if (c == '"' || c == '\\')
            quoted += '\\';
        quoted += c;
    }
    return quoted + "\"";
}

// COCKPIT_FILE takes the names of the files that come with the game and of those in the cockpit folder, and a full path
// to a file it copies into the folder (cCockpitFileNameOrCopy); any other name gives the default file, and no name at
// all the classic HUD. The name is the whole rest of the line (a name with a blank, from an old user.cfg without quotes
// too), and it is written in quotes when it needs them
class cCockpitFileConf : public tConfItem<tString> {
public:
    cCockpitFileConf() : tConfItemBase("COCKPIT_FILE"), tConfItem<tString>("COCKPIT_FILE", sc_cockpitFile) {}
    void ReadVal(std::istream &s) {
        std::string rest;
        std::getline(s, rest);
        tString name = cCockpitFileFromLine(rest);
        if (!Writable()) {
            if (cCockpitFileName(name) != *target)
                con << tOutput("$nconfig_error_protected", title);
            return;
        }
        name = cCockpitFileNameOrCopy(name);
        if (name == *target)
            return;
        if (printChange) {
            tOutput o;
            o.SetTemplateParameter(1, title);
            o.SetTemplateParameter(2, *target);
            o.SetTemplateParameter(3, name);
            o << "$config_value_changed";
            con << o;
        }
        *target = name;
        changed = true;
    }
    void WriteVal(std::ostream &s) {
        s << cCockpitFileLine(*target);
    }
};
static cCockpitFileConf sc_cockpitFileConf;

tString const &cCockpitCurrentFile() {
    return sc_cockpitFile;
}

void cCockpitSetFile(tString const &name) {
    sc_cockpitFile = cCockpitFileName(name);
}

// the parts of the 0.4 HUDs the classic HUD has no switch for (the others share SHOW_SPEED and the rest, gHud.cpp),
// and the map for the HUDs that have none: the classic HUD and the page's
static bool sc_showClock = true, sc_showFpsBar = true, sc_showMap04 = true, sc_showMap = false;
static tConfItem<bool> sc_showClockConf("COCKPIT_SHOW_CLOCK", sc_showClock);
static tConfItem<bool> sc_showFpsBarConf("COCKPIT_SHOW_FPS_BAR", sc_showFpsBar);
static tConfItem<bool> sc_showMap04Conf("COCKPIT_SHOW_MAP", sc_showMap04);
static tConfItem<bool> sc_showMapConf("SHOW_MAP", sc_showMap);

// where SHOW_MAP's map sits: its center and its half size in 0.4's coordinates (x -1 left to 1 right, y -1 bottom to
// 0.5 top); cCockpitMinimapPlace keeps it in the window. The stock place is the right edge above the meters
static REAL sc_minimapX = 0.78, sc_minimapY = -0.3, sc_minimapSize = 0.2;
static tConfItem<REAL> sc_minimapXConf("MINIMAP_X", sc_minimapX);
static tConfItem<REAL> sc_minimapYConf("MINIMAP_Y", sc_minimapY);
static tConfItem<REAL> sc_minimapSizeConf("MINIMAP_SIZE", sc_minimapSize);

namespace {
float ClampTo(REAL value, float low, float high, float otherwise) {
    if (!(value == value))
        return otherwise;
    return value < low ? low : value > high ? high : static_cast<float>(value);
}
}

void cCockpitMinimapPlace(float &x, float &y, float &size) {
    size = ClampTo(sc_minimapSize, 0.05f, 0.5f, 0.2f);
    x = ClampTo(sc_minimapX, size - 1.f, 1.f - size, 0.78f);
    y = ClampTo(sc_minimapY, size - 1.f, .5f - size, -0.3f);
}

// the sources current_pos_x and current_pos_y; off, a file that names them gets nothing (NoSourceHere)
static bool sc_debugData = false;
static tConfItem<bool> sc_debugDataConf("COCKPIT_DEBUG_DATA", sc_debugData);

// the game data sources a server forbids, separated by colons
static tString sc_forbiddenSources;
static nSettingItem<tString> sc_forbiddenSourcesConf("FORBID_COCKPIT_DATA", sc_forbiddenSources);

#ifdef DEDICATED
bool cCockpitActive() {
    return false;
}
#else

bool cCockpitActive() {
#ifdef __EMSCRIPTEN__
    return false;
#endif
    if (!*static_cast<char const *>(sc_cockpitFile))
        return false;
#if defined(AA_PAGE_HOST) && !defined(__EMSCRIPTEN__)
    if (gInterfaceIsPage(gInterface_Hud) || gInterfaceHudModern())
        return false;
#endif
    return true;
}

// *******************************************************************************************
// the game data
// *******************************************************************************************

namespace {

REAL sc_fastestSpeedRound = 0, sc_fastestSpeed = 0;
tString sc_fastestNameRound, sc_fastestName;
int sc_topScore = 0;

struct tm LocalTime() {
    time_t raw;
    time(&raw);
    struct tm const *local = localtime(&raw);
    struct tm ret;
    if (local) ret = *local; else memset(&ret, 0, sizeof(ret));
    return ret;
}

typedef cValue::Variant (*SourceFunc)(cCockpit &cockpit, bool top);

// the sources of the cycle in view have no value in the top viewport
#define CYCLE_SOURCE(name, expr) \
    cValue::Variant name(cCockpit &c, bool top) { \
        if (top || !c.GetFocusCycle()) return cValue::Variant(); \
        gCycle const &cycle = *c.GetFocusCycle(); (void)cycle; \
        return cValue::Variant(expr); }

CYCLE_SOURCE(PlayerRubber, static_cast<float>(cycle.GetRubber()))
CYCLE_SOURCE(PlayerAcceleration, static_cast<float>(cycle.GetAcceleration()))
CYCLE_SOURCE(PlayerSpeed, static_cast<float>(cycle.Speed()))
CYCLE_SOURCE(MaxSpeed, static_cast<int>(ceil(gCycleMovement::MaximalSpeed() / 10.) * 10))
CYCLE_SOURCE(PlayerBrakes, static_cast<float>(cycle.GetBrakingReservoir()))
CYCLE_SOURCE(CurrentPosX, static_cast<float>(cycle.Position().x))
CYCLE_SOURCE(CurrentPosY, static_cast<float>(cycle.Position().y))

cValue::Variant CurrentPing(cCockpit &c, bool top) {
    ePlayerNetID *p = 0;
    if (!top && c.GetPlayer()) p = c.GetPlayer()->netPlayer;
    if (!p) return cValue::Variant();
    return cValue::Variant(static_cast<int>(p->ping * 1000));
}

int Alive(cCockpit &c, bool friends) {
    ePlayerNetID *me = c.GetCurrentOrFocusedPlayer();
    eTeam *team = me ? me->CurrentTeam() : 0;
    int alive = 0;
    for (int i = se_PlayerNetIDs.Len() - 1; i >= 0; --i) {
        ePlayerNetID *p = se_PlayerNetIDs(i);
        if (p->Object() && p->Object()->Alive() && (p->CurrentTeam() == team) == friends)
            ++alive;
    }
    return alive;
}

cValue::Variant EnemiesAlive(cCockpit &c, bool top) {
    if (top) return cValue::Variant();
    return cValue::Variant(Alive(c, false));
}

cValue::Variant FriendsAlive(cCockpit &c, bool top) {
    if (top) return cValue::Variant();
    return cValue::Variant(Alive(c, true));
}

cValue::Variant Framerate(cCockpit &, bool) {
    return cValue::Variant(se_FPS());
}

cValue::Variant RunningTime(cCockpit &, bool) {
    return cValue::Variant(static_cast<float>(tSysTimeFloat()));
}

cValue::Variant CurrentMinutes(cCockpit &, bool) { return cValue::Variant(LocalTime().tm_min); }
cValue::Variant CurrentHours(cCockpit &, bool) { return cValue::Variant(LocalTime().tm_hour); }
cValue::Variant CurrentHours12h(cCockpit &, bool) { return cValue::Variant((LocalTime().tm_hour + 11) % 12 + 1); }
cValue::Variant CurrentSeconds(cCockpit &, bool) { return cValue::Variant(LocalTime().tm_sec); }

cValue::Variant CurrentScore(cCockpit &c, bool top) {
    ePlayerNetID *p = top ? 0 : c.GetCurrentOrFocusedPlayer();
    if (!p) return cValue::Variant();
    return cValue::Variant(p->TotalScore());
}

cValue::Variant TopScore(cCockpit &, bool) {
    return cValue::Variant(sc_topScore);
}

cValue::Variant CurrentScoreTeam(cCockpit &c, bool top) {
    if (top) return cValue::Variant();
    ePlayerNetID *p = c.GetCurrentOrFocusedPlayer();
    eTeam *team = p ? p->CurrentTeam() : 0;
    return cValue::Variant(team ? team->Score() : 0);
}

cValue::Variant TopScoreTeam(cCockpit &, bool) {
    int max = 0;
    for (int i = 0; i < eTeam::teams.Len(); ++i)
        if (eTeam::teams(i)->Score() > max)
            max = eTeam::teams(i)->Score();
    return cValue::Variant(max);
}

cValue::Variant FastestSpeed(cCockpit &, bool) { return cValue::Variant(static_cast<float>(sc_fastestSpeed)); }
cValue::Variant FastestName(cCockpit &, bool) { return cValue::Variant(sc_fastestName); }
cValue::Variant FastestSpeedRound(cCockpit &, bool) { return cValue::Variant(static_cast<float>(sc_fastestSpeedRound)); }
cValue::Variant FastestNameRound(cCockpit &, bool) { return cValue::Variant(sc_fastestNameRound); }

// the game plays no music
cValue::Variant CurrentSong(cCockpit &, bool) { return cValue::Variant(tString()); }

cValue::Variant CycleRubber(cCockpit &, bool) { return cValue::Variant(static_cast<float>(sg_rubberCycle)); }

struct NamedSource {
    char const *name;
    SourceFunc func;
};

NamedSource const sc_sources[] = {
    { "player_rubber", &PlayerRubber },
    { "player_acceleration", &PlayerAcceleration },
    { "current_ping", &CurrentPing },
    { "player_speed", &PlayerSpeed },
    { "max_speed", &MaxSpeed },
    { "player_brakes", &PlayerBrakes },
    { "enemies_alive", &EnemiesAlive },
    { "friends_alive", &FriendsAlive },
    { "current_framerate", &Framerate },
    { "time_since_start", &RunningTime },
    { "current_minutes", &CurrentMinutes },
    { "current_hours", &CurrentHours },
    { "current_hours12h", &CurrentHours12h },
    { "current_seconds", &CurrentSeconds },
    { "current_score", &CurrentScore },
    { "top_score", &TopScore },
    { "current_score_team", &CurrentScoreTeam },
    { "top_score_team", &TopScoreTeam },
    { "fastest_speed", &FastestSpeed },
    { "fastest_name", &FastestName },
    { "fastest_speed_round", &FastestSpeedRound },
    { "fastest_name_round", &FastestNameRound },
    { "current_song", &CurrentSong },
    { "cycle_rubber", &CycleRubber },
};

// with COCKPIT_DEBUG_DATA only
NamedSource const sc_debugSources[] = {
    { "current_pos_x", &CurrentPosX },
    { "current_pos_y", &CurrentPosY },
};

SourceFunc FindSource(tString const &name) {
    for (NamedSource const &source : sc_sources)
        if (name == source.name)
            return source.func;
    if (sc_debugData)
        for (NamedSource const &source : sc_debugSources)
            if (name == source.name)
                return source.func;
    return 0;
}

// 0.4's sources this game has not (and the debug ones while COCKPIT_DEBUG_DATA is off): they give nothing, as a forbidden
// source does. Any other name is text, as in 0.4
bool NoSourceHere(tString const &name) {
    for (char const *missing : { "time_to_impact_front", "time_to_impact_left", "time_to_impact_right" })
        if (name == missing)
            return true;
    for (NamedSource const &source : sc_debugSources)
        if (name == source.name)
            return true;
    return false;
}

bool Forbidden(tString const &name) {
    tString const list = sc_forbiddenSources;
    char const *text = list;
    size_t const len = strlen(name);
    for (char const *start = text; *start; ) {
        char const *end = strchr(start, ':');
        size_t const n = end ? size_t(end - start) : strlen(start);
        if (n == len && !strncmp(start, name, n))
            return true;
        if (!end) break;
        start = end + 1;
    }
    return false;
}

// the HUD switch for a widget's part attribute; none for no part or the minimap's (SHOW_MAP shows all of it)
bool const *PartSwitch(tString const &part) {
    static struct { char const *part; bool const *shown; } const parts[] = {
        { "speed", &subby_ShowSpeedMeter },
        { "rubber", &subby_ShowRubberMeter },
        { "brakes", &subby_ShowBrakeMeter },
        { "ping", &subby_ShowPing },
        { "score", &subby_ShowScore },
        { "alive", &subby_ShowAlivePeople },
        { "fastest", &subby_ShowSpeedFastest },
        { "clock", &sc_showClock },
        { "fpsbar", &sc_showFpsBar },
        { "map", &sc_showMap04 },
    };
    for (auto const &p : parts)
        if (part == p.part)
            return p.shown;
    return 0;
}

void UpdateFastest() {
    if (se_GameTime() < 0)
        sc_fastestSpeedRound = 0;
    sc_fastestSpeed = 0;
    sc_topScore = 0;
    for (int i = 0; i < se_PlayerNetIDs.Len(); i++) {
        ePlayerNetID *p = se_PlayerNetIDs[i];
        if (gCycle *h = dynamic_cast<gCycle *>(p->Object())) {
            if (h->Speed() > sc_fastestSpeedRound && h->Alive()) {
                sc_fastestSpeedRound = h->Speed();
                sc_fastestNameRound = p->GetName();
            }
            if (h->Speed() > sc_fastestSpeed && h->Alive()) {
                sc_fastestSpeed = h->Speed();
                sc_fastestName = p->GetName();
            }
        }
        int const score = p->TotalScore();
        if (score > sc_topScore)
            sc_topScore = score;
    }
}

}

// *******************************************************************************************
// cCockpit
// *******************************************************************************************

static int sc_cockpitCount = 0;

cCockpit::cCockpit(cockpit_type type) :
        m_Type(type),
        m_Player(0),
        m_FocusPlayer(0),
        m_ViewportPlayer(0),
        m_FocusCycle(0),
        m_SpawnCycle(0),
        m_SpawnDir(1, 0),
        m_SourceCount(0) {
    ++sc_cockpitCount;
}

cCockpit::~cCockpit() {
    ClearWidgets();
    --sc_cockpitCount;
}

int cCockpit::Count() {
    return sc_cockpitCount;
}

void cCockpit::ClearWidgets() {
    m_SourceCount = 0;
    m_EventHandlers.clear();
    m_Widgets.clear();
}

bool cCockpit::Source(tString const &name, cValue::Callback::Source &source) {
    SourceFunc func = FindSource(name);
    if (!func && NoSourceHere(name)) {
        source = cValue::Callback::Source();
        return true;
    }
    if (!func)
        return false;
    if (Forbidden(name)) {
        source = cValue::Callback::Source();
        return true;
    }
    bool const top = m_Type == VIEWPORT_TOP;
    cCockpit *self = this;
    source = [self, func, top]() { return func(*self, top); };
    ++m_SourceCount;
    return true;
}

bool cCockpit::ProcessCockpit(tString const &name) {
    ClearWidgets();
    int count = 0;
    cCockpitFile const *files = cCockpitFiles(count);
    char const *text = 0;
    for (int i = 0; i < count; ++i)
        if (name == files[i].name)
            text = files[i].text;
    std::string fromFolder;
    if (name == cCockpitMinimapName()) {
        float x, y, size;
        cCockpitMinimapPlace(x, y, size);
        fromFolder = cCockpitMinimapText(x, y, size);
        text = fromFolder.c_str();
    }
    if (!text)
        for (tString const &imported : cCockpitImportedFileNames())
            if (name == imported && ReadImported(name, fromFolder))
                text = fromFolder.c_str();
    if (!text)
        return false;

    cXmlDocument doc;
    if (!doc.Read(text, name)) {
        tERR_WARN("Cockpit file " << name << ": " << doc.Error());
        return false;
    }
    cXmlNode resource = doc.Root();
    if (!resource.IsOfType("Resource") || resource.GetProp("type") != "aacockpit") {
        tERR_WARN("Type 'aacockpit' expected, found '" << resource.GetProp("type") << "' instead");
        return false;
    }
    for (cXmlNode cur = resource.GetFirstChild(); cur; ++cur) {
        if (cur.IsOfType("Cockpit")) {
            ProcessWidgets(cur);
            Readjust();
            return true;
        }
    }
    tERR_WARN("No Cockpit node found!");
    return false;
}

void cCockpit::ProcessWidgets(cXmlNode cur) {
    std::map<tString, cXmlNode> templates;
    for(cur = cur.GetFirstChild(); cur; ++cur) {
        if (cur.IsOfType("text") || cur.IsOfType("comment")) continue;
        if (cur.IsOfType("WidgetTemplate")) {
            templates[cur.GetProp("id")] = cur;
            continue;
        }
        if (cur.IsOfType("Camview")) continue;
        tString const viewport = cur.GetProp("viewport");
        if (viewport != (m_Type == VIEWPORT_TOP ? "top" : "all"))
            continue;
        std::unique_ptr<cWidget::Base> widget_ptr(ProcessWidgetType(cur));
        if(!widget_ptr) {
            tERR_WARN("Unknown Widget type '" << cur.GetName() << "'");
            continue;
        }
        cWidget::Base &widget = *widget_ptr;

        widget.SetCockpit(this);
        widget.ParseTemplate(true);

        //Process all templates first
        std::string use(static_cast<char const *>(cur.GetProp("usetemplate")));
        use += " "; //add the extra seperator, makes things easier
        size_t pos = 0, next;
        while((next = use.find(' ', pos)) != std::string::npos) {
            tString thisuse(use.substr(pos, next - pos).c_str());
            if(templates.count(thisuse)) {
                ProcessWidget(templates[thisuse], widget);
            } else if (*static_cast<char const *>(thisuse)) {
                tERR_WARN("Nothing known about template id '" << thisuse << "'.");
            }
            pos = next+1;
        }

        widget.ParseTemplate(false);
        ProcessWidget(cur, widget);
        m_Widgets.push_back(std::move(widget_ptr));
    }
}

void cCockpit::ProcessWidget(cXmlNode cur, cWidget::Base &widget) {
    ProcessWidgetCamera(cur, widget);
    int num = 0;
    cur.GetProp("toggle", num);
    AddEventHandler(num, &widget);
    widget.SetDefaultState(cur.GetPropBool("toggleDefault") || cur.GetProp("toggleDefault") == "on");
    widget.SetSticky(cur.GetPropBool("toggleSticky"));
    tString const part = cur.GetProp("part");
    if (*static_cast<char const *>(part))
        widget.SetShown(PartSwitch(part));
    ProcessWidgetCore(cur, widget);
    widget.PostParsingProcess();
}

void cCockpit::AddEventHandler(int id, cWidget::Base *widget) {
    m_EventHandlers.insert(std::pair<int, cWidget::Base *>(id, widget));
}

cWidget::Base *cCockpit::ProcessWidgetType(cXmlNode cur) {
    if(cur.IsOfType("NeedleGauge"))
        return new cWidget::NeedleGauge();
    if(cur.IsOfType("BarGauge"))
        return new cWidget::BarGauge();
    if(cur.IsOfType("VerticalBarGauge"))
        return new cWidget::VerticalBarGauge();
    if(cur.IsOfType("Label"))
        return new cWidget::Label();
    if(cur.IsOfType("Map"))
        return new cWidget::Map();
    if(cur.IsOfType("Rectangle"))
        return new cWidget::Rectangle();
    return 0;
}

void cCockpit::ProcessWidgetCamera(cXmlNode cur, cWidget::Base &widget) {
    std::string cam(static_cast<char const *>(cur.GetProp("camera")));
    if(cam.empty()) {
        tERR_WARN("Empty camera string");
        widget.SetCam(all);
        return;
    }
    std::map<std::string, unsigned> cams;
    cams["custom"] = custom;
    cams["follow"] = follow;
    cams["free"] = free;
    cams["in"] = in;
    cams["server_custom"] = server_custom;
    cams["smart"] = smart;
    cams["mer"] = mer;
    cams["all"] = all;
    cams["*"] = all;

    unsigned ret=0;
    bool invert=false;
    if(cam[0] == '^') {
        invert=true;
        cam.erase(0,1);
    }
    cam += " "; //add the extra seperator, makes things easier

    size_t pos = 0, next;
    while((next = cam.find(' ', pos)) != std::string::npos) {
        std::string thiscam = cam.substr(pos, next - pos);
        if(cams.count(thiscam)) {
            ret |= cams[thiscam];
        } else {
            tERR_WARN("Nothing known about camera type '" << thiscam.c_str() << "'.");
        }
        pos = next+1;
    }
    if(invert) {
        ret = ~ret;
    }
    widget.SetCam(ret);
}

void cCockpit::ProcessWidgetCore(cXmlNode cur, cWidget::Base &widget) {
    for (cur = cur.GetFirstChild(); cur; ++cur) {
        if(cur.IsOfType("comment") || cur.IsOfType("text")) continue;
        widget.Process(cur);
    }
}

void cCockpit::SetPlayer(ePlayer *player) {
    m_Player = player;
    m_ViewportPlayer = m_FocusPlayer = m_Player->netPlayer;
    if (player->cam) {
        for(int i =0 ; i< se_PlayerNetIDs.Len(); i++){
            ePlayerNetID *testPlayer = se_PlayerNetIDs[i];
            if(const eGameObject *testCycle = testPlayer->Object()) {
                if(player->cam->Center() == testCycle) {
                    m_FocusPlayer = testPlayer;
                }
            }
        }
    }
    if(m_FocusPlayer != 0) {
        m_FocusCycle = dynamic_cast<gCycle *>(m_FocusPlayer->Object());
    } else {
        m_FocusCycle = 0;
    }
    if (m_FocusCycle && m_FocusCycle != m_SpawnCycle) {
        m_SpawnCycle = m_FocusCycle;
        m_SpawnDir = m_FocusCycle->Direction();
    }
}

eCoord cCockpit::SpawnDirection() const {
    return m_SpawnDir;
}

ePlayerNetID *cCockpit::GetCurrentOrFocusedPlayer() {
    if(m_ViewportPlayer && m_ViewportPlayer->CurrentTeam()){
        return m_ViewportPlayer;
    } else {
        return m_FocusPlayer;
    }
}

void cCockpit::Render() {
    switch(m_Type) {
    case VIEWPORT_ALL:
        if(m_FocusPlayer != 0 && m_ViewportPlayer != 0 && m_Player->cam &&
           m_FocusCycle && ( !m_Player->netPlayer || !m_Player->netPlayer->IsChatting()) && se_GameTime()>-2) {
            Color(1,1,1);
            unsigned bit = 0;
            switch(m_Player->cam->GetCamMode()) {
            case CAMERA_IN:
            case CAMERA_SMART_IN:
                bit = in;
                break;
            case CAMERA_CUSTOM:
                bit = custom;
                break;
            case CAMERA_FREE:
                bit = free;
                break;
            case CAMERA_FOLLOW:
                bit = follow;
                break;
            case CAMERA_SMART:
                bit = smart;
                break;
            case CAMERA_SERVER_CUSTOM:
                bit = server_custom;
                break;
            case CAMERA_MER:
                bit = mer;
                break;
            case CAMERA_COUNT:
                break;
            }
            for (auto const &widget : m_Widgets) {
                if ((widget->GetCam() & bit) && widget->Active()) {
                    widget->Render();
                }
            }
        }
        break;
    case VIEWPORT_TOP:
        sr_ResetRenderState(true);
        glViewport(GLsizei(0), GLsizei(0), GLsizei(sr_screenWidth), GLsizei(sr_screenWidth));
        for (auto const &widget : m_Widgets) {
            if (widget->Active()) {
                widget->Render();
            }
        }
        break;
    }
}

bool cCockpit::HandleEvent(int id, bool state) {
    if(m_EventHandlers.count(id)){
        for(auto iter = m_EventHandlers.find(id); iter != m_EventHandlers.end() && iter->first == id; ++iter) {
            iter->second->HandleEvent(state, id);
        }
        return true;
    }
    return false;
}

void cCockpit::Readjust() {
    if(m_Type != VIEWPORT_TOP) return;
    if (sr_screenWidth == 0 || sr_screenHeight == 0) return;
    Readjust(4./3. / (static_cast<float>(sr_screenWidth)/static_cast<float>(sr_screenHeight)));
}

void cCockpit::Readjust(float factor) {
    for (auto const &widget : m_Widgets) {
        if(cWidget::WithCoordinates *coordWidget = dynamic_cast<cWidget::WithCoordinates *>(widget.get())) {
            coordWidget->SetFactor(factor);
        }
    }
}

// *******************************************************************************************
// drawing
// *******************************************************************************************

namespace {

struct Cockpits {
    std::unique_ptr<cCockpit> top;
    std::unique_ptr<cCockpit> players[MAX_PLAYERS];
    float factors[MAX_PLAYERS];
    tString file, forbidden;
    bool debug = false;
    float mapX = 0, mapY = 0, mapSize = 0;
    int width = 0, height = 0;
};

Cockpits &TheCockpits() {
    static Cockpits cockpits;
    return cockpits;
}

// a cockpit as the file and the window are now
void Prepare(std::unique_ptr<cCockpit> &cockpit, cCockpit::cockpit_type type) {
    if (!cockpit) {
        cockpit.reset(new cCockpit(type));
        tString const &file = TheCockpits().file;
        if (!cockpit->ProcessCockpit(file)) {
            tString const fallback = cCockpitFileNames().front();
            if (file != fallback) {
                tERR_WARN("Cockpit file " << file << " does not read; the default HUD shows instead.");
                cockpit->ProcessCockpit(fallback);
            }
        }
    }
}

void Display() {
    // (the fastest and the top score only for a cockpit that is drawn: with none, each frame walked every player)
    if (!subby_ShowHUD)
        return;
    // the 0.4 HUD, else the map alone when it is wanted
    tString file;
    if (cCockpitActive())
        file = sc_cockpitFile;
#ifndef __EMSCRIPTEN__
    else if (sc_showMap)
        file = cCockpitMinimapName();
#endif
    if (!*static_cast<char const *>(file))
        return;
    UpdateFastest();

    Cockpits &c = TheCockpits();
    // (MINIMAP_X and the rest move the map at once: a new place builds the cockpits anew)
    float mapX, mapY, mapSize;
    cCockpitMinimapPlace(mapX, mapY, mapSize);
    if (c.file != file || c.forbidden != sc_forbiddenSources || c.debug != sc_debugData || c.width != sr_screenWidth || c.height != sr_screenHeight
            || c.mapX != mapX || c.mapY != mapY || c.mapSize != mapSize) {
        c.file = file;
        c.mapX = mapX;
        c.mapY = mapY;
        c.mapSize = mapSize;
        c.forbidden = sc_forbiddenSources;
        c.debug = sc_debugData;
        c.width = sr_screenWidth;
        c.height = sr_screenHeight;
        c.top.reset();
        for (auto &player : c.players)
            player.reset();
    }

    sr_ResetRenderState(true);

    if (!(se_mainGameTimer &&
            se_mainGameTimer->speed > .9 &&
            se_mainGameTimer->speed < 1.1 &&
            se_mainGameTimer->IsSynced() )) return;

    rViewportConfiguration* viewportConfiguration = rViewportConfiguration::CurrentViewportConfiguration();

    for ( int viewport = viewportConfiguration->num_viewports-1; viewport >= 0; --viewport )
    {
        int playerID = sr_viewportBelongsToPlayer[ viewport ];
        ePlayer* player = ePlayer::PlayerConfig( playerID );
        if (!player || playerID < 0 || playerID >= MAX_PLAYERS)
            continue;

        rViewport *port = viewportConfiguration->Port( viewport );

        // select the corrected viewport
        port->EqualAspectBottom().Select();

        std::unique_ptr<cCockpit> &cockpit = c.players[playerID];
        float const factor = 4./3. / (static_cast<float>(sr_screenWidth)/static_cast<float>(sr_screenHeight)) * port->GetHeight() / port->GetWidth();
        if (!cockpit || c.factors[playerID] != factor) {
            Prepare(cockpit, cCockpit::VIEWPORT_ALL);
            cockpit->Readjust(factor);
            c.factors[playerID] = factor;
        }

        cockpit->SetPlayer(player);
        cockpit->Render();
    }

    Prepare(c.top, cCockpit::VIEWPORT_TOP);
    c.top->Render();
}

rPerFrameTask sc_display(&Display);

bool ProcessKey(REAL x, int num) {
    bool ret = false;
    Cockpits &c = TheCockpits();
    if (c.top && c.top->HandleEvent(num, x > 0))
        ret = true;
    for (auto &player : c.players)
        if (player && player->HandleEvent(num, x > 0))
            ret = true;
    return ret;
}

bool ProcessKey1(REAL x) { return ProcessKey(x, 1); }
bool ProcessKey2(REAL x) { return ProcessKey(x, 2); }
bool ProcessKey3(REAL x) { return ProcessKey(x, 3); }
bool ProcessKey4(REAL x) { return ProcessKey(x, 4); }
bool ProcessKey5(REAL x) { return ProcessKey(x, 5); }

uActionGlobal sc_key1("COCKPIT_KEY_1");
uActionGlobal sc_key2("COCKPIT_KEY_2");
uActionGlobal sc_key3("COCKPIT_KEY_3");
uActionGlobal sc_key4("COCKPIT_KEY_4");
uActionGlobal sc_key5("COCKPIT_KEY_5");
uActionGlobalFunc sc_key1Func(&sc_key1, &ProcessKey1, true);
uActionGlobalFunc sc_key2Func(&sc_key2, &ProcessKey2, true);
uActionGlobalFunc sc_key3Func(&sc_key3, &ProcessKey3, true);
uActionGlobalFunc sc_key4Func(&sc_key4, &ProcessKey4, true);
uActionGlobalFunc sc_key5Func(&sc_key5, &ProcessKey5, true);

}

#endif
