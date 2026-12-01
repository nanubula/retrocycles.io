/* The desktop client's launcher: what the player starts. It lives in the root of an install, beside app/, and runs the
   game in app/. When a verified release waits in versions/desktop.N it swaps the folders first, gives the new release a few starts to say
   that it works, and swaps back if it does not. Only then is anything replaced, so no running exe is ever overwritten. See
   desktop/release/README.md. It reads the same state file as the game (src/tron/gDesktopUpdateState.h).

   It waits for the game to end and writes a non-zero exit code to launcher.log (a crash; the game's own report is in its user folder,
   src/tron/gCrashReport.h). Only a release on trial is rolled back for it. On macOS it stays only as long as a new release is on trial, as
   before: the Dock shows the process the player started, so that one becomes the game.

   macOS: app/ holds release.txt, this launcher and Retrocycles.app, the game's own signed bundle. A swap renames
   whole folders outside any bundle, so every signature stays valid. The player starts another copy of this launcher:
   the main executable of the Retrocycles.app they downloaded, whose Contents/Resources/app is the release it came with.
   Like the AppImage's AppRun, that copy puts the release into the player's own folder the first time (or when it brings
   a newer one) and runs the launcher there. desktop/mac/README.md.

   A retrocycles:// link (src/tron/gDesktopLink.h) as the only argument: the system starts this for it. Only a known route
   passes (gDesktopLinkRoute), anything else is refused and nothing starts. On Windows a game that runs gets the page's path
   (WM_COPYDATA to its message window) and comes forward; else, and elsewhere, the game starts with --open <path>. */

#ifdef _WIN32
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <wchar.h>
typedef wchar_t pchar;
#define P( text ) L##text
#define SEP L"\\"
#define pfmt _snwprintf
#define PS "%ls"
#else
#include <dirent.h>
#include <strings.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
typedef char pchar;
#define P( text ) text
#define SEP "/"
#define pfmt snprintf
#define PS "%s"
#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include <mach-o/dyld.h>
#endif
#endif

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "gDesktopUpdateState.h"
#include "gDesktopUpdateDisk.h"
#include "gDesktopLink.h"

#define PATH_CHARS 4096
/* a new release that shows no sign of life in this time is stopped. Tests set RETROCYCLES_LAUNCHER_TIMEOUT. */
#define TRIAL_SECONDS 180

static pchar sg_root[PATH_CHARS], sg_self[PATH_CHARS];

/* ---- paths and files, per system ---------------------------------------------------------------- */

static void Path( pchar * out, pchar const * a, pchar const * b )
{
#ifdef _WIN32
    _snwprintf( out, PATH_CHARS, L"%ls\\%ls", a, b );
#else
    snprintf( out, PATH_CHARS, "%s/%s", a, b );
#endif
    out[PATH_CHARS - 1] = 0;
}

static void VersionPath( pchar * out, int release )
{
    pchar name[64];
#ifdef _WIN32
    _snwprintf( name, 64, L"versions\\desktop.%d", release );
#else
    snprintf( name, 64, "versions/desktop.%d", release );
#endif
    Path( out, sg_root, name );
}

static int IsDir( pchar const * path )
{
#ifdef _WIN32
    DWORD const a = GetFileAttributesW( path );
    return a != INVALID_FILE_ATTRIBUTES && ( a & FILE_ATTRIBUTE_DIRECTORY );
#else
    struct stat s;
    return stat( path, &s ) == 0 && S_ISDIR( s.st_mode );
#endif
}

static FILE * Open( pchar const * path, char const * mode )
{
#ifdef _WIN32
    wchar_t wide[8];
    int i = 0;
    for ( ; mode[i] && i < 7; ++i )
        wide[i] = (wchar_t)mode[i];
    wide[i] = 0;
    return _wfopen( path, wide );
#else
    return fopen( path, mode );
#endif
}

static void Sleep_ms( int ms )
{
#ifdef _WIN32
    Sleep( (DWORD)ms );
#else
    usleep( (useconds_t)ms * 1000 );
#endif
}

static int Rename( pchar const * from, pchar const * to )
{
#ifdef _WIN32
    return MoveFileExW( from, to, MOVEFILE_REPLACE_EXISTING ) != 0;
#else
    return rename( from, to ) == 0;
#endif
}

/* folders: something may hold a file a moment longer (a webview process that is just ending, a virus scanner) */
static int RenameRetry( pchar const * from, pchar const * to )
{
    int i;
    for ( i = 0; i < 15; ++i )
    {
        if ( Rename( from, to ) )
            return 1;
        Sleep_ms( 200 );
    }
    return 0;
}

static void RemoveFile( pchar const * path )
{
#ifdef _WIN32
    DeleteFileW( path );
#else
    unlink( path );
#endif
}

static void RemoveTree( pchar const * path )
{
#ifdef _WIN32
    pchar pattern[PATH_CHARS];
    WIN32_FIND_DATAW found;
    HANDLE find;
    DWORD const attributes = GetFileAttributesW( path );
    /* the path itself a link (symbolic link, junction): only the link goes */
    if ( attributes != INVALID_FILE_ATTRIBUTES && ( attributes & FILE_ATTRIBUTE_REPARSE_POINT ) )
    {
        if ( attributes & FILE_ATTRIBUTE_DIRECTORY )
            RemoveDirectoryW( path );
        else
        {
            SetFileAttributesW( path, FILE_ATTRIBUTE_NORMAL );
            DeleteFileW( path );
        }
        return;
    }
    Path( pattern, path, L"*" );
    find = FindFirstFileW( pattern, &found );
    if ( find != INVALID_HANDLE_VALUE )
    {
        do
        {
            pchar child[PATH_CHARS];
            if ( !wcscmp( found.cFileName, L"." ) || !wcscmp( found.cFileName, L".." ) )
                continue;
            Path( child, path, found.cFileName );
            /* a link is removed, never followed */
            if ( ( found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) && !( found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT ) )
                RemoveTree( child );
            else if ( found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY )
                RemoveDirectoryW( child );
            else
            {
                SetFileAttributesW( child, FILE_ATTRIBUTE_NORMAL );
                DeleteFileW( child );
            }
        }
        while ( FindNextFileW( find, &found ) );
        FindClose( find );
    }
    RemoveDirectoryW( path );
#else
    DIR * dir;
    struct stat self;
    /* the path itself a link: only the link goes */
    if ( lstat( path, &self ) == 0 && S_ISLNK( self.st_mode ) )
    {
        unlink( path );
        return;
    }
    dir = opendir( path );
    if ( dir )
    {
        struct dirent * entry;
        while ( ( entry = readdir( dir ) ) != NULL )
        {
            pchar child[PATH_CHARS];
            struct stat s;
            if ( !strcmp( entry->d_name, "." ) || !strcmp( entry->d_name, ".." ) )
                continue;
            Path( child, path, entry->d_name );
            if ( lstat( child, &s ) == 0 && S_ISDIR( s.st_mode ) )
                RemoveTree( child );
            else
                unlink( child );
        }
        closedir( dir );
    }
    rmdir( path );
#endif
}

static void MakeDir( pchar const * path )
{
#ifdef _WIN32
    CreateDirectoryW( path, NULL );
#else
    mkdir( path, 0755 );
#endif
}

/* reads a small file; "" when there is none */
static void ReadSmall( pchar const * path, char * out, size_t size )
{
    FILE * f = Open( path, "rb" );
    size_t n = 0;
    if ( f )
    {
        n = fread( out, 1, size - 1, f );
        fclose( f );
    }
    out[n] = 0;
}

static void Log( char const * format, ... )
{
    pchar path[PATH_CHARS], update[PATH_CHARS];
    FILE * f;
    va_list args;
    Path( update, sg_root, P( "update" ) );
    MakeDir( update );
    Path( path, update, P( "launcher.log" ) );
    /* the log of one bad day must not grow without end */
    f = Open( path, "rb" );
    if ( f )
    {
        long size;
        fseek( f, 0, SEEK_END );
        size = ftell( f );
        fclose( f );
        if ( size > 64 * 1024 )
            RemoveFile( path );
    }
    f = Open( path, "ab" );
    if ( !f )
        return;
    {
        time_t const now = time( NULL );
        struct tm const * const utc = gmtime( &now );
        if ( utc )
            fprintf( f, "%04d-%02d-%02d %02d:%02d:%02d ", utc->tm_year + 1900, utc->tm_mon + 1, utc->tm_mday, utc->tm_hour, utc->tm_min, utc->tm_sec );
    }
    va_start( args, format );
    vfprintf( f, format, args );
    va_end( args );
    fputc( '\n', f );
    fclose( f );
}

#ifdef GUPD_LAUNCHER_TEST
/* a test build only (desktop/launcher/test/launcher_test.sh): RETROCYCLES_LAUNCHER_CRASH=<step> stops the launcher at that step, as a
   power cut or a crash would */
static void CrashPoint( char const * step )
{
    char const * const at = getenv( "RETROCYCLES_LAUNCHER_CRASH" );
    if ( at && !strcmp( at, step ) )
    {
        Log( "test: stops at %s", step );
        exit( 99 );
    }
}
#else
#define CrashPoint( step ) ( (void)0 )
#endif

/* the names of app/ and versions/ to the disk after a rename (gDesktopUpdateDisk.h) */
static void SyncNames( void )
{
    pchar versions[PATH_CHARS];
    Path( versions, sg_root, P( "versions" ) );
    gUpdSyncFolder( versions );
    gUpdSyncFolder( sg_root );
}

/* ---- the state ------------------------------------------------------------------------------------ */

/* the lock of the state that the game holds too (gDesktopUpdateDisk.h), held for a read, change and write. It nests. */
static gUpdLock sg_lock = GUPD_NO_LOCK;
static int sg_lockDepth = 0;

static void LockState( void )
{
    pchar update[PATH_CHARS];
    if ( sg_lockDepth++ > 0 )
        return;
    Path( update, sg_root, P( "update" ) );
    MakeDir( update );
    sg_lock = gUpdStateLock( update, 10000 );
    if ( sg_lock == GUPD_NO_LOCK )
        Log( "the state has no lock after 10 s: it goes on without one" );
}

static void UnlockState( void )
{
    if ( --sg_lockDepth > 0 )
        return;
    gUpdStateUnlock( sg_lock );
    sg_lock = GUPD_NO_LOCK;
}

static void LoadState( gUpdState * state )
{
    pchar path[PATH_CHARS];
    char text[8192];
    Path( path, sg_root, P( "update" SEP "state.txt" ) );
    ReadSmall( path, text, sizeof( text ) );
    gUpdStateParse( text, state );
}

/* through a temporary file of this process, on the disk before the rename: a power cut leaves the old state or the new one */
static int SaveState( gUpdState const * state )
{
    pchar update[PATH_CHARS], temporary[PATH_CHARS], final[PATH_CHARS], name[64];
    char text[8192];
    FILE * f;
    int const length = gUpdStateFormat( state, text, sizeof( text ) );
    int good;
    if ( length < 0 )
        return 0;
    Path( update, sg_root, P( "update" ) );
    MakeDir( update );
    pfmt( name, 64, P( "state.launcher.%lu.tmp" ), gUpdProcessId() );
    name[63] = 0;
    Path( temporary, update, name );
    Path( final, update, P( "state.txt" ) );
    LockState();
    f = Open( temporary, "wb" );
    if ( !f )
    {
        UnlockState();
        return 0;
    }
    good = fwrite( text, 1, (size_t)length, f ) == (size_t)length;
    good = gUpdSyncOpen( f ) && good;
    good = fclose( f ) == 0 && good;
    good = good && Rename( temporary, final );
    if ( good )
        gUpdSyncFolder( update );
    else
        RemoveFile( temporary );
    UnlockState();
    return good;
}

static int AppRelease( void )
{
    pchar path[PATH_CHARS];
    char text[512], package[64];
    Path( path, sg_root, P( "app" SEP "release.txt" ) );
    ReadSmall( path, text, sizeof( text ) );
    return gUpdParseReleaseFile( text, package, sizeof( package ) );
}

/* the game wrote update/started.txt: release N runs */
static int MarkerSays( int release )
{
    pchar path[PATH_CHARS];
    char text[64];
    Path( path, sg_root, P( "update" SEP "started.txt" ) );
    ReadSmall( path, text, sizeof( text ) );
    return release > 0 && gUpdParseRelease( text ) == release;
}

static void RemoveMarker( void )
{
    pchar path[PATH_CHARS];
    Path( path, sg_root, P( "update" SEP "started.txt" ) );
    RemoveFile( path );
}

/* ---- swaps ------------------------------------------------------------------------------------------ */

#ifndef _WIN32
/* a running game holds this lock shared. On Windows its open exe is what stops the rename. */
static int NoGameRuns( void )
{
    pchar path[PATH_CHARS];
    int fd, free_;
    Path( path, sg_root, "update/running" );
    fd = open( path, O_RDWR | O_CREAT | O_CLOEXEC, 0644 );
    if ( fd < 0 )
        return 1;
    free_ = flock( fd, LOCK_EX | LOCK_NB ) == 0;
    close( fd );
    return free_;
}
#else
static int NoGameRuns( void )
{
    return 1;
}
#endif

/* app/ goes to versions/desktop.<current>, versions/desktop.<next> to app/. On a failure everything goes back and returns 0. */
/* "update and restart" (src/tron/gDesktopUpdate.cpp): the game that started this launcher quits now. The launcher waits up to this
   many seconds for it to end before the swap, instead of leaving the update for the next start. 0: no wait. */
static int RestartWait( void )
{
    char const * const text = getenv( "RETROCYCLES_RESTART_WAIT" );
    int const seconds = text ? atoi( text ) : 0;
    return seconds > 0 && seconds <= 120 ? seconds : 0;
}

static int WaitForNoGame( void )
{
    int left = RestartWait() * 1000;
    while ( !NoGameRuns() )
    {
        if ( left <= 0 )
            return 0;
        Sleep_ms( 100 );
        left -= 100;
    }
    return 1;
}

#ifdef __linux__
/* a process that has ended and waits for its parent to read its exit code */
static int Zombie( unsigned long pid )
{
    char path[64], text[512], * end;
    snprintf( path, sizeof( path ), "/proc/%lu/stat", pid );
    ReadSmall( path, text, sizeof( text ) );
    end = strrchr( text, ')' );
    return end && end[1] == ' ' && end[2] == 'Z';
}
#endif

/* 1 when the process has ended within limit_ms (or is not there at all), 0 when it still runs */
static int ProcessEnds( unsigned long pid, int limit_ms )
{
#ifdef _WIN32
    HANDLE const process = OpenProcess( SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid );
    FILETIME made, mine, ended, kernel, user;
    DWORD result;
    if ( !process )
        return 1;
    /* a number in use again: a process that started after this launcher is not the game that started it */
    if ( GetProcessTimes( process, &made, &ended, &kernel, &user ) && GetProcessTimes( GetCurrentProcess(), &mine, &ended, &kernel, &user ) &&
         CompareFileTime( &made, &mine ) > 0 )
    {
        CloseHandle( process );
        return 1;
    }
    result = WaitForSingleObject( process, (DWORD)limit_ms );
    CloseHandle( process );
    return result != WAIT_TIMEOUT;
#else
    int waited = 0;
    for ( ;; )
    {
        if ( kill( (pid_t)pid, 0 ) != 0 && errno == ESRCH )
            return 1;
#ifdef __linux__
        if ( Zombie( pid ) )
            return 1;
#endif
        if ( waited >= limit_ms )
            return 0;
        Sleep_ms( 50 );
        waited += 50;
    }
#endif
}

/* "update and restart": the game that started this launcher said its process (RETROCYCLES_RESTART_PID) and quits now. Nothing starts
   before it has ended, so two games never run: it gets four times the restart wait (120 s from the game's 30). 0: it still runs. */
static int WaitForOldGame( void )
{
    char const * const text = getenv( "RETROCYCLES_RESTART_PID" );
    unsigned long const pid = text ? strtoul( text, NULL, 10 ) : 0;
    int const seconds = RestartWait() > 0 ? RestartWait() * 4 : 120;
    if ( pid == 0 || pid == gUpdProcessId() )
        return 1;
    if ( ProcessEnds( pid, 0 ) )
        return 1;
    Log( "waits for the game that quits (process %lu), at most %d s", pid, seconds );
    if ( ProcessEnds( pid, seconds * 1000 ) )
    {
        Log( "the game that quits has ended" );
        return 1;
    }
    Log( "the game that quits still runs after %d s: nothing starts", seconds );
    return 0;
}

static int Swap( int current, int next );

/* on Windows the open exe of the game that quits holds the folder for a moment */
static int SwapWaiting( int current, int next )
{
    int left = RestartWait() * 1000;
    for ( ;; )
    {
        if ( Swap( current, next ) )
            return 1;
        if ( left <= 0 )
            return 0;
        Sleep_ms( 250 );
        left -= 250;
    }
}

static int Swap( int current, int next )
{
    pchar app[PATH_CHARS], from[PATH_CHARS], to[PATH_CHARS];
    Path( app, sg_root, P( "app" ) );
    VersionPath( to, current );
    VersionPath( from, next );
    if ( !IsDir( from ) )
        return 0;
    /* a leftover of an earlier run of this very release */
    if ( IsDir( to ) )
        RemoveTree( to );
    if ( IsDir( app ) && !RenameRetry( app, to ) )
        return 0;
    CrashPoint( "swap-half" );
    if ( !RenameRetry( from, app ) )
    {
        if ( !RenameRetry( to, app ) )
            Log( "swap: could not put the old release back" );
        return 0;
    }
    SyncNames();
    return 1;
}

/* the rest of a rollback: state->trying is bad (in the bad list already), state->trying_from goes back into app/. From RollBack(), and
   from Recover() after a power cut or a crash in the middle of one. 1: trying_from is app/ again. 0: nothing to go back to, the player
   keeps what there is. */
static int GoBack( gUpdState * state )
{
    int const bad = state->trying, from = state->trying_from;
    pchar app[PATH_CHARS], version[PATH_CHARS];
    int back = 0;
    Path( app, sg_root, P( "app" ) );
    VersionPath( version, from );
    if ( from > 0 && AppRelease() == from )
        back = 1; /* both renames were done: only the state is left */
    else if ( from > 0 && IsDir( version ) )
    {
        if ( IsDir( app ) )
            back = Swap( bad, from );
        else if ( RenameRetry( version, app ) )
        {
            /* app/ had gone to versions/ already */
            SyncNames();
            back = 1;
        }
    }
    CrashPoint( "rollback-swapped" );
    if ( !back )
    {
        Log( "rollback not possible" );
        state->trying = state->trying_from = state->attempts = 0;
        SaveState( state );
        return 0;
    }
    state->rolled_back = bad;
    state->trying = state->trying_from = state->attempts = 0;
    state->previous = 0;
    SaveState( state );
    RemoveMarker();
    VersionPath( version, bad );
    RemoveTree( version );
    return 1;
}

/* a crash or a power cut between the renames: finishes what the state says was started */
static void Recover( gUpdState * state )
{
    pchar app[PATH_CHARS], version[PATH_CHARS];
    int release;
    Path( app, sg_root, P( "app" ) );
    release = AppRelease();
    if ( state->trying > 0 && gUpdStateIsBad( state, state->trying ) )
    {
        /* RollBack() writes the release as bad before its first rename: the rollback goes on, never the swap to the bad release */
        int const from = state->trying_from;
        Log( "recover: the rollback of desktop.%d goes on", state->trying );
        if ( GoBack( state ) )
            Log( "recover: desktop.%d back in app", from );
        release = AppRelease();
    }
    else if ( state->trying > 0 && release != state->trying )
    {
        VersionPath( version, state->trying );
        if ( !IsDir( app ) && IsDir( version ) )
        {
            if ( Rename( version, app ) )
                Log( "recover: desktop.%d back in app", state->trying );
        }
        else if ( IsDir( version ) && release == state->trying_from )
        {
            if ( Swap( release, state->trying ) )
                Log( "recover: finished the swap to desktop.%d", state->trying );
        }
        else
        {
            /* trying_from stays until the end of this: app/ may have to come from there */
            Log( "recover: desktop.%d is gone", state->trying );
            state->trying = state->attempts = 0;
            SaveState( state );
        }
        release = AppRelease();
    }
    if ( !IsDir( app ) )
    {
        /* whatever is newest and not known to be bad */
        int candidates[2], i;
        candidates[0] = state->trying_from;
        candidates[1] = state->previous;
        for ( i = 0; i < 2; ++i )
        {
            if ( candidates[i] <= 0 )
                continue;
            VersionPath( version, candidates[i] );
            if ( IsDir( version ) && Rename( version, app ) )
            {
                Log( "recover: desktop.%d back in app", candidates[i] );
                state->trying = state->attempts = 0;
                break;
            }
        }
    }
    if ( state->trying == 0 && state->trying_from != 0 )
    {
        state->trying_from = 0;
        SaveState( state );
    }
}

static void RemoveFileList( void )
{
    pchar path[PATH_CHARS];
    Path( path, sg_root, P( "update" SEP GUPD_FILE_LIST ) );
    RemoveFile( path );
}

/* versions/desktop.N, file by file, against update/pending.files: the game wrote that list from the signed manifest, on the disk, before
   "pending N". Here, and not in the game: this is the last moment before the swap, so it also sees what happened to the files since the
   game staged them (a power cut before the disk had them, a disk fault, a program that changed or removed one). 1: whole. */
static int StagedIsWhole( int release, char * why, size_t why_size )
{
    pchar path[PATH_CHARS], version[PATH_CHARS];
    char * text;
    size_t n = 0;
    int whole;
    FILE * f;
    Path( path, sg_root, P( "update" SEP GUPD_FILE_LIST ) );
    VersionPath( version, release );
    text = (char *)malloc( GUPD_FILE_LIST_MAX + 1 );
    if ( !text )
    {
        snprintf( why, why_size, "no memory" );
        return 0;
    }
    f = Open( path, "rb" );
    if ( f )
    {
        n = fread( text, 1, GUPD_FILE_LIST_MAX, f );
        fclose( f );
    }
    text[n] = 0;
    whole = gUpdCheckFiles( version, text, release, why, why_size );
    free( text );
    return whole;
}

/* versions/ keeps the release before this one and what waits to come. Everything else there goes. */
static void Prune( gUpdState const * state )
{
    pchar versions[PATH_CHARS], child[PATH_CHARS];
    Path( versions, sg_root, P( "versions" ) );
#ifdef _WIN32
    {
        pchar pattern[PATH_CHARS];
        WIN32_FIND_DATAW found;
        HANDLE find;
        Path( pattern, versions, L"*" );
        find = FindFirstFileW( pattern, &found );
        if ( find == INVALID_HANDLE_VALUE )
            return;
        do
        {
            char name[128];
            int n;
            if ( !wcscmp( found.cFileName, L"." ) || !wcscmp( found.cFileName, L".." ) )
                continue;
            if ( !WideCharToMultiByte( CP_UTF8, 0, found.cFileName, -1, name, sizeof( name ), NULL, NULL ) )
                continue;
            n = gUpdParseRelease( name );
            if ( n > 0 && ( n == state->previous || n == state->pending ) )
                continue;
            Path( child, versions, found.cFileName );
            RemoveTree( child );
        }
        while ( FindNextFileW( find, &found ) );
        FindClose( find );
    }
#else
    {
        DIR * dir = opendir( versions );
        struct dirent * entry;
        if ( !dir )
            return;
        while ( ( entry = readdir( dir ) ) != NULL )
        {
            int n;
            if ( !strcmp( entry->d_name, "." ) || !strcmp( entry->d_name, ".." ) )
                continue;
            n = gUpdParseRelease( entry->d_name );
            if ( n > 0 && ( n == state->previous || n == state->pending ) )
                continue;
            Path( child, versions, entry->d_name );
            RemoveTree( child );
        }
        closedir( dir );
    }
#endif
}

/* app/launcher is the launcher of the release that runs. Once it has proved itself, it replaces this one. A running exe cannot be
   overwritten on Windows, but it can be renamed; the old one goes at the next start. */
static void ReplaceSelf( void )
{
    pchar source[PATH_CHARS], temporary[PATH_CHARS], old[PATH_CHARS];
    FILE * in, * out;
    char buffer[65536];
    size_t n;
    int same = 1, good = 1;
#ifdef _WIN32
    Path( source, sg_root, L"app\\launcher.exe" );
#else
    Path( source, sg_root, "app/launcher" );
#endif
    in = Open( source, "rb" );
    if ( !in )
        return;
    {
        FILE * self = Open( sg_self, "rb" );
        char other[65536];
        if ( !self )
        {
            fclose( in );
            return;
        }
        while ( same )
        {
            size_t const a = fread( buffer, 1, sizeof( buffer ), in ), b = fread( other, 1, sizeof( other ), self );
            if ( a != b || memcmp( buffer, other, a ) )
                same = 0;
            if ( a == 0 )
                break;
        }
        fclose( self );
    }
    if ( same )
    {
        fclose( in );
        return;
    }
    rewind( in );
#ifdef _WIN32
    _snwprintf( temporary, PATH_CHARS, L"%ls.new", sg_self );
    _snwprintf( old, PATH_CHARS, L"%ls.old", sg_self );
#else
    snprintf( temporary, PATH_CHARS, "%s.new", sg_self );
    snprintf( old, PATH_CHARS, "%s.old", sg_self );
#endif
    temporary[PATH_CHARS - 1] = 0;
    old[PATH_CHARS - 1] = 0;
    out = Open( temporary, "wb" );
    if ( !out )
    {
        fclose( in );
        return;
    }
    while ( ( n = fread( buffer, 1, sizeof( buffer ), in ) ) > 0 )
        good = good && fwrite( buffer, 1, n, out ) == n;
    fclose( in );
    /* on the disk before the rename: a power cut must not leave a launcher of zeros */
    good = gUpdSyncOpen( out ) && good;
    good = fclose( out ) == 0 && good;
#ifndef _WIN32
    chmod( temporary, 0755 );
#endif
    if ( good && Rename( sg_self, old ) )
    {
        if ( Rename( temporary, sg_self ) )
        {
            gUpdSyncFolder( sg_root );
            Log( "launcher replaced" );
            return;
        }
        Rename( old, sg_self );
    }
    RemoveFile( temporary );
    Log( "launcher: could not replace it" );
}

/* the release proved itself */
static void Commit( gUpdState * state )
{
    int const from = state->trying_from;
    Log( "desktop.%d starts: kept, desktop.%d stays as the one before", state->trying, from );
    /* the game ran and may have changed the state meanwhile (the rollback notice seen, a newer key): read it again, and change only
       what is the launcher's */
    LockState();
    LoadState( state );
    state->previous = from;
    state->trying = state->trying_from = state->attempts = 0;
    SaveState( state );
    UnlockState();
    RemoveMarker();
    Prune( state );
    ReplaceSelf();
}

/* the release failed: the one before it comes back, and this one never again */
static int RollBack( gUpdState * state, char const * why )
{
    int const bad = state->trying, from = state->trying_from, attempts = state->attempts;
    Log( "desktop.%d failed (%s): back to desktop.%d", bad, why, from );
    /* first, on the disk: the release is bad, still with trying and trying_from. After a power cut from here on Recover() goes on
       back to trying_from, and never swaps the bad release in again. The game may have changed other fields while it ran: read again. */
    LockState();
    LoadState( state );
    state->trying = bad;
    state->trying_from = from;
    state->attempts = attempts;
    gUpdStateAddBad( state, bad );
    SaveState( state );
    UnlockState();
    CrashPoint( "rollback-saved" );
    return GoBack( state );
}

/* ---- the game ----------------------------------------------------------------------------------------- */

#ifdef _WIN32
typedef HANDLE Game;
#define NO_GAME NULL

static wchar_t const * ArgumentsOf( wchar_t const * line )
{
    /* past the program's own name, as the C runtime splits it */
    int quoted = 0;
    while ( *line && ( quoted || ( *line != L' ' && *line != L'\t' ) ) )
    {
        if ( *line == L'"' )
            quoted = !quoted;
        ++line;
    }
    while ( *line == L' ' || *line == L'\t' )
        ++line;
    return line;
}

/* 1: StartGame starts the check at the start (the game in its update check mode), not the game */
static int sg_check = 0;

/* the game's arguments: the launcher's own, or --open <path> for a link */
static wchar_t const * sg_arguments = NULL;

static Game StartGame( void )
{
    static wchar_t line[32768];
    pchar app[PATH_CHARS], exe[PATH_CHARS];
    STARTUPINFOW info;
    PROCESS_INFORMATION process;
    Path( app, sg_root, L"app" );
    Path( exe, app, L"armagetronad.exe" );
    /* app/ is the working folder. The game's own folders come first, so a test's or a player's arguments can override them. */
    if ( sg_check )
        _snwprintf( line, 32768, L"\"%ls\" --desktop-update-check", exe );
    else
        _snwprintf( line, 32768, L"\"%ls\" --datadir data --configdir config %ls", exe, sg_arguments ? sg_arguments : ArgumentsOf( GetCommandLineW() ) );
    line[32767] = 0;
    memset( &info, 0, sizeof( info ) );
    info.cb = sizeof( info );
    /* what the launcher was started with: a test's hidden or minimized window goes on to the game */
    GetStartupInfoW( &info );
    info.lpReserved = NULL;
    info.lpDesktop = NULL;
    info.lpTitle = NULL;
    info.cbReserved2 = 0;
    info.lpReserved2 = NULL;
    if ( !CreateProcessW( exe, line, NULL, NULL, FALSE, 0, NULL, app, &info, &process ) )
    {
        Log( "cannot start the game: error %lu", GetLastError() );
        return NO_GAME;
    }
    CloseHandle( process.hThread );
    return process.hProcess;
}

/* 1 it ended (code set), 0 it still runs */
static int GameEnded( Game game, int * code )
{
    DWORD value = 0;
    if ( WaitForSingleObject( game, 0 ) != WAIT_OBJECT_0 )
        return 0;
    GetExitCodeProcess( game, &value );
    *code = (int)value;
    return 1;
}

/* waits for the end; its exit code */
static int WaitGame( Game game )
{
    DWORD value = 0;
    WaitForSingleObject( game, INFINITE );
    GetExitCodeProcess( game, &value );
    return (int)value;
}

static void StopGame( Game game )
{
    TerminateProcess( game, 3 );
    WaitForSingleObject( game, 5000 );
}

static void Done( Game game )
{
    CloseHandle( game );
}

static void Notify( wchar_t const * text )
{
    MessageBoxW( NULL, text, L"Retrocycles", MB_OK | MB_ICONERROR );
}
#else
typedef pid_t Game;
#define NO_GAME 0

static char ** sg_argv;
/* 1: StartGame starts the check at the start (the game in its update check mode), not the game */
static int sg_check = 0;

#ifdef __APPLE__
/* the game in its bundle, and its folders relative to app/ */
#define GAME_EXE "Retrocycles.app/Contents/MacOS/armagetronad"
#define GAME_DATA "Retrocycles.app/Contents/Resources/data"
#define GAME_CONFIG "Retrocycles.app/Contents/Resources/config"
#else
#define GAME_EXE "armagetronad"
#define GAME_DATA "data"
#define GAME_CONFIG "config"
#endif

static void Exec( void )
{
    pchar app[PATH_CHARS], exe[PATH_CHARS], lib[PATH_CHARS];
    Path( app, sg_root, "app" );
    Path( exe, app, GAME_EXE );
    Path( lib, app, "lib" );
    if ( IsDir( lib ) )
    {
        char const * const old = getenv( "LD_LIBRARY_PATH" );
        static char value[PATH_CHARS * 2];
        snprintf( value, sizeof( value ), "%s%s%s", lib, old && *old ? ":" : "", old ? old : "" );
        setenv( "LD_LIBRARY_PATH", value, 1 );
    }
    if ( chdir( app ) != 0 )
        _exit( 127 );
    if ( sg_check )
    {
        char * check[3];
        check[0] = exe;
        check[1] = (char *)"--desktop-update-check";
        check[2] = NULL;
        execv( exe, check );
        _exit( 127 );
    }
    {
        /* app/ is the working folder. The game's own folders come first, so a test's or a player's arguments can override them. */
        int count = 0, i;
        char ** args;
        while ( sg_argv[count] )
            ++count;
        args = (char **)calloc( (size_t)count + 6, sizeof( char * ) );
        if ( !args )
            _exit( 127 );
        args[0] = exe;
        args[1] = (char *)"--datadir";
        args[2] = (char *)GAME_DATA;
        args[3] = (char *)"--configdir";
        args[4] = (char *)GAME_CONFIG;
        for ( i = 1; i < count; ++i )
            args[i + 4] = sg_argv[i];
        execv( exe, args );
    }
    Log( "cannot start the game: %s", strerror( errno ) );
    _exit( 127 );
}

static Game StartGame( void )
{
    pid_t const child = fork();
    if ( child == 0 )
        Exec();
    return child > 0 ? child : NO_GAME;
}

static int GameEnded( Game game, int * code )
{
    int status = 0;
    pid_t const got = waitpid( game, &status, WNOHANG );
    if ( got == 0 )
        return 0;
    *code = got < 0 ? 127 : WIFEXITED( status ) ? WEXITSTATUS( status ) : 128 + WTERMSIG( status );
    return 1;
}

static int WaitGame( Game game )
{
    int status = 0;
    pid_t got;
    do
        got = waitpid( game, &status, 0 );
    while ( got < 0 && errno == EINTR );
    return got < 0 ? 127 : WIFEXITED( status ) ? WEXITSTATUS( status ) : 128 + WTERMSIG( status );
}

static void StopGame( Game game )
{
    int status, i;
    kill( game, SIGTERM );
    for ( i = 0; i < 20; ++i )
    {
        if ( waitpid( game, &status, WNOHANG ) != 0 )
            return;
        Sleep_ms( 100 );
    }
    kill( game, SIGKILL );
    waitpid( game, &status, 0 );
}

static void Done( Game game )
{
    (void)game;
}

static void Notify( char const * text )
{
    fprintf( stderr, "%s\n", text );
#ifdef __APPLE__
    {
        CFStringRef message = CFStringCreateWithCString( NULL, text, kCFStringEncodingUTF8 );
        CFUserNotificationDisplayNotice( 0, kCFUserNotificationStopAlertLevel, NULL, NULL, NULL, CFSTR( "Retrocycles" ), message, NULL );
        if ( message )
            CFRelease( message );
    }
#endif
}
#endif

static int TrialSeconds( void )
{
    char const * const text = getenv( "RETROCYCLES_LAUNCHER_TIMEOUT" );
    int const value = text ? atoi( text ) : 0;
    return value > 0 ? value : TRIAL_SECONDS;
}

/* the game ended during the trial, and its end is known already */
static int sg_gameEnded = 0;

/* a new release on trial: waits for its word, its end or the time. 1: it may go on, nothing more to do. 0: rolled back, start the old one. */
static int Trial( Game game, gUpdState * state )
{
    int const seconds = TrialSeconds();
    int waited = 0;
    while ( 1 )
    {
        int code = 0;
        if ( MarkerSays( state->trying ) )
        {
            Commit( state );
            return 1;
        }
        if ( GameEnded( game, &code ) )
        {
            sg_gameEnded = 1;
            /* it may have said so just before it ended */
            if ( MarkerSays( state->trying ) )
            {
                Commit( state );
                return 1;
            }
            if ( code == 0 )
            {
                /* closed at once, by the player or by itself: this counts as a start, not as a failure */
                Log( "desktop.%d ended before its word, attempt %d of %d", state->trying, state->attempts, GUPD_MAX_ATTEMPTS );
                return 1;
            }
            {
                char why[64];
                snprintf( why, sizeof( why ), "exit code %d", code );
                return !RollBack( state, why );
            }
        }
        if ( waited >= seconds * 10 )
        {
            StopGame( game );
            return !RollBack( state, "no word in time" );
        }
        Sleep_ms( 100 );
        ++waited;
    }
}

#ifndef __APPLE__
/* ---- the check at the start --------------------------------------------------------------------------------
   No verified release waits: the game, in its update check mode (src/tron/gDesktopUpdate.cpp, gDesktopUpdateCheckAtStart), asks the channel
   with a short time limit and downloads and verifies a newer release with all the usual checks, in a small window with "PLAY NOW". The
   launcher has no network code of its own. Exit code 20: a release waits now. Anything else: the release that is there starts. */
#define CHECK_READY 20

/* the game's limit to the manifest's first byte (RETROCYCLES_UPDATE_START_LIMIT_MS there too); the launcher stops a check that has no
   download going at twice that and one second more */
static int CheckLimitMs( void )
{
    char const * const text = getenv( "RETROCYCLES_UPDATE_START_LIMIT_MS" );
    int const value = text ? atoi( text ) : 0;
    return ( value >= 100 && value <= 60000 ? value : 1500 ) * 2 + 1000;
}

static int Exists( pchar const * path )
{
    FILE * const file = Open( path, "rb" );
    if ( !file )
        return 0;
    fclose( file );
    return 1;
}

static void CheckAtStart( gUpdState * state )
{
    pchar marker[PATH_CHARS];
    int const limit = CheckLimitMs();
    int waited = 0, code = 0;
    Game check;
    Path( marker, sg_root, P( "update" SEP "download.txt" ) );
    RemoveFile( marker );
    sg_check = 1;
    check = StartGame();
    sg_check = 0;
    if ( check == NO_GAME )
    {
        Log( "the check at the start did not run" );
        return;
    }
    while ( !GameEnded( check, &code ) )
    {
        /* a download that makes progress has its own limits (no byte for a while, or PLAY NOW); 30 min is the end in any case */
        if ( ( waited >= limit && !Exists( marker ) ) || waited >= 30 * 60 * 1000 )
        {
            StopGame( check );
            Done( check );
            RemoveFile( marker );
            Log( "the check at the start took too long: the game starts" );
            LoadState( state );
            return;
        }
        Sleep_ms( 10 );
        waited += 10;
    }
    Done( check );
    RemoveFile( marker );
    /* the state file says what waits, whatever the exit code: the check writes "pending" only after every check passed */
    (void)code;
    LoadState( state );
}
#endif

static int Run( void )
{
    gUpdState state;
    pchar old[PATH_CHARS];
    Game game;

    /* the launcher a release replaced */
#ifdef _WIN32
    _snwprintf( old, PATH_CHARS, L"%ls.old", sg_self );
#else
    snprintf( old, PATH_CHARS, "%s.old", sg_self );
#endif
    old[PATH_CHARS - 1] = 0;
    RemoveFile( old );

    if ( !WaitForOldGame() )
        return 0;

    LoadState( &state );
    Recover( &state );

    if ( state.trying > 0 && MarkerSays( state.trying ) )
        Commit( &state );

#ifndef __APPLE__
    /* nothing waits and nothing is on trial: a short look for a newer release before the game starts (macOS: the game's own check only) */
    if ( state.trying == 0 && state.pending == 0 && NoGameRuns() && !getenv( "RETROCYCLES_RESTART_WAIT" ) )
        CheckAtStart( &state );
#endif

    if ( state.trying > 0 )
    {
        ++state.attempts;
        if ( state.attempts > GUPD_MAX_ATTEMPTS )
            RollBack( &state, "too many starts without a word" );
        else
            SaveState( &state );
    }
    else if ( state.pending > 0 )
    {
        pchar version[PATH_CHARS];
        char why[600];
        int const pending = state.pending, current = AppRelease();
        VersionPath( version, pending );
        state.pending = 0;
        if ( gUpdStateIsBad( &state, pending ) || !IsDir( version ) || pending <= current )
        {
            Log( "desktop.%d is not for here any more", pending );
            RemoveFileList();
            SaveState( &state );
        }
        else if ( !NoGameRuns() && !WaitForNoGame() )
        {
            state.pending = pending;
            Log( "another game runs here: desktop.%d waits", pending );
        }
        else if ( !StagedIsWhole( pending, why, sizeof( why ) ) )
        {
            /* a power cut before the disk had its files, a disk fault, or a program that changed one: never swapped in. The game
               downloads it again. */
            Log( "desktop.%d is not whole (%s): it is removed, the game downloads it again", pending, why );
            RemoveTree( version );
            RemoveFileList();
            SaveState( &state );
        }
        else
        {
            /* the state first: Recover() finishes this after a power cut */
            state.trying = pending;
            state.trying_from = current;
            state.attempts = 1;
            RemoveMarker();
            if ( SaveState( &state ) && ( CrashPoint( "swap-saved" ), SwapWaiting( current, pending ) ) )
            {
                Log( "swapped to desktop.%d from desktop.%d", pending, current );
                RemoveFileList();
            }
            else
            {
                /* something holds the folder: maybe a running game on Windows. It waits for the next start. */
                Log( "could not swap to desktop.%d: it waits", pending );
                state.pending = pending;
                state.trying = state.trying_from = state.attempts = 0;
                SaveState( &state );
            }
        }
    }

    /* nothing on trial: on macOS the game replaces this process */
#ifdef __APPLE__
    if ( state.trying == 0 )
        Exec();
#endif

    game = StartGame();
    if ( game == NO_GAME )
    {
        if ( state.trying > 0 && RollBack( &state, "it does not start" ) )
            game = StartGame();
        if ( game == NO_GAME )
        {
            Notify( P( "The game files are missing or damaged. Please install Retrocycles again." ) );
            return 1;
        }
        Done( game );
        return 0;
    }

    if ( state.trying > 0 && !Trial( game, &state ) )
    {
        /* the player still wants to play: the old release starts */
        Done( game );
        sg_gameEnded = 0;
        game = StartGame();
        if ( game == NO_GAME )
        {
            Notify( P( "The game files are missing or damaged. Please install Retrocycles again." ) );
            return 1;
        }
    }
#ifndef __APPLE__
    /* after any trial: a crash is written down, and nothing else happens (only a release on trial is rolled back) */
    if ( !sg_gameEnded )
    {
        int const code = WaitGame( game );
        if ( code != 0 )
            Log( "the game ended with exit code %d (0x%08x)", code, (unsigned)code );
    }
#endif
    Done( game );
    return 0;
}

#ifdef _WIN32
/* the link of the command line, if that is all it holds: 1 and its page path in route; -1 a link that is not ours; 0 none */
static int LinkArgument( char * route, size_t size )
{
    wchar_t const * rest = ArgumentsOf( GetCommandLineW() );
    wchar_t link[400];
    char text[400];
    size_t n = 0;
    int const quoted = *rest == L'"';
    if ( _wcsnicmp( rest + quoted, L"retrocycles:", 12 ) != 0 )
        return 0;
    rest += quoted;
    while ( rest[n] && rest[n] != L'"' && n < 399 )
    {
        link[n] = rest[n];
        ++n;
    }
    link[n] = 0;
    if ( rest[n] && !( quoted && rest[n] == L'"' && rest[n + 1] == 0 ) )
        return -1;
    /* only ASCII can pass */
    for ( n = 0; link[n]; ++n )
    {
        if ( link[n] < 0x20 || link[n] > 0x7e )
            return -1;
        text[n] = (char)link[n];
    }
    text[n] = 0;
    return gDesktopLinkRoute( text, route, size ) ? 1 : -1;
}

/* the running game takes the path, and is allowed to come forward; 0 when no game runs or it did not take it */
static int HandLink( char const * route )
{
    HWND const window = FindWindowExW( HWND_MESSAGE, NULL, L"" GDESKTOP_LINK_WINDOW_CLASS, NULL );
    COPYDATASTRUCT data;
    DWORD process = 0;
    DWORD_PTR answer = 0;
    if ( !window )
        return 0;
    GetWindowThreadProcessId( window, &process );
    if ( process )
        AllowSetForegroundWindow( process );
    data.dwData = GDESKTOP_LINK_COPYDATA;
    data.cbData = (DWORD)strlen( route ) + 1;
    data.lpData = (void *)route;
    return SendMessageTimeoutW( window, WM_COPYDATA, 0, (LPARAM)&data, SMTO_ABORTIFHUNG, 5000, &answer ) && answer == TRUE;
}

int WINAPI wWinMain( HINSTANCE instance, HINSTANCE previous, PWSTR arguments, int show )
{
    wchar_t * cut;
    char route[400];
    static wchar_t open[420];
    int link;
    (void)instance;
    (void)previous;
    (void)arguments;
    (void)show;
    if ( !GetModuleFileNameW( NULL, sg_self, PATH_CHARS ) )
        return 1;
    wcscpy( sg_root, sg_self );
    cut = wcsrchr( sg_root, L'\\' );
    if ( !cut )
        return 1;
    *cut = 0;
    link = LinkArgument( route, sizeof( route ) );
    if ( link < 0 )
    {
        Log( "a link that is not ours: refused" );
        return 2;
    }
    if ( link > 0 )
    {
        if ( HandLink( route ) )
            return 0;
        _snwprintf( open, 420, L"--open %hs", route );
        open[419] = 0;
        sg_arguments = open;
    }
    return Run();
}
#else
#ifdef __APPLE__
/* the Developer ID team of this program's signature, in team (size bytes); "" when it is ad hoc or has none */
static void OwnTeam( char * team, size_t size )
{
    SecCodeRef self = NULL;
    SecStaticCodeRef code = NULL;
    CFDictionaryRef info = NULL;
    team[0] = 0;
    if ( SecCodeCopySelf( kSecCSDefaultFlags, &self ) == errSecSuccess &&
         SecCodeCopyStaticCode( self, kSecCSDefaultFlags, &code ) == errSecSuccess &&
         SecCodeCopySigningInformation( code, kSecCSSigningInformation, &info ) == errSecSuccess && info )
    {
        CFStringRef const id = (CFStringRef)CFDictionaryGetValue( info, kSecCodeInfoTeamIdentifier );
        if ( id && CFGetTypeID( id ) == CFStringGetTypeID() && !CFStringGetCString( id, team, (CFIndex)size, kCFStringEncodingUTF8 ) )
            team[0] = 0;
    }
    if ( info )
        CFRelease( info );
    if ( code )
        CFRelease( code );
    if ( self )
        CFRelease( self );
}

/* whether path (a program or a bundle, with everything in it) has a valid Developer ID signature of team */
static int SignedByTeam( char const * path, char const * team )
{
    char text[256];
    CFStringRef wanted = NULL;
    SecRequirementRef requirement = NULL;
    CFURLRef url = NULL;
    SecStaticCodeRef code = NULL;
    int ok = 0;
    /* what notarization asks of every program in the bundle: Apple's Developer ID chain and this team */
    snprintf( text, sizeof( text ),
              "anchor apple generic and certificate 1[field.1.2.840.113635.100.6.2.6] exists and "
              "certificate leaf[field.1.2.840.113635.100.6.1.13] exists and certificate leaf[subject.OU] = \"%s\"", team );
    wanted = CFStringCreateWithCString( NULL, text, kCFStringEncodingUTF8 );
    url = CFURLCreateFromFileSystemRepresentation( NULL, (UInt8 const *)path, (CFIndex)strlen( path ), false );
    if ( wanted && url && SecRequirementCreateWithString( wanted, kSecCSDefaultFlags, &requirement ) == errSecSuccess &&
         SecStaticCodeCreateWithPath( url, kSecCSDefaultFlags, &code ) == errSecSuccess )
        ok = SecStaticCodeCheckValidity( code, kSecCSCheckAllArchitectures | kSecCSCheckNestedCode | kSecCSStrictValidate,
                                         requirement ) == errSecSuccess;
    if ( code )
        CFRelease( code );
    if ( requirement )
        CFRelease( requirement );
    if ( url )
        CFRelease( url );
    if ( wanted )
        CFRelease( wanted );
    return ok;
}

/* the release in the Library folder is this program's team's: its launcher and its game. An ad hoc build (no team)
   checks nothing */
static int CopyIsOurs( char const * root, char const * team )
{
    pchar file[PATH_CHARS];
    if ( !team[0] )
        return 1;
    Path( file, root, "app/launcher" );
    if ( !SignedByTeam( file, team ) )
        return 0;
    Path( file, root, "app/Retrocycles.app" );
    return SignedByTeam( file, team );
}

/* the copy in the downloaded Retrocycles.app: <bundle>/Contents/MacOS/<this>, the release in <bundle>/Contents/Resources/app.
   It puts that release into ~/Library/Application Support/Retrocycles Releases/<package id> unless the copy there is as new
   or newer (it updated itself), then runs the launcher there. 0: this is not such a copy. When this program has a
   Developer ID signature, the copy there runs only with a valid signature of the same team; else it is copied again. */
static int CopyRunCopy( char ** argv )
{
    char team[64];
    pchar seed[PATH_CHARS], file[PATH_CHARS], root[PATH_CHARS], have[PATH_CHARS], text[512], package[64], other[64];
    char const * const home = getenv( "HOME" );
    char * cut;
    size_t length;
    int newer, current;
    snprintf( seed, PATH_CHARS, "%s", sg_self );
    cut = strrchr( seed, '/' );
    if ( !cut )
        return 0;
    *cut = 0;
    length = strlen( seed );
    if ( length < 15 || strcmp( seed + length - 15, "/Contents/MacOS" ) != 0 )
        return 0;
    seed[length - 5] = 0;
    strncat( seed, "Resources/app", PATH_CHARS - strlen( seed ) - 1 );
    Path( file, seed, "release.txt" );
    ReadSmall( file, text, sizeof( text ) );
    newer = gUpdParseReleaseFile( text, package, sizeof( package ) );
    if ( newer <= 0 || !package[0] || !home || !*home )
        return 0;

    snprintf( root, PATH_CHARS, "%s/Library/Application Support/Retrocycles Releases/%s", home, package );
    Path( have, root, "app/release.txt" );
    ReadSmall( have, text, sizeof( text ) );
    current = gUpdParseReleaseFile( text, other, sizeof( other ) );
    OwnTeam( team, sizeof( team ) );
    if ( current > 0 && newer <= current && !CopyIsOurs( root, team ) )
    {
        Log( "the release in the Library folder has no valid signature of this program's team: copied again" );
        current = 0;
    }
    if ( current <= 0 || newer > current )
    {
        pchar target[PATH_CHARS], folder[PATH_CHARS];
        pid_t child;
        int status = 0;
        snprintf( folder, PATH_CHARS, "%s/Library/Application Support/Retrocycles Releases", home );
        MakeDir( folder );
        MakeDir( root );
        Path( target, root, "app.new" );
        RemoveTree( target );
        /* ditto keeps the bundles as they are signed. The download's quarantine stays behind: Gatekeeper checked these
           bytes as part of the downloaded app, and a release the game fetches itself has none either. */
        child = fork();
        if ( child == 0 )
        {
            execl( "/usr/bin/ditto", "ditto", "--noqtn", seed, target, (char *)NULL );
            _exit( 127 );
        }
        if ( child < 0 || waitpid( child, &status, 0 ) != child || !WIFEXITED( status ) || WEXITSTATUS( status ) != 0 )
        {
            Notify( "Retrocycles could not copy its files into your Library folder." );
            return 1;
        }
        Path( file, root, "app" );
        RemoveTree( file );
        Path( file, root, "versions" );
        RemoveTree( file );
        Path( file, root, "update" );
        MakeDir( file );
        Path( file, root, "update/state.txt" );
        RemoveFile( file );
        Path( file, root, "update/started.txt" );
        RemoveFile( file );
        Path( file, root, "app" );
        if ( !Rename( target, file ) )
        {
            Notify( "Retrocycles could not copy its files into your Library folder." );
            return 1;
        }
    }
    if ( !CopyIsOurs( root, team ) )
    {
        Notify( "The game files are missing or damaged. Please install Retrocycles again." );
        return 1;
    }
    setenv( "RETROCYCLES_ROOT", root, 1 );
    Path( file, root, "app/launcher" );
    argv[0] = file;
    execv( file, argv );
    Notify( "The game files are missing or damaged. Please install Retrocycles again." );
    return 1;
}
#endif

int main( int argc, char ** argv )
{
    char * cut;
    (void)argc;
#ifdef __APPLE__
    {
        /* Finder used to add a process serial number */
        int from, to = 1;
        for ( from = 1; from < argc; ++from )
            if ( strncmp( argv[from], "-psn_", 5 ) != 0 )
                argv[to++] = argv[from];
        argv[to] = NULL;
    }
#endif
    /* a link (gDesktopLink.h) as the only argument: --open <path> for the game. No game that runs is asked here yet: a
       second game starts */
    if ( argc == 2 && strncasecmp( argv[1], "retrocycles:", 12 ) == 0 )
    {
        static char route[400];
        static char * linked[4];
        if ( !gDesktopLinkRoute( argv[1], route, sizeof( route ) ) )
            return 2;
        linked[0] = argv[0];
        linked[1] = (char *)"--open";
        linked[2] = route;
        linked[3] = NULL;
        argv = linked;
    }
    sg_argv = argv;
    {
        /* an AppImage's launcher is told where its root is: it runs from the image, its install is in the player's folder */
        char const * const root = getenv( "RETROCYCLES_ROOT" );
#ifdef __APPLE__
        char found[PATH_CHARS];
        uint32_t size = sizeof( found );
        if ( _NSGetExecutablePath( found, &size ) != 0 || !realpath( found, sg_self ) )
            return 1;
        if ( !root || !*root )
        {
            int const copied = CopyRunCopy( argv );
            if ( copied )
                return copied;
        }
#else
        ssize_t const n = readlink( "/proc/self/exe", sg_self, PATH_CHARS - 1 );
        if ( n <= 0 )
            return 1;
        sg_self[n] = 0;
#endif
        if ( root && *root )
        {
            snprintf( sg_root, PATH_CHARS, "%s", root );
            /* no self-replacing out of a mounted image */
            snprintf( sg_self, PATH_CHARS, "%s/launcher", root );
        }
        else
        {
            strncpy( sg_root, sg_self, PATH_CHARS - 1 );
            sg_root[PATH_CHARS - 1] = 0;
            cut = strrchr( sg_root, '/' );
            if ( !cut )
                return 1;
            *cut = 0;
        }
    }
    return Run();
}
#endif
