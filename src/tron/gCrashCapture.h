#ifndef ArmageTron_GCRASHCAPTURE_H
#define ArmageTron_GCRASHCAPTURE_H

/* The desktop client's crash capture: one small text file per crash in a folder of the player's own user folder
   (gCrashReportCore.h says what it holds). No other process, no library beyond the system's, no memory dump.

   Windows: an unhandled exception filter walks the stack from the exception's CONTEXT with RtlLookupFunctionEntry and
   RtlVirtualUnwind. Linux and macOS: a signal handler on an alternate stack for SIGSEGV, SIGBUS, SIGILL, SIGFPE and SIGABRT, with
   backtrace() and dladdr() loaded before any crash and a file opened at the start; then the signal again with its default action, so
   the process still ends as a crash. Everywhere: std::set_terminate. One report per process. */

#include "gCrashReportCore.h"

#include <string>

//! once, early: folder (UTF-8) gets the reports. Fills the context's build, os, osVersion and arch. Empty folder: no handlers.
void gCrashCaptureInstall( std::string const & folder );
//! what the game fills in while it runs (release, gpu, quality, inGame)
gCrashContext & gCrashCaptureContext();
//! a report of this point now, for an error the program caught (kind caught or terminate). The report's file name, or empty if
//! there is none (no folder, or this process already wrote one). After a caught one the program may go on: a later crash writes its own.
std::string gCrashCaptureNow( char const * kind, char const * code );
//! the file the build id comes from has one: false on a build linked without it
bool gCrashCaptureHasBuildId();

#endif
