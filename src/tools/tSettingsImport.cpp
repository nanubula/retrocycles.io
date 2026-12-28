// see tSettingsImport.h
#include "tSettingsImport.h"

#include "tConfiguration.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <sstream>

#include <sys/stat.h>
#include <dirent.h>

#ifdef WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <direct.h>
#endif

namespace tSettingsImport
{

static std::string Upper( std::string text )
{
    std::transform( text.begin(), text.end(), text.begin(), []( unsigned char c ) { return static_cast< char >( std::toupper( c ) ); } );
    return text;
}

static std::string Lower( std::string text )
{
    std::transform( text.begin(), text.end(), text.begin(), []( unsigned char c ) { return static_cast< char >( std::tolower( c ) ); } );
    return text;
}

static bool StartsWith( std::string const & text, char const * start )
{
    return text.compare( 0, std::strlen( start ), start ) == 0;
}

static bool EndsWith( std::string const & text, char const * end )
{
    size_t const n = std::strlen( end );
    return text.size() >= n && text.compare( text.size() - n, n, end ) == 0;
}

bool IsSecret( std::string const & upperName, std::string const & value )
{
    // PASSWORD (the saved logins), ADMIN_PASS and whatever a fork calls theirs
    static char const * const words[] = { "PASS", "SECRET", "TOKEN", "CREDENTIAL", "COOKIE", "SESSION", 0 };
    for ( char const * const * word = words; *word; ++word )
        if ( upperName.find( *word ) != std::string::npos )
            return true;

    // an instant chat line that logs in, for example
    std::string const low = Lower( value );
    return low.find( "/login" ) != std::string::npos || low.find( "/admin" ) != std::string::npos;
}

bool IsMachineState( std::string const & name )
{
    // Screen state, the old install's driver, and what would fight this game's own choices. TEXT_OUT and
    // CONSOLE_COLUMNS: a saved value can hide all text (0 is "no text" and "cram nothing", depending on the version).
    // fullscreen's display and refresh rate (0.4) are the player's choice; their ARMAGETRON_LAST_ pair is the game's state
    if ( name == "ARMAGETRON_DISPLAY_INDEX" || name == "ARMAGETRON_REFRESH_RATE" )
        return false;
    static char const * const names[] = {
        "FAILED_ATTEMPTS", "FIRST_USE", "FULLSCREEN", "COLORDEPTH", "ZDEPTH", "CHECK_ERRORS", "USE_SDL", "USE_DIRECTX",
        "SOFTWARE_RENDERER", "USE_DISPLAYLISTS", "SWAP_MODE", "ZTRICK", "SAVED_IN_VERSION", "TEXT_OUT", "CONSOLE_COLUMNS",
        "MOVIEPACK", "SERVER_NAME", "SERVER_IP", "SERVER_DNS", "SERVER_PORT", "CLIENT_PORT",
        "TALK_TO_MASTER", "BROWSER_QUALITY", "MAX_FPS", "SOUND_BUFFER_SHIFT", "SOUND_BUFFER_SIZE", 0 };
    for ( char const * const * one = names; *one; ++one )
        if ( name == *one )
            return true;
    static char const * const prefixes[] = {
        "ARMAGETRON_", "LAST_", "GL_", "CUSTOM_SCREEN", "CHOSEN_", "NATIVE_", "BOOKMARK__MASTER", "AUTHORITY_",
        "HASH_METHOD", 0 };
    for ( char const * const * one = prefixes; *one; ++one )
        if ( StartsWith( name, *one ) )
            return true;
    return EndsWith( name, "_LAST" );
}

bool KeyNumber( std::string const & name, int & keysym )
{
    static int const keyLimit = 337; // SDLK_NEWLAST: the game's key map has this many entries

    if ( !name.empty() && std::isdigit( static_cast< unsigned char >( name[0] ) ) )
    {
        keysym = std::atoi( name.c_str() );
        return keysym >= 0 && keysym < keyLimit;
    }
    if ( !StartsWith( name, "SCANCODE_" ) )
        return false;

    std::string const key = name.substr( 9 );
    if ( key.size() == 1 )
    {
        unsigned char const c = key[0];
        if ( std::isalpha( c ) )
        {
            keysym = std::tolower( c );
            return true;
        }
        if ( std::isdigit( c ) || std::strchr( "`-=[]\\;',./", c ) )
        {
            keysym = c;
            return true;
        }
        return false;
    }
    if ( key.size() >= 2 && key.size() <= 3 && key[0] == 'F' && std::isdigit( static_cast< unsigned char >( key[1] ) ) )
    {
        int const n = std::atoi( key.c_str() + 1 );
        if ( n >= 1 && n <= 15 )
        {
            keysym = 281 + n;
            return true;
        }
        return false;
    }

    // SDL 1.2's numbers, which the game's key map keeps
    static std::map< std::string, int > const keys = {
        { "RETURN", 13 }, { "ESCAPE", 27 }, { "BACKSPACE", 8 }, { "TAB", 9 }, { "SPACE", 32 }, { "DELETE", 127 },
        { "UP", 273 }, { "DOWN", 274 }, { "RIGHT", 275 }, { "LEFT", 276 }, { "INSERT", 277 }, { "HOME", 278 },
        { "END", 279 }, { "PAGEUP", 280 }, { "PAGEDOWN", 281 }, { "NUMLOCKCLEAR", 300 }, { "CAPSLOCK", 301 },
        { "SCROLLLOCK", 302 }, { "RSHIFT", 303 }, { "LSHIFT", 304 }, { "RCTRL", 305 }, { "LCTRL", 306 },
        { "RALT", 307 }, { "LALT", 308 }, { "RGUI", 309 }, { "LGUI", 310 }, { "PAUSE", 19 }, { "PRINTSCREEN", 316 },
        { "KP_0", 256 }, { "KP_1", 257 }, { "KP_2", 258 }, { "KP_3", 259 }, { "KP_4", 260 }, { "KP_5", 261 },
        { "KP_6", 262 }, { "KP_7", 263 }, { "KP_8", 264 }, { "KP_9", 265 }, { "KP_PERIOD", 266 }, { "KP_DIVIDE", 267 },
        { "KP_MULTIPLY", 268 }, { "KP_MINUS", 269 }, { "KP_PLUS", 270 }, { "KP_ENTER", 271 }, { "KP_EQUALS", 272 } };
    auto const found = keys.find( key );
    if ( found == keys.end() )
        return false;
    keysym = found->second;
    return true;
}

std::string Latin1FromUtf8( std::string const & text )
{
    std::string out;
    out.reserve( text.size() );
    for ( size_t i = 0; i < text.size(); )
    {
        unsigned char const c = text[i];
        if ( c < 0x80 )
        {
            out += static_cast< char >( c );
            ++i;
            continue;
        }
        // a sequence takes only the continuation bytes that follow; C0 and C1 would encode ASCII again (overlong)
        size_t const length = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
        size_t taken = 1;
        while ( taken < length && i + taken < text.size() && ( static_cast< unsigned char >( text[i + taken] ) & 0xC0 ) == 0x80 )
            ++taken;
        if ( length == 2 && taken == 2 && c >= 0xC2 && c <= 0xC3 )
            out += static_cast< char >( ( ( c & 0x03 ) << 6 ) | ( text[i + 1] & 0x3F ) );
        else
            out += '?';
        i += taken;
    }
    return out;
}

std::string Utf8FromLatin1( std::string const & text )
{
    std::string out;
    out.reserve( text.size() );
    for ( unsigned char const c : text )
    {
        if ( c < 0x80 )
            out += static_cast< char >( c );
        else
        {
            out += static_cast< char >( 0xC0 | ( c >> 6 ) );
            out += static_cast< char >( 0x80 | ( c & 0x3F ) );
        }
    }
    return out;
}

// a name to put in a report: anything else in that place might be a piece of a value
static bool LooksLikeName( std::string const & name )
{
    if ( name.empty() || name.size() > 64 )
        return false;
    for ( unsigned char c : name )
        if ( !std::isupper( c ) && !std::isdigit( c ) && c != '_' )
            return false;
    return true;
}

static void Note( std::vector< std::string > & list, std::string const & name )
{
    if ( std::find( list.begin(), list.end(), name ) == list.end() )
        list.push_back( name );
}

// 0.3 and 0.4 number the cameras with the mer camera at 5, before the server custom camera; here it is 7, after the
// internal smart camera. START_CAM_<player> holds a number, ALLOW_CAM_<player>_<camera> has one in its name.
static int Camera04( int camera )
{
    switch ( camera )
    {
    case 5: return 7; // mer
    case 6: return 5; // server custom
    case 7: return 6; // smart internal
    default: return camera;
    }
}

bool Map04Line( std::string & name, std::string & value )
{
    if ( name == "CAMERA_GLANCE_SNAP" )
        return false; // a number in 0.4, a switch here
    if ( StartsWith( name, "START_CAM_" ) )
    {
        std::istringstream in( value );
        int camera = 0;
        if ( in >> camera )
        {
            std::ostringstream out;
            out << Camera04( camera );
            value = out.str();
        }
        return true;
    }
    if ( StartsWith( name, "ALLOW_CAM_" ) )
    {
        size_t const last = name.find_last_of( '_' );
        if ( last != std::string::npos && last + 1 < name.size() && last > 10 )
        {
            int const camera = std::atoi( name.c_str() + last + 1 );
            std::ostringstream out;
            out << name.substr( 0, last + 1 ) << Camera04( camera );
            name = out.str();
        }
        return true;
    }
    return true;
}

static void ReadKeyLine( std::string const & rest, Result & result, std::string const & line )
{
    std::istringstream in( rest );
    std::string key, word;
    in >> key >> word;
    if ( key.empty() || key[0] == '-' )
        return; // "KEYBOARD -1": an empty key map

    int keysym = 0;
    if ( word != "PLAYER_BIND" || !KeyNumber( key, keysym ) )
    {
        // old key names are short and plain; the line itself stays out of the report
        Note( result.badKeys, key.size() <= 32 ? key : std::string( "?" ) );
        return;
    }
    std::string binding;
    std::getline( in, binding );
    std::ostringstream out;
    out << "KEYBOARD " << keysym << " PLAYER_BIND" << binding;
    result.saved.push_back( out.str() );
    ++result.keys;
    (void)line;
}

bool NextLine( std::istream & in, std::string & line )
{
    line.clear();
    bool any = false;
    for ( int c = in.get(); c != EOF; c = in.get() )
    {
        any = true;
        if ( c == '\n' || c == '\r' )
            return true;
        line += static_cast< char >( c );
    }
    return any;
}

bool HasControlBytes( std::string const & text )
{
    for ( unsigned char const c : text )
        if ( c < 0x20 && c != '\t' )
            return true;
    return false;
}

void ReadLines( std::istream & in, bool utf8, Lookup const & lookup, Result & result )
{
    std::string line;
    while ( NextLine( in, line ) )
    {
        size_t const start = line.find_first_not_of( " \t" );
        if ( start == std::string::npos || line[start] == '#' )
            continue;
        if ( utf8 )
            line = Latin1FromUtf8( line );
        // a name or value with a control character is no setting the game wrote
        if ( HasControlBytes( line ) )
        {
            ++result.otherLines;
            continue;
        }

        size_t const end = line.find_first_of( " \t", start );
        std::string name = Upper( line.substr( start, end == std::string::npos ? std::string::npos : end - start ) );
        size_t const valueStart = end == std::string::npos ? std::string::npos : line.find_first_not_of( " \t", end );
        std::string value = valueStart == std::string::npos ? std::string() : line.substr( valueStart );

        if ( !LooksLikeName( name ) )
        {
            ++result.otherLines;
            continue;
        }
        if ( IsSecret( name, value ) )
        {
            Note( result.secrets, name );
            continue;
        }
        if ( name == "KEYBOARD" )
        {
            ReadKeyLine( value, result, line );
            continue;
        }
        if ( IsMachineState( name ) )
        {
            if ( name == "MOVIEPACK" )
                result.moviepack = value;
            Note( result.machine, name );
            continue;
        }
        if ( utf8 && !Map04Line( name, value ) )
        {
            Note( result.unknown, name );
            continue;
        }
        // 0.4's default own engine volume: this game's mix is another, its own default stays
        if ( utf8 && name == "SOUND_SELF_FACTOR" )
        {
            char * end = 0;
            double const factor = std::strtod( value.c_str(), &end );
            if ( end != value.c_str() && factor > 0.25 - 1e-6 && factor < 0.25 + 1e-6 )
            {
                result.selfVolumeDefault = true;
                continue;
            }
        }
        // the old games' stock is 10 sources, and a player of 0.2.8 can have 2 (often with the sound off): this game's
        // own number stays (soundSourcesLeast)
        if ( name == "SOUND_SOURCES" )
        {
            char * end = 0;
            long const sources = std::strtol( value.c_str(), &end, 10 );
            if ( end == value.c_str() || sources < soundSourcesLeast )
            {
                result.fewSoundSources = true;
                continue;
            }
        }

        // a player's name as a room keeps it: a longer one would end in a colour code cut in two
        if ( name.size() == 8 && name.compare( 0, 7, "PLAYER_" ) == 0 && name[7] >= '1' && name[7] <= '4' )
            value = CutName( value );

        switch ( lookup( name ) )
        {
        case Kind_Saved:
            result.saved.push_back( name + " " + value );
            break;
        case Kind_Unsaved:
            result.unsaved.push_back( name + " " + value );
            break;
        case Kind_Command:
            Note( result.commands, name );
            break;
        case Kind_Unknown:
            // a stray word may be a piece of a value: only what looks like a setting's name gets named
            if ( name.find( '_' ) != std::string::npos )
                Note( result.unknown, name );
            else
                ++result.otherLines;
            break;
        }
    }
}

static bool IsFile( std::string const & path )
{
    struct stat info;
    return stat( path.c_str(), &info ) == 0 && !( info.st_mode & S_IFDIR );
}

// a font file as the font code opens it: the Latin-1 bytes on Windows (the system's code page), UTF-8 elsewhere
static bool IsFontFile( std::string const & latin1 )
{
#ifdef WIN32
    return IsFile( latin1 );
#else
    return IsFile( Utf8FromLatin1( latin1 ) );
#endif
}

bool IsVersion04( std::string const & version )
{
    return StartsWith( version, "0.4" );
}

bool IsVersion03( std::string const & version )
{
    return StartsWith( version, "0.3" );
}

Result Read( Install const & install, Lookup const & lookup )
{
    Result result;
    {
        std::ifstream in( install.file.c_str(), std::ios::in | std::ios::binary );
        ReadLines( in, install.utf8, lookup, result );
    }
    for ( std::string const & file : install.autoexecs )
    {
        std::ifstream in( file.c_str(), std::ios::in | std::ios::binary );
        // the autoexec.cfg files of user_3_1_utf8.cfg's versions are UTF-8 too
        ReadLines( in, install.utf8, lookup, result );
    }
    // on or off belongs to the pack: without one the setting says nothing about this game
    if ( !install.moviepack.empty() && !result.moviepack.empty() && lookup( "MOVIEPACK" ) == Kind_Saved )
    {
        result.saved.push_back( "MOVIEPACK " + result.moviepack );
        result.machine.erase( std::remove( result.machine.begin(), result.machine.end(), std::string( "MOVIEPACK" ) ), result.machine.end() );
    }
    if ( install.utf8 )
    {
        if ( IsVersion04( install.version ) || IsVersion03( install.version ) )
            Fill04Defaults( lookup, result, IsVersion03( install.version ) );
        KeepCustomFontIfThere( result, IsFontFile );
    }
    return result;
}

std::vector< std::pair< std::string, std::string > > const & Defaults04()
{
    static std::vector< std::pair< std::string, std::string > > const defaults = {
        { "CAMERA_GLANCE_MODE", "2" },
        { "CAMERA_GLANCE_TAKEOVER", "0" },
        { "DISPLAY_COLORED_NAMES_OVER_CYCLES", "1" },
        { "FADEOUT_NAME_OPACITY", "0.75" },
        { "ENABLE_NAME_HILIGHTING", "1" },
        { "FONT_TYPE", "3" },
    };
    return defaults;
}

// the name of a "NAME value" line
static std::string LineName( std::string const & line )
{
    return line.substr( 0, line.find( ' ' ) );
}

void KeepCustomFontIfThere( Result & result, std::function< bool ( std::string const & path ) > const & exists )
{
    std::string path;
    bool found = false;
    for ( std::vector< std::string > const * lines : { &result.saved, &result.unsaved } )
        for ( std::string const & line : *lines )
            if ( LineName( line ) == "FONT_FILE_CUSTOM" )
            {
                // the lines are "NAME value"
                path = line.size() > 17 ? line.substr( 17 ) : std::string();
                found = true;
            }
    if ( found && !path.empty() && exists( path ) )
        return;
    for ( std::vector< std::string > * lines : { &result.saved, &result.unsaved } )
        lines->erase( std::remove_if( lines->begin(), lines->end(), []( std::string const & line )
            {
                std::string const name = LineName( line );
                return name == "FONT_FILE_CUSTOM" || name == "USE_CUSTOM_FONT";
            } ), lines->end() );
}

std::string ReplacedHudNote( Result const & result, std::function< std::string ( std::string const & name ) > const & taken )
{
    std::string name;
    for ( std::vector< std::string > const * lines : { &result.saved, &result.unsaved } )
        for ( std::string const & line : *lines )
            if ( LineName( line ) == "COCKPIT_FILE" )
                name = line.size() > 13 ? line.substr( 13 ) : std::string();
    if ( name.empty() || Lower( taken( name ) ) == Lower( name ) )
        return std::string();
    return "The HUD file " + name + " is not in this game. The standard HUD replaces it.\n";
}

void Fill04Defaults( Lookup const & lookup, Result & result, bool from03 )
{
    for ( auto const & setting : Defaults04() )
    {
        // names fade by opacity since 0.4
        if ( from03 && setting.first == "FADEOUT_NAME_OPACITY" )
            continue;
        bool there = false;
        for ( std::vector< std::string > const * lines : { &result.saved, &result.unsaved } )
            for ( std::string const & line : *lines )
                there = there || LineName( line ) == setting.first;
        if ( there )
            continue;
        std::string const line = setting.first + " " + setting.second;
        switch ( lookup( setting.first ) )
        {
        case Kind_Saved:
            result.saved.push_back( line );
            break;
        case Kind_Unsaved:
            result.unsaved.push_back( line );
            break;
        default:
            break;
        }
    }
}

Kind ConfigKind( std::string const & name )
{
    tConfItemBase::tConfItemMap const & items = tConfItemBase::GetConfItemMap();
    auto const found = items.find( tString( name.c_str() ) );
    if ( found == items.end() )
        return Kind_Unknown;
    tConfItemBase * const item = found->second;
    // a function item keeps CanSave() true, but it holds no value: it runs
    if ( !item->CanSave() || dynamic_cast< tConfItemFunc * >( item ) )
        return Kind_Command;
    return item->Save() ? Kind_Saved : Kind_Unsaved;
}

static long long FileTime( std::string const & path )
{
    struct stat info;
    if ( stat( path.c_str(), &info ) != 0 )
        return 0;
    return static_cast< long long >( info.st_mtime );
}

static std::string FileName( std::string const & path )
{
    size_t const slash = path.find_last_of( "/\\" );
    return slash == std::string::npos ? path : path.substr( slash + 1 );
}

std::vector< std::string > const & TextureNames()
{
    // the cycle, its trail, the floor and the rim: what players change; fonts, sky and the rest stay this game's
    static std::vector< std::string > const names = { "cycle_body.png", "cycle_wheel.png", "dir_wall.png", "floor.png", "rim_wall.png" };
    return names;
}

static std::string StripColors( std::string const & text )
{
    std::string out;
    for ( size_t i = 0; i < text.size(); ++i )
    {
        if ( text.compare( i, 2, "0x" ) == 0 && i + 8 <= text.size() )
        {
            i += 7;
            continue;
        }
        out += text[i];
    }
    return out;
}

// the first value of a setting in a file, for the list of installs
static std::string FirstValue( Install const & install, char const * wanted )
{
    std::ifstream in( install.file.c_str(), std::ios::in | std::ios::binary );
    std::string line;
    size_t const wantedLength = std::strlen( wanted );
    while ( NextLine( in, line ) )
    {
        size_t const start = line.find_first_not_of( " \t" );
        if ( start == std::string::npos || line.compare( start, wantedLength, wanted ) != 0 || HasControlBytes( line ) )
            continue;
        size_t const value = line.find_first_not_of( " \t", start + wantedLength );
        if ( start + wantedLength < line.size() && value != std::string::npos && value > start + wantedLength )
            return install.utf8 ? Latin1FromUtf8( line.substr( value ) ) : line.substr( value );
    }
    return std::string();
}

// a character a part of a HUD file name may hold; own: a name of this game's cockpit folder
static bool IsCockpitNameChar( unsigned char c, bool own )
{
    return std::isalnum( c ) || c == '-' || c == '_' || c == '+' || c == '.' || ( own && ( c == ' ' || c == '(' || c == ')' ) );
}

static bool IsCockpitName( std::string const & name, bool own )
{
    static char const * const end = ".aacockpit.xml";
    std::string const lower = Lower( name );
    bool const ending = EndsWith( lower, end ) ? name.size() > std::strlen( end ) : own && EndsWith( lower, ".xml" ) && name.size() > 4;
    if ( name.size() > 160 || !ending )
        return false;
    size_t start = 0;
    while ( start <= name.size() )
    {
        size_t slash = name.find( '/', start );
        if ( slash == std::string::npos )
            slash = name.size();
        // an empty part, or one that starts with a dot ("..", ".hidden")
        if ( slash == start || name[start] == '.' )
            return false;
        if ( name[start] == ' ' || name[slash - 1] == ' ' )
            return false;
        for ( size_t i = start; i < slash; ++i )
            if ( !IsCockpitNameChar( name[i], own ) )
                return false;
        start = slash + 1;
    }
    return true;
}

bool IsCockpitName( std::string const & name )
{
    return IsCockpitName( name, false );
}

bool IsUserCockpitName( std::string const & name )
{
    return IsCockpitName( name, true );
}

bool IsStockCockpit( std::string const & name )
{
    // 0.4's resource/proto/AATeam and its build's resource/included
    static char const * const starts[] = { "anonymous/standard-", "aateam/", "wrtlprnft/", "lucifer/sick/playroom-", "z-man/", 0 };
    std::string const lower = Lower( name );
    for ( char const * const * start = starts; *start; ++start )
        if ( StartsWith( lower, *start ) )
            return true;
    return false;
}

static bool IsFolder( std::string const & path )
{
    struct stat info;
    return stat( path.c_str(), &info ) == 0 && S_ISDIR( info.st_mode );
}

// a link (a symbolic link; on Windows any reparse point: links and junctions)
static bool IsLink( std::string const & path )
{
#ifdef WIN32
    DWORD const attributes = GetFileAttributesA( path.c_str() );
    return attributes != INVALID_FILE_ATTRIBUTES && ( attributes & FILE_ATTRIBUTE_REPARSE_POINT );
#else
    struct stat info;
    return lstat( path.c_str(), &info ) == 0 && S_ISLNK( info.st_mode );
#endif
}

static long FileSize( std::string const & path )
{
    struct stat info;
    if ( stat( path.c_str(), &info ) != 0 || !S_ISREG( info.st_mode ) )
        return -1;
    return static_cast< long >( info.st_size );
}

// the HUD files in folder and its folders; prefix is folder's part of their names. resource: a 0.4 resource folder
// (automatic/ and included/ are its own parts, and the files that come with 0.4 are left out)
static void AddCockpits( std::string const & folder, std::string const & prefix, int depth, bool resource, std::vector< CockpitFile > & found )
{
    DIR * dir = opendir( folder.c_str() );
    if ( !dir )
        return;
    std::vector< std::string > names;
    while ( dirent * entry = readdir( dir ) )
        names.push_back( entry->d_name );
    closedir( dir );
    std::sort( names.begin(), names.end() );

    for ( std::string const & entry : names )
    {
        if ( entry.empty() || entry[0] == '.' || int( found.size() ) >= cockpitFilesMax )
            continue;
        // the resource folder's own parts: automatic/ is read first, included/ holds the game's files
        if ( resource && prefix.empty() && depth == 0 && ( Lower( entry ) == "automatic" || Lower( entry ) == "included" ) )
            continue;
        std::string const path = folder + "/" + entry, name = prefix + entry;
        if ( IsFolder( path ) )
        {
            if ( depth < 6 && !IsLink( path ) )
                AddCockpits( path, name + "/", depth + 1, resource, found );
            continue;
        }
        if ( resource ? !IsCockpitName( name ) || IsStockCockpit( name ) : !IsUserCockpitName( name ) )
            continue;
        long const size = FileSize( path );
        if ( size <= 0 || size > cockpitBytesMax )
            continue;
        std::string const lower = Lower( name );
        bool known = false;
        for ( CockpitFile const & file : found )
            if ( Lower( file.name ) == lower )
                known = true;
        if ( known )
            continue;
        CockpitFile file;
        file.from = path;
        file.name = name;
        found.push_back( file );
    }
}

std::vector< CockpitFile > FindCockpits( std::string const & resourceFolder )
{
    std::vector< CockpitFile > found;
    // 0.4 looks in resource/automatic before resource/ (tPathResource::Paths)
    AddCockpits( resourceFolder + "/automatic", std::string(), 1, true, found );
    AddCockpits( resourceFolder, std::string(), 0, true, found );
    std::sort( found.begin(), found.end(), []( CockpitFile const & a, CockpitFile const & b ) { return a.name < b.name; } );
    return found;
}

std::vector< CockpitFile > FindUserCockpits( std::string const & folder )
{
    std::vector< CockpitFile > found;
    AddCockpits( folder, std::string(), 0, false, found );
    std::sort( found.begin(), found.end(), []( CockpitFile const & a, CockpitFile const & b ) { return a.name < b.name; } );
    return found;
}

static std::string FileText( std::string const & path );

// a picture or a model of a moviepack, by its name
static bool IsMoviepackName( std::string const & entry )
{
    std::string const lower = Lower( entry );
    for ( char const * ending : { ".png", ".jpg", ".jpeg", ".ase", ".mod" } )
        if ( EndsWith( lower, ending ) )
            return true;
    return false;
}

// the files in folder, then those in its folders (the limits then leave out a player's spare files, not the pack's own)
static void AddMoviepack( std::string const & folder, std::string const & prefix, int depth, long & bytes, std::vector< MoviepackFile > & found )
{
    DIR * dir = opendir( folder.c_str() );
    if ( !dir )
        return;
    std::vector< std::string > names, folders;
    while ( dirent * entry = readdir( dir ) )
        names.push_back( entry->d_name );
    closedir( dir );
    std::sort( names.begin(), names.end() );

    for ( std::string const & entry : names )
    {
        // the undo list has one path a line
        if ( entry.empty() || entry[0] == '.' || HasControlBytes( entry ) )
            continue;
        std::string const path = folder + "/" + entry, name = prefix + entry;
        if ( IsFolder( path ) )
        {
            if ( depth < 3 && !IsLink( path ) )
                folders.push_back( entry );
            continue;
        }
        if ( !IsMoviepackName( entry ) || int( found.size() ) >= moviepackFilesMax )
            continue;
        long const size = FileSize( path );
        if ( size <= 0 || size > moviepackBytesMax || size > moviepackBytesAllMax - bytes )
            continue;
        std::string const lower = Lower( name );
        if ( std::any_of( found.begin(), found.end(), [&]( MoviepackFile const & file ) { return Lower( file.name ) == lower; } ) )
            continue;
        bytes += size;
        MoviepackFile file;
        file.from = path;
        file.name = name;
        found.push_back( file );
    }
    for ( std::string const & entry : folders )
        AddMoviepack( folder + "/" + entry, prefix + entry + "/", depth + 1, bytes, found );
}

std::vector< MoviepackFile > FindMoviepack( std::vector< std::string > const & folders )
{
    std::vector< MoviepackFile > found;
    MoviepackFile settings;
    settings.name = "settings.cfg";
    for ( std::string const & folder : folders )
    {
        // an empty one counts: the game only looks if it is there
        long const size = FileSize( folder + "/settings.cfg" );
        if ( settings.from.empty() && size >= 0 && size <= configBytesMax )
            settings.from = folder + "/settings.cfg";
    }
    if ( settings.from.empty() )
        return found;

    long bytes = 0;
    for ( std::string const & folder : folders )
        AddMoviepack( folder, std::string(), 0, bytes, found );
    found.push_back( settings );
    return found;
}

bool IsCockpitPath( std::string const & text )
{
    if ( !text.empty() && ( text[0] == '/' || text[0] == '\\' ) )
        return true;
    return text.size() >= 3 && std::isalpha( static_cast< unsigned char >( text[0] ) ) && text[1] == ':' && ( text[2] == '/' || text[2] == '\\' );
}

std::string CockpitCopyName( std::string const & path )
{
    static char const * const end = ".aacockpit.xml";
    std::string stem = FileName( path );
    std::string const lower = Lower( stem );
    if ( EndsWith( lower, end ) )
        stem.resize( stem.size() - std::strlen( end ) );
    else if ( EndsWith( lower, ".xml" ) )
        stem.resize( stem.size() - 4 );
    for ( char & c : stem )
        if ( !IsCockpitNameChar( c, true ) )
            c = '_';
    size_t const start = stem.find_first_not_of( ". " );
    stem = start == std::string::npos ? std::string() : stem.substr( start );
    // room for the ending and a "-99"
    if ( stem.size() > 120 )
        stem.resize( 120 );
    size_t const last = stem.find_last_not_of( ' ' );
    stem.resize( last == std::string::npos ? 0 : last + 1 );
    if ( stem.empty() )
        stem = "hud";
    return stem + end;
}

bool CopyCockpitIn( std::string const & path, std::string const & folder, std::string & name )
{
    if ( folder.empty() || IsLink( path ) )
        return false;
    long const size = FileSize( path );
    if ( size <= 0 || size > cockpitBytesMax )
        return false;
    std::string text;
    {
        std::ifstream in( path.c_str(), std::ios::in | std::ios::binary );
        if ( !in.good() )
            return false;
        std::vector< char > buffer( cockpitBytesMax + 1 );
        in.read( buffer.data(), static_cast< std::streamsize >( buffer.size() ) );
        std::streamsize const got = in.gcount();
        if ( got <= 0 || got > cockpitBytesMax )
            return false;
        text.assign( buffer.data(), static_cast< size_t >( got ) );
    }

    size_t const slash = folder.find_last_of( "/\\" );
    for ( std::string const & make : { slash == std::string::npos ? std::string() : folder.substr( 0, slash ), folder } )
        if ( !make.empty() )
        {
#ifdef WIN32
            _mkdir( make.c_str() );
#else
            mkdir( make.c_str(), 0755 );
#endif
        }
    if ( !IsFolder( folder ) || IsLink( folder ) )
        return false;
    // the names there in any case: foo and FOO are one HUD for COCKPIT_FILE
    std::map< std::string, std::string > there;
    for ( CockpitFile const & file : FindUserCockpits( folder ) )
        there[ Lower( file.name ) ] = file.name;

    std::string const first = CockpitCopyName( path );
    std::string const stem = first.substr( 0, first.size() - std::strlen( ".aacockpit.xml" ) );
    for ( int n = 1; n < 100; ++n )
    {
        std::string const candidate = n == 1 ? first : stem + "-" + std::to_string( n ) + ".aacockpit.xml";
        auto const listed = there.find( Lower( candidate ) );
        std::string const on = folder + "/" + ( listed == there.end() ? candidate : listed->second );
        if ( listed != there.end() || IsLink( on ) || IsFile( on ) || IsFolder( on ) )
        {
            if ( !IsLink( on ) && FileSize( on ) == size && FileText( on ) == text )
            {
                name = listed == there.end() ? candidate : listed->second;
                return true;
            }
            continue;
        }
        std::ofstream out( on.c_str(), std::ios::out | std::ios::binary );
        out.write( text.data(), static_cast< std::streamsize >( text.size() ) );
        out.close();
        if ( !out.good() )
        {
            std::remove( on.c_str() );
            return false;
        }
        name = candidate;
        return true;
    }
    return false;
}

bool IsStockConfigName( std::string const & name )
{
    // what the old versions' config folder holds (0.2.8, 0.2.9, 0.4), and what this game's has
    static char const * const names[] = { "settings.cfg", "settings_dedicated.cfg", "settings_authentication.cfg",
                                          "settings_visual.cfg", "default.cfg", "aiplayers.cfg", "autoexec.cfg", "user.cfg",
                                          "user_3_1_utf8.cfg", "classic.cfg", "desktop.cfg", "browser_keys.cfg",
                                          "browser_user.cfg", "keys_cursor.cfg", "keys_cursor_single.cfg", "keys_twohand.cfg",
                                          "keys_wasd.cfg", "keys_x.cfg", "keys_zqsd.cfg", "page_settings.cfg", 0 };
    std::string const lower = Lower( name );
    for ( char const * const * stock = names; *stock; ++stock )
        if ( lower == *stock )
            return true;
    return false;
}

bool IsConfigName( std::string const & name )
{
    if ( name.size() > 160 || !EndsWith( Lower( name ), ".cfg" ) || name.size() == 4 )
        return false;
    size_t start = 0;
    while ( start <= name.size() )
    {
        size_t slash = name.find( '/', start );
        if ( slash == std::string::npos )
            slash = name.size();
        // an empty part, or one that starts with a dot ("..", ".hidden")
        if ( slash == start || name[start] == '.' )
            return false;
        for ( size_t i = start; i < slash; ++i )
        {
            unsigned char const c = name[i];
            if ( !std::isalnum( c ) && c != '-' && c != '_' && c != '+' && c != '.' && c != ' ' )
                return false;
        }
        start = slash + 1;
    }
    return true;
}

std::vector< std::string > IncludedNames( std::string const & text )
{
    // user.cfg escapes the spaces of a value ("/console\ include\ Sanity.cfg"); 0.2.8 writes them as they are
    std::string plain;
    for ( size_t i = 0; i < text.size(); ++i )
    {
        if ( text[i] == '\\' && i + 1 < text.size() )
            ++i;
        plain += text[i];
    }
    std::vector< std::string > names;
    std::istringstream in( plain );
    std::string word, last;
    while ( in >> word )
    {
        std::string const before = Lower( last );
        last = word;
        // "INCLUDE x.cfg" as a line; "/console include x.cfg" in an instant chat
        if ( before != "include" && before != "sinclude" && before != "/include" )
            continue;
        if ( IsConfigName( word ) && std::find( names.begin(), names.end(), word ) == names.end() )
            names.push_back( word );
    }
    return names;
}

std::vector< ConfigFile > FindConfigs( std::vector< std::string > const & folders )
{
    std::vector< ConfigFile > found;
    for ( std::string const & folder : folders )
    {
        DIR * dir = opendir( folder.c_str() );
        if ( !dir )
            continue;
        std::vector< std::string > names;
        while ( dirent * entry = readdir( dir ) )
            names.push_back( entry->d_name );
        closedir( dir );
        std::sort( names.begin(), names.end() );
        for ( std::string const & name : names )
        {
            if ( int( found.size() ) >= configFilesMax )
                return found;
            if ( !IsConfigName( name ) || IsStockConfigName( name ) )
                continue;
            long const size = FileSize( folder + "/" + name );
            if ( size < 0 || size > configBytesMax )
                continue;
            bool known = false;
            for ( ConfigFile const & file : found )
                known = known || Lower( file.name ) == Lower( name );
            if ( known )
                continue;
            ConfigFile file;
            file.from = folder + "/" + name;
            file.name = name;
            found.push_back( file );
        }
    }
    return found;
}

static std::string FileText( std::string const & path )
{
    std::ifstream in( path.c_str(), std::ios::in | std::ios::binary );
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

// the quoted strings of a line of a Steam .vdf or .acf file, with their \\ and \" escapes undone
static std::vector< std::string > VdfStrings( std::string const & line )
{
    std::vector< std::string > strings;
    std::size_t i = 0;
    while ( ( i = line.find( '"', i ) ) != std::string::npos )
    {
        std::string text;
        ++i;
        while ( i < line.size() && line[i] != '"' )
        {
            if ( line[i] == '\\' && i + 1 < line.size() )
                ++i;
            text += line[i++];
        }
        if ( i >= line.size() )
            break;
        ++i;
        strings.push_back( text );
    }
    return strings;
}

std::vector< std::string > SteamLibraries( std::string const & vdf )
{
    std::vector< std::string > libraries;
    std::istringstream in( vdf );
    std::string line;
    int depth = 0;
    while ( std::getline( in, line ) )
    {
        // Steam writes each { and } on a line of its own
        std::size_t const first = line.find_first_not_of( " \t\r" );
        if ( first != std::string::npos && line[first] == '{' )
            ++depth;
        if ( first != std::string::npos && line[first] == '}' )
            --depth;
        std::vector< std::string > const strings = VdfStrings( line );
        if ( strings.size() < 2 || strings[1].empty() )
            continue;
        // now: "path" "D:\\SteamLibrary" in a numbered block (its "apps" block: app id and size); before 2021: "1"
        // "D:\\SteamLibrary" in the top block
        std::string const & key = strings[0];
        bool const numbered = !key.empty() && std::all_of( key.begin(), key.end(), []( char c ) { return std::isdigit( static_cast< unsigned char >( c ) ) != 0; } );
        if ( Lower( key ) == "path" || ( numbered && depth == 1 ) )
            libraries.push_back( strings[1] );
    }
    return libraries;
}

std::string SteamInstallDir( std::string const & acf )
{
    std::istringstream in( acf );
    std::string line;
    while ( std::getline( in, line ) )
    {
        std::vector< std::string > const strings = VdfStrings( line );
        if ( strings.size() >= 2 && Lower( strings[0] ) == "installdir" )
            return strings[1];
    }
    return std::string();
}

#ifdef WIN32
// the Steam client's folder of the Retrocycles app: in the library that has its appmanifest, under steamapps/common/ by the
// name the manifest gives ("Retroycles" since its first release), or none
static std::string SteamProgramFolder()
{
    std::vector< std::string > steams;
    char path[MAX_PATH * 2];
    DWORD size = sizeof( path );
    if ( RegGetValueA( HKEY_CURRENT_USER, "Software\\Valve\\Steam", "SteamPath", RRF_RT_REG_SZ, nullptr, path, &size ) == ERROR_SUCCESS && path[0] )
        steams.push_back( path );
    for ( char const * variable : { "ProgramFiles(x86)", "ProgramFiles" } )
    {
        char const * const programs = std::getenv( variable );
        if ( programs && *programs )
            steams.push_back( std::string( programs ) + "/Steam" );
    }

    std::vector< std::string > libraries;
    for ( std::string const & steam : steams )
    {
        libraries.push_back( steam );
        for ( std::string const & library : SteamLibraries( FileText( steam + "/steamapps/libraryfolders.vdf" ) ) )
            libraries.push_back( library );
    }
    for ( std::string const & library : libraries )
    {
        std::string const apps = library + "/steamapps/";
        std::string const manifest = apps + "appmanifest_1306180.acf";
        if ( FileTime( manifest ) <= 0 )
            continue;
        std::string const name = SteamInstallDir( FileText( manifest ) );
        if ( !name.empty() && name.find_first_of( "/\\" ) == std::string::npos && name != "." && name != ".." && IsFolder( apps + "common/" + name ) )
            return apps + "common/" + name;
    }
    return std::string();
}

// the program folder of the install whose user folder has this name, or none. The installer's folder is "Armagetron Advanced"
// under Program Files (32 bit builds: Program Files (x86)), its user folder "Armagetron"; the Steam client's user folder is
// "Retrocycles" (SteamProgramFolder).
static std::string ProgramFolder( std::string const & userFolderName )
{
    if ( userFolderName == "Retrocycles" )
        return SteamProgramFolder();
    if ( userFolderName != "Armagetron" )
        return std::string();
    for ( char const * variable : { "ProgramFiles(x86)", "ProgramFiles" } )
    {
        char const * const programs = std::getenv( variable );
        if ( !programs || !*programs )
            continue;
        std::string const program = std::string( programs ) + "/Armagetron Advanced";
        if ( IsFolder( program ) )
            return program;
    }
    return std::string();
}
#endif

void IncludedConfigs( Install const & install, Result const & result, std::vector< ConfigFile > & found, std::vector< std::string > & missing )
{
    std::vector< std::string > wanted;
    auto want = [&]( std::string const & text )
    {
        for ( std::string const & name : IncludedNames( text ) )
            if ( std::find( wanted.begin(), wanted.end(), name ) == wanted.end() )
                wanted.push_back( name );
    };
    for ( std::string const & line : result.saved )
        want( line );
    for ( std::string const & line : result.unsaved )
        want( line );
    for ( ConfigFile const & file : install.extraConfigs )
        want( FileText( file.from ) );

    auto known = [&]( std::string const & name )
    {
        for ( ConfigFile const & file : install.extraConfigs )
            if ( Lower( file.name ) == Lower( name ) )
                return true;
        for ( ConfigFile const & file : found )
            if ( Lower( file.name ) == Lower( name ) )
                return true;
        return false;
    };
    // the list grows while it is read: an included file's own INCLUDEs come after it
    for ( size_t i = 0; i < wanted.size(); ++i )
    {
        std::string const & name = wanted[i];
        if ( IsStockConfigName( FileName( name ) ) || known( name ) )
            continue;
        if ( int( install.extraConfigs.size() + found.size() ) >= configFilesMax )
            break;
        bool there = false;
        for ( std::string const & folder : install.includeFolders )
        {
            long const size = FileSize( folder + "/" + name );
            if ( size < 0 || size > configBytesMax )
                continue;
            ConfigFile file;
            file.from = folder + "/" + name;
            file.name = name;
            found.push_back( file );
            want( FileText( file.from ) );
            there = true;
            break;
        }
        if ( !there && std::find( missing.begin(), missing.end(), name ) == missing.end() )
            missing.push_back( name );
    }
}

bool Inspect( std::string const & root, Install & install )
{
    install = Install();
    install.root = root;

    // 0.2.8 and 0.2.9 keep var/user.cfg; 0.3 and 0.4 config/user_3_1_utf8.cfg. A folder used by both has both.
    std::string const forms[] = { root + "/var/user.cfg", root + "/config/user_3_1_utf8.cfg", root + "/user.cfg" };
    for ( std::string const & form : forms )
    {
        long long const time = FileTime( form );
        if ( time > install.modified )
        {
            install.modified = time;
            install.file = form;
        }
    }
    if ( install.file.empty() )
        return false;

    install.utf8 = FileName( install.file ) == "user_3_1_utf8.cfg";
    for ( std::string const & form : { root + "/config/autoexec.cfg", root + "/var/autoexec.cfg" } )
        if ( FileTime( form ) > 0 )
            install.autoexecs.push_back( form );

    // where the old version's INCLUDE finds a file (tConfiguration.cpp Include: var/ first, then config/; the user folder's
    // before the program folder's): the player's own files there, which a bind or the console INCLUDEs by name
    std::vector< std::string > userFolders = { root + "/var", root + "/config" };
    std::vector< std::string > programFolders;
    // the user folder's moviepack goes before the program folder's (the old tPathData)
    std::vector< std::string > moviepackFolders = { root + "/moviepack" };

#ifdef WIN32
    // 0.2.8 and 0.2.9 read their textures from the program folder, and players put their own there, their .cfg files in its
    // config/ too (ProgramFolder)
    std::string const program = ProgramFolder( FileName( root ) );
    if ( !program.empty() )
    {
        std::string const folder = program + "/textures/";
        for ( std::string const & name : TextureNames() )
            if ( FileTime( folder + name ) > 0 )
                install.textures.push_back( folder + name );
        programFolders = { program + "/var", program + "/config" };
        moviepackFolders.push_back( program + "/moviepack" );
    }
#endif

    std::vector< std::string > const folders = { userFolders[0], programFolders.empty() ? std::string() : programFolders[0], userFolders[1],
                                                 programFolders.empty() ? std::string() : programFolders[1] };
    for ( std::string const & folder : folders )
        if ( !folder.empty() )
            install.includeFolders.push_back( folder );
    install.extraConfigs = FindConfigs( install.includeFolders );
    // a file that only an INCLUDE names may also lie in the user folder itself (IncludedConfigs looks there last)
    install.includeFolders.push_back( root );

    // 0.4's own HUD files: in resource/ and the downloaded ones in resource/automatic/
    install.cockpits = FindCockpits( root + "/resource" );

    install.moviepack = FindMoviepack( moviepackFolders );

    // the name as the import keeps it (ReadLines), without its colours
    install.player = StripColors( CutName( FirstValue( install, "PLAYER_1" ) ) );
    std::string const saved = FirstValue( install, "SAVED_IN_VERSION" );
    if ( !saved.empty() )
        install.version = saved;
    else
        install.version = install.utf8 ? "0.4" : "0.2.8";
    return true;
}

bool EasedCameraTurn( std::string const & version )
{
    // the numbers before the first character that is not a digit or a dot: "0.2.9.2.0", "0.4.0_alpha20230111"
    int part[5] = { 0, 0, 0, 0, -1 };
    int count = 0;
    std::size_t i = 0;
    while ( count < 5 && i < version.size() && std::isdigit( static_cast< unsigned char >( version[i] ) ) )
    {
        int value = 0;
        while ( i < version.size() && std::isdigit( static_cast< unsigned char >( version[i] ) ) )
            value = value * 10 + ( version[i++] - '0' );
        part[count++] = value;
        if ( i < version.size() && version[i] == '.' )
            ++i;
        else
            break;
    }
    if ( count < 2 )
        return false;
    if ( part[0] > 0 || part[1] > 2 )
        return true;
    if ( part[1] < 2 || part[2] < 9 )
        return false;
    // 0.2.9: from 0.2.9.2; a 0.2.9 build without the fourth number is a later branch build
    return count < 4 || part[3] >= 2;
}

std::vector< std::string > KnownRoots()
{
    std::vector< std::string > roots;
#ifdef WIN32
    char const * const appdata = std::getenv( "APPDATA" );
    if ( appdata && *appdata )
    {
        // 0.2.8 and 0.2.9: Armagetron; 0.4: Armagetron Experimental (both seen on a real PC). The others
        // follow the same naming: from what the installers call the program, not seen on a machine yet.
        // Retrocycles: the Steam client (0.2.9, var/user.cfg; seen on a real PC). This game's own folder is
        // "Retrocycles Desktop", so the import never reads its own settings.
        for ( char const * name : { "Armagetron", "Armagetron Experimental", "Armagetron Advanced",
                                    "Armagetron Advanced Experimental", "Armagetron Beta", "Armagetron Alpha",
                                    "Retrocycles" } )
            roots.push_back( std::string( appdata ) + "/" + name );
    }
#else
    char const * const home = std::getenv( "HOME" );
    if ( home && *home )
    {
        std::string const h( home );
#ifdef __APPLE__
        // the program's title (upstream tDirectories.cpp: "~/Library/Application Support/" PROGTITLE). 0.2.8 and 0.2.9 releases and
        // the 0.2.9 macOS bundle: Armagetron Advanced (src/macosx/client/config.h). 0.4 builds take their title from
        // docker/scripts/brand.sh: Advanced, Beta, Alpha, Experimental, WIP. "Armagetron": old readme_macosx. Not checked on a Mac.
        for ( char const * name : { "Armagetron Advanced", "Armagetron Experimental", "Armagetron Beta", "Armagetron Alpha",
                                    "Armagetron WIP", "Armagetron" } )
            roots.push_back( h + "/Library/Application Support/" + name );
#endif
        // the program's id, as in --userdatadir's default; not checked on a machine yet except .armagetronad
        for ( char const * name : { "/.armagetronad", "/.armagetronad-experimental", "/.armagetronad-alpha",
                                    "/.armagetronad-beta", "/.armagetronad-rc",
                                    "/snap/armagetronad/current/.armagetronad" } )
            roots.push_back( h + name );
    }
#endif
    return roots;
}

std::vector< Install > Find()
{
    std::vector< Install > installs;
    for ( std::string const & root : KnownRoots() )
    {
        Install install;
        if ( Inspect( root, install ) )
            installs.push_back( install );
    }
    std::stable_sort( installs.begin(), installs.end(), []( Install const & a, Install const & b ) { return a.modified > b.modified; } );
    return installs;
}

static void ReportList( std::ostream & out, char const * title, std::vector< std::string > const & list )
{
    if ( list.empty() )
        return;
    out << title << " (" << list.size() << "):\n";
    for ( std::string const & name : list )
        out << "  " << name << "\n";
}

std::string Report( Install const & install, Result const & result )
{
    std::ostringstream out;
    out << "Settings import. The old folder was only read.\n";
    out << "From: " << install.root << " (" << install.version << ")\n";
    out << "File: " << FileName( install.file ) << "\n";
    out << "Imported: " << result.saved.size() - result.keys + result.unsaved.size() << " settings, " << result.keys << " key binds\n\n";
    ReportList( out, "Skipped, may hold a secret", result.secrets );
    ReportList( out, "Skipped, screen or machine state", result.machine );
    ReportList( out, "Skipped, not in this game", result.unknown );
    ReportList( out, "Skipped, commands", result.commands );
    ReportList( out, "Skipped, keys without a number here", result.badKeys );
    if ( result.otherLines > 0 )
        out << "Skipped, lines that are not settings: " << result.otherLines << "\n";
    if ( result.selfVolumeDefault )
        out << "Skipped, SOUND_SELF_FACTOR 0.25 (0.4's default): kept this game's own engine volume\n";
    if ( result.fewSoundSources )
        out << "Skipped, SOUND_SOURCES below " << soundSourcesLeast << ": kept " << soundSourcesLeast << ". With fewer, sounds cut each other off.\n";
    return out.str();
}

// a colour code at i: 0x and six hex digits, or 0xRESETT (tColor::VerifyColorCode, tColoredString::RemoveColorsLoose)
static bool IsColourCode( std::string const & text, size_t i )
{
    if ( i + 8 > text.size() || text[i] != '0' || text[i + 1] != 'x' )
        return false;
    if ( text.compare( i + 2, 6, "RESETT" ) == 0 )
        return true;
    for ( size_t k = i + 2; k < i + 8; ++k )
        if ( !std::isxdigit( static_cast< unsigned char >( text[k] ) ) )
            return false;
    return true;
}

std::string CutName( std::string const & name )
{
    std::string out;
    size_t shown = 0;
    size_t i = 0;
    for ( ; i < name.size() && shown < nameShownMax; )
    {
        if ( IsColourCode( name, i ) )
        {
            out += name.substr( i, 8 );
            i += 8;
            continue;
        }
        out += name[i++];
        ++shown;
    }
    // cut: a character that shows was left out (the codes after the last one colour nothing)
    bool cut = false;
    while ( i < name.size() && !cut )
    {
        if ( IsColourCode( name, i ) )
            i += 8;
        else
            cut = true;
    }
    // no colour code at the end: it colours nothing. In a name that was cut, a piece of one ("0x00") is no code at all;
    // in a whole name it is what the player typed ("10x")
    for ( ;; )
    {
        if ( out.size() >= 8 && IsColourCode( out, out.size() - 8 ) )
        {
            out.resize( out.size() - 8 );
            continue;
        }
        size_t const piece = cut ? out.rfind( "0x" ) : std::string::npos;
        if ( piece != std::string::npos && out.size() - piece < 8 )
        {
            bool hex = true;
            for ( size_t k = piece + 2; k < out.size(); ++k )
                hex = hex && std::isxdigit( static_cast< unsigned char >( out[k] ) );
            if ( hex )
            {
                out.resize( piece );
                continue;
            }
        }
        return out;
    }
}

bool HasTurnKeys( std::vector< KeyBind > const & binds )
{
    for ( KeyBind const & bind : binds )
        if ( bind.player == 1 && ( bind.action == "CYCLE_TURN_LEFT" || bind.action == "CYCLE_TURN_RIGHT" ) )
            return true;
    return false;
}

std::string MenuKeyLine( std::vector< KeyBind > const & binds, std::string & moved )
{
    moved.clear();
    for ( KeyBind const & bind : binds )
        if ( bind.action == "INGAME_MENU" )
            return std::string();
    for ( KeyBind const & bind : binds )
        if ( bind.key == escapeKey )
            moved = bind.action;
    std::ostringstream line;
    line << "KEYBOARD " << escapeKey << " PLAYER_BIND INGAME_MENU 0";
    return line.str();
}

static bool CopyFile( std::string const & from, std::string const & to )
{
    std::ifstream in( from.c_str(), std::ios::in | std::ios::binary );
    if ( !in.good() )
        return false;
    std::ofstream out( to.c_str(), std::ios::out | std::ios::binary | std::ios::trunc );
    out << in.rdbuf();
    return out.good();
}

void KeepBefore( std::string const & file, std::string const & backup, std::string const & absent )
{
    // the first import's: a later one would keep the first one's file as the one from before
    if ( HasBefore( backup, absent ) )
        return;
    if ( IsFile( file ) )
        CopyFile( file, backup );
    else
        std::ofstream( absent.c_str(), std::ios::out | std::ios::trunc ) << "1\n";
}

void RestoreBefore( std::string const & file, std::string const & backup, std::string const & absent )
{
    if ( !IsFile( backup ) || !CopyFile( backup, file ) )
        std::remove( file.c_str() );
    std::remove( backup.c_str() );
    std::remove( absent.c_str() );
}

bool HasBefore( std::string const & backup, std::string const & absent )
{
    return IsFile( backup ) || IsFile( absent );
}

}
