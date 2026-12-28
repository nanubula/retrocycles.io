// The desktop client's import of old Armagetron settings: the classic menus over tSettingsImport.
#ifndef ArmageTron_gSettingsImport_H
#define ArmageTron_gSettingsImport_H

//! before the configuration loads: finishes an undo asked for on the last run
void gSettingsImportBeforeLoad();

//! the Classic package's first start: offers the old installs it finds; no installs, no notice
void gSettingsImportOffer();

//! System Settings: the same list, plus undo
void gSettingsImportMenu();

// ---- the same for the page (Settings > IMPORT on the desktop client, gBrowserDesktop.cpp host_import_*) ----------

#include <string>
#include <vector>

//! an old install found, as the page lists it
struct gSettingsImportFound
{
    std::string root;    //!< its folder: what the page sends back to import it
    std::string version; //!< "0.2.8", "0.4" or the file's SAVED_IN_VERSION
    std::string player;  //!< first player's name as the import keeps it, colour codes left out, in UTF-8
    std::string date;    //!< the settings file's day, YYYY-MM-DD
};

//! the old installs found, newest first
std::vector< gSettingsImportFound > gSettingsImportFind();

//! whether an import can be undone (its backup is there)
bool gSettingsImportCanUndo();

//! what one import did (the classic menu's message in numbers); ok false: no install at that folder
struct gSettingsImportCounts
{
    bool ok = false;
    std::string version;
    int settings = 0, keys = 0, secrets = 0, machine = 0, unknown = 0, copied = 0;
    int cockpits = 0; //!< the 0.4 HUD files among the copied ones
    int moviepack = 0; //!< the moviepack's files among the copied ones
};

//! imports the install found at `root`
gSettingsImportCounts gSettingsImportRun( std::string const & root );

//! the settings from before the import come back at the next start
void gSettingsImportUndoAtNextStart();

// ---- parts of the import -------------------------------------------------------------------------------------------

namespace tSettingsImport { struct Install; }

//! copies the install's own 0.4 HUD files into the cockpit folder (cCockpitImportedFolder), by their names, never over a
//! file that is there; each copy goes on the undo list. copied gets the names copied, kept those of the files there already.
void gSettingsImportCopyCockpits( tSettingsImport::Install const & install, std::vector< std::string > & copied, std::vector< std::string > & kept );

//! copies the install's moviepack into moviepack/ in the user data folder, never over a file that is there; each copy goes on
//! the undo list. A pack that is there already stays as it is, and nothing is copied. copied gets the names copied, kept what
//! stayed and is not the same. The game shows the pack at once.
void gSettingsImportCopyMoviepack( tSettingsImport::Install const & install, std::vector< std::string > & copied, std::vector< std::string > & kept );

#endif
