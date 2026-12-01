// See gCrashReport.h.

#include "gCrashReport.h"
#include "gCrashCapture.h"
#include "gCrashReportCore.h"
#include "gDesktopUpdate.h"
#include "gDesktopUpdateFetch.h"
#include "gGame.h"
#ifdef AA_GLES2
#include "gBrowser.h"
#include "gBrowserQuality.h"
#endif

#include "rScreen.h"
#include "tConfiguration.h"
#include "tDirectories.h"
#include "tSysTime.h"
#include "uMenu.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

#ifdef WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

// 0 ask, 1 always send, 2 never: the reports are deleted
static int sg_crashReports = 0;
static tConfItem< int > sg_crashReportsConf( "CRASH_REPORTS", sg_crashReports );

namespace
{
char const * const sg_defaultPlatform = "https://api.retrocycles.io";

std::string sg_folder;             // UTF-8, empty: no reports
std::vector< std::string > sg_ask; // the reports of earlier runs that wait for the player's answer
bool sg_classicAsked = false;
bool sg_gpuKnown = false;
double sg_nextQuality = 0;

void Log( std::string const & line )
{
    std::printf( "crash reports: %s\n", line.c_str() );
    std::fflush( stdout );
}

std::string PlatformUrl()
{
#ifdef AA_DESKTOP_TEST_BUILD
    // a test build can name another platform
    char const * const url = getenv( "RETROCYCLES_PLATFORM_URL" );
    return url && *url ? url : sg_defaultPlatform;
#else
    return sg_defaultPlatform;
#endif
}

std::string CrashFolder()
{
    tString const & user = tDirectories::UserData();
    if ( user.Len() <= 1 )
        return std::string();
    std::string const narrow( static_cast< char const * >( user ) );
#ifdef WIN32
    // the user folder is in the system's code page (APPDATA as getenv gives it); the reports' files take UTF-8
    int const size = MultiByteToWideChar( CP_ACP, 0, narrow.c_str(), -1, nullptr, 0 );
    if ( size <= 1 )
        return std::string();
    std::wstring wide( size_t( size ), L'\0' );
    MultiByteToWideChar( CP_ACP, 0, narrow.c_str(), -1, &wide[0], size );
    wide.resize( size_t( size - 1 ) );
    return ( fs::path( wide ) / "crashes" ).u8string();
#else
    return ( fs::u8path( narrow ) / "crashes" ).u8string();
#endif
}

void Remove( std::string const & path )
{
    std::error_code error;
    fs::remove( fs::u8path( path ), error );
}

// on a thread of its own: a slow platform costs no frame. Each report the platform answered is deleted; one without an answer waits for the next start.
void SendAll( std::string platform, std::vector< std::string > files )
{
#ifdef WIN32
    SetThreadPriority( GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL );
#endif
    int sent = 0, refused = 0, unreadable = 0, kept = 0;
    for ( std::string const & path : files )
    {
        std::ifstream in( fs::u8path( path ), std::ios::binary );
        std::stringstream text;
        text << in.rdbuf();
        in.close();
        gCrashReportData report;
        if ( !gCrashParse( text.str(), report ) )
        {
            Remove( path );
            ++unreadable;
            continue;
        }
        std::string response;
        long status = 0;
        // no bearer: a report is linked to no account
        if ( gDesktopUpdate::HttpPostJson( platform + "/v1/desktop/crash", gCrashJson( report ), std::string(), response, status ) )
        {
            Remove( path );
            if ( status >= 200 && status < 300 )
                ++sent;
            else
                ++refused;
        }
        else
            ++kept;
    }
    Log( std::to_string( sent ) + " sent, " + std::to_string( refused ) + " refused by the platform, " + std::to_string( unreadable ) + " unreadable, "
         + std::to_string( kept ) + " kept for the next start (no answer)" );
}

void Send( std::vector< std::string > const & files )
{
    if ( files.empty() )
        return;
    std::thread( SendAll, PlatformUrl(), files ).detach();
}
}

void gCrashReportInstall()
{
    sg_folder = CrashFolder();
    gCrashCaptureInstall( sg_folder );
}

#ifdef AA_DESKTOP_TEST_BUILD
static void sg_TestCrashAtStart();
#endif

void gCrashReportStart()
{
    if ( sg_folder.empty() )
        return;
    int const release = gDesktopUpdateRelease();
    if ( release > 0 )
        snprintf( gCrashCaptureContext().release, sizeof( gCrashCaptureContext().release ), "desktop.%d", release );
    if ( !gCrashCaptureHasBuildId() )
        Log( "this build has no build id: a report cannot be matched to its binary" );
#ifdef AA_DESKTOP_TEST_BUILD
    sg_TestCrashAtStart();
#endif

    gCrashKeepNewest( sg_folder, gCRASH_KEEP );
    std::vector< std::string > const files = gCrashList( sg_folder );
    if ( files.empty() )
        return;
    if ( sg_crashReports == 2 )
    {
        gCrashRemoveAll( sg_folder );
        Log( std::to_string( files.size() ) + " deleted (CRASH_REPORTS 2)" );
    }
    else if ( release <= 0 )
        Log( std::to_string( files.size() ) + " kept: this build is no release, it sends none" );
    else if ( sg_crashReports == 1 )
    {
        Log( "sending " + std::to_string( files.size() ) + " (CRASH_REPORTS 1)" );
        Send( files );
    }
    else
    {
        sg_ask = files;
        Log( std::to_string( files.size() ) + " wait for the player's answer" );
    }
}

void gCrashReportCaught( char const * what, bool fatal )
{
    static bool loopReported = false;
    if ( !fatal && loopReported )
        return;
    loopReported = loopReported || !fatal;
    std::string const name = gCrashCaptureNow( "caught", what ? "std_exception" : "unknown" );
    // the text of the exception goes to this log only: it can hold anything
    std::string line = std::string( fatal ? "the game stopped on an exception nobody caught" : "the frame loop caught an unknown exception, the game goes on" )
                       + ( what ? std::string( ": " ) + what : std::string() );
    line += name.empty() ? ", no report" : ", report crashes/" + name;
    Log( line );
}

int gCrashReportAsk()
{
    return int( sg_ask.size() );
}

void gCrashReportAnswer( bool send )
{
    if ( sg_ask.empty() )
        return;
    std::vector< std::string > const files = sg_ask;
    sg_ask.clear();
    if ( send )
    {
        Log( "the player said send" );
        Send( files );
    }
    else
    {
        for ( std::string const & path : files )
            Remove( path );
        Log( "the player said do not send: " + std::to_string( files.size() ) + " deleted" );
    }
}

int & gCrashReportSetting()
{
    return sg_crashReports;
}

// ---- the classic menus ---------------------------------------------------------------------------------------------

namespace
{
class gCrashAnswerItem : public uMenuItemAction
{
public:
    gCrashAnswerItem( uMenu * menu, char const * name, char const * help, bool send )
        : uMenuItemAction( menu, tOutput( name ), tOutput( help ) ), send_( send ) {}

    void Enter() override
    {
        gCrashReportAnswer( send_ );
        menu->Exit();
    }
private:
    bool send_;
};
}

void gCrashReportClassicAsk()
{
    if ( sg_ask.empty() || sg_classicAsked )
        return;
    sg_classicAsked = true;
    uMenu menu( tOutput( "$crash_reports_title" ), false );
    // the items run bottom up: "send" comes first
    gCrashAnswerItem skip( &menu, "$crash_reports_skip_text", "$crash_reports_skip_help", false );
    gCrashAnswerItem send( &menu, "$crash_reports_send_text", "$crash_reports_send_help", true );
    menu.Enter();
}

// ---- every frame: what a report says about this moment -------------------------------------------------------------

#ifdef AA_DESKTOP_TEST_BUILD
// a test build only: DESKTOP_TEST_CRASH segv|abort|terminate crashes on purpose, 2 s after the first frame with a renderer. throw: an
// exception that nobody catches, at the start. throw-frame: one in a frame, which the frame loop catches (gBrowser.cpp)
static std::string sg_testCrash;
static double sg_testCrashAt = -1;
static void sg_TestCrashConf( std::istream & s )
{
    s >> sg_testCrash;
    sg_testCrashAt = -1;
}
static tConfItemFunc sg_testCrashConfItem( "DESKTOP_TEST_CRASH", &sg_TestCrashConf );

void __attribute__( ( noinline ) ) gCrashTestFault()
{
    int volatile * volatile nowhere = nullptr;
    *nowhere = 1;
}

void __attribute__( ( noinline ) ) gCrashTestRun( std::string const & kind )
{
    if ( kind == "segv" )
        gCrashTestFault();
    else if ( kind == "abort" )
        abort();
    else if ( kind == "terminate" )
        std::terminate();
    else if ( kind == "throw-frame" )
        throw 42;
}

static void sg_TestCrashAtStart()
{
    if ( sg_testCrash != "throw" )
        return;
    sg_testCrash.clear();
    Log( "DESKTOP_TEST_CRASH throw" );
    throw 42;
}
#endif

static void sg_CrashFrame()
{
    if ( sg_folder.empty() )
        return;
    gCrashContext & context = gCrashCaptureContext();
    bool inGame = gGameRunning();
#ifdef AA_GLES2
    // the attract scene behind the menus is no game
    if ( gBrowserGetState() == gBrowser_Scene || gBrowserGetState() == gBrowser_Idle )
        inGame = false;
#endif
    context.inGame = inGame ? 1 : 0;
    if ( !sg_gpuKnown && gl_renderer.Len() > 1 )
    {
        sg_gpuKnown = true;
        gCrashPrintable( context.gpu, sizeof( context.gpu ), gl_renderer );
    }
    double const now = tRealSysTimeFloat();
    if ( now >= sg_nextQuality )
    {
        sg_nextQuality = now + 1;
#ifdef AA_GLES2
        std::string const quality = gBrowserQualityName();
        if ( quality.size() < sizeof( context.quality ) && quality != context.quality )
            memcpy( context.quality, quality.c_str(), quality.size() + 1 );
#endif
    }
#ifdef AA_DESKTOP_TEST_BUILD
    if ( !sg_testCrash.empty() && sg_gpuKnown )
    {
        if ( sg_testCrashAt < 0 )
            sg_testCrashAt = now + 2;
        else if ( now >= sg_testCrashAt )
        {
            std::string const kind = sg_testCrash;
            sg_testCrash.clear();
            Log( "DESKTOP_TEST_CRASH " + kind );
            gCrashTestRun( kind );
        }
    }
#endif
}
static rPerFrameTask sg_crashFrameTask( &sg_CrashFrame );
