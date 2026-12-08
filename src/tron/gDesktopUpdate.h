#ifndef ArmageTron_GDESKTOPUPDATE_H
#define ArmageTron_GDESKTOPUPDATE_H

/* The desktop client's updater in the game: one background thread around gDesktopUpdateCore. It checks at start and every
   6 h, downloads, verifies and leaves the release for the launcher (desktop/launcher/launcher.c), which swaps it in at the next start.
   Nothing here runs during a frame but a counter and a look at two flags. It never interrupts a match: the notices come from the menus. */

#include <string>

//! after the configuration: reads app/release.txt, adds "-io-<version>" (gUpdVersionTag) to the program's version, starts the thread
void gDesktopUpdateStart();
//! the display is up: 5 s and some frames from now the game signals to the launcher that this release works
void gDesktopUpdateDisplayReady();

//! changes whenever something in gDesktopUpdateStatusJson changed
unsigned gDesktopUpdateStatusVersion();
//! for the page: {"managed","release","channel","on","phase","ready","rolledBack","error","canRestart","restarting"}
std::string gDesktopUpdateStatusJson();
//! the release that runs (desktop.N), or 0 for a build that is no release
int gDesktopUpdateRelease();
//! for the classic menus: the release that waits for the next start, or 0
int gDesktopUpdateReadyRelease();
//! a release that did not start and was rolled back, or 0, until gDesktopUpdateRollbackSeen()
int gDesktopUpdateRolledBack();
void gDesktopUpdateRollbackSeen();
//! a check now, for "update to play here" and the page's button
void gDesktopUpdateCheckNow();
//! "Update and restart": checks now (with no wait for the first automatic check after the start), and when the release is downloaded and verified, starts the
//! launcher and quits, so the launcher swaps to it at once. With no restart possible (a build that is no release, macOS) it only checks.
void gDesktopUpdateNow();
//! the same, and the new release goes back to this room by itself: "udp://host:port" or "room:<platform room id>" (gDesktopUpdate::Rejoin
//! says the formats; anything else is dropped). The new release gets it once, through update/rejoin.txt.
void gDesktopUpdateNow( std::string const & rejoin );
//! the page joined (or tried) the room that the status's "rejoin" named: it goes from the status
void gDesktopUpdateRejoinTaken();
//! the classic menus at the start: the room to go back to after "update and restart", once. False: none, or one only the page can join.
bool gDesktopUpdateTakeClassicRejoin( std::string & host, int & port );
//! the classic menus connect to this server: the too-old menu's "update and restart" comes back to it
void gDesktopUpdateNoteServer( std::string const & host, int port );
//! the check at the start: app/armagetronad --desktop-update-check, which the launcher runs before the game. Exit code 20: a release
//! waits now; 0: start the release that is there. Never returns.
int gDesktopUpdateCheckAtStart();
//! the game can restart into an update by itself (a managed install on Windows or Linux, with its launcher)
bool gDesktopUpdateCanRestart();
//! the reason a server gave when it refused or removed this client says that the room needs a newer release
bool gDesktopUpdateTooOldReason( std::string const & reason );
//! the classic menus, after such a refusal: the text and the "update and restart" choice
void gDesktopUpdateTooOldMenu();
//! the classic main menu, never in a game: says once per start what waits
void gDesktopUpdateClassicNotice();
//! the classic Settings submenu
void gDesktopUpdateClassicMenu();

#endif
