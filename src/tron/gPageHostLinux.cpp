/*
SPDX-License-Identifier: GPL-2.0-or-later

This file is part of the browser and platform additions to Armagetron Advanced.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

/* The page over the game window on Linux (the system's WebKitGTK 4.1, or 4.0 on older systems, in a helper
   process, an install screen where it is missing). WebKitGTK cannot sit in an SDL window, so it draws off-screen in
   retrocycles-page-host (desktop/linux/page-host), a process with none of the game's libraries: the distro's GTK
   never meets our copies. Its frames come through shared memory, and the game lays the newest one over its own frame
   just before the swap (sr_swapOverlay, sr_GLES2OverlayDraw), with the page's premultiplied alpha. Hidden, nothing is
   copied or drawn, and the helper hides its GTK window, so it draws nothing either.

   Input: while the page has it, an SDL3 event tap (sr_SDL3EventTap) hands keys and the mouse to the helper before the
   game sees them. A key keeps its side: the release of a key the game saw pressed goes to the game, and the other way
   round, so no key stays down on either side when the input switches.

   The other end is desktop/linux/page-host/page_host.cpp, the messages gPageHostLinux.h. If the helper dies, the state
   turns gPageHost_Ended and the game goes on with the classic interface (gBrowserDesktop.cpp); gPageHostStart may run
   again. If it cannot start because WebKitGTK is missing, gPageHostAvailable says so, and the install screen
   (gPageInstallLinux.cpp) says to the player what to install. */

#include "gPageHost.h"

#if defined( __linux__ ) && defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )

#include "gPageHostLinux.h"
#include "rScreen.h"

#include <SDL3/SDL.h>
#include <GLES2/gl2.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

// rGLES2.h and rSysdep.h, without the layer's GL names in this file
GLuint sr_GLES2OverlayUpload( GLuint texture, void const * bgra, int width, int height, int firstRow, int rows, bool resized );
void sr_GLES2OverlayDraw( GLuint texture, GLuint window, int width, int height );
extern void ( *sr_swapOverlay )();
extern bool ( *sr_SDL3EventTap )( void const * event );

// the helper's first word may take this long (a cold start loads WebKitGTK from disk)
static double const sg_helloSeconds = 20;
// unsent bytes to the helper above this: it no longer reads, so it is stopped
static size_t const sg_maxUnsent = 32u << 20;

static double sg_Now()
{
    timespec t;
    clock_gettime( CLOCK_MONOTONIC, &t );
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static void sg_Log( char const * format, ... ) __attribute__( ( format( printf, 1, 2 ) ) );
static void sg_Log( char const * format, ... )
{
    char line[1024];
    va_list args;
    va_start( args, format );
    vsnprintf( line, sizeof( line ), format, args );
    va_end( args );
    printf( "NATIVE: page host: %s\n", line );
    fflush( stdout );
}

// ---- the helper and its libraries ---------------------------------------------------------------------------------

// the helper of that name beside the game (gPageWireHelper, gPageWireHelperOlder); empty if there is none to try
static std::string sg_HelperPath( char const * name )
{
#ifdef AA_DESKTOP_TEST_BUILD
    // a test build can name another one, and then tries only that
    char const * other = getenv( "RC_PAGE_HOST" );
    if ( other && *other )
        return strcmp( name, gPageWireHelper ) == 0 ? std::string( other ) : std::string();
#endif
    char exe[4096] = { 0 };
    ssize_t const n = readlink( "/proc/self/exe", exe, sizeof( exe ) - 1 );
    std::string const path = n > 0 ? std::string( exe, n ) : std::string( "./armagetronad" );
    return path.substr( 0, path.rfind( '/' ) ) + "/" + name;
}

extern char ** environ;

// the environment of a child: nothing of ours reaches the distro's libraries. LD_LIBRARY_PATH keeps the player's own
// folders, without the game's (the launcher puts app/lib first) and the AppImage's; LD_PRELOAD goes. Made before the
// fork, because the game has threads and a child may only exec
static std::string sg_libraryPath;
static std::vector< char * > sg_CleanEnvironment()
{
    char exe[4096] = { 0 };
    ssize_t const n = readlink( "/proc/self/exe", exe, sizeof( exe ) - 1 );
    std::string const game = n > 0 ? std::string( exe, n ).substr( 0, std::string( exe, n ).rfind( '/' ) ) : std::string();
    char const * appDir = getenv( "APPDIR" );
    char const * path = getenv( "LD_LIBRARY_PATH" );
    sg_libraryPath.clear();
    std::stringstream folders( path ? path : "" );
    std::string folder;
    while ( std::getline( folders, folder, ':' ) )
    {
        bool const ours = folder.empty() || ( !game.empty() && folder.compare( 0, game.size(), game ) == 0 ) ||
                          ( appDir && *appDir && folder.compare( 0, strlen( appDir ), appDir ) == 0 );
        if ( !ours )
            sg_libraryPath += ( sg_libraryPath.empty() ? "LD_LIBRARY_PATH=" : ":" ) + folder;
    }
    std::vector< char * > out;
    for ( char ** e = environ; e && *e; ++e )
        if ( strncmp( *e, "LD_LIBRARY_PATH=", 16 ) != 0 && strncmp( *e, "LD_PRELOAD=", 11 ) != 0 )
            out.push_back( *e );
    if ( !sg_libraryPath.empty() )
        out.push_back( &sg_libraryPath[0] );
    out.push_back( NULL );
    return out;
}

namespace
{
struct gHelperCheck
{
    bool done = false, ok = false, libraryMissing = false, absent = false;
    std::string helper, why, missing, version;
};
gHelperCheck sg_check;
}

static std::string sg_OsRelease()
{
    std::ifstream file( "/etc/os-release" );
    if ( !file )
        file.open( "/usr/lib/os-release" );
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

// a helper with --check: the loader finds its libraries and it says WebKitGTK's version, or the loader names what is missing
static gHelperCheck sg_CheckHelper( std::string const & helper )
{
    gHelperCheck check;
    check.done = true;
    check.helper = helper;
    if ( helper.empty() || access( helper.c_str(), X_OK ) != 0 )
    {
        check.absent = true;
        check.why = "the page helper is missing";
        return check;
    }
    int out[2];
    if ( pipe2( out, O_CLOEXEC ) != 0 )
    {
        check.why = "no pipe";
        return check;
    }
    std::vector< char * > env = sg_CleanEnvironment();
    char checkArg[] = "--check";
    char * argv[] = { const_cast< char * >( helper.c_str() ), checkArg, NULL };
    pid_t const pid = fork();
    if ( pid == 0 )
    {
        dup2( out[1], 1 );
        dup2( out[1], 2 );
        execve( helper.c_str(), argv, &env[0] );
        _exit( 126 );
    }
    close( out[1] );
    if ( pid < 0 )
    {
        close( out[0] );
        check.why = "no process";
        return check;
    }
    std::string said;
    double const until = sg_Now() + 5;
    for ( ;; )
    {
        pollfd p = { out[0], POLLIN, 0 };
        int const left = static_cast< int >( ( until - sg_Now() ) * 1000 );
        if ( left <= 0 || poll( &p, 1, left ) <= 0 )
            break;
        char buffer[512];
        ssize_t const got = read( out[0], buffer, sizeof( buffer ) );
        if ( got <= 0 )
            break;
        if ( said.size() < 8192 )
            said.append( buffer, got );
    }
    close( out[0] );
    int status = 0;
    if ( waitpid( pid, &status, WNOHANG ) == 0 )
    {
        usleep( 100000 );
        if ( waitpid( pid, &status, WNOHANG ) == 0 )
        {
            kill( pid, SIGKILL );
            waitpid( pid, &status, 0 );
            check.why = "the page helper did not answer its check";
            return check;
        }
    }
    while ( !said.empty() && ( said.back() == '\n' || said.back() == '\r' ) )
        said.pop_back();
    int const code = WIFEXITED( status ) ? WEXITSTATUS( status ) : -1;
    if ( code == 0 )
    {
        check.ok = true;
        check.version = said;
        return check;
    }
    // ld.so: "...: error while loading shared libraries: libwebkit2gtk-4.1.so.0: cannot open shared object file: ..."
    std::string const mark = "error while loading shared libraries: ";
    size_t const at = said.find( mark );
    if ( code == gPageWireExitMissing && at != std::string::npos )
    {
        size_t const from = at + mark.size();
        check.missing = said.substr( from, said.find( ':', from ) - from );
        check.libraryMissing = true;
        check.why = "WebKitGTK is not installed (" + check.missing + " is missing)";
        return check;
    }
    check.why = "the page helper failed its check (" + std::to_string( code ) + ")";
    sg_Log( "the check said: %s", said.substr( 0, 300 ).c_str() );
    return check;
}

// the 4.1 helper; where its WebKitGTK is missing (or the helper is), the 4.0 helper if the build has one. When neither can
// run, the answer is the one of the WebKitGTK this system's packages have
static void sg_Check()
{
    sg_check = sg_CheckHelper( sg_HelperPath( gPageWireHelper ) );
    if ( sg_check.ok || !( sg_check.libraryMissing || sg_check.absent ) )
        return;
    std::string const older = sg_HelperPath( gPageWireHelperOlder );
    if ( older.empty() || access( older.c_str(), X_OK ) != 0 )
        return;
    gHelperCheck const other = sg_CheckHelper( older );
    if ( other.ok || gPageWireOlderWebKit( sg_OsRelease() ) )
        sg_check = other;
}

static gHelperCheck const & sg_Checked()
{
    if ( !sg_check.done )
    {
        sg_Check();
        if ( sg_check.ok )
            sg_Log( "%s%s", sg_check.version.c_str(), sg_check.helper == sg_HelperPath( gPageWireHelperOlder ) ? " (the WebKitGTK 4.0 helper)" : "" );
        else
            sg_Log( "no page: %s", sg_check.why.c_str() );
    }
    return sg_check;
}

bool gPageHostLinuxLibraryMissing()
{
    return sg_Checked().libraryMissing;
}

std::string const & gPageHostLinuxMissingName()
{
    return sg_Checked().missing;
}

void gPageHostLinuxCheckAgain()
{
    sg_check.done = false;
    sg_Checked();
}

std::string gPageHostLinuxInstallCommand()
{
    return gPageWireInstallCommand( sg_OsRelease() );
}

void gPageHostLinuxCopy( std::string const & text )
{
    SDL_SetClipboardText( text.c_str() );
}

bool gPageHostAvailable( std::string & why )
{
    gHelperCheck const & check = sg_Checked();
    if ( !check.ok )
        why = check.why;
    return check.ok;
}

// ---- the running helper -----------------------------------------------------------------------------------------

namespace
{
struct gHelper
{
    pid_t pid = -1;
    int fd = -1;
    uint8_t const * shm = NULL;
    std::thread reader;
    std::atomic< bool > readerDone{ false };
    std::atomic< bool > helloSeen{ false };
    std::atomic< bool > loaded{ false };
    bool messaged = false;
    double startedAt = 0;
    bool sandbox = true;
    std::string version;

    // to the helper
    std::mutex outLock;
    std::string out;
    size_t sent = 0;

    // from the helper, for the main thread
    std::mutex inLock;
    std::deque< std::string > messages, urls;

    // the newest frame, and the rows changed since the last upload
    std::mutex frameLock;
    std::vector< uint8_t > pixels;
    int width = 0, height = 0, firstRow = 0, lastRow = -1;
    bool resized = false;
};
gHelper * sg_helper = NULL;

gPageHostState sg_state = gPageHost_Off;
std::string sg_error;
SDL_Window * sg_window = NULL;
std::string sg_folder, sg_data;
bool sg_visible = false, sg_input = false;
// the mouse only (gPageHostSetPointer): the keys stay with the game
bool sg_pointer = false;
int sg_viewWidth = 0, sg_viewHeight = 0;

GLuint sg_texture = 0;
bool sg_hasFrame = false;

// which side saw each key go down; the page's keys that type go as their text (sg_Tap)
std::set< int > sg_gameKeys, sg_pageKeys, sg_textKeys;
// the hardware code of the last key that types: its text goes with it
uint16_t sg_textHardware = 0;
// key presses the page got since the input became its own (the log, for tests)
int sg_keysToPage = 0;
}

static void sg_Flush( gHelper & h )
{
    while ( h.sent < h.out.size() )
    {
        ssize_t const n = send( h.fd, h.out.data() + h.sent, h.out.size() - h.sent, MSG_DONTWAIT | MSG_NOSIGNAL );
        if ( n <= 0 )
            break;
        h.sent += n;
    }
    if ( h.sent == h.out.size() )
    {
        h.out.clear();
        h.sent = 0;
    }
    else if ( h.out.size() - h.sent > sg_maxUnsent )
    {
        // it does not read: as if it had died (the reader sees the end)
        kill( h.pid, SIGKILL );
        h.out.clear();
        h.sent = 0;
    }
}

static void sg_Send( gHelper & h, char type, void const * bytes, uint32_t length )
{
    std::lock_guard< std::mutex > lock( h.outLock );
    gPageWireAppend( h.out, type, bytes, length );
    sg_Flush( h );
}

static void sg_Send( char type, void const * bytes, uint32_t length )
{
    if ( sg_helper )
        sg_Send( *sg_helper, type, bytes, length );
}

// on the reader thread: the rows the helper wrote, out of the shared memory before it writes the next ones
static void sg_OnFrame( gHelper & h, std::string const & bytes )
{
    gPageWireFrame f;
    if ( bytes.size() != sizeof( f ) )
        return;
    memcpy( &f, bytes.data(), sizeof( f ) );
    if ( f.width <= 0 || f.height <= 0 || f.width > gPageWireMaxWidth || f.height > gPageWireMaxHeight || f.firstRow < 0 || f.rows <= 0 ||
         f.firstRow + f.rows > f.height )
        return;
    {
        std::lock_guard< std::mutex > lock( h.frameLock );
        size_t const row = size_t( f.width ) * 4;
        if ( f.width != h.width || f.height != h.height )
        {
            h.width = f.width;
            h.height = f.height;
            h.pixels.assign( row * f.height, 0 );
            h.resized = true;
        }
        memcpy( &h.pixels[row * f.firstRow], h.shm + row * f.firstRow, row * f.rows );
        if ( h.lastRow < h.firstRow )
        {
            h.firstRow = f.firstRow;
            h.lastRow = f.firstRow + f.rows - 1;
        }
        else
        {
            h.firstRow = std::min( h.firstRow, static_cast< int >( f.firstRow ) );
            h.lastRow = std::max( h.lastRow, static_cast< int >( f.firstRow + f.rows - 1 ) );
        }
    }
    // the shared memory is the helper's again
    sg_Send( h, gPageWire_Ack, NULL, 0 );
}

static void sg_Reader( gHelper * h )
{
    gPageWireReader wire;
    for ( ;; )
    {
        pollfd p = { h->fd, POLLIN, 0 };
        int const ready = poll( &p, 1, 250 );
        if ( ready < 0 && errno != EINTR )
            break;
        if ( !h->helloSeen && sg_Now() - h->startedAt > sg_helloSeconds )
            break;
        if ( ready <= 0 )
            continue;
        char buffer[65536];
        ssize_t const got = read( h->fd, buffer, sizeof( buffer ) );
        if ( got <= 0 )
            break;
        wire.Add( buffer, got );
        char type;
        std::string bytes;
        while ( wire.Next( type, bytes ) )
        {
            switch ( type )
            {
            case gPageWire_Hello:
                h->version = bytes;
                h->helloSeen = true;
                break;
            case gPageWire_Loaded:
                if ( !h->loaded )
                    sg_Log( "page loaded after %.0f ms", ( sg_Now() - h->startedAt ) * 1000 );
                h->loaded = true;
                break;
            case gPageWire_Frame:
                sg_OnFrame( *h, bytes );
                break;
            case gPageWire_Message:
            {
                std::lock_guard< std::mutex > lock( h->inLock );
                if ( !h->messaged )
                    sg_Log( "first message from the page after %.0f ms", ( sg_Now() - h->startedAt ) * 1000 );
                h->messaged = true;
                h->messages.push_back( bytes );
                break;
            }
            case gPageWire_Url:
            {
                std::lock_guard< std::mutex > lock( h->inLock );
                h->urls.push_back( bytes );
                break;
            }
            case gPageWire_Log:
                sg_Log( "%s", bytes.c_str() );
                break;
            default:
                break;
            }
        }
        if ( wire.Broken() )
            break;
    }
    h->readerDone = true;
}

// the helper ends: its process, socket, memory and thread. Its exit code, or -1
static int sg_Close()
{
    gHelper * h = sg_helper;
    sg_helper = NULL;
    sg_hasFrame = false;
    sg_gameKeys.clear();
    sg_pageKeys.clear();
    sg_textKeys.clear();
    if ( !h )
        return -1;
    shutdown( h->fd, SHUT_RDWR );
    if ( h->reader.joinable() )
        h->reader.join();
    close( h->fd );
    // its end of the socket closed: it leaves at once; a stuck one is stopped
    int status = 0, code = -1;
    pid_t got = 0;
    for ( int i = 0; i < 100 && ( got = waitpid( h->pid, &status, WNOHANG ) ) == 0; ++i )
        usleep( 2000 );
    if ( got == 0 )
    {
        kill( h->pid, SIGKILL );
        waitpid( h->pid, &status, 0 );
    }
    else if ( got == h->pid )
        code = WIFEXITED( status ) ? WEXITSTATUS( status ) : 128 + WTERMSIG( status );
    if ( h->shm )
        munmap( const_cast< uint8_t * >( h->shm ), gPageWireShmBytes );
    delete h;
    return code;
}

static bool sg_Spawn()
{
    int pair[2];
    if ( socketpair( AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair ) != 0 )
        return false;
    int const shm = memfd_create( "retrocycles-page", MFD_CLOEXEC );
    void * map = MAP_FAILED;
    if ( shm >= 0 && ftruncate( shm, static_cast< off_t >( gPageWireShmBytes ) ) == 0 )
        map = mmap( NULL, gPageWireShmBytes, PROT_READ, MAP_SHARED, shm, 0 );
    if ( map == MAP_FAILED )
    {
        close( pair[0] );
        close( pair[1] );
        if ( shm >= 0 )
            close( shm );
        return false;
    }
    gHelper * h = new gHelper;
    h->shm = static_cast< uint8_t const * >( map );
    h->fd = pair[0];
    // the helper tries WebKit's sandbox at each start, and goes without it where it cannot run. Only a test build can
    // start it without
#ifdef AA_DESKTOP_TEST_BUILD
    h->sandbox = !getenv( "RC_PAGE_HOST_NO_SANDBOX" );
#else
    h->sandbox = true;
#endif
    std::string const helper = sg_Checked().helper;
    // the argument list is made before the fork: the child only execs
    std::string a[8] = { helper, std::to_string( pair[1] ), std::to_string( shm ), sg_folder, sg_data, std::to_string( sg_viewWidth ),
                         std::to_string( sg_viewHeight ), h->sandbox ? "1" : "0" };
    char * argv[9];
    for ( int i = 0; i < 8; ++i )
        argv[i] = &a[i][0];
    argv[8] = NULL;
    bool const verbose = getenv( "RC_PAGE_HOST_VERBOSE" ) != NULL;
    int const null = verbose ? -1 : open( "/dev/null", O_WRONLY | O_CLOEXEC );
    std::vector< char * > env = sg_CleanEnvironment();
    h->startedAt = sg_Now();
    h->pid = fork();
    if ( h->pid == 0 )
    {
        // the two it keeps, without close-on-exec
        fcntl( pair[1], F_SETFD, 0 );
        fcntl( shm, F_SETFD, 0 );
        // GTK's and WebKit's own warnings are not the player's; a test asks for them
        if ( null >= 0 )
            dup2( null, 2 );
        execve( helper.c_str(), argv, &env[0] );
        _exit( 126 );
    }
    if ( null >= 0 )
        close( null );
    close( pair[1] );
    close( shm );
    if ( h->pid < 0 )
    {
        munmap( const_cast< uint8_t * >( h->shm ), gPageWireShmBytes );
        close( h->fd );
        delete h;
        return false;
    }
    sg_helper = h;
    h->reader = std::thread( &sg_Reader, h );
    sg_Log( "helper %d starting, %dx%d, sandbox %s", static_cast< int >( h->pid ), sg_viewWidth, sg_viewHeight, h->sandbox ? "on" : "off" );
    return true;
}

static void sg_Fail( std::string const & why )
{
    sg_state = gPageHost_Failed;
    sg_error = why;
    sg_Log( "failed: %s", why.c_str() );
}

static void sg_ViewSize()
{
    int w = 0, h = 0;
    if ( sg_window )
        SDL_GetWindowSizeInPixels( sg_window, &w, &h );
    sg_viewWidth = std::max( 64, std::min( w > 0 ? w : 1280, gPageWireMaxWidth ) );
    sg_viewHeight = std::max( 64, std::min( h > 0 ? h : 720, gPageWireMaxHeight ) );
}

// on the main thread, every frame and every state query: what the helper sent, and whether it still runs
static void sg_Pump()
{
    gHelper * h = sg_helper;
    if ( !h )
        return;
    {
        std::lock_guard< std::mutex > lock( h->outLock );
        if ( !h->out.empty() )
            sg_Flush( *h );
    }
    if ( sg_state == gPageHost_Starting && h->helloSeen )
    {
        sg_state = gPageHost_Up;
        sg_Log( "up after %.0f ms: %s", ( sg_Now() - h->startedAt ) * 1000, h->version.c_str() );
        // what was asked before it was up
        char const visible = sg_visible, input = sg_input;
        sg_Send( gPageWire_Visible, &visible, 1 );
        sg_Send( gPageWire_Focus, &input, 1 );
    }
    std::deque< std::string > messages, urls;
    {
        std::lock_guard< std::mutex > lock( h->inLock );
        messages.swap( h->messages );
        urls.swap( h->urls );
    }
    for ( std::string const & text : messages )
        gPageHostOnMessage( text );
    for ( std::string const & url : urls )
        gPageHostOpenUrl( url, std::string() );

    if ( !h->readerDone )
        return;
    bool const wasUp = sg_state == gPageHost_Up;
    bool const loaded = h->loaded;
    bool const answered = h->helloSeen;
    double const ran = sg_Now() - h->startedAt;
    int const code = sg_Close();
    if ( wasUp )
    {
        sg_state = gPageHost_Ended;
        sg_error = "the page helper stopped (" + std::to_string( code ) + ( loaded ? "" : ", before the page loaded" ) + ")";
        sg_Log( "%s after %.0f s", sg_error.c_str(), ran );
        return;
    }
    if ( code == gPageWireExitMissing )
        return sg_Fail( "WebKitGTK is not installed" );
    sg_Fail( !answered && code < 0 ? "the page helper did not answer" : "the page helper did not start (" + std::to_string( code ) + ")" );
}

static void sg_ForgetTexture()
{
    // the GL context goes with a new screen mode, and its textures with it
    sg_texture = 0;
    sg_hasFrame = false;
    if ( sg_helper )
    {
        std::lock_guard< std::mutex > lock( sg_helper->frameLock );
        sg_helper->resized = true;
    }
}
static rCallbackBeforeScreenModeChange sg_forgetTexture( &sg_ForgetTexture );

static void sg_Overlay()
{
    sg_Pump();
    gHelper * h = sg_helper;
    if ( h && sg_state == gPageHost_Up && sg_visible )
    {
        {
            std::lock_guard< std::mutex > lock( h->frameLock );
            if ( h->width > 0 && ( h->resized || !sg_texture || h->lastRow >= h->firstRow ) )
            {
                bool const whole = h->resized || !sg_texture;
                sg_texture = sr_GLES2OverlayUpload( sg_texture, &h->pixels[0], h->width, h->height, h->firstRow, h->lastRow - h->firstRow + 1, whole );
                h->resized = false;
                h->firstRow = 0;
                h->lastRow = -1;
                sg_hasFrame = true;
            }
        }
        if ( sg_hasFrame )
        {
            int w = 0, hh = 0;
            SDL_GetWindowSizeInPixels( sg_window, &w, &hh );
            sr_GLES2OverlayDraw( sg_texture, 0, w, hh );
        }
    }
}

// ---- input --------------------------------------------------------------------------------------------------------

// GDK's modifier bits
enum
{
    gGdkShift = 1 << 0, gGdkLock = 1 << 1, gGdkControl = 1 << 2, gGdkAlt = 1 << 3, gGdkSuper = 1 << 26
};

// the GDK keyval (an X keysym) of a key
static uint32_t sg_Keyval( SDL_KeyboardEvent const & k, bool & modifier )
{
    modifier = false;
    switch ( k.scancode )
    {
    case SDL_SCANCODE_LEFT: return 0xff51;
    case SDL_SCANCODE_UP: return 0xff52;
    case SDL_SCANCODE_RIGHT: return 0xff53;
    case SDL_SCANCODE_DOWN: return 0xff54;
    case SDL_SCANCODE_HOME: return 0xff50;
    case SDL_SCANCODE_END: return 0xff57;
    case SDL_SCANCODE_PAGEUP: return 0xff55;
    case SDL_SCANCODE_PAGEDOWN: return 0xff56;
    case SDL_SCANCODE_INSERT: return 0xff63;
    case SDL_SCANCODE_DELETE: return 0xffff;
    case SDL_SCANCODE_RETURN: return 0xff0d;
    case SDL_SCANCODE_KP_ENTER: return 0xff8d;
    case SDL_SCANCODE_ESCAPE: return 0xff1b;
    case SDL_SCANCODE_BACKSPACE: return 0xff08;
    case SDL_SCANCODE_TAB: return ( k.mod & SDL_KMOD_SHIFT ) ? 0xfe20 : 0xff09;
    case SDL_SCANCODE_LSHIFT: modifier = true; return 0xffe1;
    case SDL_SCANCODE_RSHIFT: modifier = true; return 0xffe2;
    case SDL_SCANCODE_LCTRL: modifier = true; return 0xffe3;
    case SDL_SCANCODE_RCTRL: modifier = true; return 0xffe4;
    case SDL_SCANCODE_LALT: modifier = true; return 0xffe9;
    case SDL_SCANCODE_RALT: modifier = true; return 0xfe03;
    case SDL_SCANCODE_LGUI: modifier = true; return 0xffeb;
    case SDL_SCANCODE_RGUI: modifier = true; return 0xffec;
    case SDL_SCANCODE_CAPSLOCK: modifier = true; return 0xffe5;
    default: break;
    }
    if ( k.scancode >= SDL_SCANCODE_F1 && k.scancode <= SDL_SCANCODE_F12 )
        return 0xffbe + ( k.scancode - SDL_SCANCODE_F1 );
    // what the key types with this layout and these modifiers: Latin-1 is its own keyval, the rest is Unicode's
    SDL_Keycode const c = SDL_GetKeyFromScancode( k.scancode, k.mod, false );
    if ( ( c & SDLK_SCANCODE_MASK ) || c < 0x20 || c == 0x7f )
        return 0;
    if ( c < 0x100 )
        return c;
    return 0x01000000 | c;
}

static uint32_t sg_State( SDL_Keymod mod )
{
    uint32_t s = 0;
    if ( mod & SDL_KMOD_SHIFT )
        s |= gGdkShift;
    if ( mod & SDL_KMOD_CAPS )
        s |= gGdkLock;
    if ( mod & SDL_KMOD_CTRL )
        s |= gGdkControl;
    if ( mod & SDL_KMOD_ALT )
        s |= gGdkAlt;
    if ( mod & SDL_KMOD_GUI )
        s |= gGdkSuper;
    return s;
}

static void sg_SendKey( SDL_KeyboardEvent const & k, bool down )
{
    gPageWireKey w;
    memset( &w, 0, sizeof( w ) );
    bool modifier = false;
    w.keyval = sg_Keyval( k, modifier );
    w.state = sg_State( k.mod );
    w.time = static_cast< uint32_t >( k.timestamp / 1000000 );
    w.hardware = k.raw;
    w.down = down;
    w.modifier = modifier;
    if ( w.keyval || w.hardware )
        sg_Send( gPageWire_Key, &w, sizeof( w ) );
}

// window points to page pixels
static void sg_PagePoint( float x, float y, int32_t & px, int32_t & py )
{
    int w = 0, h = 0;
    SDL_GetWindowSize( sg_window, &w, &h );
    px = static_cast< int32_t >( w > 0 ? x * sg_viewWidth / w : x );
    py = static_cast< int32_t >( h > 0 ? y * sg_viewHeight / h : y );
}

// a key that types a character with the player's layout, not a command (Ctrl, Alt, Super)
static bool sg_Types( SDL_KeyboardEvent const & k )
{
    bool modifier = false;
    uint32_t const keyval = sg_Keyval( k, modifier );
    bool const named = keyval >= 0xfe00 && keyval <= 0xffff;
    return keyval && !named && !modifier && !( k.mod & ( SDL_KMOD_CTRL | SDL_KMOD_LALT | SDL_KMOD_GUI ) );
}

// a character of the system's typed text as a key press and release: GTK's input method types it in the page
static void sg_SendCharacter( uint32_t codePoint )
{
    gPageWireKey w;
    memset( &w, 0, sizeof( w ) );
    w.keyval = codePoint < 0x100 ? codePoint : 0x01000000 | codePoint;
    w.time = static_cast< uint32_t >( SDL_GetTicks() );
    w.hardware = sg_textHardware;
    w.down = true;
    sg_Send( gPageWire_Key, &w, sizeof( w ) );
    w.down = false;
    sg_Send( gPageWire_Key, &w, sizeof( w ) );
}

static bool sg_Tap( void const * event )
{
    SDL_Event const & e = *static_cast< SDL_Event const * >( event );
    // the keys are the page's once it can take them; before that the game window passes them on (gDesktopTakeKey)
    bool const page = sg_input && sg_helper && sg_state == gPageHost_Up && sg_helper->loaded;
    // the mouse also goes there for a choice over the game (gPageHostSetPointer)
    bool const mouse = page || ( sg_pointer && sg_helper && sg_state == gPageHost_Up && sg_helper->loaded );
    switch ( e.type )
    {
    case SDL_EVENT_KEY_DOWN:
        if ( !page )
        {
            sg_gameKeys.insert( e.key.scancode );
            return false;
        }
        ++sg_keysToPage;
        // a key that types, with the system's text input on (gBrowserDesktop.cpp SetInput): its text goes instead
        // (SDL_EVENT_TEXT_INPUT, made by the system), so a dead key and the letter after it make one accented letter.
        // GTK would type the dead key's own character
        if ( SDL_TextInputActive( sg_window ) && sg_Types( e.key ) )
        {
            sg_textKeys.insert( e.key.scancode );
            sg_textHardware = e.key.raw;
            return true;
        }
        sg_pageKeys.insert( e.key.scancode );
        sg_SendKey( e.key, true );
        return true;
    case SDL_EVENT_KEY_UP:
        if ( sg_gameKeys.erase( e.key.scancode ) )
            return false;
        if ( sg_textKeys.erase( e.key.scancode ) )
            return true;
        if ( sg_pageKeys.erase( e.key.scancode ) || page )
        {
            sg_SendKey( e.key, false );
            return true;
        }
        return false;
    case SDL_EVENT_TEXT_INPUT:
        if ( !page )
            return false;
        for ( char const * c = e.text.text; c && *c; )
        {
            // UTF-8 to code points; a broken sequence goes
            unsigned char const lead = static_cast< unsigned char >( *c );
            if ( lead >= 0x80 && lead < 0xc0 )
            {
                ++c;
                continue;
            }
            int const length = lead >= 0xf0 ? 4 : lead >= 0xe0 ? 3 : lead >= 0xc0 ? 2 : 1;
            uint32_t code = length == 1 ? lead : lead & ( 0x3f >> ( length - 1 ) );
            int k = 1;
            for ( ; k < length && ( static_cast< unsigned char >( c[k] ) & 0xc0 ) == 0x80; ++k )
                code = ( code << 6 ) | ( c[k] & 0x3f );
            if ( k == length && code >= 0x20 && code != 0x7f )
                sg_SendCharacter( code );
            c += k;
        }
        sg_textHardware = 0;
        return true;
    case SDL_EVENT_TEXT_EDITING:
        return page;
    case SDL_EVENT_MOUSE_MOTION:
    {
        if ( !mouse )
            return false;
        gPageWireMouse m;
        memset( &m, 0, sizeof( m ) );
        sg_PagePoint( e.motion.x, e.motion.y, m.x, m.y );
        sg_Send( gPageWire_Motion, &m, sizeof( m ) );
        return true;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    {
        if ( !mouse )
            return false;
        gPageWireMouse m;
        memset( &m, 0, sizeof( m ) );
        sg_PagePoint( e.button.x, e.button.y, m.x, m.y );
        // GDK numbers the side buttons 8 and 9
        m.button = e.button.button <= 3 ? e.button.button : e.button.button + 4;
        m.down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        m.clicks = e.button.clicks;
        sg_Send( gPageWire_Button, &m, sizeof( m ) );
        return true;
    }
    case SDL_EVENT_MOUSE_WHEEL:
    {
        if ( !mouse )
            return false;
        gPageWireMouse m;
        memset( &m, 0, sizeof( m ) );
        sg_PagePoint( e.wheel.mouse_x, e.wheel.mouse_y, m.x, m.y );
        float const flip = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1;
        m.dx = e.wheel.x * flip;
        m.dy = e.wheel.y * flip;
        sg_Send( gPageWire_Wheel, &m, sizeof( m ) );
        return true;
    }
    default:
        return false;
    }
}

// ---- gPageHost.h ------------------------------------------------------------------------------------------------

bool gPageHostStart( void * window, std::string const & folder, std::string const & dataFolder )
{
    if ( sg_helper )
        gPageHostStop();
    std::string why;
    if ( !gPageHostAvailable( why ) )
        return sg_Fail( why ), false;
    sg_window = static_cast< SDL_Window * >( window );
    if ( !sg_window )
        return sg_Fail( "no window" ), false;
    // the helper serves the page from here whatever its own folder
    char here[4096];
    std::string const base = getcwd( here, sizeof( here ) ) ? std::string( here ) + "/" : std::string();
    sg_folder = folder.empty() || folder[0] == '/' ? folder : base + folder;
    sg_data = dataFolder.empty() || dataFolder[0] == '/' ? dataFolder : base + dataFolder;
    sg_error.clear();
    sg_ViewSize();
    sg_state = gPageHost_Starting;
    if ( !sg_Spawn() )
        return sg_Fail( "the page helper did not start" ), false;
    sr_swapOverlay = &sg_Overlay;
    sr_SDL3EventTap = &sg_Tap;
    return true;
}

gPageHostState gPageHostGetState()
{
    sg_Pump();
    return sg_state;
}

std::string const & gPageHostError()
{
    return sg_error;
}

void gPageHostPost( std::string const & text )
{
    sg_Send( gPageWire_Post, text.data(), static_cast< uint32_t >( text.size() ) );
}

void gPageHostKeepSize( bool )
{
}

void gPageHostSetVisible( bool visible )
{
    if ( visible == sg_visible )
        return;
    sg_visible = visible;
    // a page shown again draws its next frame first: never the one from before it was hidden
    if ( visible )
        sg_hasFrame = false;
    char const v = visible;
    sg_Send( gPageWire_Visible, &v, 1 );
}

void gPageHostSetInput( bool page )
{
    if ( page == sg_input )
        return;
    sg_input = page;
    if ( page )
        sg_Log( "input to the page" );
    else
        sg_Log( "input to the game (%d keys went to the page)", sg_keysToPage );
    sg_keysToPage = 0;
    char const v = page;
    sg_Send( gPageWire_Focus, &v, 1 );
}

void gPageHostSetPointer( bool pointer )
{
    sg_pointer = pointer;
}

void gPageHostSetFullscreen( bool )
{
    // nothing lies over the window: the game draws the page itself, in any kind of fullscreen
}

void gPageHostResize( int, int )
{
    int const w = sg_viewWidth, h = sg_viewHeight;
    sg_ViewSize();
    if ( w == sg_viewWidth && h == sg_viewHeight )
        return;
    int32_t const size[2] = { sg_viewWidth, sg_viewHeight };
    sg_Send( gPageWire_Resize, size, sizeof( size ) );
}

void gPageHostStop()
{
    sr_swapOverlay = NULL;
    sr_SDL3EventTap = NULL;
    sg_Close();
    sg_visible = false;
    sg_input = false;
    sg_pointer = false;
    sg_error.clear();
    sg_state = gPageHost_Off;
}

#ifdef AA_DESKTOP_TEST_BUILD
static std::string sg_testBrowser;
#endif

void gPageHostOpenUrl( std::string const & url, std::string const & testCommand )
{
#ifdef AA_DESKTOP_TEST_BUILD
    // first: a test names its browser before any link can open the player's own
    if ( !testCommand.empty() )
        sg_testBrowser = testCommand;
#else
    (void)testCommand;
#endif
    if ( url.compare( 0, 8, "https://" ) != 0 && url.compare( 0, 7, "http://" ) != 0 )
        return;
    // the test command goes through the shell: no quote may end the address there
    if ( url.find_first_of( "\n\r'" ) != std::string::npos )
        return;
    std::string open = "xdg-open", address = url;
    char * player[] = { &open[0], &address[0], NULL };
    std::vector< char * > env = sg_CleanEnvironment();
#ifdef AA_DESKTOP_TEST_BUILD
    std::string line = sg_testBrowser + " '" + url + "'";
    std::string shell = "sh", dashC = "-c";
    char * test[] = { &shell[0], &dashC[0], &line[0], NULL };
    bool const quiet = sg_testBrowser.empty();
#else
    bool const quiet = true;
#endif
    int const null = ::open( "/dev/null", O_RDWR | O_CLOEXEC );
    pid_t const pid = fork();
    if ( pid == 0 )
    {
        // twice, so the browser is nobody's zombie
        if ( fork() != 0 )
            _exit( 0 );
        setsid();
        if ( null >= 0 )
        {
            dup2( null, 0 );
            if ( quiet )
            {
                dup2( null, 1 );
                dup2( null, 2 );
            }
        }
#ifdef AA_DESKTOP_TEST_BUILD
        if ( !quiet )
            execve( "/bin/sh", test, &env[0] );
        else
#endif
            execvpe( "xdg-open", player, &env[0] );
        _exit( 127 );
    }
    if ( null >= 0 )
        close( null );
    if ( pid > 0 )
        waitpid( pid, NULL, 0 );
}

#endif
