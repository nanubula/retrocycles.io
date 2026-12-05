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
//! @brief the 0.4 HUD: a cockpit file's widgets, drawn over each player's view (COCKPIT_FILE)
//!
//! COCKPIT_FILE names one of the cockpit files that come with the game (cCockpitFiles.cpp) or one in the cockpit folder of
//! the user data (cCockpitImportedFolder: the old installs' own files, which the settings import copies there); empty, the
//! classic HUD (gHud.cpp) draws instead. A file from the folder reads the same way, with the same widgets and data sources.

#ifndef ARMAGETRON_COCKPIT_H
#define ARMAGETRON_COCKPIT_H

#include "cockpit/cValue.h"
#include "eCoord.h"
#include "tString.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace cWidget {
class Base;
}
class ePlayer;
class ePlayerNetID;
class gCycle;
class cXmlNode;

//! the name COCKPIT_FILE takes for name: name itself for a file that comes with the game, the folder's name of the file in the
//! cockpit folder (the case may differ), "" for "", else the default file (Anonymous/standard-0.0.1.aacockpit.xml)
tString cCockpitFileName(tString const &name);
//! what COCKPIT_FILE takes for a name a player gives: as cCockpitFileName, but on the desktop a name the list has not
//! reads the cockpit folder again first, and a full path (tSettingsImport::IsCockpitPath) is the name its file gets in the
//! folder (tSettingsImport::CopyCockpitIn). A name that gives the default file instead says so on the console
tString cCockpitFileNameOrCopy(tString const &name);
//! the names of the files that come with the game, the default first, then those in the cockpit folder (folder false: none of those)
std::vector<tString> cCockpitFileNames(bool folder = true);
//! the cockpit folder: cockpits/ in the user data folder; "" with no user data folder
tString cCockpitImportedFolder();
//! the names of the files in the cockpit folder, by their path in it (tSettingsImport::FindUserCockpits), read once;
//! Refresh reads the folder again. None in the browser
std::vector<tString> const &cCockpitImportedFileNames();
void cCockpitImportedRefresh();
//! the file's title for a menu
tString cCockpitFileTitle(tString const &name);
//! COCKPIT_FILE's value as a config line has it: the whole rest of the line, trimmed; in quotes (" or '), without them
//! and with \" \' \\ as the characters (as the page writes it, settings/hudChoice.ts cockpitFileText)
tString cCockpitFileFromLine(std::string const &line);
//! the value as COCKPIT_FILE writes it: as it is, or in quotes with " and \ escaped when it has a blank, a quote or a
//! backslash, so that cCockpitFileFromLine reads the same name back
std::string cCockpitFileLine(tString const &name);
//! the file COCKPIT_FILE names now, and setting it (through cCockpitFileName)
tString const &cCockpitCurrentFile();
void cCockpitSetFile(tString const &name);
//! true when the 0.4 HUD draws instead of the classic one
bool cCockpitActive();
//! where SHOW_MAP's map sits (MINIMAP_X, MINIMAP_Y, MINIMAP_SIZE): its center x, y and its half size size, in 0.4's
//! coordinates, the size 0.05 to 0.5 and the center so that all of the map is in the window
void cCockpitMinimapPlace(float &x, float &y, float &size);

#ifndef DEDICATED

//! Cockpit class: keeps a list of widgets and delegates rendering and parsing to them
class cCockpit {
public:
    enum cockpit_type {
        VIEWPORT_TOP, //!< once over the whole screen
        VIEWPORT_ALL  //!< in each player's viewport
    }; //!< modes for the cockpit, will only parse certain types of widgets

    enum cameras {
        custom        = 0001,
        follow        = 0002,
        free          = 0004,
        in            = 0010,
        server_custom = 0020,
        smart         = 0040,
        mer           = 0100,
        all           = 0177
    }; //!< the different cameras, can be combined via the | operator

    explicit cCockpit(cockpit_type type);
    ~cCockpit();

    //! reads a cockpit file that comes with the game or one of the cockpit folder; false if name is none of them or the
    //! file does not read
    bool ProcessCockpit(tString const &name);

    void SetPlayer(ePlayer *player); //!< sets the player the currently rendered viewport belongs to
    void Render(); //!< Renders the cockpit
    void Readjust(float factor); //!< Readjusts the cockpit to a given factor
    void Readjust(); //!< Readjusts the top cockpit to the window

    void AddEventHandler(int id, cWidget::Base *widget); //!< add a key event handler
    bool HandleEvent(int id, bool state);

    ePlayer *GetPlayer() { return m_Player; } //!< The player the viewport belongs to
    gCycle *GetFocusCycle() { return m_FocusCycle; } //!< the cycle that's being followed in the current view
    eCoord SpawnDirection() const; //!< the focus cycle's driving direction when it was first seen
    ePlayerNetID *GetCurrentOrFocusedPlayer(); //!< If the viewport player has a team, the viewport player, else the currently focused player

    //! the game data source of that name (lower case): true if there is one; source is empty if the server forbids it
    bool Source(tString const &name, cValue::Callback::Source &source);

    //! the widgets the file has, as parsed (for tests)
    size_t WidgetCount() const { return m_Widgets.size(); }
    //! the game data sources the widgets read, as parsed (for tests)
    size_t SourceCount() const { return m_SourceCount; }

    static int Count(); //!< the cockpits there are
private:
    cockpit_type m_Type;
    ePlayer *m_Player;
    ePlayerNetID *m_FocusPlayer;
    ePlayerNetID *m_ViewportPlayer;
    gCycle *m_FocusCycle;
    gCycle const *m_SpawnCycle; //!< the cycle m_SpawnDir belongs to
    eCoord m_SpawnDir;
    size_t m_SourceCount; //!< the sources Source gave
    std::vector<std::unique_ptr<cWidget::Base> > m_Widgets;
    std::multimap<int, cWidget::Base *> m_EventHandlers;

    void ProcessWidgets(cXmlNode cur);
    cWidget::Base *ProcessWidgetType(cXmlNode cur);
    void ProcessWidgetCamera(cXmlNode cur, cWidget::Base &widget);
    void ProcessWidgetCore(cXmlNode cur, cWidget::Base &widget);
    void ProcessWidget(cXmlNode cur, cWidget::Base &widget);
    void ClearWidgets();
};

#endif
#endif
