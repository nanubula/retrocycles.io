// see gSettingsImport.h
#include "gSettingsImport.h"

#if defined(AA_SDL3) && !defined(DEDICATED)

#include "cockpit/cCockpit.h"
#include "eSound.h"
#include "gStuff.h"
#include "tConfiguration.h"
#include "tDirectories.h"
#include "tSettingsImport.h"
#include "tSysTime.h"
#include "uInput.h"
#include "uMenu.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>
#include <iterator>
#include <set>
#include <vector>
#include <sys/stat.h>
#ifdef WIN32
#include <direct.h>
#endif

// files in the game's own var folder
static char const * const sg_userCfg = "user.cfg";
static char const * const sg_userBackup = "user.cfg.before-import";
static char const * const sg_autoexecCfg = "autoexec.cfg";
static char const * const sg_autoexecBackup = "autoexec.cfg.before-import";
// the marker of a file that did not exist before the first import (tSettingsImport::KeepBefore)
static char const * const sg_userAbsent = "user.cfg.absent-before-import";
static char const * const sg_autoexecAbsent = "autoexec.cfg.absent-before-import";
static char const * const sg_undoMarker = "import_undo_at_next_start";
static char const * const sg_report = "import_report.txt";
// the files the import copied in (one path a line): undo removes them
static char const * const sg_copiedList = "import_copied.txt";

// 1 after an import: the account sync's next start keeps this device's settings over the account's and sends them
// (web/page/src/settings/configSync.ts), then sets it back to 0. Without it, a device that never synced with the account
// takes the account's settings, and they replace what was imported
static bool sg_importKeepOnSync = false;
static tConfItem< bool > sg_importKeepOnSyncConf( "IMPORT_KEEP_ON_SYNC", sg_importKeepOnSync );

static std::string VarPath( char const * name )
{
    return std::string( static_cast< char const * >( tDirectories::Var().GetWritePath( name ) ) );
}

static bool Exists( std::string const & path )
{
    std::ifstream in( path.c_str(), std::ios::in | std::ios::binary );
    return in.good();
}

static bool Copy( std::string const & from, std::string const & to )
{
    std::ifstream in( from.c_str(), std::ios::in | std::ios::binary );
    if ( !in.good() )
        return false;
    std::ofstream out( to.c_str(), std::ios::out | std::ios::binary | std::ios::trunc );
    out << in.rdbuf();
    return out.good();
}

// the files an import changes, each with its way back
struct gImportKept
{
    char const * file, * backup, * absent;
};
static gImportKept const sg_kept[] = { { sg_userCfg, sg_userBackup, sg_userAbsent }, { sg_autoexecCfg, sg_autoexecBackup, sg_autoexecAbsent } };

static bool CanUndo()
{
    for ( gImportKept const & kept : sg_kept )
        if ( tSettingsImport::HasBefore( VarPath( kept.backup ), VarPath( kept.absent ) ) )
            return true;
    return false;
}

void gSettingsImportBeforeLoad()
{
    if ( !Exists( VarPath( sg_undoMarker ) ) )
        return;
    std::remove( VarPath( sg_undoMarker ).c_str() );

    // the files from before the first import, or none where there was none
    for ( gImportKept const & kept : sg_kept )
        tSettingsImport::RestoreBefore( VarPath( kept.file ), VarPath( kept.backup ), VarPath( kept.absent ) );

    // the player's .cfg files, the textures, the HUD files and the moviepack it copied in
    {
        std::ifstream list( VarPath( sg_copiedList ).c_str() );
        std::string path;
        while ( std::getline( list, path ) )
            if ( !path.empty() )
                std::remove( path.c_str() );
    }
    std::remove( VarPath( sg_copiedList ).c_str() );
}

static std::string FileNameOf( std::string const & path )
{
    size_t const slash = path.find_last_of( "/\\" );
    return slash == std::string::npos ? path : path.substr( slash + 1 );
}

static bool SameBytes( std::string const & a, std::string const & b )
{
    std::ifstream ina( a.c_str(), std::ios::in | std::ios::binary ), inb( b.c_str(), std::ios::in | std::ios::binary );
    if ( !ina.good() || !inb.good() )
        return false;
    std::istreambuf_iterator< char > ea, eb;
    return std::equal( std::istreambuf_iterator< char >( ina ), ea, std::istreambuf_iterator< char >( inb ), eb );
}

static void MakeFolder( std::string const & path )
{
#ifdef WIN32
    _mkdir( path.c_str() );
#else
    mkdir( path.c_str(), 0755 );
#endif
}

static std::string Lower( std::string text )
{
    for ( char & c : text )
        c = static_cast< char >( std::tolower( static_cast< unsigned char >( c ) ) );
    return text;
}

// each folder of path, from the first under base
static void MakeFolders( std::string const & base, std::string const & name )
{
    for ( size_t slash = name.find( '/' ); slash != std::string::npos; slash = name.find( '/', slash + 1 ) )
        MakeFolder( base + "/" + name.substr( 0, slash ) );
}

void gSettingsImportCopyCockpits( tSettingsImport::Install const & install, std::vector< std::string > & copied, std::vector< std::string > & kept )
{
    std::string const folder( static_cast< char const * >( cCockpitImportedFolder() ) );
    if ( folder.empty() || install.cockpits.empty() )
        return;
    std::ofstream list( VarPath( sg_copiedList ).c_str(), std::ios::out | std::ios::app );
    MakeFolder( std::string( static_cast< char const * >( tDirectories::UserData() ) ) );
    MakeFolder( folder );
    // the files there, by name in any case: cockpits/foo and cockpits/FOO are one HUD for COCKPIT_FILE
    std::set< std::string > there;
    cCockpitImportedRefresh();
    for ( tString const & name : cCockpitImportedFileNames() )
        there.insert( Lower( static_cast< char const * >( name ) ) );
    for ( tSettingsImport::CockpitFile const & file : install.cockpits )
    {
        if ( !tSettingsImport::IsCockpitName( file.name ) || tSettingsImport::IsStockCockpit( file.name ) )
            continue;
        std::string const to = folder + "/" + file.name;
        if ( there.count( Lower( file.name ) ) || Exists( to ) )
        {
            kept.push_back( "cockpits/" + file.name );
            continue;
        }
        MakeFolders( folder, file.name );
        if ( Copy( file.from, to ) )
        {
            list << to << "\n";
            copied.push_back( file.name );
        }
    }
    cCockpitImportedRefresh();
}

void gSettingsImportCopyMoviepack( tSettingsImport::Install const & install, std::vector< std::string > & copied, std::vector< std::string > & kept )
{
    std::string const userData( static_cast< char const * >( tDirectories::UserData() ) );
    if ( userData.empty() || install.moviepack.empty() )
        return;
    std::string const folder = userData + "/moviepack";

    // two packs are never mixed: one that is there stays whole. Said, unless it is this one
    if ( tDirectories::Data().GetReadPath( "moviepack/settings.cfg" ).Len() > 1 )
    {
        for ( tSettingsImport::MoviepackFile const & file : install.moviepack )
        {
            tString const there = tDirectories::Data().GetReadPath( ( "moviepack/" + file.name ).c_str() );
            if ( there.Len() <= 1 || !SameBytes( file.from, static_cast< char const * >( there ) ) )
            {
                kept.push_back( "moviepack" );
                return;
            }
        }
        return;
    }

    std::ofstream list( VarPath( sg_copiedList ).c_str(), std::ios::out | std::ios::app );
    MakeFolder( userData );
    MakeFolder( folder );
    for ( tSettingsImport::MoviepackFile const & file : install.moviepack )
    {
        std::string const to = folder + "/" + file.name;
        if ( Exists( to ) )
        {
            if ( !SameBytes( file.from, to ) )
                kept.push_back( "moviepack/" + file.name );
            continue;
        }
        MakeFolders( folder, file.name );
        if ( Copy( file.from, to ) )
        {
            list << to << "\n";
            copied.push_back( file.name );
        }
    }

    // as at the start: found, and its settings loaded (tConfiguration.cpp)
    sg_FindMoviePack();
    std::ifstream settings;
    if ( !copied.empty() && tDirectories::Data().Open( settings, "moviepack/settings.cfg" ) )
    {
        tCurrentAccessLevel level( tAccessLevel_Owner, true );
        bool const printChange = tConfItemBase::printChange;
        tConfItemBase::printChange = false;
        tConfItemBase::LoadAll( settings );
        tConfItemBase::printChange = printChange;
    }
}

// copies the old install's own .cfg files into var/, where INCLUDE looks first (tConfiguration.cpp), and its changed
// textures into the user data folder; never over a file that is there already, never one named as one of this game's own
// .cfg files. What it copied goes to the undo list and the report, with the HUD files and the moviepack copied before.
static void CopyFiles( tSettingsImport::Install const & install, tSettingsImport::Result const & result, std::ostream & report,
                       int & copied, std::vector< std::string > const & cockpits, std::vector< std::string > const & moviepack,
                       std::vector< std::string > kept )
{
    std::ofstream list( VarPath( sg_copiedList ).c_str(), std::ios::out | std::ios::app );
    std::vector< std::string > configs, textures, ours;

    // the files where the old version's INCLUDE finds them, and those an INCLUDE names that lie elsewhere in its folders
    std::vector< tSettingsImport::ConfigFile > files = install.extraConfigs, included;
    std::vector< std::string > missing;
    tSettingsImport::IncludedConfigs( install, result, included, missing );
    files.insert( files.end(), included.begin(), included.end() );
    std::string const varFolder = VarPath( "" );
    for ( tSettingsImport::ConfigFile const & file : files )
    {
        std::string const & name = file.name;
        tString const stock = tDirectories::Config().GetReadPath( name.c_str() );
        std::string const to = VarPath( name.c_str() );
        if ( tSettingsImport::IsStockConfigName( FileNameOf( name ) ) || stock.Len() > 1 )
            ours.push_back( name );
        else if ( Exists( to ) )
            kept.push_back( name );
        else
        {
            MakeFolders( varFolder, name );
            if ( Copy( file.from, to ) )
            {
                list << to << "\n";
                configs.push_back( name );
            }
        }
    }

    std::string const userData( static_cast< char const * >( tDirectories::UserData() ) );
    if ( !userData.empty() && !install.textures.empty() )
    {
        std::string const folder = userData + "/textures";
        MakeFolder( userData );
        MakeFolder( folder );
        for ( std::string const & from : install.textures )
        {
            std::string const name = FileNameOf( from );
            std::string const to = folder + "/" + name;
            // a stock file is the same as ours: nothing to copy
            tString const ours = tDirectories::Data().GetReadPath( ( "textures/" + name ).c_str() );
            if ( ours.Len() > 1 && SameBytes( from, static_cast< char const * >( ours ) ) )
                continue;
            if ( Exists( to ) )
                kept.push_back( "textures/" + name );
            else if ( Copy( from, to ) )
            {
                list << to << "\n";
                textures.push_back( name );
            }
        }
    }

    copied = int( configs.size() + textures.size() + cockpits.size() + moviepack.size() );
    if ( !configs.empty() )
    {
        report << "\nCopied to var/, as they were (" << configs.size() << "):\n";
        for ( std::string const & name : configs )
            report << "  " << name << "\n";
    }
    if ( !textures.empty() )
    {
        report << "\nTextures copied from the old program folder (" << textures.size() << "):\n";
        for ( std::string const & name : textures )
            report << "  " << name << "\n";
    }
    if ( !cockpits.empty() )
    {
        report << "\n0.4 HUD files copied to cockpits/ (" << cockpits.size() << "):\n";
        for ( std::string const & name : cockpits )
            report << "  " << name << "\n";
    }
    if ( !moviepack.empty() )
    {
        report << "\nMoviepack files copied to moviepack/ (" << moviepack.size() << "):\n";
        for ( std::string const & name : moviepack )
            report << "  " << name << "\n";
    }
    if ( !kept.empty() )
    {
        report << "\nNot copied, this game has a file of that name already (" << kept.size() << "):\n";
        for ( std::string const & name : kept )
            report << "  " << name << "\n";
    }
    if ( !ours.empty() )
    {
        report << "\nNot copied, the name of one of this game's own .cfg files (" << ours.size() << "):\n";
        for ( std::string const & name : ours )
            report << "  " << name << "\n";
    }
    if ( !missing.empty() )
    {
        report << "\nNamed by an include, but not in the old folders (" << missing.size() << "):\n";
        for ( std::string const & name : missing )
            report << "  " << name << "\n";
    }
}

// tSettingsImport knows the size of the key map
static_assert( SDLK_NEWLAST == 337, "tSettingsImport::KeyNumber needs the key map's size" );

static void RunLines( std::vector< std::string > const & lines )
{
    for ( std::string const & line : lines )
    {
        std::stringstream in( line );
        tConfItemBase::LoadLine( in );
    }
}

// the sound device settings as they are now (SOUND_QUALITY 0 is the sound off)
static std::string SoundDevice()
{
    std::ostringstream out;
    tConfItemBase::tConfItemMap const & map = tConfItemBase::GetConfItemMap();
    for ( char const * name : { "SOUND_QUALITY", "SOUND_CHANNELS" } )
    {
        auto const item = map.find( tString( name ) );
        if ( item != map.end() )
            item->second->WriteVal( out );
        out << " ";
    }
    return out.str();
}

static std::string DateOf( long long time )
{
    std::time_t const t = static_cast< std::time_t >( time );
    char text[16] = "";
    std::tm const * const local = std::localtime( &t );
    if ( local )
        std::strftime( text, sizeof( text ), "%Y-%m-%d", local );
    return text;
}

// the key map now, as tSettingsImport looks at it
static std::vector< tSettingsImport::KeyBind > KeyBinds()
{
    std::vector< tSettingsImport::KeyBind > binds;
    for ( int key = 0; key < SDLK_NEWLAST; ++key )
    {
        uBind * bind = keymap[key];
        if ( !bind || !bind->act )
            continue;
        tSettingsImport::KeyBind entry = { key, std::string( static_cast< char const * >( bind->act->internalName ) ), 0 };
        for ( int player = 1; player <= uMAX_PLAYERS; ++player )
            if ( bind->CheckPlayer( player ) )
            {
                entry.player = player;
                break;
            }
        binds.push_back( entry );
    }
    return binds;
}

static gSettingsImportCounts DoImport( tSettingsImport::Install const & install )
{
    // what the import changed in the key map so the player keeps the menu and the turns: for the report
    std::vector< std::string > keyNotes;

    tSettingsImport::Result const result = tSettingsImport::Read( install, tSettingsImport::ConfigKind );

    // the HUD files first: COCKPIT_FILE then takes the name of one
    std::vector< std::string > cockpits, filesKept;
    gSettingsImportCopyCockpits( install, cockpits, filesKept );

    // the way back: the files from before the first import, also if the player imports again
    for ( gImportKept const & kept : sg_kept )
        tSettingsImport::KeepBefore( VarPath( kept.file ), VarPath( kept.backup ), VarPath( kept.absent ) );

    std::string const soundBefore = SoundDevice();
    {
        tCurrentAccessLevel level( tAccessLevel_Owner, true );
        bool const printChange = tConfItemBase::printChange;
        tConfItemBase::printChange = false; // no values on the console

        // the old key map is complete: it replaces this game's defaults
        if ( result.keys > 0 )
        {
            for ( int key = SDLK_NEWLAST - 1; key >= 0; --key )
                keymap[key] = NULL;
        }
        RunLines( result.saved );
        RunLines( result.unsaved );

        // old versions have Esc built in; this one binds it (default.cfg). A map without it must not lock the menu away.
        if ( result.keys > 0 && !keymap[SDLK_ESCAPE] )
            RunLines( std::vector< std::string >( 1, "KEYBOARD 27 PLAYER_BIND INGAME_MENU 0" ) );

        // nor the cycle: no key to turn, the template a first start gets (gDesktopRun); then a key for the menu in any
        // case (a hand-made map can give Esc to another action), Esc's own action named in the report
        if ( !tSettingsImport::HasTurnKeys( KeyBinds() ) )
        {
            RunLines( std::vector< std::string >( 1, "INCLUDE browser_keys.cfg" ) );
            keyNotes.push_back( "The old key map has no keys to turn: this game's keys for driving (D F and J K, the arrows) were added." );
        }
        std::string moved;
        std::string const menuLine = tSettingsImport::MenuKeyLine( KeyBinds(), moved );
        if ( !menuLine.empty() )
        {
            RunLines( std::vector< std::string >( 1, menuLine ) );
            keyNotes.push_back( moved.empty() ? "The old key map has no key for the menu: Esc opens it."
                                : "The old key map has no key for the menu: Esc opens it, and no longer does " + moved + "." );
        }

        // the camera's turn as the old version had it: 0.2.8 turned to the driving direction
        RunLines( std::vector< std::string >( 1, std::string( "CAMERA_FOLLOW_MODEL_TURN " ) + ( tSettingsImport::EasedCameraTurn( install.version ) ? "1" : "0" ) ) );

        // "0.2.8" for 0.4's settings too: this game's migrations move values on from before 0.2.9, and 0.4 kept those
        tConfigMigration::Migrate( tString( "0.2.8" ) );

        sg_importKeepOnSync = true;

        tConfItemBase::printChange = printChange;
    }

    // the sound device takes a new SOUND_QUALITY or SOUND_CHANNELS only when it opens again, as the sound menu and the
    // page's setConfig do it: else an imported "sound off" showed off while the sound played on
    if ( SoundDevice() != soundBefore )
    {
        se_SoundExit();
        se_SoundInit();
    }

    // user.cfg does not keep these; our own autoexec.cfg does
    if ( !result.unsaved.empty() )
    {
        std::ofstream out( VarPath( sg_autoexecCfg ).c_str(), std::ios::out | std::ios::app );
        out << "# imported from " << install.root << "\n";
        for ( std::string const & line : result.unsaved )
            if ( !tSettingsImport::HasControlBytes( line ) )
                out << line << "\n";
    }
    st_SaveConfig();

    std::vector< std::string > moviepack;
    gSettingsImportCopyMoviepack( install, moviepack, filesKept );

    int copied = 0;
    {
        std::ofstream out( VarPath( sg_report ).c_str(), std::ios::out | std::ios::trunc );
        out << tSettingsImport::Report( install, result );
        if ( !keyNotes.empty() )
        {
            out << "\nKeys changed so that you can drive and open the menu:\n";
            for ( std::string const & note : keyNotes )
                out << "  " << note << "\n";
        }
        // a 0.4 HUD this game does not have (0.4's own files other than the standard one): the standard HUD shows
        out << tSettingsImport::ReplacedHudNote( result, []( std::string const & name )
            {
                return std::string( static_cast< char const * >( cCockpitFileName( tString( name.c_str() ) ) ) );
            } );
        CopyFiles( install, result, out, copied, cockpits, moviepack, filesKept );
    }

    gSettingsImportCounts counts;
    counts.ok = true;
    counts.version = install.version;
    counts.settings = int( result.saved.size() ) - result.keys + int( result.unsaved.size() );
    counts.keys = result.keys;
    counts.secrets = int( result.secrets.size() );
    counts.machine = int( result.machine.size() + result.commands.size() + result.badKeys.size() );
    counts.unknown = int( result.unknown.size() );
    counts.copied = copied;
    counts.cockpits = int( cockpits.size() );
    counts.moviepack = int( moviepack.size() );
    return counts;
}

// the classic menu's import: the same, and its message
static void Import( tSettingsImport::Install const & install )
{
    gSettingsImportCounts const counts = DoImport( install );
    tOutput message;
    message.SetTemplateParameter( 1, counts.settings );
    message.SetTemplateParameter( 2, counts.keys );
    message.SetTemplateParameter( 3, counts.secrets );
    message.SetTemplateParameter( 4, counts.machine );
    message.SetTemplateParameter( 5, counts.unknown );
    message.SetTemplateParameter( 6, counts.copied );
    message.AddString( counts.copied > 0 ? "$settings_import_done_files" : "$settings_import_done" );
    uMenu::Message( tOutput( "$settings_import_done_title", install.version.c_str() ), message, 300 );
}

//! one install in the list
class gImportItem: public uMenuItemAction
{
public:
    gImportItem( uMenu * menu, tOutput const & name, tSettingsImport::Install const & install )
        : uMenuItemAction( menu, name, tOutput( "$settings_import_item_help" ) ), install_( install ) {}

    void Enter() override
    {
        Import( install_ );
        menu->Exit();
    }
private:
    tSettingsImport::Install install_;
};

static void Undo()
{
    std::ofstream( VarPath( sg_undoMarker ).c_str() ) << "1\n";
    uMenu::Message( tOutput( "$settings_import_undo_title" ), tOutput( "$settings_import_undo_done" ), 300 );
}

static void ShowList( std::vector< tSettingsImport::Install > const & installs, bool withUndo )
{
    uMenu list( tOutput( "$settings_import_title" ), false );
    uMenuItemExit later( &list, tOutput( "$settings_import_later" ), tOutput( "$settings_import_later_help" ) );

    // the items run bottom up in a menu: the newest last, so it comes first
    std::vector< gImportItem * > items;
    uMenuItemFunction * undo = NULL;
    if ( withUndo && CanUndo() )
        undo = new uMenuItemFunction( &list, tOutput( "$settings_import_undo_text" ), tOutput( "$settings_import_undo_help" ), &Undo );
    for ( int i = int( installs.size() ) - 1; i >= 0; --i )
    {
        tSettingsImport::Install const & install = installs[i];
        std::string const date = DateOf( install.modified );
        items.push_back( new gImportItem( &list, tOutput( "$settings_import_item", install.version.c_str(), install.player.c_str(), date.c_str() ), install ) );
    }
    list.Enter();
    for ( gImportItem * item : items )
        delete item;
    delete undo;
}

std::vector< gSettingsImportFound > gSettingsImportFind()
{
    std::vector< gSettingsImportFound > found;
    std::vector< tSettingsImport::Install > const installs = tSettingsImport::Find();
    // newest first, as the classic list shows them
    for ( int i = int( installs.size() ) - 1; i >= 0; --i )
    {
        gSettingsImportFound f;
        f.root = installs[i].root;
        f.version = installs[i].version;
        // the page reads UTF-8: the name as the game will show it (Latin-1, the import's cut, "?" for what it cannot keep)
        f.player = tSettingsImport::Utf8FromLatin1( installs[i].player );
        f.date = DateOf( installs[i].modified );
        found.push_back( f );
    }
    return found;
}

bool gSettingsImportCanUndo()
{
    return CanUndo();
}

gSettingsImportCounts gSettingsImportRun( std::string const & root )
{
    // only a folder the search finds: the page names one of the list, nothing else is read
    for ( tSettingsImport::Install const & install : tSettingsImport::Find() )
        if ( install.root == root )
            return DoImport( install );
    return gSettingsImportCounts();
}

void gSettingsImportUndoAtNextStart()
{
    std::ofstream( VarPath( sg_undoMarker ).c_str() ) << "1" << std::endl;
}

void gSettingsImportOffer()
{
    std::vector< tSettingsImport::Install > const installs = tSettingsImport::Find();
    if ( !installs.empty() )
        ShowList( installs, false );
}

void gSettingsImportMenu()
{
    std::vector< tSettingsImport::Install > const installs = tSettingsImport::Find();
    if ( installs.empty() && !CanUndo() )
    {
        uMenu::Message( tOutput( "$settings_import_title" ), tOutput( "$settings_import_none" ), 10 );
        return;
    }
    ShowList( installs, true );
}

#endif // AA_SDL3
