# macOS client

Built and tested on GitHub's macOS runners (`.github/workflows/desktop-mac-ci.yml`) and on a real Mac (see "On a real
Mac" below).

## Build

On a Mac with Xcode's command line tools and Homebrew (`autoconf automake libtool pkgconf ninja cmake`; the runners have cmake already),
from a clean checkout. The build takes committed files only (`git archive HEAD`):

    bash desktop/mac/build_deps_mac.sh ~/rcdeps                        # once: SDL3, SDL3_image, SDL3_mixer, libpng, GLES headers, ANGLE
    bash desktop/win/build_page.sh "$PWD/build/page"                   # the page (Node 22)
    TEST_BUILD=1 bash desktop/mac/build_client_mac.sh ~/rcdeps build/dist build/page
    bash desktop/release/build_launcher.sh macos build/launcher && bash desktop/mac/sign_mac.sh build/launcher
    bash desktop/mac/package_mac.sh build/dist build/launcher 1 build/packages

The configure line is Linux's: `--enable-sdl3 --enable-gles --enable-music`. Arm64 only, macOS 11 and newer. A universal build would
build every library and the game twice; not done.

## Renderer: ANGLE on Metal

The game's renderer is `rGLES2.cpp` on OpenGL ES 3 (the browser's WebGL 2). Apple's OpenGL has no ES context, and it is the old
desktop GL 4.1 core profile, which has none of ES's `GL_LUMINANCE`/`GL_ALPHA` textures or client side arrays that `rGLES2.cpp`
uses. ANGLE translates ES 3 to Metal, so the renderer runs unchanged. SDL3 asks for an ES profile and loads EGL; on macOS
`sr_SDL3Init` points `SDL_EGL_LIBRARY` and `SDL_OPENGL_LIBRARY` at `Contents/Frameworks/libEGL.dylib` and `libGLESv2.dylib`.
`NATIVE: renderer ...` in stdout says what runs.

ANGLE has no release builds, and its own build needs depot_tools and much runner time, so `build_deps_mac.sh` takes the two dylibs from a
pinned Electron release (v42.0.0; Chromium links ANGLE into its own framework now; ANGLE is BSD, `LICENSE-ANGLE.txt` in the bundle). Their install names are changed to `@rpath`, so
they are signed again with the bundle.

## The bundle

    Retrocycles.app/Contents/
      MacOS/armagetronad
      Frameworks/libSDL3.0.dylib, libSDL3_image.0.dylib, libSDL3_mixer.0.dylib, libEGL.dylib, libGLESv2.dylib
      Resources/data (with data/page), Resources/config (Classic: + classic.cfg), retrocycles.icns, LICENSE-ANGLE.txt
      Info.plist        desktop/mac/Info.plist.in: io.retrocycles.desktop.game, NSHighResolutionCapable

Plain files only: the updater keeps no links. The window has `SDL_WINDOW_HIGH_PIXEL_DENSITY`, so the game draws in pixels on a Retina
display; `rSDL3.cpp` scales the mouse from points. `tDirectories.cpp` finds `Resources/data` and `Resources/config` from the executable.
The player's folder is `~/Library/Application Support/Retrocycles Desktop` (not `Retrocycles`: upstream's Steam build uses it).
The settings import looks at `~/Library/Application Support/Armagetron Advanced` (0.2.8, 0.2.9, the 0.2.9 bundle), `Armagetron
Experimental`, `Beta`, `Alpha`, `WIP` (0.4 brand names, upstream `docker/scripts/brand.sh`) and `Armagetron`. Checked against
upstream's code only, not against a real old install.

## The page over the game

`src/tron/gPageHostMac.mm`: a WKWebView with a clear background over the SDL window. The page is the same build as on Windows; a script at
document start gives it `window.chrome.webview` and `window.__rcDesktop` (`host: 'wkwebview'`), so `web/page` needs no change. Native to
page: `callAsyncJavaScript` with the text as an argument. Page to native: a script message handler.

The origin is `rcdesktop://desktop.retrocycles.invalid`, served from the page folder by a `WKURLSchemeHandler`. WKWebView takes no
handler for `https`, so the origin differs from Windows' `https://desktop.retrocycles.invalid`. **The platform must allow this origin too**
(CORS, and the desktop sign-in's origin check, `Desktop:Origin` in the platform), and the site's `/fonts/cjk/*` header with it. A test build
logs `origin ... secure ... subtle ...`: whether WebKit treats this scheme as a secure context (the sign-in's PKCE needs `crypto.subtle`).

Input: SDL sees every key and mouse event of the window, whichever view has the focus. While the page has the input,
`sr_SDL3InputToPage` drops them before the game (`rSDL3.cpp`), and the webview is the first responder; while the game has it, the webview
passes every click through (`hitTest`). WebKit keeps the page's storage in `~/Library/WebKit/io.retrocycles.desktop.game`, not in
`var/webview`. A test build (`TEST_BUILD=1`) makes the page inspectable (Safari, Develop menu) and prints the page's errors on stdout.

## Passwords

`tools/tCredentialStore.cpp`: the login keychain, one generic password per key (service = the key, account = the player). An item
belongs to the program that made it. A build with another signature must ask the player once before it reads the item, so every release
must keep one signing identity. Ad hoc builds differ at each build.

Only an Apple team id keeps that identity: the login keychain gives every item a partition list, and a program without a team id is
known by its code hash. Tested on an M2 Max: two builds signed with one self-signed certificate (the same designated
requirement) still asked, and so did an item made with an "any application" access list. Until there is a Developer ID, each update
asks a signed-in player once (macOS's dialog, above the game, "armagetronad wants to use ... in your keychain"). The device session is
read on a thread of its own (`gBrowserDesktop.cpp` ReadSession), so the game keeps running while the dialog waits. Remembered
passwords for other IDs (`ePlayer.cpp`) are still read on the main thread when a server asks for them.

## Install, update, launcher

    Retrocycles.app (from the dmg; the player may put it anywhere, it is never changed)
      Contents/MacOS/Retrocycles        the launcher (desktop/launcher/launcher.c)
      Contents/Resources/app/           the release it came with: release.txt, launcher, Retrocycles.app

    ~/Library/Application Support/Retrocycles Releases/<package id>/   (macos-arm64, macos-arm64-classic): an install, as on Linux
      app/             release.txt, launcher, Retrocycles.app (the game, signed on its own)
      versions/desktop.N/, update/

The outer launcher copies `Resources/app` there with `ditto --noqtn` the first time, or when it brings a newer release than the copy has
(the AppImage's `AppRun` does the same), then runs `app/launcher` there with `RETROCYCLES_ROOT`. From then on it is an install like any
other: the game (`gDesktopUpdate.cpp`) fetches, checks the minisign manifest and unpacks into `versions/desktop.N`, and the launcher swaps
the folders at the next start, with the same trial and rollback. A swap renames whole folders beside the bundles, never anything in a
bundle, so each signature stays valid: Gatekeeper checked the outer app at download, and an update the game fetches has no quarantine.
The release's own `app/launcher` runs each time, so a launcher fix comes with an update.

## Signing and notarization

`sign_mac.sh`: without `MAC_SIGN_IDENTITY`, ad hoc (`codesign -s -`), no hardened runtime (library validation would refuse ad hoc libraries).
With it: hardened runtime, secure timestamp, `entitlements.plist` (no exceptions). `notarize_mac.sh`: `notarytool submit --wait` with an
App Store Connect API key, then `stapler staple`; it skips without the secrets. `package_mac.sh` signs app/ first, makes the update zip
from it, then builds the outer app, signs, notarizes and staples it, and makes the dmg (signed with the identity).

What the maintainer adds to the secrets of the environment `desktop-release` (desktop-release.yml, job "macOS packages"; desktop/release/README.md, "Environments"):

| Secret | What |
|---|---|
| `MAC_CERT_P12` | the Developer ID Application certificate and key, `.p12`, base64 |
| `MAC_CERT_PASSWORD` | its password |
| `MAC_SIGN_IDENTITY` | `Developer ID Application: <name> (<team id>)` |
| `NOTARY_KEY_ID`, `NOTARY_ISSUER_ID`, `NOTARY_KEY` | an App Store Connect API key (Developer role) and the `.p8` text |

Without them the job still builds, and logs `DEVELOPER ID SKIPPED` and `NOTARIZATION SKIPPED`, unless the repository variable
`DESKTOP_SIGNING` requires `developer-id`: then the job stops (`desktop/release/README.md`, "Code signatures").

## Tests on the runner

`.github/workflows/desktop-mac-ci.yml` (macos-15 arm64): the page on a Linux runner, then on the Mac the libraries (cached), the
client and a dedicated server (ccache), the packages, and the unit tests (the keychain test runs on the real login keychain).
The release workflow uses no cache: it builds the libraries again from the pinned sources, so a release takes about 10 minutes longer.

The runner is a virtual Mac with a paravirtual GPU: ANGLE's Metal renderer is "Apple Paravirtual device", and its frame rates say
nothing about a real Mac.

Two macOS-only causes of crashes, found here: Apple's OpenGL framework answered the game's `glGetString` (now the game's own, as on
Windows), and upstream's "init the screen once in windowed mode" before fullscreen made a second GL context, which `rGLES2.cpp` does
not support (now off with `AA_GLES2`).

## On a real Mac

MacBook Pro 16 M2 Max, macOS 26.6.2, Xcode 26.6, built-in 3456x2234 display at 120 Hz. Unit tests 402 of 402 in a GUI
session; over SSH the keychain test fails (no unlocked login keychain there). Seen working: the page in platform mode (`rcdesktop://` is
a secure context with `crypto.subtle`; the platform's CORS allows it), Server Browser with pings, spectating a room, Direct Connect to a
local dedicated server, local recording and replay playback, the browser sign-in start (loopback listener), Settings > IMPORT finding a
0.2.8 folder, quit, and the dmg's launcher installing into `Retrocycles Releases` and starting the game.

Frame rate (Metal HUD frame counter, `MTL_HUD_ENABLED=1 MTL_HUD_LOG_ENABLED=1`, read from the unified log): fullscreen local game with
the Training screen closed, about 430 fps with the classic HUD and with the game-drawn HUD, about 390 with the page's HUD (the page is
composited then); spectating an 8-player room about 435. Low quality is no faster: the main thread waits in `CAMetalLayer nextDrawable`.
A window is composited by macOS and stays at the display's 120 Hz. `glBufferSubData` into the stream buffer made ANGLE wait for the GPU in
each wall draw (91 fps, auto quality down to low), so macOS streams by mapping (`rGLES2.cpp` StreamMode).

## Not done here

Client integrity (`gIntegrityImage.cpp` reads ELF and PE images only), a universal build, the Dock icon when the launcher hands over to
the game, display latency, other Macs (Intel, M1, external displays), frame rates above about 430 (drawable count, ANGLE's present path).
