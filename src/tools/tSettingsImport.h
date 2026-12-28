// Finding and reading the settings of old Armagetron installs. This part only reads: it opens old
// files for reading and hands back lines. It never writes to an old folder and never passes a secret on. The game
// side (tron/gSettingsImport.cpp) applies the lines; KeepBefore and RestoreBefore write only to files it names in this
// game's own folders.
#ifndef ArmageTron_tSettingsImport_H
#define ArmageTron_tSettingsImport_H

#include <functional>
#include <istream>
#include <string>
#include <utility>
#include <vector>

namespace tSettingsImport
{

//! a 0.4 HUD file: where it is and its name as COCKPIT_FILE gives it (its path under resource/)
struct CockpitFile
{
    std::string from;                   //!< the file
    std::string name;                   //!< for example vov/mine-0.0.1.aacockpit.xml
};

//! a player's own .cfg file of an old install: where it is and its name as INCLUDE gives it (a relative path)
struct ConfigFile
{
    std::string from;                   //!< the file
    std::string name;                   //!< for example Sanity.cfg, or cams/far.cfg
};

//! a file of an old install's moviepack: where it is and its path in moviepack/
struct MoviepackFile
{
    std::string from;                   //!< the file
    std::string name;                   //!< for example cycle.ase, or other cycles/cycle_dot.ase
};

//! one old user folder
struct Install
{
    std::string root;                   //!< the folder
    std::string file;                   //!< its settings file: the newest of var/user.cfg, config/user_3_1_utf8.cfg, user.cfg
    bool utf8 = false;                  //!< the file is UTF-8 (user_3_1_utf8.cfg), the game's text is Latin-1
    std::vector< std::string > autoexecs; //!< its autoexec.cfg files, read after the settings file
    std::vector< ConfigFile > extraConfigs; //!< the player's own .cfg files where the old version's INCLUDE finds them (FindConfigs), copied, never run
    std::vector< std::string > includeFolders; //!< the folders the old version's INCLUDE reads, in its order, then the user folder itself
    std::vector< std::string > textures; //!< the program folder's textures a player changes (cycle, walls, floor), Windows 0.2.8 and the Steam client only
    std::vector< CockpitFile > cockpits; //!< the player's own 0.4 HUD files in resource/ (FindCockpits), copied, never run
    std::vector< MoviepackFile > moviepack; //!< the player's moviepack (FindMoviepack), settings.cfg last; empty: the old game showed none
    std::string version;                //!< "0.2.8", "0.4" or the file's SAVED_IN_VERSION
    std::string player;                 //!< first player's name, without colour codes
    long long modified = 0;             //!< the settings file's time (seconds since 1970)
};

//! what a name is in this game
enum Kind
{
    Kind_Unknown,   //!< nothing of that name
    Kind_Command,   //!< a command: runs, does not hold a value
    Kind_Unsaved,   //!< a setting that user.cfg does not keep
    Kind_Saved      //!< a setting that user.cfg keeps
};
typedef std::function< Kind ( std::string const & name ) > Lookup;

//! what came out of an install. Names only outside saved and unsaved, never a value.
struct Result
{
    std::vector< std::string > saved;   //!< lines to run; the game's user.cfg keeps them
    std::vector< std::string > unsaved; //!< lines to run and to keep in the game's own autoexec.cfg
    int keys = 0;                       //!< key binds among the saved lines
    std::vector< std::string > secrets; //!< passwords and the like: never leave this module
    std::vector< std::string > machine; //!< screen, driver and other state of the old install
    std::vector< std::string > unknown; //!< names this game does not have
    std::vector< std::string > commands; //!< commands in an autoexec.cfg
    std::vector< std::string > badKeys; //!< key names without a key here
    int otherLines = 0;                 //!< lines that do not look like a setting (not even named in the report)
    std::string moviepack;              //!< the old MOVIEPACK value: machine state, imported only with a moviepack (Read)
    bool selfVolumeDefault = false;     //!< 0.4's default SOUND_SELF_FACTOR 0.25 was there: this game's own stays
    bool fewSoundSources = false;       //!< a SOUND_SOURCES below soundSourcesLeast was there: this game's own stays
};

//! the fewest SOUND_SOURCES the import takes: this game's default (eSound.cpp). With fewer, the mixer's loudness
//! threshold drops the player's own engine for seconds at a time, and the sound breaks up
int const soundSourcesLeast = 32;

//! the folders old versions use on this system; depends on APPDATA or HOME
std::vector< std::string > KnownRoots();

//! the texture names the import copies from an old program folder
std::vector< std::string > const & TextureNames();

//! the library folders that a Steam libraryfolders.vdf names, in its order
std::vector< std::string > SteamLibraries( std::string const & vdf );

//! the "installdir" of a Steam appmanifest_<id>.acf, or empty
std::string SteamInstallDir( std::string const & acf );

//! the most HUD files FindCockpits gives, and the largest file it takes
int const cockpitFilesMax = 64;
long const cockpitBytesMax = 256 * 1024;

//! a HUD file name COCKPIT_FILE can take for a file on disk: a relative path of plain parts (letters, digits, "-", "_", "+",
//! "."; no part that starts with "."), ending in .aacockpit.xml
bool IsCockpitName( std::string const & name );

//! a HUD file name of this game's cockpit folder: as IsCockpitName, and parts may also hold blanks, "(" and ")" (none at a
//! part's start or end); ending in .aacockpit.xml or .xml
bool IsUserCockpitName( std::string const & name );

//! true for a full path as a player types or pastes it: "/...", "\\...", "C:\..." or "C:/..."
bool IsCockpitPath( std::string const & text );

//! the name a HUD file at path gets in the cockpit folder: its base name, each character IsUserCockpitName does not take
//! as "_", ending in .aacockpit.xml
std::string CockpitCopyName( std::string const & path );

//! copies the HUD file at path (a file, not a link, of 1 to cockpitBytesMax bytes) into folder as CockpitCopyName, or
//! with -2, -3 ... before the ending when a file with other content has that name; a file there with the same content
//! is used as it is. name: the file's name in folder. False if path is no such file or the copy fails
bool CopyCockpitIn( std::string const & path, std::string const & folder, std::string & name );

//! a HUD file that comes with 0.4 (Anonymous/standard-*, AATeam/, wrtlprnft/, Lucifer/sick/Playroom-*, Z-Man/), by its name
bool IsStockCockpit( std::string const & name );

//! the HUD files under a resource folder, by name: those in automatic/ first, then the others; none in included/, none
//! that come with 0.4, none over cockpitBytesMax, at most cockpitFilesMax. Sorted by name. Links to folders are not followed.
std::vector< CockpitFile > FindCockpits( std::string const & resourceFolder );

//! the HUD files under this game's cockpit folder (cockpits/ in the user data), by their path in it: every folder the
//! same, IsUserCockpitName names only, none over cockpitBytesMax, at most cockpitFilesMax, a name in another case once.
//! Sorted by name. Links to folders are not followed.
std::vector< CockpitFile > FindUserCockpits( std::string const & folder );

//! the most moviepack files the import copies, the largest file it takes, and the most bytes of all of them
int const moviepackFilesMax = 256;
long const moviepackBytesMax = 32 * 1024 * 1024;
long const moviepackBytesAllMax = 256 * 1024 * 1024;

//! the moviepack in the folders (each a moviepack/ folder; the first one's file wins, as the old game looks for them): pictures
//! and models by their path in it, folders inside too (a player's other cycles), and its settings.cfg, which comes last: with
//! it the game takes the pack as installed. None without a settings.cfg. Links to folders in it are not followed.
std::vector< MoviepackFile > FindMoviepack( std::vector< std::string > const & folders );

//! the most .cfg files the import copies, and the largest file it takes
int const configFilesMax = 64;
long const configBytesMax = 256 * 1024;

//! a .cfg file of the old versions' or this game's own config folder, by its name (settings.cfg, default.cfg, the key templates): never copied
bool IsStockConfigName( std::string const & name );

//! a name INCLUDE can take for a file the import copies: a relative path of plain parts (no part that starts with "."),
//! ending in .cfg
bool IsConfigName( std::string const & name );

//! the .cfg files named by INCLUDE or SINCLUDE in the text (a user.cfg line, an instant chat's "/console include x.cfg", a
//! .cfg file), IsConfigName names only, in order, each once
std::vector< std::string > IncludedNames( std::string const & text );

//! the player's own .cfg files in the folders: the top level of each, none that IsStockConfigName, user.cfg, autoexec.cfg or
//! user_3_1_utf8.cfg names, a name in another case once (the first folder's), none over configBytesMax
std::vector< ConfigFile > FindConfigs( std::vector< std::string > const & folders );

//! the .cfg files an INCLUDE of the old version reaches that are not in install.extraConfigs yet: named in the settings
//! (result.saved, result.unsaved) or in a .cfg file found, and those files' own INCLUDEs; looked for in
//! install.includeFolders. Names not found go to missing. At most configFilesMax files in all
void IncludedConfigs( Install const & install, Result const & result, std::vector< ConfigFile > & found, std::vector< std::string > & missing );

//! looks at one folder; false if it has no settings file
bool Inspect( std::string const & root, Install & install );

//! every old install found, newest first
std::vector< Install > Find();

//! sorts one file's lines into result
void ReadLines( std::istream & in, bool utf8, Lookup const & lookup, Result & result );

//! reads an install's settings file and autoexec.cfg files
Result Read( Install const & install, Lookup const & lookup );

//! the Lookup of the game: what a name is among this program's settings. Every function item (INCLUDE, SAY, QUIT ...) is a command.
Kind ConfigKind( std::string const & name );

//! the settings a 0.4 file (user_3_1_utf8.cfg) gets with these values when neither it nor its autoexec.cfg files have a
//! line for them: 0.4's own defaults where this game's differ, and CAMERA_GLANCE_TAKEOVER 0 (0.4's glance never ends on a
//! turn). A 0.3 file gets the same without FADEOUT_NAME_OPACITY (0.3 has no such setting).
std::vector< std::pair< std::string, std::string > > const & Defaults04();

//! adds a line for each of Defaults04 the result has no line for; a name lookup does not know is left out. from03: for a
//! 0.3 file, without the settings 0.3 does not have
void Fill04Defaults( Lookup const & lookup, Result & result, bool from03 = false );

//! the version an install's settings come from: 0.4 (Read fills Defaults04), 0.3 (Defaults04 without 0.4's own), else none
bool IsVersion04( std::string const & version );
bool IsVersion03( std::string const & version );

//! USE_CUSTOM_FONT and FONT_FILE_CUSTOM (0.4's own font file) stay only if exists finds the file FONT_FILE_CUSTOM names
//! (Latin-1, as the lines are); else the result keeps neither line (Read does it for UTF-8 installs)
void KeepCustomFontIfThere( Result & result, std::function< bool ( std::string const & path ) > const & exists );

//! the import report's note on the HUD: COCKPIT_FILE names a file this game does not have (taken gives the name
//! COCKPIT_FILE takes for it), so the standard HUD shows instead. "" if there is nothing to say
std::string ReplacedHudNote( Result const & result, std::function< std::string ( std::string const & name ) > const & taken );

//! the import report: names only
std::string Report( Install const & install, Result const & result );

//! SDL 1.2 shaped key number for a key of a saved key map: a number (0.2.8) or SCANCODE_<name> (0.4); false if none
bool KeyNumber( std::string const & name, int & keysym );

//! the camera of that version turns to the cycle model's heading (CAMERA_FOLLOW_MODEL_TURN): 0.2.9.2 and later, 0.3, 0.4
bool EasedCameraTurn( std::string const & version );

//! UTF-8 to the game's Latin-1 (other characters, overlong forms and broken sequences become '?')
std::string Latin1FromUtf8( std::string const & text );
//! the next line of a config file: it ends at LF or CR, as the game's own reading of config files does
bool NextLine( std::istream & in, std::string & line );
//! whether text has a byte below 0x20 other than a tab
bool HasControlBytes( std::string const & text );
//! the game's Latin-1 to UTF-8
std::string Utf8FromLatin1( std::string const & text );

//! the most characters a player's name shows: a room keeps a longer name only without its colours, cut to this
//! (armagetronad_server ePlayer.cpp: the name without colour codes, se_CutString( ..., 16 ) with the closing zero)
size_t const nameShownMax = 15;

//! a player's name (Latin-1, colour codes 0xRRGGBB in it) cut so that a room keeps it as it is: at most nameShownMax
//! characters that show, colour codes whole and not counted, no colour code at its end, and no piece of one at the end
//! of a name that was cut
std::string CutName( std::string const & name );

//! a line of a 0.3 or 0.4 file (user_3_1_utf8.cfg) in this game's terms: the camera numbers of START_CAM_* and ALLOW_CAM_*;
//! false for a name that means something else here
bool Map04Line( std::string & upperName, std::string & value );

//! true for a setting that is never copied, by name or by value (secrets, then machine state)
bool IsSecret( std::string const & upperName, std::string const & value );
bool IsMachineState( std::string const & upperName );

// ---- the key map after an import: the player keeps a way to the menu and keys to turn ----

//! one bind of the key map: the key (SDL 1.2 shaped number), its action's name and its player (0: a global action)
struct KeyBind
{
    int key;
    std::string action;
    int player;
};

//! true when a key turns player 1's cycle (CYCLE_TURN_LEFT or CYCLE_TURN_RIGHT)
bool HasTurnKeys( std::vector< KeyBind > const & binds );

//! no key opens the menu (INGAME_MENU): the line that makes Esc open it. Esc's own action goes; `moved` gets its name
//! ("" when Esc had none). No line ("") when a key opens the menu already
std::string MenuKeyLine( std::vector< KeyBind > const & binds, std::string & moved );

//! the key number of Esc
int const escapeKey = 27;

// ---- the way back: files of this game's own var folder that an import changes (user.cfg, autoexec.cfg) ----

//! before an import changes `file`: at the first import, a copy of it (`backup`), or the marker `absent` when it did not
//! exist. A later import keeps what the first one kept, so the undo goes back to the settings from before all of them
void KeepBefore( std::string const & file, std::string const & backup, std::string const & absent );

//! the undo: the backup back in place of `file`, or no `file` when it did not exist before (the marker, or no backup at
//! all); then the backup and the marker go
void RestoreBefore( std::string const & file, std::string const & backup, std::string const & absent );

//! true when KeepBefore kept something that RestoreBefore can go back to
bool HasBefore( std::string const & backup, std::string const & absent );

}

#endif
