# The page on the Linux client

Linux uses the system's WebKitGTK 4.1 in a helper process, or WebKitGTK 4.0 on older systems (Ubuntu 20.04, Debian 11),
with an install screen when it is missing. No library of WebKit ships with the game.

## How it works

- `retrocycles-page-host` (`page_host.cpp`) lies beside `armagetronad` in the game folder. It links only the distro's
  `libwebkit2gtk-4.1.so.0`, GTK 3 and their libraries, and none of the game's. It starts without `LD_PRELOAD` and
  without the game's and the AppImage's folders in `LD_LIBRARY_PATH` (the launcher puts `app/lib` there), so none of
  our copies reach it; the player's own folders stay. It is built on Ubuntu 22.04 (glibc 2.35).
- `retrocycles-page-host-4.0` lies beside it: the same source built on Ubuntu 20.04 against `libwebkit2gtk-4.0.so.37`
  (libsoup 2), for the systems whose packages have no WebKitGTK 4.1. Every call of `page_host.cpp` is in both APIs.
  The game checks the 4.1 helper first (`--check`); where the loader cannot find its libraries (or the helper is not
  there), it checks the 4.0 helper and uses it if that one can run. When neither can, the install screen speaks of the
  WebKitGTK this system's packages have (`gPageWireOlderWebKit`: the code names focal and bullseye in os-release).
  Ubuntu 20.04 has WebKitGTK 2.38.6, which Ubuntu no longer updates; the page itself runs there as on 4.1 (no CSS
  nesting, which the built page does not use).
- WebKitGTK draws the page into a `GtkOffscreenWindow`. On GTK's damage the helper copies the changed rows to shared
  memory (a memfd, 3840x2160 at most; a bigger window stretches the page) and sends their numbers over the socket. The
  game copies them out and acks; then the helper may write the next frame.
- The game (`src/tron/gPageHostLinux.cpp`) uploads the changed rows and lays the page over its finished frame just
  before the swap (`sr_swapOverlay` in `rSysdep.cpp`, `sr_GLES2OverlayDraw` in `rGLES2.cpp`), with the page's
  premultiplied alpha. Hidden: the helper hides its window and draws nothing, and the game draws and copies nothing.
  Because the game draws the page itself, exclusive fullscreen can show it too.
- The page is served from `data/page` as `rcpage://desktop/` (a secure, CORS-enabled scheme of the helper). A user
  script gives the page `window.chrome.webview` (the WebView2 shape `web/page/src/aa/host/desktop.ts` uses) and
  `window.__rcDesktop = {host: 'webkitgtk'}`. The messages of `web/wasm/API.md` are the same strings as on Windows.
- Input (`sr_SDL3EventTap` in `rSDL3.cpp`): while the page has the input, the game's SDL3 event filter hands keys,
  mouse and wheel to the helper before the game sees them, key repeats included. A key keeps its side: the release
  of a key the game saw pressed goes to the game, and the other way round. GTK makes the text from the keys (no IME).
- Links that leave the page (`target=_blank`, `window.open`, a clicked link to http or https) go to `xdg-open`.
  Every other navigation of the page or a frame away from `rcpage://desktop/` is refused, and the page's messages count
  only while the view is at that origin. Context menus, file choosers and permission requests are refused: nobody would
  see their windows.
- WebKit's sandbox is on where it can run. It runs the web process and its D-Bus proxy in bubblewrap (`/usr/bin/bwrap`),
  which needs namespaces; where bubblewrap fails, WebKit's start ends the helper (a GLib error, SIGTRAP). So at each
  start, before WebKit, the helper runs `/usr/bin/bwrap` itself with WebKit's namespaces (UTS, PID, IPC, the network
  unless the X display is remote) and the mounts WebKit cannot do without, around `true` (about 15 ms). If that fails
  (no user namespaces, Ubuntu 24.04's AppArmor rule for programs without a profile, a container without the
  capabilities, root without `CAP_SYS_ADMIN`, no bubblewrap, or no `xdg-dbus-proxy` with a session bus), the page runs
  without the sandbox and the log says so once, with bubblewrap's words:
  `page host: WebKit's sandbox cannot run on this system (bwrap: ...): the page runs without it`. The page shows no
  notice of it: the bridge has no message for the host's state, so that log line is the only sign. Nothing is kept: when
  the system allows it again, the sandbox is back at the next start. In Flatpak and Snap WebKit does not use
  bubblewrap, and the helper does not try it.
- The helper dies (killed, a crash, its web process ends): the game sees `gPageHost_Ended`, logs `page stopped`, and
  plays on with the classic interface. Out of a game the page starts again at once; in a game, a move or the game's
  end bring it back. Three stops within three minutes: the classic menus, as if there were no page.
- No WebKitGTK: `--check` fails in the loader, and the game names the missing library. Once, the install screen comes
  up in the classic menus with the command for this distro (`gPageHostLinuxWire.cpp`: Debian and Ubuntu, Fedora, Arch,
  openSUSE), "Copy the command", the commands for other distributions, "Try again" and "Play with the classic menus".
  After that, "Retrocycles menus" in the main menu brings the screen back. "Try again" finds the library: the page
  starts.

## Build

`build.sh <source root> <out> [4.1|4.0]`: 4.1 in `aa-sdl3` (`libwebkit2gtk-4.1-dev`), 4.0 in `aa-sdl3-focal`
(`libwebkit2gtk-4.0-dev`). `desktop/release/build_client_linux.sh` builds the helper of the image it runs in (the release
runs it in `aa-sdl3-focal`) and copies `/page` to `data/page`; `desktop/release/build_page_host_linux.sh` adds the 4.1
helper from `aa-sdl3`. `make_package.py` marks both helpers executable in both packages.

The helper serves the page's HTML with the policy of `content-security-policy.txt` (`desktop/win/build_page.sh`) as a
`Content-Security-Policy` header when the player's WebKitGTK is 2.36 or later; the page has it as a `<meta>` in any case.

## Environment variables

`RC_PAGE_HOST_VERBOSE=1` shows the helper's own output (with the sandbox check's time and exit code). In a test build
(`TEST_BUILD=1`) only, `RC_PAGE_HOST` names another helper and `RC_PAGE_HOST_NO_SANDBOX=1` starts it without the sandbox;
a release ignores both.

## Not done

IME and dead keys (GTK makes text from SDL's key values; non-US layouts were not tested), the mouse cursor's shape,
HiDPI scale, page video. The platform must allow the origin `rcpage://desktop` for its API and the site's fonts.
