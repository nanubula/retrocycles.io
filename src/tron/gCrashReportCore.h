#ifndef ArmageTron_GCRASHREPORTCORE_H
#define ArmageTron_GCRASHREPORTCORE_H

/* The desktop client's crash reports without the game: the text file a crash writes, its strict reader, the body that goes to the
   platform (POST /v1/desktop/crash) and the folder's files. A report holds only what gCrashContext and gCrashEvent hold: no memory, no
   paths, no names, no chat, no addresses of servers, no settings text.

   gCrashFormat runs in a signal handler or an unhandled exception filter: it allocates nothing and calls no library function. */

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

enum
{
    gCRASH_FORMAT = 1,       //!< the report's format version
    gCRASH_MAX_FRAMES = 64,  //!< frames in one report
    gCRASH_MAX_MODULE = 64,  //!< characters of a module's file name
    gCRASH_KEEP = 5          //!< reports kept in the folder
};

//! what the game knows before a crash. Fixed arrays: a crash reads them as they are. Empty strings are allowed.
struct gCrashContext
{
    char release[24];    //!< desktop.N, or empty for a build that is no release
    char build[88];      //!< lower case hex: GNU build-id, PE CodeView GUID + age, Mach-O UUID
    char os[16];         //!< windows, linux, macos
    char osVersion[65];
    char arch[17];
    char gpu[129];       //!< the GL renderer string, printable ASCII
    char quality[25];    //!< the graphics tier, auto:medium for example
    volatile int inGame; //!< 1 in a game, 0 in the menus
};

struct gCrashFrame
{
    char module[ gCRASH_MAX_MODULE + 1 ]; //!< the file name only, never a folder
    uint64_t offset;                      //!< from the module's base
};

//! what one crash adds
struct gCrashEvent
{
    char const * kind;  //!< exception, signal, terminate, caught
    char code[33];      //!< 0xc0000005, SIGSEGV, terminate, unknown
    uint64_t uptime;    //!< seconds
    gCrashFrame frames[ gCRASH_MAX_FRAMES ];
    int count;
};

//! the report's text into out. Returns its length, 0 if it did not fit. Async-signal-safe.
size_t gCrashFormat( gCrashContext const & context, gCrashEvent const & event, char * out, size_t size );

//! the file name part of a path, with each character that a report does not allow as _ (at most gCRASH_MAX_MODULE). Async-signal-safe.
void gCrashModuleName( char * out, size_t size, char const * path );
//! printable ASCII only, other bytes as ?, cut at size - 1. Async-signal-safe.
void gCrashPrintable( char * out, size_t size, char const * text );
//! lower case hex of bytes. Async-signal-safe.
void gCrashHex( char * out, size_t size, unsigned char const * bytes, size_t count );

//! a report as it is read back
struct gCrashReportData
{
    std::string release, build, os, osVersion, arch, gpu, quality, where, kind, code;
    uint64_t uptime = 0;
    std::vector< std::pair< std::string, uint64_t > > frames;
};

//! true only for a whole report that keeps every rule of the platform's schema, with a release (desktop.N)
bool gCrashParse( std::string const & text, gCrashReportData & out );
//! the JSON body of POST /v1/desktop/crash
std::string gCrashJson( gCrashReportData const & report );

//! crash-<unix time>-<pid>.txt: true, and the time
bool gCrashFileTime( std::string const & name, long long & time );
//! the reports in folder, oldest first (full paths, UTF-8)
std::vector< std::string > gCrashList( std::string const & folder );
//! removes the oldest reports until at most keep are left
void gCrashKeepNewest( std::string const & folder, size_t keep );
//! removes every report
void gCrashRemoveAll( std::string const & folder );

#endif
