// Finding and reading the settings of old Armagetron installs. This part only reads: it opens old
// files for reading and hands back lines. It never writes to an old folder and never passes a secret on. The game
// side (tron/gSettingsImport.cpp) applies the lines.
#ifndef ArmageTron_tSettingsImport_H
#define ArmageTron_tSettingsImport_H

#include <functional>
#include <istream>
#include <string>
#include <vector>

namespace tSettingsImport
{

//! one old user folder
struct Install
{
    std::string root;                   //!< the folder
    std::string file;                   //!< its settings file: the newest of var/user.cfg, config/user_3_1_utf8.cfg, user.cfg
    bool utf8 = false;                  //!< the file is UTF-8 (user_3_1_utf8.cfg), the game's text is Latin-1
    std::vector< std::string > autoexecs; //!< its autoexec.cfg files, read after the settings file
    std::vector< std::string > extraConfigs; //!< the player's own .cfg files in var/ (camera files and the like), copied, never run
    std::vector< std::string > textures; //!< the program folder's textures a player changes (cycle, walls, floor), Windows 0.2.8 only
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
};

//! the folders old versions use on this system; depends on APPDATA or HOME
std::vector< std::string > KnownRoots();

//! the texture names the import copies from an old program folder
std::vector< std::string > const & TextureNames();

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

//! the import report: names only
std::string Report( Install const & install, Result const & result );

//! SDL 1.2 shaped key number for a key of a saved key map: a number (0.2.8) or SCANCODE_<name> (0.4); false if none
bool KeyNumber( std::string const & name, int & keysym );

//! the camera of that version turns to the cycle model's heading (CAMERA_FOLLOW_MODEL_TURN): 0.2.9.2 and later, 0.3, 0.4
bool EasedCameraTurn( std::string const & version );

//! UTF-8 to the game's Latin-1 (other characters become '?')
std::string Latin1FromUtf8( std::string const & text );

//! a line of a 0.3 or 0.4 file (user_3_1_utf8.cfg) in this game's terms: the camera numbers of START_CAM_* and ALLOW_CAM_*;
//! false for a name that means something else here
bool Map04Line( std::string & upperName, std::string & value );

//! true for a setting that is never copied, by name or by value (secrets, then machine state)
bool IsSecret( std::string const & upperName, std::string const & value );
bool IsMachineState( std::string const & upperName );

}

#endif
