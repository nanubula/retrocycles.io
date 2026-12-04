// The cockpit files that come with the game (cCockpitFiles.cpp). GPL, see the file COPYING.
#ifndef ARMAGETRON_CCOCKPITFILES_H
#define ARMAGETRON_CCOCKPITFILES_H

#include <string>

//! one cockpit file: its name as COCKPIT_FILE gives it and its text
struct cCockpitFile {
    char const *name;
    char const *text;
};

//! the files; the first is the default
cCockpitFile const *cCockpitFiles(int &count);

//! the cockpit DTD the files are read with
char const *cCockpitDtd();

//! the map alone, for the HUDs that have none (SHOW_MAP): its name, not one of the files COCKPIT_FILE takes, and its
//! text with the map's center at x, y and its half size size (0.4's coordinates; cCockpitMinimapPlace)
char const *cCockpitMinimapName();
std::string cCockpitMinimapText(float x, float y, float size);

#endif
