#ifndef ArmageTron_GCRASHREPORT_H
#define ArmageTron_GCRASHREPORT_H

/* The desktop client's crash reports in the game (gCrashCapture.h writes them, gCrashReportCore.h says what is in them). At the next
   start the game asks once: the page's notice (gBrowserDesktop.cpp, "_crash") or the classic main menu. CRASH_REPORTS: 0 ask (the
   default), 1 always send, 2 never (the reports are deleted). A report goes to the platform (POST /v1/desktop/crash) with no sign-in
   token, and is deleted after the platform answered or the player said no. At most gCRASH_KEEP stay in the folder. */

#include <string>

//! after the command line: the crashes/ folder of the user folder, and the handlers
void gCrashReportInstall();
//! after the configuration and gDesktopUpdateStart: the release, then what the setting says for the reports of earlier runs
void gCrashReportStart();
//! an exception that nobody else caught: a log line and a report. what: a std::exception's text for the log only, or null.
//! fatal: main()'s last catch, the game ends. Not fatal: the frame loop's catch (gBrowser.cpp), the game goes on; one such report
//! per run, so that an error in every session does not fill the folder.
void gCrashReportCaught( char const * what, bool fatal = true );

//! the reports that wait for the player's answer, 0 if none (or the answer came)
int gCrashReportAsk();
//! the player's answer: send them, or not
void gCrashReportAnswer( bool send );
//! the classic main menu, out of a game: asks, once per start
void gCrashReportClassicAsk();
//! CRASH_REPORTS, for the classic Settings menu
int & gCrashReportSetting();

#endif
