// See gDesktopUpdate.h. desktop/release/README.md has the whole picture.

#include "gDesktopUpdate.h"
#include "gDesktopNet.h"
#include "gDesktopUpdateCore.h"
#include "gDesktopUpdateFetch.h"
#include "gDesktopUpdateState.h"
#include "gDesktopUpdateWindow.h"
#include "gHudMenu.h"

#include "nNetwork.h"
#include "rFont.h"
#include "rRender.h"
#include "rScreen.h"
#include "tConfiguration.h"
#include "tLocale.h"
#include "tSysTime.h"
#include "tString.h"
#include "uMenu.h"

#include "thirdparty/nlohmann/json.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <vector>

#ifdef WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <climits>
#include <mach-o/dyld.h>
#endif

namespace fs = std::filesystem;

// the channels' files, on a permanent pre-release of the public repo (desktop/release/README.md)
static char const * const sg_channelsUrl = "https://github.com/nanubula/retrocycles.io/releases/download/desktop-channels";

// a test build can name other channel files (RETROCYCLES_UPDATE_URL); a release always uses its own
static std::string sg_ChannelsUrl()
{
#ifdef AA_DESKTOP_TEST_BUILD
    char const * const url = getenv( "RETROCYCLES_UPDATE_URL" );
    if ( url && *url )
        return url;
#endif
    return sg_channelsUrl;
}
static double const sg_checkEvery = 6 * 3600;

// The game always updates: there is no setting that stops it. A DESKTOP_UPDATE line in a configuration file of an early test build is
// read and does nothing, with no console line, and it is not written again.
static void sg_OldUpdateSetting( std::istream & s )
{
    tString rest;
    rest.ReadLine( s );
}
static tConfItemFunc sg_oldUpdateSettingConf( "DESKTOP_UPDATE", &sg_OldUpdateSetting );
// 0 stable, 1 test
static int sg_updateChannel = 0;
static tConfItem< int > sg_updateChannelConf( "DESKTOP_UPDATE_CHANNEL", sg_updateChannel );

namespace
{
// everything the thread touches stays alive to the end of the process: the thread is not joined, a stuck connection must not hold up the exit
struct Shared
{
    std::mutex mutex;
    std::condition_variable wake;
    bool checkNow = false;
    bool forceOnce = false; // "update and restart": its check runs at once, with no wait for the first automatic check
    bool itStarted = false;
    std::atomic< int > channel{ 0 };
    std::atomic< unsigned > version{ 1 };
    std::atomic< bool > abort{ false };
    // "update and restart": the serial of the player's last request (0: none), and of the last request a check answered
    // with no release to restart into. That answer ends the request: a release that a later check stages waits for the
    // next start, and never quits a game the player went on with (gDesktopUpdateNow, UpdateFrame)
    std::atomic< unsigned > restartAsked{ 0 };
    std::atomic< unsigned > restartAnswered{ 0 };
    // the last check did not run (no connection) or got no answer: the next return of the connection checks at once
    std::atomic< bool > waitsForNet{ false };

    // under mutex
    std::string phase = "none", error;
    int ready = 0, rolledBack = 0;

    std::string root, package, baseUrl;
    int installed = 0;
    std::vector< gDesktopUpdate::Key > keys;
};

Shared * sg_shared = nullptr;

// in the frame
bool sg_signalLauncher = false;
double sg_displayReadyAt = -1;
int sg_framesSinceReady = 0;
bool sg_classicNoticeDone = false;
double sg_classicNoticeUntil = -1;
// "update and restart": the player asked and the request is open; the restart went out
bool sg_restartWanted = false;
bool sg_restartDone = false;
// the last request ended with no release to restart into: the notices say why while the phase does (RestartShown)
bool sg_restartRefused = false;
// "update and restart" asked before the updater started (a configuration file): it runs at the start
bool sg_updateNowAtStart = false;
// "update and restart" from a room: where the new release goes back to (gDesktopUpdateNow), and what the new release took at its start
gDesktopUpdate::Rejoin sg_rejoinOut;
std::mutex sg_rejoinMutex;
gDesktopUpdate::Rejoin sg_rejoinIn;
// the room the classic menus connected to last (gDesktopUpdateNoteServer)
std::string sg_lastServer;
// the settings that update/settings.txt holds, as far as this game wrote them
std::string sg_startSettingsWritten;
int sg_lastChannel = 0;
}

static void Log( std::string const & text )
{
    if ( !sg_shared )
        return;
    fs::path const folder = fs::u8path( sg_shared->root ) / "update";
    std::error_code error;
    fs::create_directories( folder, error );
    fs::path const path = folder / "update.log";
    if ( fs::file_size( path, error ) > 64 * 1024 && !error )
        fs::remove( path, error );
    std::ofstream out( path, std::ios::binary | std::ios::app );
    time_t const now = time( nullptr );
    char stamp[32] = "";
    if ( tm const * const utc = gmtime( &now ) )
        strftime( stamp, sizeof( stamp ), "%Y-%m-%d %H:%M:%S ", utc );
    out << stamp << text << "\n";
}

static std::string ReadText( std::string const & path )
{
    std::ifstream in( fs::u8path( path ), std::ios::binary );
    char buffer[1024];
    in.read( buffer, sizeof( buffer ) );
    return std::string( buffer, size_t( in.gcount() ) );
}

// update/settings.txt: the channel, for the check at the start, which runs before any configuration is read
static void WriteStartSettings( int channel )
{
    std::string const text = gDesktopUpdate::FormatStartSettings( channel );
    if ( !sg_shared || text == sg_startSettingsWritten )
        return;
    fs::path const path = fs::u8path( gDesktopUpdate::StartSettingsPath( sg_shared->root ) );
    fs::path const temp = path.parent_path() / "settings.tmp";
    std::error_code error;
    fs::create_directories( path.parent_path(), error );
    {
        std::ofstream out( temp, std::ios::binary | std::ios::trunc );
        out << text;
        if ( !out )
            return;
    }
    fs::rename( temp, path, error );
    if ( !error )
        sg_startSettingsWritten = text;
}

static void SetPhase( char const * phase, std::string const & error = std::string(), int ready = -1 )
{
    {
        std::lock_guard< std::mutex > lock( sg_shared->mutex );
        sg_shared->phase = phase;
        sg_shared->error = error;
        if ( ready >= 0 )
            sg_shared->ready = ready;
    }
    ++sg_shared->version;
}

// ---- only one game of an install checks --------------------------------------------------------------

namespace
{
class OneChecker
{
public:
    explicit OneChecker( std::string const & root )
    {
        fs::path const path = fs::u8path( root ) / "update" / "check.lock";
        std::error_code error;
        fs::create_directories( path.parent_path(), error );
#ifdef WIN32
        handle_ = CreateFileW( path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr );
#else
        fd_ = open( path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644 );
        if ( fd_ >= 0 && flock( fd_, LOCK_EX | LOCK_NB ) != 0 )
        {
            close( fd_ );
            fd_ = -1;
        }
#endif
    }
    ~OneChecker()
    {
#ifdef WIN32
        if ( handle_ != INVALID_HANDLE_VALUE )
            CloseHandle( handle_ );
#else
        if ( fd_ >= 0 )
            close( fd_ );
#endif
    }
    bool Got() const
    {
#ifdef WIN32
        return handle_ != INVALID_HANDLE_VALUE;
#else
        return fd_ >= 0;
#endif
    }
private:
#ifdef WIN32
    HANDLE handle_;
#else
    int fd_;
#endif
};
}

// ---- the thread -------------------------------------------------------------------------------------

// ask: the player's request that this check answers (0: none, or a check answered it already)
static void CheckOnce( Shared & shared, unsigned ask )
{
    OneChecker lock( shared.root );
    if ( !lock.Got() )
    {
        Log( "another game of this install is checking" );
        return;
    }
    std::string const channel = shared.channel.load() == 1 ? "test" : "stable";
    SetPhase( "checking" );

    gDesktopUpdate::Install install;
    install.root = shared.root;
    install.package = shared.package;
    install.installed = shared.installed;
    install.channel = channel;
    install.keys = shared.keys;
    install.baseUrl = shared.baseUrl;
    install.now = time( nullptr );
    install.abort = &shared.abort;

    gDesktopUpdate::Result const result = gDesktopUpdate::CheckAndStage( install, []( std::string const & url, std::function< bool( char const *, size_t ) > const & sink ) { return gDesktopUpdate::HttpFetch( url, sink ); } );
    switch ( result.outcome )
    {
    case gDesktopUpdate::Outcome::UpToDate:
        Log( channel + ": nothing new, manifest says desktop." + std::to_string( result.release ) );
        // "update and restart" with nothing to restart into says why once, and ends: the newest release did not start here (it was
        // rolled back), or the channel has nothing newer yet. The checks after it say "current" again
        if ( ask && result.release > shared.installed )
        {
            char name[32];
            SetPhase( "failed", std::string( "Retrocycles " ) + gUpdReleaseName( result.release, name, sizeof( name ) ) + " did not start on this computer", 0 );
        }
        else if ( ask )
            SetPhase( "failed", "no newer release is out yet", 0 );
        else
            SetPhase( "current", std::string(), 0 );
        if ( ask )
            shared.restartAnswered = ask;
        break;
    case gDesktopUpdate::Outcome::Ready:
        Log( channel + ": desktop." + std::to_string( result.release ) + " waits for the next start" );
        SetPhase( "ready", std::string(), result.release );
        break;
    case gDesktopUpdate::Outcome::Refused:
    {
        std::string const why = gDesktopUpdate::RefusalName( result.refusal );
        Log( channel + ": refused: " + why );
        if ( result.refusal == gDesktopUpdate::Refusal::Network )
            shared.waitsForNet = true;
        // any other refusal ends the player's request; a network one leaves it open: the check runs again when the connection is back
        else if ( ask )
            shared.restartAnswered = ask;
        // a channel behind the release that runs is normal after switching to it, and no fault
        SetPhase( result.refusal == gDesktopUpdate::Refusal::Rollback ? "current" : "failed", result.refusal == gDesktopUpdate::Refusal::Rollback ? std::string() : why );
        break;
    }
    }
}

static void Thread( Shared * shared )
{
#ifdef WIN32
    // low priority for the CPU and for the disk: a download never competes with a frame
    SetThreadPriority( GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN );
#endif
    // a test does not wait
    char const * const waitText = getenv( "RETROCYCLES_UPDATE_WAIT" );
    int const firstWait = waitText ? atoi( waitText ) : 20;

    {
        // not before this release has told the launcher that it runs: the launcher then owns the state file
        std::unique_lock< std::mutex > lock( shared->mutex );
        shared->wake.wait( lock, [shared] { return shared->itStarted; } );
        // the first check a little after the start; the player's "update and restart" does not wait for it
        shared->wake.wait_for( lock, std::chrono::seconds( firstWait ), [shared] { return shared->forceOnce; } );
        // the first turn comes now: a "check now" asked meanwhile is that turn, not a second one after it
        shared->checkNow = false;
    }

    while ( !shared->abort.load() )
    {
        bool force = false;
        {
            std::lock_guard< std::mutex > lock( shared->mutex );
            force = shared->forceOnce;
            shared->forceOnce = false;
        }
        // the player's request this turn answers: one no turn answered yet (gDesktopUpdateNow counts up before it wakes the thread)
        unsigned const asked = shared->restartAsked.load();
        unsigned const ask = asked != shared->restartAnswered.load() ? asked : 0;
        if ( gDesktopNet::Current() == gDesktopNet::State::Offline )
        {
            // no request with no connection: the check runs when it comes back (the listener in gDesktopUpdateStart). The player's
            // "update and restart" says why it did not run, and its notice keeps the button
            shared->waitsForNet = true;
            Log( "no network connection: the check waits for it" );
            if ( force )
                SetPhase( "failed", "no network connection", -1 );
            else
                SetPhase( "offline" );
        }
        else
        {
            shared->waitsForNet = false;
            try
            {
                CheckOnce( *shared, ask );
            }
            catch ( std::exception const & e )
            {
                Log( std::string( "the check stopped: " ) + e.what() );
                SetPhase( "failed", "stopped" );
                if ( ask )
                    shared->restartAnswered = ask;
            }
        }
        std::unique_lock< std::mutex > lock( shared->mutex );
        shared->wake.wait_for( lock, std::chrono::duration< double >( sg_checkEvery ), [shared] { return shared->checkNow; } );
        shared->checkNow = false;
    }
}

// ---- the game's side ---------------------------------------------------------------------------------

static std::string ExeFolder()
{
#ifdef WIN32
    wchar_t path[32768];
    DWORD const n = GetModuleFileNameW( nullptr, path, 32768 );
    if ( n == 0 || n >= 32768 )
        return std::string();
    return fs::path( path ).parent_path().u8string();
#elif defined( __APPLE__ )
    // app/Retrocycles.app/Contents/MacOS/armagetronad (desktop/mac/README.md): the folder that holds the bundle
    char found[4096], path[PATH_MAX];
    uint32_t size = sizeof( found );
    if ( _NSGetExecutablePath( found, &size ) != 0 || !realpath( found, path ) )
        return std::string();
    fs::path const macos = fs::path( path ).parent_path();
    if ( macos.filename() != "MacOS" || macos.parent_path().filename() != "Contents" )
        return macos.u8string();
    return macos.parent_path().parent_path().parent_path().u8string();
#else
    char path[4096];
    ssize_t const n = readlink( "/proc/self/exe", path, sizeof( path ) - 1 );
    if ( n <= 0 )
        return std::string();
    path[n] = 0;
    return fs::path( path ).parent_path().u8string();
#endif
}

#ifndef WIN32
// the launcher sees that a game runs here (on Windows the open exe says it)
static void HoldRunningLock( std::string const & root )
{
    fs::path const path = fs::u8path( root ) / "update" / "running";
    std::error_code error;
    fs::create_directories( path.parent_path(), error );
    int const fd = open( path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644 );
    if ( fd >= 0 )
        flock( fd, LOCK_SH | LOCK_NB );
    // open to the end of the process
}
#endif

void gDesktopUpdateStart()
{
    // app/armagetronad (macOS: app/Retrocycles.app) of an install or a portable folder, and nothing else: a build from source has no release.txt
    fs::path const exe = fs::u8path( ExeFolder() );
    std::error_code error;
    if ( exe.empty() || exe.filename() != "app" || !fs::exists( exe / "release.txt", error ) )
        return;

    Shared * shared = new Shared;
    shared->root = exe.parent_path().u8string();
    if ( !gDesktopUpdate::ReadInstalled( shared->root, shared->installed, shared->package ) )
    {
        delete shared;
        return;
    }
    shared->keys = gDesktopUpdate::BuiltInKeys();
    shared->baseUrl = sg_ChannelsUrl();
    shared->channel = sg_updateChannel;
    sg_lastChannel = sg_updateChannel;
    shared->phase = "idle";

    gUpdState state;
    gUpdStateParse( gDesktopUpdate::StateFile::Read( shared->root ).c_str(), &state );
    shared->rolledBack = state.rolled_back;
    if ( state.pending > 0 )
    {
        shared->ready = state.pending;
        shared->phase = "ready";
    }
    sg_shared = shared;
    WriteStartSettings( sg_updateChannel );
    {
        // "update and restart" from a room: the room to go back to, once, and only for this release (a rollback removes it unused)
        gDesktopUpdate::Rejoin rejoin;
        std::string why;
        bool const taken = gDesktopUpdate::TakeRejoin( shared->root, shared->installed, (long long)time( nullptr ), rejoin, why );
        if ( !why.empty() )
            Log( why );
        if ( taken )
        {
            std::lock_guard< std::mutex > lock( sg_rejoinMutex );
            sg_rejoinIn = rejoin;
        }
    }

    // the version servers and logs see: "0.2.9.3_alpha20261204-io-0.9.10" for desktop.91000. The configuration keeps the plain version, so
    // settings migrate as always.
    char tag[32];
    sn_programVersion = sn_programVersion + "-" + gUpdVersionTag( shared->installed, tag, sizeof( tag ) );

#ifndef WIN32
    HoldRunningLock( shared->root );
#endif
    Log( std::string( "version " ) + static_cast< char const * >( sn_programVersion ) );
    Log( "this is desktop." + std::to_string( shared->installed ) + " " + shared->package + ( shared->keys.empty() ? ", no update key: no updates" : "" ) );
    sg_signalLauncher = state.trying == shared->installed;
    if ( !sg_signalLauncher )
    {
        std::lock_guard< std::mutex > lock( shared->mutex );
        shared->itStarted = true;
    }
    // the connection: a check that waited for it, or got no answer, runs when it comes back
    gDesktopNet::OnChange( [shared]( gDesktopNet::State state )
    {
        if ( state == gDesktopNet::State::Offline || !shared->waitsForNet.load() )
            return;
        Log( "the network connection is back: the check runs now" );
        gDesktopUpdateCheckNow();
    } );
    gDesktopNet::StartWatch();
    if ( !shared->keys.empty() )
        std::thread( Thread, shared ).detach();
    else
        shared->phase = "nokeys";
    if ( sg_updateNowAtStart )
        gDesktopUpdateNow();
}

void gDesktopUpdateDisplayReady()
{
    if ( sg_shared && sg_displayReadyAt < 0 )
    {
        sg_displayReadyAt = tRealSysTimeFloat();
        sg_framesSinceReady = 0;
    }
}

static void SignalLauncher()
{
    fs::path const folder = fs::u8path( sg_shared->root ) / "update";
    {
        std::ofstream out( folder / "started.tmp", std::ios::binary | std::ios::trunc );
        out << "desktop." << sg_shared->installed << "\n";
    }
    std::error_code error;
    fs::rename( folder / "started.tmp", folder / "started.txt", error );
    Log( "told the launcher that this release runs" );
}

// ---- "update and restart" ----------------------------------------------------------------------------

// The launcher the player starts (make_package.py names it, the same in both packages). An older Classic install has the
// Classic name, which its launcher keeps when it replaces itself. An AppImage install has
// none in its root: then this release's own copy in app/, told where the root is. Empty: no restart (macOS, or no launcher).
static fs::path LauncherPath( bool & needsRoot )
{
    needsRoot = false;
    if ( !sg_shared )
        return fs::path();
#ifdef __APPLE__
    return fs::path();
#else
    fs::path const root = fs::u8path( sg_shared->root );
    std::error_code error;
#ifdef WIN32
    for ( char const * name : { "Retrocycles.exe", "Retrocycles Classic.exe" } )
        if ( fs::exists( root / name, error ) )
            return root / name;
    return fs::path();
#else
    for ( char const * name : { "retrocycles", "retrocycles-classic" } )
        if ( fs::exists( root / name, error ) )
            return root / name;
    fs::path const own = root / "app" / "launcher";
    needsRoot = fs::exists( own, error );
    return needsRoot ? own : fs::path();
#endif
#endif
}

// The arguments the player gave, without the program and without the folders that the launcher puts first (it adds them again).
template< class S >
static std::vector< S > PlayerArguments( std::vector< S > all, S const & datadir, S const & configdir )
{
    if ( !all.empty() )
        all.erase( all.begin() );
    if ( all.size() >= 4 && all[0] == datadir && all[2] == configdir )
        all.erase( all.begin(), all.begin() + 4 );
    return all;
}

#ifdef WIN32
static std::wstring QuoteArgument( std::wstring const & arg )
{
    if ( !arg.empty() && arg.find_first_of( L" \t\"" ) == std::wstring::npos )
        return arg;
    std::wstring out = L"\"";
    size_t slashes = 0;
    for ( wchar_t c : arg )
    {
        if ( c == L'\\' )
            ++slashes;
        else
        {
            if ( c == L'"' )
                out.append( slashes + 1, L'\\' );
            slashes = 0;
        }
        out += c;
    }
    out.append( slashes, L'\\' );
    return out + L"\"";
}
#endif

// Starts the launcher, which waits until this game has ended and then swaps to the release that waits, and quits.
static void RestartIntoUpdate()
{
    bool needsRoot = false;
    fs::path const launcher = LauncherPath( needsRoot );
    if ( launcher.empty() )
    {
        Log( "update and restart: no launcher to start, the update waits for the next start" );
        return;
    }
    if ( !sg_rejoinOut.kind.empty() )
    {
        // the new release goes back to the room by itself (only it: the file names it)
        gDesktopUpdate::Rejoin rejoin = sg_rejoinOut;
        rejoin.release = gDesktopUpdateReadyRelease();
        rejoin.written = (long long)time( nullptr );
        if ( gDesktopUpdate::WriteRejoin( sg_shared->root, rejoin ) )
            Log( "update and restart: desktop." + std::to_string( rejoin.release ) + " goes back to " + rejoin.kind + " " + rejoin.target );
        else
            Log( "update and restart: the room could not be written down, the new release starts in the menu" );
    }
    bool started = false;
#ifdef WIN32
    std::vector< std::wstring > all;
    int count = 0;
    if ( wchar_t ** argv = CommandLineToArgvW( GetCommandLineW(), &count ) )
    {
        for ( int i = 0; i < count; ++i )
            all.push_back( argv[i] );
        LocalFree( argv );
    }
    std::wstring line = QuoteArgument( launcher.wstring() );
    for ( auto const & arg : PlayerArguments< std::wstring >( all, L"--datadir", L"--configdir" ) )
        line += L" " + QuoteArgument( arg );
    SetEnvironmentVariableW( L"RETROCYCLES_RESTART_WAIT", L"30" );
    // the launcher waits for this process to end before the swap (desktop/launcher/launcher.c, WaitForOldGame)
    SetEnvironmentVariableW( L"RETROCYCLES_RESTART_PID", std::to_wstring( GetCurrentProcessId() ).c_str() );
    STARTUPINFOW startup;
    ZeroMemory( &startup, sizeof( startup ) );
    startup.cb = sizeof( startup );
    PROCESS_INFORMATION process;
    ZeroMemory( &process, sizeof( process ) );
    std::wstring const folder = launcher.parent_path().wstring();
    if ( CreateProcessW( launcher.c_str(), &line[0], nullptr, nullptr, FALSE, 0, nullptr, folder.c_str(), &startup, &process ) )
    {
        CloseHandle( process.hThread );
        CloseHandle( process.hProcess );
        started = true;
    }
#else
    std::vector< std::string > all;
    {
        std::ifstream in( "/proc/self/cmdline", std::ios::binary );
        std::string arg;
        while ( std::getline( in, arg, '\0' ) )
            all.push_back( arg );
    }
    std::vector< std::string > args = PlayerArguments< std::string >( all, "--datadir", "--configdir" );
    std::string const path = launcher.u8string();
    std::vector< char * > argv;
    argv.push_back( const_cast< char * >( path.c_str() ) );
    for ( auto & arg : args )
        argv.push_back( &arg[0] );
    argv.push_back( nullptr );
    setenv( "RETROCYCLES_RESTART_WAIT", "30", 1 );
    setenv( "RETROCYCLES_RESTART_PID", std::to_string( getpid() ).c_str(), 1 );
    if ( needsRoot )
        setenv( "RETROCYCLES_ROOT", sg_shared->root.c_str(), 1 );
    pid_t const child = fork();
    if ( child == 0 )
    {
        setsid();
        execv( path.c_str(), argv.data() );
        _exit( 127 );
    }
    started = child > 0;
#endif
    if ( !started )
    {
        Log( "update and restart: the launcher did not start, the update waits for the next start" );
        return;
    }
    Log( "update and restart: the launcher starts desktop." + std::to_string( gDesktopUpdateReadyRelease() ) + ", this game quits" );
    uMenu::quickexit = uMenu::QuickExit_Total;
}

// the player's request as the notices show it: open, or ended with no release while the phase says why ("failed"). Once a later
// check says something else, the ended request shows no more
static bool RestartShown( std::string const & phase )
{
    if ( sg_restartRefused && phase != "failed" )
        sg_restartRefused = false;
    return sg_restartWanted || sg_restartRefused;
}

// every frame: a look at a few values, nothing more
static void UpdateFrame()
{
    if ( !sg_shared )
        return;
    if ( sg_displayReadyAt >= 0 && !sg_shared->itStarted )
    {
        ++sg_framesSinceReady;
        if ( sg_framesSinceReady >= 30 && tRealSysTimeFloat() > sg_displayReadyAt + 5 )
        {
            if ( sg_signalLauncher )
                SignalLauncher();
            {
                std::lock_guard< std::mutex > lock( sg_shared->mutex );
                sg_shared->itStarted = true;
            }
            sg_shared->wake.notify_all();
        }
    }
    if ( sg_lastChannel != sg_updateChannel )
    {
        sg_lastChannel = sg_updateChannel;
        sg_shared->channel = sg_updateChannel;
        WriteStartSettings( sg_updateChannel );
        ++sg_shared->version;
        gDesktopUpdateCheckNow();
    }
    // "update and restart" that a check answered with no release to restart into: the request ends here
    if ( sg_restartWanted && !sg_restartDone && sg_shared->restartAnswered.load() == sg_shared->restartAsked.load() )
    {
        sg_restartWanted = false;
        sg_restartRefused = true;
        Log( "update and restart: no release to restart into, the request ends" );
        ++sg_shared->version;
    }
    // "update and restart": the release is downloaded and verified, so the launcher can swap it in now
    if ( sg_restartWanted && !sg_restartDone && sn_GetNetState() == nSTANDALONE && gDesktopUpdateReadyRelease() > 0 )
    {
        sg_restartDone = true;
        RestartIntoUpdate();
    }
    if ( ( sg_restartWanted || sg_restartRefused ) && !sg_restartDone && uMenu::MenuActive() && sr_glOut )
    {
        std::string phase, error;
        {
            std::lock_guard< std::mutex > lock( sg_shared->mutex );
            phase = sg_shared->phase;
            error = sg_shared->error;
        }
        if ( RestartShown( phase ) )
        {
            sr_ResetRenderState( true );
            Color( 1, 1, .6 );
            rTextField line( -.95, -.82, .022, .044 );
            tOutput text;
            if ( phase == "failed" )
            {
                text.SetTemplateParameter( 1, error.c_str() );
                text << "$desktop_update_now_failed_line";
            }
            else
                text << "$desktop_update_now_line";
            line << text;
        }
    }
    // the classic menus, out of any network game: one line at the bottom for 20 s. The menus hide the console, so it is drawn here, in the frame's
    // own pass. In a match nothing shows; the page has its own notice.
    if ( uMenu::MenuActive() && sn_GetNetState() == nSTANDALONE && !sg_classicNoticeDone && !gHudMenuShown() )
    {
        int const ready = gDesktopUpdateReadyRelease();
        if ( ready > 0 )
        {
            double const now = tRealSysTimeFloat();
            if ( sg_classicNoticeUntil < 0 )
                sg_classicNoticeUntil = now + 20;
            if ( now > sg_classicNoticeUntil )
                sg_classicNoticeDone = true;
            else if ( sr_glOut )
            {
                sr_ResetRenderState( true );
                Color( 1, 1, .6 );
                rTextField line( -.95, -.82, .022, .044 );
                tOutput text;
                text.SetTemplateParameter( 1, ready );
                text << "$desktop_update_ready_line";
                line << text;
            }
        }
    }
}
static rPerFrameTask sg_updateFrameTask( &UpdateFrame );

unsigned gDesktopUpdateStatusVersion()
{
    return sg_shared ? sg_shared->version.load() : 0;
}

std::string gDesktopUpdateStatusJson()
{
    nlohmann::json out;
    out["managed"] = sg_shared != nullptr;
    if ( sg_shared )
    {
        std::lock_guard< std::mutex > lock( sg_shared->mutex );
        out["release"] = "desktop." + std::to_string( sg_shared->installed );
        out["channel"] = sg_shared->channel.load() == 1 ? "test" : "stable";
        out["phase"] = sg_shared->phase;
        out["ready"] = sg_shared->ready;
        out["rolledBack"] = sg_shared->rolledBack;
        out["error"] = sg_shared->error;
        out["canRestart"] = gDesktopUpdateCanRestart();
        out["restarting"] = RestartShown( sg_shared->phase );
    }
    {
        std::lock_guard< std::mutex > lock( sg_rejoinMutex );
        if ( !sg_rejoinIn.kind.empty() )
            out["rejoin"] = ( sg_rejoinIn.kind == "udp" ? "udp://" : sg_rejoinIn.kind + ":" ) + sg_rejoinIn.target;
    }
    return out.dump();
}

int gDesktopUpdateRelease()
{
    return sg_shared ? sg_shared->installed : 0;
}

int gDesktopUpdateReadyRelease()
{
    if ( !sg_shared )
        return 0;
    std::lock_guard< std::mutex > lock( sg_shared->mutex );
    return sg_shared->ready;
}

int gDesktopUpdateRolledBack()
{
    if ( !sg_shared )
        return 0;
    std::lock_guard< std::mutex > lock( sg_shared->mutex );
    return sg_shared->rolledBack;
}

void gDesktopUpdateRollbackSeen()
{
    if ( !sg_shared )
        return;
    {
        std::lock_guard< std::mutex > lock( sg_shared->mutex );
        sg_shared->rolledBack = 0;
    }
    ++sg_shared->version;
    // through the state's lock: the updater's thread and the launcher write the same file
    gDesktopUpdate::StateFile::Change( sg_shared->root, []( gUpdState & state )
    {
        if ( !state.rolled_back )
            return false;
        state.rolled_back = 0;
        return true;
    } );
}

void gDesktopUpdateCheckNow()
{
    if ( !sg_shared )
        return;
    {
        std::lock_guard< std::mutex > lock( sg_shared->mutex );
        sg_shared->checkNow = true;
    }
    sg_shared->wake.notify_all();
}

// "udp://host:port" or "room:<id>": the strict formats of gDesktopUpdate::Rejoin. Anything else: no way back, the menu.
static void SetRejoinTarget( std::string const & target )
{
    gDesktopUpdate::Rejoin rejoin;
    if ( target.compare( 0, 6, "udp://" ) == 0 && gDesktopUpdate::ValidRejoinAddress( target.substr( 6 ) ) )
    {
        rejoin.kind = "udp";
        rejoin.target = target.substr( 6 );
    }
    else if ( target.compare( 0, 5, "room:" ) == 0 && gDesktopUpdate::ValidRejoinRoom( target.substr( 5 ) ) )
    {
        rejoin.kind = "room";
        rejoin.target = target.substr( 5 );
    }
    else if ( target.compare( 0, 6, "match:" ) == 0 && gDesktopUpdate::ValidRejoinMatch( target.substr( 6 ) ) )
    {
        rejoin.kind = "match";
        rejoin.target = target.substr( 6 );
    }
    else if ( target.empty() && !sg_lastServer.empty() )
    {
        // no room named: the server this game connected to last (the classic menus, or the page's own UDP connect)
        rejoin.kind = "udp";
        rejoin.target = sg_lastServer;
    }
    else if ( !target.empty() )
        Log( "update and restart: the room to go back to has no valid form, the new release starts in the menu" );
    sg_rejoinOut = rejoin;
}

void gDesktopUpdateNow()
{
    gDesktopUpdateNow( std::string() );
}

void gDesktopUpdateNow( std::string const & rejoin )
{
    if ( !sg_shared )
    {
        sg_updateNowAtStart = true;
        return;
    }
    SetRejoinTarget( rejoin );
    // a new request: the next check answers it (the thread reads the serial after it wakes)
    sg_shared->restartAsked = sg_shared->restartAsked.load() + 1;
    sg_restartWanted = gDesktopUpdateCanRestart();
    sg_restartRefused = false;
    sg_restartDone = false;
    Log( sg_restartWanted ? "update and restart: asked" : "update now: asked, no restart possible here" );
    {
        std::lock_guard< std::mutex > lock( sg_shared->mutex );
        sg_shared->forceOnce = true;
        // a release that waits already restarts at the next frame; a check goes out anyway, for a newer one
        sg_shared->checkNow = true;
    }
    ++sg_shared->version;
    sg_shared->wake.notify_all();
}

// the same from the console or a configuration file (help text: desktop_update_now_help)
static void sg_UpdateNowCommand( std::istream & )
{
    gDesktopUpdateNow();
}
static tConfItemFunc sg_updateNowConf( "DESKTOP_UPDATE_NOW", &sg_UpdateNowCommand );

bool gDesktopUpdateCanRestart()
{
    bool needsRoot = false;
    return sg_shared && !sg_shared->keys.empty() && !LauncherPath( needsRoot ).empty();
}

bool gDesktopUpdateTooOldReason( std::string const & reason )
{
    return gDesktopUpdate::TooOldReason( reason );
}

void gDesktopUpdateRejoinTaken()
{
    {
        std::lock_guard< std::mutex > lock( sg_rejoinMutex );
        if ( sg_rejoinIn.kind.empty() )
            return;
        sg_rejoinIn = gDesktopUpdate::Rejoin();
    }
    if ( sg_shared )
        ++sg_shared->version;
}

bool gDesktopUpdateTakeClassicRejoin( std::string & host, int & port )
{
    gDesktopUpdate::Rejoin rejoin;
    {
        std::lock_guard< std::mutex > lock( sg_rejoinMutex );
        rejoin = sg_rejoinIn;
        sg_rejoinIn = gDesktopUpdate::Rejoin();
    }
    if ( rejoin.kind != "udp" )
    {
        if ( !rejoin.kind.empty() )
            Log( "rejoin: a room of the platform, which the classic menus cannot join: the menu" );
        return false;
    }
    size_t const colon = rejoin.target.rfind( ':' );
    host = rejoin.target.substr( 0, colon );
    if ( host.size() > 2 && host.front() == '[' )
        host = host.substr( 1, host.size() - 2 );
    port = atoi( rejoin.target.c_str() + colon + 1 );
    Log( "rejoin: the classic menus connect to " + rejoin.target );
    return true;
}

void gDesktopUpdateNoteServer( std::string const & host, int port )
{
    std::string const bracketed = host.find( ':' ) != std::string::npos ? "[" + host + "]" : host;
    std::string const target = bracketed + ":" + std::to_string( port );
    sg_lastServer = gDesktopUpdate::ValidRejoinAddress( target ) ? target : std::string();
    // the player went on to a room: an open "update and restart" ends, so a release that comes later never takes them out of this
    // room, nor back to the one that refused them
    if ( sg_shared && !sg_restartDone && ( sg_restartWanted || sg_restartRefused ) )
    {
        sg_restartWanted = false;
        sg_restartRefused = false;
        sg_shared->restartAnswered = sg_shared->restartAsked.load();
        Log( "update and restart: the player joined a room, the request ends" );
        ++sg_shared->version;
    }
}

static void UpdateNowFromClassicMenu()
{
    gDesktopUpdateNow( std::string() );
}

// ---- the classic menus --------------------------------------------------------------------------------

void gDesktopUpdateTooOldMenu()
{
    if ( !sg_shared )
        return;
    if ( !gDesktopUpdateCanRestart() )
    {
        uMenu::Message( tOutput( "$desktop_update_too_old_title" ), tOutput( "$desktop_update_too_old_manual" ), 30 );
        gDesktopUpdateCheckNow();
        return;
    }
    // items show in reverse order of creation: "update and restart" on top, selected, with the room's demand as its help text. While it
    // downloads, the menu stays and the frame task draws the progress line; at the restart the game quits.
    uMenu menu( "$desktop_update_too_old_title" );
    uMenuItemExit later( &menu, "$desktop_update_later_text", "$desktop_update_later_help" );
    uMenuItemFunction now( &menu, "$desktop_update_now_text", "$desktop_update_too_old_text", &UpdateNowFromClassicMenu );
    menu.Enter();
}

void gDesktopUpdateClassicNotice()
{
    if ( !sg_shared )
        return;
    int const rolledBack = gDesktopUpdateRolledBack();
    if ( rolledBack > 0 )
    {
        tOutput text;
        text.SetTemplateParameter( 1, rolledBack );
        text << "$desktop_update_rolled_back";
        uMenu::Message( tOutput( "$desktop_update_title" ), text, 15 );
        gDesktopUpdateRollbackSeen();
    }
}

void gDesktopUpdateClassicMenu()
{
    uMenu menu( "$desktop_update_title" );
    uMenuItemFunction check( &menu, "$desktop_update_check_text", "$desktop_update_check_help", &gDesktopUpdateCheckNow );
    uMenuItemSelection< int > channel( &menu, "$desktop_update_channel_text", "$desktop_update_channel_help", sg_updateChannel );
    channel.NewChoice( "$desktop_update_channel_test", "$desktop_update_channel_test_help", 1 );
    channel.NewChoice( "$desktop_update_channel_stable", "$desktop_update_channel_stable_help", 0 );
    menu.Enter();
}

// ---- the check at the start ---------------------------------------------------------------------------
// The launcher runs app/armagetronad --desktop-update-check before the game, when no verified release waits. It looks at the channel with a
// short time limit, and when a newer release is there it downloads and verifies it with CheckAndStage (all the usual checks) and shows a
// small window with the size and "PLAY NOW". Exit code 20: a release waits now, the launcher swaps to it. Anything else: the launcher starts
// the release that is there, as before, and the game's own background check goes on as always.

namespace
{
int const sg_checkReady = 20;

// to the first byte of the manifest; the manifest and its signature together get twice this
int StartLimitMs()
{
    char const * const text = getenv( "RETROCYCLES_UPDATE_START_LIMIT_MS" );
    int const value = text ? atoi( text ) : 0;
    return value >= 100 && value <= 60000 ? value : 1500;
}

// a download that gets no byte for this long stops, and the release that is there starts
int StallLimitMs()
{
    char const * const text = getenv( "RETROCYCLES_UPDATE_STALL_MS" );
    int const value = text ? atoi( text ) : 0;
    return value >= 500 && value <= 600000 ? value : 10000;
}

struct StartCheck
{
    std::atomic< int > stage{ 0 }; // 0 manifest asked, 1 its first byte came, 2 package download, 3 done
    std::atomic< bool > abort{ false };
    std::atomic< uint64_t > got{ 0 };
    std::atomic< uint64_t > size{ 0 };
    std::atomic< int > release{ 0 };
    gDesktopUpdate::Result result;
};

// update/download.txt says to the launcher that a download makes progress, so it does not stop this process at its limit
void DownloadMarker( std::string const & root, bool on )
{
    fs::path const path = fs::u8path( root ) / "update" / "download.txt";
    std::error_code error;
    if ( on )
    {
        std::ofstream out( path, std::ios::binary | std::ios::trunc );
        out << "download\n";
    }
    else
        fs::remove( path, error );
}

// the launcher removes update/download.txt once this process has ended: removed here, the launcher could see this process at its limit
// with no marker in the moment before the exit, and stop it
[[noreturn]] void EndCheck( std::string const & root, int code )
{
    (void)root;
    // the check's thread may still wait for a server: the process ends with it
    fflush( nullptr );
    _exit( code );
}

double Seconds( std::chrono::steady_clock::time_point since )
{
    return std::chrono::duration< double >( std::chrono::steady_clock::now() - since ).count();
}

} // namespace

int gDesktopUpdateCheckAtStart()
{
    auto const t0 = std::chrono::steady_clock::now();
    fs::path const exe = fs::u8path( ExeFolder() );
    std::error_code error;
    if ( exe.empty() || exe.filename() != "app" || !fs::exists( exe / "release.txt", error ) )
        return 0;
    Shared * shared = new Shared;
    shared->root = exe.parent_path().u8string();
    std::string const root = shared->root;
    if ( !gDesktopUpdate::ReadInstalled( root, shared->installed, shared->package ) )
        return 0;
    sg_shared = shared; // for Log only: no thread and no frame in this mode

    // no file (the first start of an install, or the first start after an older release) or a file that is not valid: the stable channel.
    // So an old installer updates at its first start.
    int channel = 0;
    if ( !gDesktopUpdate::ParseStartSettings( ReadText( gDesktopUpdate::StartSettingsPath( root ) ), channel ) )
    {
        channel = 0;
        Log( "start check: no update settings from the game yet, the stable channel" );
    }
    std::vector< gDesktopUpdate::Key > const keys = gDesktopUpdate::BuiltInKeys();
    if ( keys.empty() )
    {
        Log( "start check: no update key in this build, no check" );
        return 0;
    }
    // no connection at all (no route, gDesktopNet.h): the game starts at once, and its own check runs when the connection comes back.
    // Before any network call.
    if ( gDesktopNet::Now() == gDesktopNet::State::Offline )
    {
        Log( "start check: no network connection, no check, the game starts" );
        return 0;
    }
    gUpdState state;
    gUpdStateParse( gDesktopUpdate::StateFile::Read( root ).c_str(), &state );
    if ( state.pending > 0 || state.trying > 0 )
        return 0;
    OneChecker lock( root );
    if ( !lock.Got() )
    {
        Log( "start check: another game of this install is checking, no check" );
        return 0;
    }

    int const limit = StartLimitMs();
    std::string const channelName = channel == 1 ? "test" : "stable";
    // shared with the thread, which this process does not wait for
    StartCheck * check = new StartCheck;
    gDesktopUpdate::Install install;
    install.root = root;
    install.package = shared->package;
    install.installed = shared->installed;
    install.channel = channelName;
    install.keys = keys;
    install.baseUrl = sg_ChannelsUrl();
    install.now = time( nullptr );
    install.abort = &check->abort;
    install.onDownload = [check, root]( int release, uint64_t size )
    {
        check->release = release;
        check->size = size;
        DownloadMarker( root, true );
        check->stage = 2;
    };
    gDesktopUpdate::Fetch const fetch = [check, limit]( std::string const & address, std::function< bool( char const *, size_t ) > const & sink )
    {
        bool const package = check->stage.load() >= 2;
        return gDesktopUpdate::HttpFetch( address, [check, package, &sink]( char const * data, size_t size )
        {
            if ( package )
                check->got += size;
            else if ( check->stage.load() == 0 )
                check->stage = 1;
            return sink( data, size );
        }, package ? 0 : limit );
    };
    std::thread( [check, install, fetch]
    {
        check->result = gDesktopUpdate::CheckAndStage( install, fetch );
        check->stage = 3;
    } ).detach();

    char text[160];
    // the manifest: no long wait for it
    while ( check->stage.load() < 2 )
    {
        int const ms = int( Seconds( t0 ) * 1000 );
        if ( check->stage.load() == 0 && ms > limit )
        {
            snprintf( text, sizeof( text ), "start check: %s: no answer in %d ms, the game starts", channelName.c_str(), limit );
            Log( text );
            EndCheck( root, 0 );
        }
        if ( ms > 2 * limit )
        {
            snprintf( text, sizeof( text ), "start check: %s: the manifest took more than %d ms, the game starts", channelName.c_str(), 2 * limit );
            Log( text );
            EndCheck( root, 0 );
        }
        std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
    }

    if ( check->stage.load() == 2 )
    {
        // a download: the window, until it is done, the player chooses PLAY NOW, or no byte comes for a while
        bool const shown = gDesktopUpdateWindowOpen();
        snprintf( text, sizeof( text ), "start check: %s: desktop.%d (%llu bytes) downloads before the start%s", channelName.c_str(), check->release.load(),
                  (unsigned long long)check->size.load(), shown ? "" : ", no window" );
        Log( text );
        uint64_t lastGot = 0;
        auto lastByte = std::chrono::steady_clock::now();
        int const stall = StallLimitMs();
        while ( check->stage.load() == 2 )
        {
            uint64_t const got = check->got.load();
            if ( got != lastGot )
            {
                lastGot = got;
                lastByte = std::chrono::steady_clock::now();
            }
            bool const playNow = shown && gDesktopUpdateWindowFrame( check->release.load(), got, check->size.load() );
            bool const stalled = Seconds( lastByte ) * 1000 > stall;
            if ( playNow || stalled )
            {
                check->abort = true;
                gDesktopUpdateWindowClose();
                // the thread stops at its next block: a little time, so it leaves no half-written folder behind
                for ( int i = 0; i < 200 && check->stage.load() != 3; ++i )
                    std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
                Log( playNow ? "start check: the player chose PLAY NOW, the game starts, the download goes on in the game"
                             : "start check: the download stalled, the game starts, the download goes on in the game" );
                EndCheck( root, 0 );
            }
            std::this_thread::sleep_for( std::chrono::milliseconds( 30 ) );
        }
    }

    gDesktopUpdateWindowClose();
    gDesktopUpdate::Result const result = check->result;
    int const ms = int( Seconds( t0 ) * 1000 );
    switch ( result.outcome )
    {
    case gDesktopUpdate::Outcome::Ready:
        snprintf( text, sizeof( text ), "start check: %s: desktop.%d is ready after %d ms, the launcher starts it", channelName.c_str(), result.release, ms );
        Log( text );
        EndCheck( root, sg_checkReady );
    case gDesktopUpdate::Outcome::UpToDate:
        snprintf( text, sizeof( text ), "start check: %s: nothing new (desktop.%d) in %d ms", channelName.c_str(), result.release, ms );
        Log( text );
        break;
    case gDesktopUpdate::Outcome::Refused:
        snprintf( text, sizeof( text ), "start check: %s: refused: %s, the game starts", channelName.c_str(), gDesktopUpdate::RefusalName( result.refusal ) );
        Log( text );
        break;
    }
    EndCheck( root, 0 );
}
