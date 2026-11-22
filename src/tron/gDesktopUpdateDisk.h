/* The disk work that the launcher (desktop/launcher/launcher.c) and the game (gDesktopUpdateCore.cpp) share, in C:
   - the data of a written file is on the disk before a rename names it, so a power cut leaves the old file or the whole new one, never
     a file of zeros under the new name;
   - the lock of update/state.txt, held while one program reads, changes and writes it;
   - the list of a staged release's files (update/pending.files) and its check with SHA-256, before the launcher swaps the release in.
   Paths have the system's own characters: wide on Windows. desktop/release/README.md. */

#ifndef ArmageTron_GDESKTOPUPDATEDISK_H
#define ArmageTron_GDESKTOPUPDATEDISK_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifdef _WIN32
typedef wchar_t gUpdChar;
#else
typedef char gUpdChar;
#endif

/* fflush, then the file's data to the disk (fsync, FlushFileBuffers). The file stays open. 1 done, 0 not. */
int gUpdSyncOpen( FILE * file );
/* the names in a folder to the disk after a rename or a new file (POSIX: fsync of the folder). Windows: nothing to do, NTFS logs them. */
void gUpdSyncFolder( gUpdChar const * folder );

/* the lock of state.txt in folder (update/): update/state.lock, locked by one program at a time. The system frees it when a program
   ends. It waits at most wait_ms for it; GUPD_NO_LOCK when there is none (the caller goes on: a lost change costs less than no game). */
typedef intptr_t gUpdLock;
#define GUPD_NO_LOCK ( (gUpdLock)-1 )
gUpdLock gUpdStateLock( gUpdChar const * folder, int wait_ms );
void gUpdStateUnlock( gUpdLock lock );

/* this process, for names of temporary files that no other process writes */
unsigned long gUpdProcessId( void );

typedef struct
{
    uint32_t state[8];
    uint64_t total;
    unsigned char buffer[64];
    size_t used;
} gUpdSha256;

void gUpdSha256Init( gUpdSha256 * hash );
void gUpdSha256Update( gUpdSha256 * hash, void const * data, size_t size );
/* ends the hash: 64 lower case hex digits and a 0 */
void gUpdSha256Hex( gUpdSha256 * hash, char out[65] );

/* update/pending.files: the files of the release that waits, from its signed manifest. The game writes it, on the disk, before
   "pending N" in state.txt:
       desktop.N
       <sha256> <size> <path>      one line for each file; the path relative to app/, with /
   The launcher checks versions/desktop.N against it before the swap, and refuses a release that is not whole. */
#define GUPD_FILE_LIST "pending.files"
#define GUPD_FILE_LIST_MAX ( 16 * 1024 * 1024 )

/* every file of list in folder, with its size and SHA-256. 1: the release is whole. 0: why gets the first fault (no list, a list of
   another release, a damaged list, a missing file, a wrong size or hash), with the file's path. */
int gUpdCheckFiles( gUpdChar const * folder, char const * list, int release, char * why, size_t why_size );

#ifdef __cplusplus
}
#endif

#endif
