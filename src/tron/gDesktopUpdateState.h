/* The update state of a desktop install, in C: the launcher (desktop/launcher/launcher.c) and the game
   (gDesktopUpdate*.cpp) read and write the same small text file, <root>/update/state.txt. Parsing only: the callers do the file
   work, always with a temporary file and a rename, so a crash leaves the old state or the new one.

   A release is its number N of "desktop.N". 0 means none. */

#ifndef ArmageTron_GDESKTOPUPDATESTATE_H
#define ArmageTron_GDESKTOPUPDATESTATE_H

#ifdef __cplusplus
extern "C" {
#endif

#define GUPD_MAX_BAD 32
#define GUPD_KEY_CHARS 16
/* a new release gets this many starts without a word from it; a start that fails outright uses them all */
#define GUPD_MAX_ATTEMPTS 2

typedef struct
{
    int pending;      /* verified and unpacked in versions/desktop.N, waiting for the next start */
    int trying;       /* it is app/ now, and has not said yet that it starts */
    int trying_from;  /* what app/ was before it: versions/desktop.N */
    int attempts;     /* starts given to trying so far */
    int previous;     /* the release before this one, kept in versions/desktop.N */
    int highest;      /* the highest release number any verified manifest has named: nothing lower is accepted */
    int rolled_back;  /* a release that did not start, for one notice in the menus; the game clears it */
    int bad[GUPD_MAX_BAD]; /* releases that did not start here: never again */
    int n_bad;
    char key[GUPD_KEY_CHARS + 1]; /* hex id of the newest update key seen in use: older keys in the client are retired */
} gUpdState;

void gUpdStateInit( gUpdState * state );
/* unknown or broken lines are skipped: a damaged file costs an update, never the game */
void gUpdStateParse( char const * text, gUpdState * state );
/* returns the length, or -1 when it does not fit */
int gUpdStateFormat( gUpdState const * state, char * out, int size );

int gUpdStateIsBad( gUpdState const * state, int release );
void gUpdStateAddBad( gUpdState * state, int release );

/* "desktop.N", N from 1 to 999999999, nothing else: N, or 0 */
int gUpdParseRelease( char const * text );

/* the version players read, from N: 90000 is "0.9.0 beta", 90001 (a data-only rebuild) "0.9.0.1 beta", 1000000 "1.0.0". The rule is in
   desktop/release/version.sh. 32 bytes hold every one. Returns out. */
char const * gUpdReleaseName( int release, char * out, int size );

/* what the program's version ends with in a release, so that servers and logs tell this client from others: 91000 is "io-0.9.10", 90001
   "io-0.9.0.1" (no " beta"). 32 bytes hold every one. Returns out. */
char const * gUpdVersionTag( int release, char * out, int size );

/* app/release.txt: "desktop.N\n<package id>\n". Returns N or 0. package gets the id if there is room for it, else it is empty. */
int gUpdParseReleaseFile( char const * text, char * package, int package_size );

#ifdef __cplusplus
}
#endif

#endif
