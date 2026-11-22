#ifndef ArmageTron_GDESKTOPUPDATEWINDOW_H
#define ArmageTron_GDESKTOPUPDATEWINDOW_H

// The window of the check at the start (desktop/release/README.md): one at a time, in that mode only.

//! false: no display (the download goes on without a window)
bool gDesktopUpdateWindowOpen();
//! one look at the input and one picture. True: the player chose PLAY NOW (a click, Enter, Space, Esc, or the window's close button).
bool gDesktopUpdateWindowFrame( int release, unsigned long long got, unsigned long long size );
void gDesktopUpdateWindowClose();

#endif
