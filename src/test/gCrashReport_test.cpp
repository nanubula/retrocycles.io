#include "doctest.h"

#include "gCrashCapture.h"
#include "gCrashReportCore.h"

#include "thirdparty/nlohmann/json.hpp"

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

#if defined( __linux__ ) && defined( __GLIBC__ )
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#endif

// The desktop client's crash reports: what a report holds, the strict reader, the body for the platform, the folder. On Linux also a
// real crash in a child process, through the signal handler.
namespace fs = std::filesystem;

namespace
{
void Fill( char * out, size_t size, char const * text )
{
    strncpy( out, text, size - 1 );
    out[ size - 1 ] = 0;
}

gCrashContext Context()
{
    gCrashContext c;
    memset( &c, 0, sizeof( c ) );
    Fill( c.release, sizeof( c.release ), "desktop.12" );
    Fill( c.build, sizeof( c.build ), "0123456789abcdef0123456789abcdef1" );
    Fill( c.os, sizeof( c.os ), "windows" );
    Fill( c.osVersion, sizeof( c.osVersion ), "10.0.19045" );
    Fill( c.arch, sizeof( c.arch ), "x86_64" );
    Fill( c.gpu, sizeof( c.gpu ), "NVIDIA GeForce RTX 3060/PCIe/SSE2" );
    Fill( c.quality, sizeof( c.quality ), "auto:medium" );
    c.inGame = 1;
    return c;
}

gCrashEvent Event( int frames )
{
    static gCrashEvent e;
    memset( &e, 0, sizeof( e ) );
    e.kind = "exception";
    Fill( e.code, sizeof( e.code ), "0xc0000005" );
    e.uptime = 345;
    for ( int i = 0; i < frames; ++i )
    {
        Fill( e.frames[i].module, sizeof( e.frames[i].module ), i % 2 ? "ntdll.dll" : "armagetronad.exe" );
        e.frames[i].offset = 0x1a2b3c + i;
    }
    e.count = frames;
    return e;
}

std::string Text( gCrashContext const & c, gCrashEvent const & e )
{
    static char buffer[16384];
    size_t const n = gCrashFormat( c, e, buffer, sizeof( buffer ) );
    return std::string( buffer, n );
}

// the text with one line replaced (or removed: replacement empty)
std::string With( std::string const & text, std::string const & key, std::string const & replacement )
{
    std::istringstream in( text );
    std::string line, out;
    while ( std::getline( in, line ) )
    {
        if ( line.compare( 0, key.size() + 1, key + " " ) == 0 )
        {
            if ( !replacement.empty() )
                out += replacement + "\n";
            continue;
        }
        out += line + "\n";
    }
    return out;
}

fs::path TempFolder( char const * name )
{
    fs::path const path = fs::temp_directory_path() / ( std::string( "rc-crash-test-" ) + name + "-" + std::to_string( std::chrono::steady_clock::now().time_since_epoch().count() ) );
    fs::create_directories( path );
    return path;
}
}

TEST_CASE( "crash report: the text and the reader agree" )
{
    std::string const text = Text( Context(), Event( 3 ) );
    CHECK( text.find( "retrocycles crash report\nformat 1\nrelease desktop.12\n" ) == 0 );
    CHECK( text.find( "where game\n" ) != std::string::npos );
    CHECK( text.find( "frame armagetronad.exe 0x1a2b3c\n" ) != std::string::npos );
    gCrashReportData report;
    REQUIRE( gCrashParse( text, report ) );
    CHECK( report.release == "desktop.12" );
    CHECK( report.gpu == "NVIDIA GeForce RTX 3060/PCIe/SSE2" );
    CHECK( report.uptime == 345 );
    CHECK( report.kind == "exception" );
    REQUIRE( report.frames.size() == 3 );
    CHECK( report.frames[1].first == "ntdll.dll" );
    CHECK( report.frames[1].second == 0x1a2b3d );

    // empty gpu and quality are allowed
    gCrashContext c = Context();
    c.gpu[0] = 0;
    c.quality[0] = 0;
    c.inGame = 0;
    REQUIRE( gCrashParse( Text( c, Event( 1 ) ), report ) );
    CHECK( report.gpu.empty() );
    CHECK( report.where == "menu" );
}

TEST_CASE( "crash report: the format does not write past its buffer" )
{
    char small[64];
    CHECK( gCrashFormat( Context(), Event( 3 ), small, sizeof( small ) ) == 0 );
    gCrashEvent const many = Event( gCRASH_MAX_FRAMES );
    char big[16384];
    size_t const n = gCrashFormat( Context(), many, big, sizeof( big ) );
    CHECK( n > 0 );
    CHECK( strlen( big ) == n );
}

TEST_CASE( "crash report: the reader refuses what the platform refuses" )
{
    std::string const good = Text( Context(), Event( 2 ) );
    gCrashReportData report;
    REQUIRE( gCrashParse( good, report ) );

    // no release: a build from source keeps its reports and sends none
    gCrashContext c = Context();
    c.release[0] = 0;
    CHECK( Text( c, Event( 1 ) ).find( "release none\n" ) != std::string::npos );
    CHECK_FALSE( gCrashParse( Text( c, Event( 1 ) ), report ) );

    CHECK_FALSE( gCrashParse( good.substr( good.find( '\n' ) + 1 ), report ) );       // no first line
    CHECK_FALSE( gCrashParse( With( good, "build", "" ), report ) );                 // a missing line
    CHECK_FALSE( gCrashParse( good + "build 0123456789abcdef\n", report ) );          // a line twice
    CHECK_FALSE( gCrashParse( good + "user someone\n", report ) );                    // an unknown line
    CHECK_FALSE( gCrashParse( With( good, "release", "release desktop.012" ), report ) );
    CHECK_FALSE( gCrashParse( With( good, "build", "build 0123ABCD0123" ), report ) );
    CHECK_FALSE( gCrashParse( With( good, "os", "os windows95" ), report ) );
    CHECK_FALSE( gCrashParse( With( good, "osversion", "osversion 10.0#1" ), report ) );
    CHECK_FALSE( gCrashParse( With( good, "gpu", "gpu caf\xe9" ), report ) );
    CHECK_FALSE( gCrashParse( With( good, "gpu", "gpu " + std::string( 129, 'x' ) ), report ) );
    CHECK_FALSE( gCrashParse( With( good, "quality", "quality Auto" ), report ) );
    CHECK_FALSE( gCrashParse( With( good, "where", "where lobby" ), report ) );
    CHECK_FALSE( gCrashParse( With( good, "uptime", "uptime -1" ), report ) );
    CHECK_FALSE( gCrashParse( With( good, "uptime", "uptime 1000000001" ), report ) );
    CHECK_FALSE( gCrashParse( With( good, "kind", "kind crash" ), report ) );
    CHECK_FALSE( gCrashParse( With( good, "code", "code 0xc000-0005" ), report ) );
    CHECK_FALSE( gCrashParse( With( good, "frame", "" ), report ) );                   // no frame
    CHECK_FALSE( gCrashParse( With( good, "frame", "frame C:\\Users\\name\\armagetronad.exe 0x10" ), report ) );
    CHECK_FALSE( gCrashParse( With( good, "frame", "frame /home/name/armagetronad 0x10" ), report ) );
    CHECK_FALSE( gCrashParse( With( good, "frame", "frame armagetronad 0x1A" ), report ) );
    CHECK_FALSE( gCrashParse( With( good, "frame", "frame armagetronad 0x" ), report ) );
    CHECK_FALSE( gCrashParse( With( good, "frame", "frame armagetronad 0x12345678901234567" ), report ) );
    std::string many = With( good, "frame", "" );
    for ( int i = 0; i <= gCRASH_MAX_FRAMES; ++i )
        many += "frame armagetronad 0x10\n";
    CHECK_FALSE( gCrashParse( many, report ) );
    CHECK_FALSE( gCrashParse( good + std::string( 20000, '#' ), report ) );
}

TEST_CASE( "crash report: module names keep only the file name" )
{
    char name[ gCRASH_MAX_MODULE + 1 ];
    gCrashModuleName( name, sizeof( name ), "C:\\Users\\Some Body\\AppData\\Roaming\\x\\armagetronad.exe" );
    CHECK( std::string( name ) == "armagetronad.exe" );
    gCrashModuleName( name, sizeof( name ), "/home/somebody/.local/lib/libGLX_nvidia.so.0" );
    CHECK( std::string( name ) == "libGLX_nvidia.so.0" );
    gCrashModuleName( name, sizeof( name ), "my game (1).exe" );
    CHECK( std::string( name ) == "my_game__1_.exe" );
    gCrashModuleName( name, sizeof( name ), std::string( 100, 'a' ).c_str() );
    CHECK( strlen( name ) == size_t( gCRASH_MAX_MODULE ) );
    char gpu[8];
    gCrashPrintable( gpu, sizeof( gpu ), "ab\ncd\xe9xyz" );
    CHECK( std::string( gpu ) == "ab?cd?x" );
    char hex[8];
    unsigned char const bytes[] = { 0x01, 0xab, 0xff, 0x10 };
    gCrashHex( hex, sizeof( hex ), bytes, 4 );
    CHECK( std::string( hex ) == "01abff" );
}

TEST_CASE( "crash report: the platform's body holds the report's fields and no other" )
{
    gCrashReportData report;
    REQUIRE( gCrashParse( Text( Context(), Event( 2 ) ), report ) );
    nlohmann::json const body = nlohmann::json::parse( gCrashJson( report ) );
    CHECK( body.size() == 13 );
    CHECK( body.at( "format" ) == 1 );
    CHECK( body.at( "release" ) == "desktop.12" );
    CHECK( body.at( "osVersion" ) == "10.0.19045" );
    CHECK( body.at( "uptime" ) == 345 );
    CHECK( body.at( "where" ) == "game" );
    REQUIRE( body.at( "frames" ).size() == 2 );
    CHECK( body.at( "frames" )[0].at( "module" ) == "armagetronad.exe" );
    CHECK( body.at( "frames" )[0].at( "offset" ) == "0x1a2b3c" );
    CHECK( body.at( "frames" )[0].size() == 2 );
}

TEST_CASE( "crash report: the folder keeps the newest five" )
{
    long long time = 0;
    CHECK( gCrashFileTime( "crash-1763300000-4242.txt", time ) );
    CHECK( time == 1763300000 );
    CHECK_FALSE( gCrashFileTime( "crash-1763300000.txt", time ) );
    CHECK_FALSE( gCrashFileTime( "crash-x-1.txt", time ) );
    CHECK_FALSE( gCrashFileTime( ".run-1.tmp", time ) );

    fs::path const folder = TempFolder( "keep" );
    for ( int i = 0; i < 8; ++i )
        std::ofstream( folder / ( "crash-" + std::to_string( 1000 + i * 7 % 8 ) + "-1.txt" ) ) << "x";
    std::ofstream( folder / "notes.txt" ) << "x";
    REQUIRE( gCrashList( folder.u8string() ).size() == 8 );
    gCrashKeepNewest( folder.u8string(), gCRASH_KEEP );
    std::vector< std::string > const left = gCrashList( folder.u8string() );
    REQUIRE( left.size() == 5 );
    CHECK( fs::path( left.front() ).filename() == "crash-1003-1.txt" );
    CHECK( fs::path( left.back() ).filename() == "crash-1007-1.txt" );
    gCrashRemoveAll( folder.u8string() );
    CHECK( gCrashList( folder.u8string() ).empty() );
    CHECK( fs::exists( folder / "notes.txt" ) );
    fs::remove_all( folder );
}

#if defined( __linux__ ) && defined( __GLIBC__ )
namespace
{
void __attribute__( ( noinline ) ) CrashTestFault()
{
    int volatile * volatile nowhere = nullptr;
    *nowhere = 1;
}

// a child that installs the capture, then fails as kind says. The parent gets the child's end and the one report it left.
int RunChild( fs::path const & folder, char const * kind, std::string & report )
{
    pid_t const child = fork();
    if ( child == 0 )
    {
        gCrashCaptureInstall( folder.u8string() );
        Fill( gCrashCaptureContext().release, sizeof( gCrashCaptureContext().release ), "desktop.7" );
        if ( !strcmp( kind, "segv" ) )
            CrashTestFault();
        else if ( !strcmp( kind, "terminate" ) )
            std::terminate();
        else if ( !strcmp( kind, "caught" ) )
        {
            gCrashCaptureNow( "caught", "unknown" );
            _exit( 1 );
        }
        else if ( !strcmp( kind, "caught-then-segv" ) )
        {
            // the frame loop's catch: the game goes on, and a later crash writes its own report
            gCrashCaptureNow( "caught", "unknown" );
            sleep( 1 );
            CrashTestFault();
        }
        _exit( 99 );
    }
    int status = 0;
    waitpid( child, &status, 0 );
    std::vector< std::string > const files = gCrashList( folder.u8string() );
    if ( files.size() == 1 )
    {
        std::ifstream in( files[0] );
        std::stringstream text;
        text << in.rdbuf();
        report = text.str();
    }
    return status;
}
}

TEST_CASE( "crash report: a real crash in a child process" )
{
    {
        fs::path const folder = TempFolder( "segv" );
        std::string text;
        int const status = RunChild( folder, "segv", text );
        // the signal again with its default action: the end is still a crash
        CHECK( WIFSIGNALED( status ) );
        CHECK( WTERMSIG( status ) == SIGSEGV );
        gCrashReportData report;
        REQUIRE( gCrashParse( text, report ) );
        CHECK( report.kind == "signal" );
        CHECK( report.code == "SIGSEGV" );
        CHECK( report.os == "linux" );
        CHECK( report.release == "desktop.7" );
        REQUIRE( report.frames.size() > 2 );
        // the first frame is where it happened: the test program itself
        CHECK( report.frames[0].first == "unit_tests" );
        // the file of the start became the report; nothing else is left
        int files = 0;
        for ( auto const & entry : fs::directory_iterator( folder ) )
        {
            (void)entry;
            ++files;
        }
        CHECK( files == 1 );
        fs::remove_all( folder );
    }
    {
        fs::path const folder = TempFolder( "terminate" );
        std::string text;
        int const status = RunChild( folder, "terminate", text );
        CHECK( WIFSIGNALED( status ) );
        CHECK( WTERMSIG( status ) == SIGABRT );
        gCrashReportData report;
        REQUIRE( gCrashParse( text, report ) );
        // one report: the abort after it found it written
        CHECK( report.kind == "terminate" );
        CHECK( report.code == "no_exception" );
        fs::remove_all( folder );
    }
    {
        fs::path const folder = TempFolder( "caught" );
        std::string text;
        int const status = RunChild( folder, "caught", text );
        CHECK( WIFEXITED( status ) );
        CHECK( WEXITSTATUS( status ) == 1 );
        gCrashReportData report;
        REQUIRE( gCrashParse( text, report ) );
        CHECK( report.kind == "caught" );
        REQUIRE( !report.frames.empty() );
        CHECK( report.frames[0].first == "unit_tests" );
        fs::remove_all( folder );
    }
    {
        fs::path const folder = TempFolder( "caught-then-segv" );
        std::string text;
        int const status = RunChild( folder, "caught-then-segv", text );
        CHECK( WIFSIGNALED( status ) );
        CHECK( WTERMSIG( status ) == SIGSEGV );
        std::vector< std::string > const files = gCrashList( folder.u8string() );
        REQUIRE( files.size() == 2 );
        std::string kinds;
        for ( std::string const & path : files )
        {
            std::ifstream in( path );
            std::stringstream one;
            one << in.rdbuf();
            gCrashReportData report;
            REQUIRE( gCrashParse( one.str(), report ) );
            kinds += report.kind + " ";
        }
        // the file names hold seconds: the sleep keeps their order
        CHECK( kinds == "caught signal " );
        fs::remove_all( folder );
    }
}
#endif
