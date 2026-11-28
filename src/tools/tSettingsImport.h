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

//! one old user folder
struct Install
{
    std::string root;                   //!< the folder
    std::string file;                   //!< its settings file: the newest of var/user.cfg, config/user_3_1_utf8.cfg, user.cfg
    bool utf8 = false;                  //!< the file is UTF-8 (user_3_1_utf8.cfg), the game's text is Latin-1
    std::vector< std::string > autoexecs; //!< its autoexec.cfg files, read after the settings file
    std::vector< std::string > extraConfigs; //!< the player's own .cfg files in var/ (camera files and the like), copied, never run
    std::vector< std::string > textures; //!< the program folder's textures a player changes (cycle, walls, floor), Windows 0.2.8 only
    std::vector< CockpitFile > cockpits; //!< the player's own 0.4 HUD files in resource/ (FindCockpits), copied, never run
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

//! the most HUD files FindCockpits gives, and the largest file it takes
int const cockpitFilesMax = 64;
long const cockpitBytesMax = 256 * 1024;

//! a HUD file name COCKPIT_FILE can take for a file on disk: a relative path of plain parts (letters, digits, "-", "_", "+",
//! "."; no part that starts with "."), ending in .aacockpit.xml
bool IsCockpitName( std::string const & name );

//! a HUD file that comes with 0.4 (Anonymous/standard-*, AATeam/, wrtlprnft/, Lucifer/sick/Playroom-*, Z-Man/), by its name
bool IsStockCockpit( std::string const & name );

//! the HUD files under a resource folder, by name: those in automatic/ first, then the others; none in included/, none
//! that come with 0.4, none over cockpitBytesMax, at most cockpitFilesMax. Sorted by name. Links to folders are not followed.
std::vector< CockpitFile > FindCockpits( std::string const & resourceFolder );

//! the HUD files under this game's cockpit folder (cockpits/ in the user data), by their path in it: every folder the
//! same, IsCockpitName names only, none over cockpitBytesMax, at most cockpitFilesMax, a name in another case once.
//! Sorted by name. Links to folders are not followed.
std::vector< CockpitFile > FindUserCockpits( std::string const & folder );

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

//! UTF-8 to the game's Latin-1 (other characters become '?')
std::string Latin1FromUtf8( std::string const & text );
//! the game's Latin-1 to UTF-8
std::string Utf8FromLatin1( std::string const & text );

//! the most characters a player's name shows: a room keeps a longer name only without its colours, cut to this
//! (armagetronad_server ePlayer.cpp: the name without colour codes, se_CutString( ..., 16 ) with the closing zero)
size_t const nameShownMax = 15;

//! a player's name (Latin-1, colour codes 0xRRGGBB in it) cut so that a room keeps it as it is: at most nameShownMax
//! characters that show, colour codes whole and not counted, no colour code or piece of one at its end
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
