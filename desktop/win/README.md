# Windows client cross build

The desktop client (`--enable-sdl3 --enable-gles`: SDL3 and the browser client's renderer `rGLES2.cpp` on OpenGL ES 3),
cross-compiled for 64-bit Windows with mingw-w64 (posix threads) in the `aa-win` image (`Dockerfile` in this folder:
`aa-build` plus mingw-w64 and NSIS).

## Build

From the repository root (Git Bash), with a Docker volume of your own for the dependency cache:

    git -c core.autocrlf=false archive --format=tar HEAD > src.tar
    MSYS_NO_PATHCONV=1 docker run --rm -e SDL=3 -v "$PWD/src.tar:/src.tar:ro" -v aa-work-desktop-win:/out \
      -v "$PWD/out:/dist" -v "$PWD/desktop/win:/w:ro" aa-win \
      bash -c 'sed "s/\r$//" /w/build_client_win.sh > /tmp/b.sh && bash /tmp/b.sh'

This is a release build. `-e TEST_BUILD=1` makes a test build (see "Test builds" below).

`build_client_win.sh` builds zlib, libpng, libcurl, libxml2 and FreeType static once (`/out/deps`), and takes the official mingw devel releases of
SDL3, SDL3_image and SDL3_mixer, and the Khronos GLES headers from the image. Each download has a fixed sha256, and a wrong one
stops the build (`desktop/release/README.md`, "Downloads"). Nothing links against a GLES library: every entry
point comes from the context at run time (`rGLES2Native.h`), so one exe runs on the driver's GLES (WGL ES profile) or on ANGLE.
The portable folder is `out/armagetronad` (the build deletes it first, so keep run folders somewhere else): the exe, the
stripped exe, the SDL DLLs, `libwinpthread-1.dll`, `data/` and `config/`. The DLLs are stripped too (the official releases carry
their debug sections). `data/` has no `AGENTS.md` notes and no Unix install scripts (`data/scripts`).

The game downloads the resources a server names (maps and their DTDs) with libcurl (`--enable-curl`): HTTP and HTTPS only,
TLS by Schannel with the Windows certificate store, no other library. libxml2 only parses and validates DTDs: `deps.sh` builds it
without XPath, schemas, RELAX NG, XInclude, HTML and the other parts the game never calls, and FreeType with the TrueType and
OpenType (CFF) drivers only. The build stops if the exe imports a libcurl or libxml2 DLL.

The game and the launcher (`desktop/release/build_launcher.sh`) are built with `-fstack-protector-strong`, `-D_FORTIFY_SOURCE=2` and
`--dynamicbase,--nxcompat,--high-entropy-va`. libssp, which both checks need, is linked static. The build stops if the exe imports
`libssp-0.dll` or if its DllCharacteristics lack ASLR or DEP. The code image stays the same at every start (`desktop/integrity`).

## Run

    cd out/armagetronad
    ./armagetronad.exe --datadir data --configdir config --userconfigdir ../run/user --vardir ../run/var

GLES path: the driver's WGL ES profile by default. ANGLE: `SDL_OPENGL_ES_DRIVER=1` with `libEGL.dll` and `libGLESv2.dll` beside
the exe or on PATH.

## Classic package, own folder, import

`build_client_win.sh` also writes `out/armagetronad-classic`: the same folder plus `config/classic.cfg`
(`desktop/classic/classic.cfg`). That file makes it the Classic package: at its first start the game reads it, shows no
first-run screens and offers the old installs it finds (`tools/tSettingsImport`, `tron/gSettingsImport`). The updater gets the
package that `app/release.txt` names. Both packages are named Retrocycles (program file, shortcut, Apps & Features, window):
installing one replaces the other.

The user folder of the SDL3 client is `%APPDATA%\Retrocycles Desktop`, `~/.retrocycles` or
`~/Library/Application Support/Retrocycles`. The import looks at `%APPDATA%\Armagetron`, `%APPDATA%\Armagetron Experimental`, `%APPDATA%\Retrocycles` (the Steam client) and
their relatives, or at the `~/.armagetronad*` folders (the `APPDATA` and `HOME` variables decide, so tests point them at copies).
It only reads them. For a test run, always give `--userdatadir`, `--userconfigdir` and `--vardir`, and point `APPDATA` at copies.

The import also copies the player's own 0.4 HUD files (`*.aacockpit.xml` under `resource/` and `resource/automatic/`, not the
files that come with 0.4) to `cockpits/` in the user folder, by their names under `resource/`. `COCKPIT_FILE` takes those names,
and the HUD style menu lists them after the HUDs that come with the game. They read with the same widgets and data sources
(`src/tron/cockpit/cCockpit.cpp`). `COCKPIT_DEBUG_DATA 1` adds the sources `current_pos_x` and `current_pos_y`. Positions are
0.4's: x goes from -1 (left edge) to 1 (right edge), y from -1 (bottom edge) to 0.5 (top edge), in every window shape.
0.4 draws into a square from the bottom of the window and scales y by 4:3 over the window's shape (`cCockpit::Readjust`),
and this game does the same: a widget at y 0.6 is above the window in 0.4 too. The Settings
page's classic HUD row lists them too (the game sends `_cockpits`, `web/wasm/API.md` "The desktop client"). The list is every
`*.aacockpit.xml` file under `cockpits/` by its path there, in any folder (`tSettingsImport::FindUserCockpits`; the 0.4
rules for `automatic/` and `included/` are only for an old `resource/` folder); links to folders are not followed, and a
name in another case is the same file. The game reads the folder again when the Settings sheet or the classic HUD menu
opens: a file put there by hand shows then. A file there under the name in another case is not copied again. When the old
`COCKPIT_FILE` names a 0.4 HUD this game does not have (0.4's own files other than the standard one), the standard HUD
shows, and the import report says which HUD it replaced.

The import copies the player's moviepack too: the pictures, models and `settings.cfg` of `moviepack/` in the old user folder
(then the program folder's, on Windows), with the folders inside it, to `moviepack/` in the user folder
(`tSettingsImport::FindMoviepack`). A folder without `settings.cfg` is no moviepack: the game does not show it. A pack that
is there already stays, and nothing is copied. The pack shows at once, without a restart, and `MOVIEPACK` (on or off) comes along
only with a pack. A pack put there by hand shows after a restart. A pack with `floor_a.png` and `floor_b.png` but no `floor.png`
gets the two-texture floor when `FLOOR_DETAIL` is 2 (one texture): that floor would be black. The setting itself does not change.

`SHOW_MAP 1` draws the 0.4 map alone over the HUDs that have no map (the classic 0.2.9 HUD and the page's). `MINIMAP_X` and
`MINIMAP_Y` are its center and `MINIMAP_SIZE` its half size, in the coordinates above (stock 0.78, -0.3 and 0.2: the right
edge above the meters). The size stays 0.05 to 0.5 and the center keeps all of the map in the window; a change moves the
map at once. A 0.4 HUD file with its own map keeps that map where the file puts it (`COCKPIT_SHOW_MAP`). They are set in the console.

A 0.3 or 0.4 file (`user_3_1_utf8.cfg`) keeps its own lines. For the settings in `tSettingsImport::Defaults04` that neither it
nor its `autoexec.cfg` files have, the import of a 0.4 file (`SAVED_IN_VERSION` 0.4..., or none) writes 0.4's default; a 0.3
file gets the same defaults (0.3 has them too) without `FADEOUT_NAME_OPACITY`, and a file of another version none: `CAMERA_GLANCE_MODE 2` (0.4's glance) and
`CAMERA_GLANCE_TAKEOVER 0`, `DISPLAY_COLORED_NAMES_OVER_CYCLES 1`, `FADEOUT_NAME_OPACITY 0.75`, `ENABLE_NAME_HILIGHTING 1` and
`FONT_TYPE 3` (0.4's TrueType text). `USE_CUSTOM_FONT` and `FONT_FILE_CUSTOM` come along only if the file that
`FONT_FILE_CUSTOM` names is there (`tSettingsImport::KeepCustomFontIfThere`); else neither line does.
Files of 0.2.8 and 0.2.9 get none of these. 0.4's `CHAT_LAYER`, `UPPER_SKY_HEIGHT`, `LOWER_SKY_HEIGHT`, `UPPER_SKY_SCALE` and
`UPPER_SKY_RED`/`_GREEN`/`_BLUE` have the same names, meanings and defaults here, so the import copies them as they are.
So are `ARMAGETRON_DISPLAY_INDEX` and `ARMAGETRON_REFRESH_RATE` (fullscreen's display and rate, below); their
`ARMAGETRON_LAST_` pair is the game's state and stays out. `SOUND_SELF_FACTOR` (the own engine's volume) is copied when the
file has a value other than 0.4's default 0.25, and gets no default: 0.4 saves its 0.25 in every file, and that value belongs
to a sound mix that keeps all engines together as loud as one, which this game does not have, so here it would only make
the own engine four times quieter. This game's default is 1. A `FONT_FILE_CUSTOM` path is looked for as the font code opens
it: the Latin-1 bytes on Windows, UTF-8 on Linux and macOS.

Classic logins go to the OS password store (`tools/tCredentialStore`): Windows Credential Manager, or the Secret Service through
libsecret if the system has it, else no saving. An entry holds the scrambled password, with the name
`Retrocycles classic login/<user>/<method and salts>`. `var/login_store.txt` holds no secret: it lists the names for
"Delete Passwords".

## The page over the game

`desktop/win/build_page.sh <folder>` builds the page folder (the same `web/page` build as the browser's, `aa_api.js`,
`servers.json`, no wasm, no CJK font slices: see "CJK fonts" below). `build_client_win.sh` copies a folder mounted at `/page`
to `data/page`. The WebView2 loader is compiled into the exe (`webview2_loader/README.md`), so no loader DLL ships, and a
`WebView2Loader.dll` beside the exe does nothing. A release loads only `data/page` of the install (`--datadir`), never a page in the user
folder; in a test build `DESKTOP_PAGE_FOLDER` loads another folder. Every HTML file of the folder gets the page's
Content-Security-Policy as a `<meta>` (scripts and styles of the folder only, fonts also from the site, connections to the
platform, the site, any https host and wss), and `content-security-policy.txt` holds it for the macOS and Linux hosts, which
also send it as a header. With no `platform.json` in the
folder the page runs in community mode, with `servers.json`. `platform.json` has `apiUrl` and `siteUrl` (the site that the
sign-in opens in the player's browser).

`src/tron/gBrowserDesktop.cpp` replaces `MainMenu()` while a page runs. `src/tron/gPageHostWin32.cpp` is the WebView2
composition controller, with the origin `https://desktop.retrocycles.invalid` and its data in `var/webview`. With no runtime, a
runtime that refuses or does not answer in 30 s, or no page folder, the game shows the classic menus, and a notice once
(`INTERFACE_PAGE_NOTICE`). Linux uses the system's WebKitGTK (4.1, or 4.0 on older systems) in a helper process (`desktop/linux/page-host/README.md`), and
macOS uses WKWebView (`desktop/mac/README.md`).

Each part is the page's (1) or classic (0): `INTERFACE_MENU` (default 1), `INTERFACE_CHAT`, `INTERFACE_SCORES`,
`INTERFACE_HUD` (chat and scores default 0: they show during play). `INTERFACE_HUD 2`, its default (Classic: 0), is the MODERN HUD drawn by the game itself
(`src/tron/gHudModern.cpp`: the page's rail, alive count and rubber glow in the same measures, colours and font; `src/tron/gHudFeed.cpp`:
the page's game feed, the room's events at the top right, which the console at the top left then leaves out), with no page
over the game. The page's HUD style MODERN sets 2 on the desktop client; 1 (the page's own meters) stays for comparisons.
`INTERFACE_CHAT 2` (the default; Classic: 0) is the chat drawn by the game in the page's look
(`src/tron/gHudChat.cpp`: the page's chat lines at rest at the top left, the same place, sizes, colours, strips, words, 8 lines
for 12 s, the events left out while a game feed shows them; Overpass and Akshar from `textures/hud_font_chat.png`). The console
at rest then draws none of its lines; full screen and PageUp/PageDown scrolled back it shows them all, and the drawn lines step
aside. The line being typed is the classic chat line (and the classic console line), with all its keys, history and sending,
drawn by the game as the page's open chat line: its well under the lines, the key (SAY, TEAM, TO name, SETTING ...) in the
channel's colour, the text scrolling with a blinking caret; the lines then stay and show the events, as in the page's open
panel (the panel's head, tabs, ground and scroll-back are left out). While the console line's first word is typed, a panel
under its well lists the settings that fit it (`src/tron/gHudSuggest.cpp`: names that start with it, then names that contain
it, each alphabetical, at most 8 rows; the matched part in ink, the current value quiet at the right; passwords and secrets
left out). Tab completes the selected name and one blank, Tab again goes on to the next, Shift+Tab back; Up and Down move
the selection (on a line from the history they stay the history's; on an empty line there is no list). With the value
being typed, one row shows the setting, its value and its help text. Test builds open it with
`DESKTOP_TEST_CHAT_LINE <seconds> <cursor> <text>` (and `DESKTOP_TEST_CONSOLE_LINE`). The scores are the `INTERFACE_SCORES`
choice, and no page shows over the game. `INTERFACE_SCORES 2` (the default; Classic: 0) is the score table drawn by the
game in the page's look (`src/tron/gHudScores.cpp`: the page's scoreboard on its MATCH tab, while the SCORE key shows it, the
same place, sizes, columns, order, team groups and colours; the platform's tabs, the match tally and NAMES NOT VERIFIED are
left out). The classic table is not drawn then, the chat lines the game draws make way for it, and no page shows over the
game. Test builds show and hide it with `DESKTOP_TEST_SCORES 1`/`0`. With chat,
scores and HUD classic, the page is hidden during play and Windows shows the borderless fullscreen window's frames
directly (PresentMon at 144 Hz: Hardware Legacy Flip, 1.2 ms). A page part during play puts the Windows compositor in
between, which adds about two screen refreshes of delay to every frame (15 ms). `NATIVE_FULLSCREEN_EXCLUSIVE 1` (off by
default) uses a real display mode while the page is hidden; it is not faster, and the change on Esc flashes the screen.

`DESKTOP_CLOSE_PAGE_IN_GAME` (Settings, Interface) says what an all-classic game does with the page. Retrocycles has 0, and
`classic.cfg` sets 1 for Classic. 0: the page stays loaded and hidden. This has no measured fps cost, it uses about 155 MB of
memory, and a move answers at once. 1: the webview closes 2 s into a game. Its processes stop, and a move or the end of
the game bring it back in about 0.5 to 1 s windowed, 1.5 to 1.7 s exclusive. The event and the keys pressed during the reload
wait for the page, and the console says that it loads. A game with one part set to the page never closes it. `classic.cfg` is
read only at a first start, so a user folder that exists keeps its value.

**The Esc menu in a game.** With `INTERFACE_MENU 1` the game draws the page's in-game menu itself during a game
(`src/tron/gHudMenu.cpp`, `gHudMenuSort.cpp`: the page's home view of `GameMenu.tsx` in the same place, sizes, lanes, order,
words and colours, in the HUD's fonts). A page over a borderless full screen game makes Windows change how it shows the
frames (Legacy Flip to Composed and back), and the player sees each change as a black flash; this menu does not show the
page. The page sends its lanes and words in its language (`host_menu`: TEAMS, EVENT PAGE, INVITE with the room's link,
FRIENDS). RESUME, INVITE (the link to the clipboard) and LEAVE THE GAME act at once. SETTINGS, FRIENDS, TEAMS and a
player's card open that part of the page directly (the `menuAct` event: one change when it opens, one when it closes), and Esc
there goes back to the game's menu on the same lane (`host_menu_back`). The keys are the classic menu's (Up, Down, Tab,
Enter, Space, Esc); the game's own keys wait while it is open, as with the page's menu. The page's own menu still opens
where the page is over the game already (the team bar, a page part of the HUD or the chat) or has something only it shows (a
challenge to a duel, a server's move, the team choice). No setting: `INTERFACE_MENU 0` keeps the classic menu.

**Clips in a game**. While the player has no live cycle in play (dead, watching,
between rounds), the Esc menu has CLIPS after TEAMS. It starts a second copy of the game, the clip viewer: this exe
with the game's own arguments and `--clip-viewer <the game's message window>`, below normal priority. The viewer shows
the page's Replays (`web/page/src/ClipViewerApp.tsx`) with the real replay and its clip tools, in a borderless window
with no taskbar button over 90% of the game window, and dims the rest of the game with a click-through window. The game
stays connected and keeps drawing behind it: its loss of the focus to the viewer is not a deactivation (no minimize, no
pause, its sound goes on). The viewer uses the same WebView2 folder (`var/webview`, the same options), so the two share
one browser process and the page's storage: the rounds saved on this device and the clip key's drafts. It opens no
sound device (the replay is silent), draws at most 60 frames a second, writes no settings (`st_configReadOnly`, no
`page_settings.cfg`), and runs no update check, integrity client, crash question, link window, sign-in or network game.
Esc (on its release), BACK TO GAME or a click on the dimmed game gives the game the foreground back at once. With
`CLIP_VIEWER_AUTO_CLOSE 1` (the default; the switch in the viewer's bar, and Settings, Interface) the viewer closes at
once when the round ends (the game leaves play, the match's last round too), and the game has the keys again; a
respawn or a join in the round does not close it, and there is no countdown. It stays loaded and hidden after
its first use (paused, 20 frames a second), so the next CLIPS shows it at once, and quits when the game leaves its
session or quits. A game in exclusive fullscreen (its own display mode) gets no CLIPS. Messages between the two:
a registered window message, posted only. Linux and macOS: no viewer yet, and no CLIPS.

**A screen or a choice over a classic game.** The page says what it holds over a running game without the keys
(`host_show`, from `web/page/src/aa/host/desktop.ts`): an element marked `data-aa-show="page"` (the connecting screen's
login step) makes the game show the page; one marked `data-aa-pointer="page"` (the team bar) also gives it the mouse and
shows the pointer (`gPageHostSetPointer`). The keys stay with the game in both. While the player is on no team in a
network game (and does not watch by choice) the page stays loaded with `DESKTOP_CLOSE_PAGE_IN_GAME 1` too, the game's
state goes to it while it is hidden, and the server's "Waiting for real players..." does not show in the center of the
screen (it counts only the players on teams).

An open panel marked `aria-modal` (the Profile, Friends, Settings) counts as a sheet as `data-aa-keys` does: the page keeps
the keys and the mouse while it is open, and a press in any page panel keeps them there. Only a press on the game with no
panel open gives them back. A server's full screen message (a message of the day, `uMenu::Message`'s own loop) hides the
page while it shows and tells it (`gDesktopModalMessage`, the `message` event). The master server's list comes in a step a
frame (`nServerInfo::GetFromMasterBegin`, `Step`, `End`): the page keeps its mouse and keys while it comes.

Shift+Esc quits the game from anywhere: in a game the game takes it (the boss key), and while the page has the keys the page
sends `host_quit` (`web/page/src/aa/host/desktop.ts`). The game quits at once, as it always did on Shift+Esc.

`config/desktop.cfg` (`desktop/desktop.cfg`) is read at every start, after `user.cfg`: no control help in a game.

**What the page changes in a game.** The page's stadium (`web/page/src/arenaTest.ts`) does not run in the COMPETITIVE tier on
the desktop client (`competitiveDesktop` in `aa/useClient.ts`). The page also does not change `SHOW_FPS` while the HUD is
classic.

### CJK fonts

The package does not carry the Noto Sans KR, JP, SC and TC slices (17 MB of a 24 MB zip). `build_page.sh` removes them,
rewrites `fonts/cjk/faces.css` so that the address of each slice is `<siteUrl>/fonts/cjk/...` (`siteUrl` of
`platform.production.json`), and corrects `fonts/NOTICE.txt`. `chat/text.ts` links the local `faces.css` the first time a CJK
line shows, and the webview gets only the slices it draws. If a slice does not come, the next family in `chat.css` draws the
line. The rest of the page does not use these fonts.

`build_page.sh` also leaves out what only the site uses: the share images, `robots.txt`, the sitemaps, the search engines' key
files, and `fonts/armagetron.ttf` (every desktop webview reads the WOFF2 copy).

The site must send `Access-Control-Allow-Origin` on `/fonts/cjk/*`, because a font is always a CORS fetch and the origin of the
page is `https://desktop.retrocycles.invalid`. Without the header the desktop client shows the system font for CJK text.

### Sign-in

Profile, sign in: the game listens on `127.0.0.1:<port>` for five minutes, until the first valid answer
(`src/tron/gDesktopSignIn.h`). It opens the player's default browser on the site with `#desktop-signin`, a state and a PKCE
challenge (made in the page, `platform/desktopSignIn.ts`). The site's page signs the player in, asks before it continues, and
returns a one-time code to the port. A wrong state gets a 400 and the wait continues. The page in the game trades the code for
a device session and gives it to the game, which keeps it in the OS password store (`Retrocycles device session`,
`DESKTOP_SESSION_STORE` in a test build). With no store, the session lasts for this run only. At each page load the game gives it back. It is in
no file and no log.

**A code instead:** Profile, use a code. The page closes the port if it was open, shows six letters and polls the platform. The
player opens `<site>/#device` in any browser, signs in and types them, then allows or refuses. The site takes no code from its
address. The session then goes to the OS store as above.

**Private rooms** are not offered on the desktop client: a room ticket goes on the signalling URL, and there is no UDP path.
`aa_connect` and the page refuse a `wss://` address or a ticket with a message.

**Linking a provider** happens on the site, in the player's browser: Google refuses an embedded webview, and the provider's
flow needs the site's cookie. The button opens the site and says what to check.

In a test build, `DESKTOP_TEST_BROWSER <command>` gives every URL that the game would open in the player's default browser to a command of the
test. `DESKTOP_SESSION_STORE RetrocyclesTest/...` keeps a test's session apart (delete the entry after the test).

### Replays and clip videos

The page's replay viewer plays on the desktop client as in the browser: the page's `aa.replay*` calls go over the
bridge (`web/page/src/aa/host/desktop.ts`), and the game sends the replay's state for the page's `replayState()` mirror up to
60 times a second (`_replay`). A record file goes to the game through a WebView2 shared buffer the game makes for it
(`host_buffer`, then `aa_replay_bytes`); without one (older runtimes, Linux, macOS) as base64 in one message.
`replayInfo()` is a Promise on the desktop client.

DOWNLOAD VIDEO in the CLIP panel asks the game (`src/tron/gVideoExport.h`, `web/page/src/platform/desktopVideo.ts`): the
same choices and bitrates as the browser's WebCodecs path (`clipsModel.ts`), and 2160p where the GPU's encoder takes it.
The game draws the replay at the video's size, frame by frame on a held clock, turns each frame into NV12 with a shader
pass (`sr_GLES2Nv12`; on the CPU where it cannot, or with `RC_VIDEO_NV12=cpu` for comparisons), reads it back through a
ring of pixel buffers, and writes H.264 High in MP4 with Media Foundation (`src/tron/gVideoEncoderMF.cpp`: the GPU's encoder, else
Windows' own; links `mfplat`, `mfreadwrite`, `mfuuid`; the names the mingw-w64 headers lack are in
`compat/MediaFoundationExtras.h`). The watermark is the page's (`clipMark.ts`), drawn at the video's size and laid over
each frame by the game. Then the system's Save dialog, in the Videos folder. Esc or CANCEL stops it. Linux and macOS
have no writer yet: the page says so.

### The site's links

A clip's link (`/clip/<token>`), a replay share link (`/replay/<token>`) and the Tournaments paths open in the desktop page
as on the site: WebView2's folder mapping knows no such files, so a navigation to one goes to `index.html?route=<path>`
(`sg_DeepLink` in `src/tron/gPageHostWin32.cpp`), and the page takes the path back before it starts, with a `<base>` at the
folder's root for its relative files (`web/page/src/desktopRoute.ts`). A site link pasted with Ctrl+V outside a text field
opens there (`web/page/src/platform/desktopLinks.ts`), and the links the desktop page makes (COPY on a clip or a share) are
the site's.

`retrocycles://clip/<token>`, `retrocycles://replay/<token>` and `retrocycles://tournaments...` open the same paths from
other programs (the site's clip and share pages have the link). The invites: `retrocycles://join/<server id>` joins that
room as the site's `?join=` does, `retrocycles://connect/<host:port>` fills Direct Connect's address and shows its warning
as `?connect=` does (it never joins); each takes `/<invite code>` after it. The site offers them when an invite link is
opened in a desktop computer's browser (`web/page/src/components/AppChoice.tsx`). The game gives an invite to the page
during a game too, and the page asks before it leaves that game. The installer registers the scheme for the player only
(`HKCU\Software\Classes\retrocycles`, pointing at the launcher; the uninstaller removes it while it still points there).
The launcher checks the link (`src/tron/gDesktopLink.c`: only these routes, tokens of `A-Z a-z 0-9 _ -`, a server id as
the platform's gateway routes one, a host name, an IPv4 or a bracketed IPv6 address and a port, nothing else) and
refuses anything else without starting the game. A game that runs takes the page's path from it (`WM_COPYDATA` to the
message window `RetrocyclesLinks`, `src/tron/gDesktopLinkWin32.cpp`) and comes forward; else the launcher starts the game
with `--open <path>`. The page goes to the path once it is ready and no game runs. Linux: the AppImage's desktop entry has
`MimeType=x-scheme-handler/retrocycles` (a second link starts a second game: no handoff there yet). macOS: `Info.plist` has the
scheme, but nothing reads the link's Apple Event yet.

### Test builds

`TEST_BUILD=1` in the environment of `build_client_win.sh` defines `AA_DESKTOP_TEST_BUILD`. Only a test build gives
`WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS` to the runtime in its environment options (for example `--host-resolver-rules`, to keep
the webview off every remote host). A release build removes every `WEBVIEW2_*` variable from its own environment before the
runtime starts, because the runtime reads the variable itself and a debug port lets any program on the PC control the page. The
build stops if the exe does not agree with `TEST_BUILD` (it looks for the name of the variable in UTF-16), and the build output
of a test build says `TEST BUILD`. `DESKTOP_PAGE_FOLDER`, `DESKTOP_TEST_BROWSER`, `DESKTOP_SESSION_STORE`, `DESKTOP_TEST_SAVE_FOLDER` (clip videos go there, no Save dialog) and `DESKTOP_TEST_CRASH` (a crash on purpose,
`desktop/release/README.md`, "Crash reports") exist in test builds only, on all three systems (Linux: `CXXFLAGS=-DAA_DESKTOP_TEST_BUILD`); a release build does not know them,
and a `user.cfg` line with one of them only prints that the command is unknown. The release workflow gives `TEST_BUILD=0`. `webview2_loader/run_loader_test.sh` checks both
kinds.

## Present paths

There is one: SDL's GL context from the driver and its swap. In a borderless window that covers its monitor, Windows shows
those frames directly (PresentMon: Hardware Legacy Flip, about 0.5 ms to the screen at 2560x1440).

The game once had two flip-model swap chains of its own (`NATIVE_FLIP_PRESENT`: under ANGLE, and for the driver's
GL through a D3D11 texture shared with `WGL_NV_DX_interop2`). They let Windows show a page part over the game without the
compositor. Both are gone, because they cost about half the frame rate whether a page part showed or not. Measured
in the same local game at 2560x1440 (RTX 3070, COMPETITIVE, PresentMon, 3 runs of 20 s a cell): SDL's swap
about 2150 fps (0.5 ms to the screen), ANGLE about 1430 (2.0 ms), interop 1020 to 1250 (1.5 to 3.5 ms). No single step of the
interop present was the cost (the flush, each copy and the lock gave 5 to 20 % each; with all off, 1830 fps), and the frame
queue's depth did not help. The page's HUD and chat themselves cost no measurable frame rate.

So nothing of the page shows over a running game by default: the game draws the page's look itself (`INTERFACE_HUD`,
`INTERFACE_CHAT` and `INTERFACE_SCORES` 2, above), at the classic interface's frame rate (about 2130 fps with every part
drawn against 2170 with every part classic). A page part during play (value 1), and the page's Esc menu while it is open,
go through the compositor (about 7 ms to the screen), with the window one row taller than the monitor meanwhile
(`gPageHostWin32.cpp`, `sg_Overhang`). The hidden webview does not get the new size when the window changes back: WebView2's
`put_Bounds` makes a hidden document visible again (`visibilitychange` "visible" with `IsVisible` false). It gets the size
when it shows (`gPageHostResize`).

Capture programs see these changes (measured: Windows Graphics Capture
and PrintWindow of the window, ffmpeg `ddagrab`, PresentMon). A new window size starts a window capture's picture again
(Discord, OBS window capture, Windows Graphics Capture: their stream stops for a moment), and each change between the
flip and the compositor takes the picture from a capture of the whole screen (Desktop Duplication: OBS display capture,
Discord screen share) for about half a second. It happens when the page shows or hides over a fullscreen game, and at
each change between fullscreen and a window. Nothing else stops the flip: another window over the game (a pixel, a
square of 64, topmost or owned, layered or not), or the window one row higher with its size kept, all still flip.
Keeping the extra row all the time stops the changes, but every frame then goes through the compositor: about 15 ms
from the present to the screen against 0.7 ms (360 Hz display), which is too much for play.

A player who only watches keeps the row once it is there (`gPageHostKeepSize`, `OnlyWatching`): a spectator's Esc menu is
the page's, so each Esc changed the size twice, and some monitors went black for a moment at each.
The size goes back when the player joins a team, not at a death or a new round. Measured with a frozen round
(RTX 3070, 2560x1440 at 143 Hz, PresentMon): Competitive 1043 fps without the row and 1026 with it, High 758 and 760;
0.5 ms to the screen against 8 to 15.

Fullscreen's display and refresh rate have 0.4's names (Settings, GRAPHICS, display; `src/render/rSDL3.cpp`).
`ARMAGETRON_DISPLAY_INDEX` is a place in SDL's list of displays: 0 (the default) is the display the window is on, or at a
start the display of the window's saved place (`WINDOW_POS_X`/`_Y`), else the main display; 1 and up is that display. In
0.4, 0 is the first display, and 0.4 sets the index to the window's display when the player moves the window, so its 0 and
ours end in the same place in most cases; the first display cannot be chosen by number here. A
display that is not connected is as 0, and the saved value stays for when it comes back. `ARMAGETRON_REFRESH_RATE` 0 is the
display's own rate; another rate (more than 1 Hz away) uses a display mode with the closest rate the display has, only while
no page part shows (as `NATIVE_FULLSCREEN_EXCLUSIVE`), and the change on Esc can flash the screen. If SDL refuses the mode,
fullscreen is borderless. The page changes both at once (`sr_ReinitDisplay`). The game sends the page its displays
(`_displays`, `web/wasm/API.md`), again when they change.

`NATIVE_FULLSCREEN_EXCLUSIVE 1` (a real display mode), `NATIVE_GL_ONE_CPU 1` (no NVIDIA threaded optimization, for
comparisons; it is slower).

0.2.8 writes `FAILED_ATTEMPTS` before it sets the display mode and clears it at a clean exit. Runs that were stopped by force
increase it. Then it goes to 640x480 and keeps that. When you compare with 0.2.8, start each of its runs from a new config.
