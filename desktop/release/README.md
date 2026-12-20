# Desktop client releases and updates

## On disk

An install and a portable folder have the same layout. Only the installer adds a shortcut, an Apps & Features entry and the
`retrocycles://` links for the player (`desktop/win/README.md`, "The site's links").

    <root>/
      Retrocycles.exe          the launcher (desktop/launcher/launcher.c), retrocycles on Linux; an older Classic install: "Retrocycles Classic.exe", retrocycles-classic
      app/                     the release that runs. Always this path: firewall rules and driver profiles go by path.
        armagetronad.exe, data/, config/, release.txt ("desktop.N\n<package id>\n"), launcher.exe (this release's launcher)
      versions/desktop.N/      the release before this one, and the next one once it is verified
      update/state.txt         gDesktopUpdateState.h: pending, trying, previous, highest, bad releases, key seen
      update/state.lock        held by the game or the launcher while it reads, changes and writes state.txt (gDesktopUpdateDisk.h)
      update/pending.files     the files of the release that waits, from its signed manifest: "desktop.N", then "<sha256> <size> <path>"
      update/started.txt       the game's word to the launcher
      update/update.log, launcher.log    what happened; no secrets, at most 64 KB each. launcher.log also has each exit of the game with a code that is not 0

The player's settings are not here: `%APPDATA%\Retrocycles Desktop` or `~/.retrocycles`, shared by both packages. Passwords and sessions are in the OS password store.
So nothing an update does can reach them. "Portable" means that nothing needs installing. It does not mean that the settings travel with the folder.

`app/data/page/fonts/cjk` holds only `faces.css`: the CJK font slices come from the site when they are drawn, or a system font draws the line (`desktop/win/README.md`, "CJK fonts").

A folder without `app/release.txt`, such as a build from source, never updates. A build with no key (`update-keys.txt` empty) reports itself and never asks.

## What happens

1. The game (`src/tron/gDesktopUpdate.cpp`) runs one background thread, at Windows background priority. It checks about 20 s after the start and every 6 h. A frame only reads a few values.
2. It reads `<channel>.json` and `.minisig`, and checks them (`gDesktopUpdateCore`): signature, key, product, channel, release number, expiry. Only signed bytes are parsed.
3. It downloads the package, never more than the manifest says, checks size and hash, unpacks each listed file with its own size and hash, and refuses anything unlisted. The result goes to `versions/desktop.N`, and `state.txt` gets `pending N`. `app/` is not touched.
   The order on the disk: each file is flushed (fsync, `FlushFileBuffers`) and the folders too (POSIX), then the rename to `versions/desktop.N`,
   then `update/pending.files`, then `pending N`. So a power cut leaves no `pending N` for files that the disk does not have yet.
   `state.txt` is always written through a temporary file of the process, flushed before the rename, under `update/state.lock`:
   the game's two writers (the updater's thread, and the main thread when the player saw the rollback notice) and the launcher write one
   at a time, and each reads the file again before its change.
4. The page shows a notice out of a game. The classic menus show one console line, out of network games. Nothing shows in a match.
5. At the next start (or in the same start: "The check at the start") the launcher first checks each file of `versions/desktop.N` against
   `update/pending.files`: size and SHA-256. A release that is not whole (a disk fault, a program that changed a file, no list) is removed,
   with its reason in `launcher.log`, and the release that is there starts; the game downloads it again. This check is in the launcher
   and not in the game: it is the last moment before the swap, so it also sees what happened to the files after the game staged them.
   Then the launcher moves `app/` to `versions/desktop.<old>` and `versions/desktop.N` to `app/`. If another game of this install runs, the update waits.
6. On trial: 5 s and 30 frames after the display is up, the game writes `started.txt`. The launcher then keeps the release, keeps the one before it, removes older ones and replaces itself with the new launcher.
7. Failure: a non-zero exit, no word in 180 s, or three starts that end cleanly without a word. The launcher marks the release bad (on the disk, before the first rename), swaps back, starts the old release in the same start, and leaves a notice. A start after a power cut or a crash in the middle of this goes on back to the old release, never forward to the bad one. A bad release is never tried again. Older releases are never installed again either (`highest`): the way out of a bad release is a higher number.

The game always updates when it has a network connection: there is no setting that stops it. `DESKTOP_UPDATE_CHANNEL`: 0 stable, 1 test (Settings, Interface, and the classic Settings menu). A `DESKTOP_UPDATE` line in a `user.cfg` or a pasted text of an early test build changes nothing and shows nothing: the game reads it with no console line and does not write it again, and the page's paste skips it with no word (`meansNothingNow` in `web/page/src/settings/pasteNever.ts`).

The player's own "Update and restart" (the page's too-old notice, the classic "Update needed" menu, `DESKTOP_UPDATE_NOW` in the console) runs a check at once: it does not wait for the first automatic check after the start. Then the download with every usual verification and refusal, the restart into the new release and the way back into the room. Asked with no network connection, it sends no request, says "no network connection", and the notice keeps its button. When the connection comes back, the check runs by itself, and the restart follows when the release is verified and no network game runs.
The request ends when a check finds nothing to restart into (it says why once: "no newer release is out yet", a refusal) or when the player
joins a room: a release that a later check stages then waits for the next start, and never quits the game by itself.

"Update to play here": `gDesktopUpdateCheckNow()`, `gDesktopUpdateReadyRelease()` and the status are there for a server that refuses an old release (`desktop/integrity/README.md`).

After the trial (and with no trial) the launcher waits for the game on Windows and Linux, and writes an exit code that is not 0 to
`launcher.log`. Only a release on trial is rolled back. On macOS the launcher gives its process to the game, as before, so it sees no exit.

## The check at the start

A player who opens the game after a release starts that release in the same start, with no restart.

1. When no verified release waits and no release is on trial (and no other game of this install runs, on Linux), the launcher starts
   `app/armagetronad --desktop-update-check` before the game. The launcher has no network code: this mode of the game uses the same
   fetch and the same checks as the background check (`CheckAndStage`: signature, key, product, channel, release, expiry, the floor,
   size, hashes, no unlisted file). No configuration is read and no game starts in this mode.
2. Time limit: 1.5 s to the first byte of the manifest, 3 s for the manifest and its signature (`RETROCYCLES_UPDATE_START_LIMIT_MS`
   changes the 1.5 s, for tests). The fetch has the same limit for each step. The launcher stops the check at twice the limit and 1 s
   more if no download is going on.
3. A newer release: the check downloads it, shows a small window (the release, the MB, a bar, PLAY NOW) and writes
   `update/download.txt` so that the launcher waits. When it is verified, `state.txt` gets `pending N` and the check ends with code 20.
   The launcher reads `state.txt` again after every check and swaps as at any start: the new release starts under the usual trial and
   rollback rules.
4. PLAY NOW (a click, Enter, Space, Esc or the window's close button), or no byte for 10 s (`RETROCYCLES_UPDATE_STALL_MS`): the
   download stops, nothing is installed, and the release that is there starts. The game's own background check downloads it again later.
5. No network connection at all ("No network connection" below): no request, `start check: no network connection, no check, the
   game starts`, and the game starts at once. A slow or broken channel, a refusal, a network that has a route but no internet: one
   line in `update.log` (`start check: ...`) and the release that is there starts, as before, within the time limit.
6. The check reads `update/settings.txt` ("channel 0|1"), which the game writes from `DESKTOP_UPDATE_CHANNEL` at its start and at
   each change. No file (the first start of an install, or the first start after a release before this one) or a file that is not
   valid: the stable channel, so an old installer updates at its first start. The file of an earlier test build also has a line
   "on 0" or "on 1": it changes nothing.
7. macOS: no check at the start. The launcher gives its process to the game as before, and the game's background check and the
   manual restart stay as they are.

The launcher is 63,488 bytes on Windows and 34,960 bytes on Linux (`build_launcher.sh`): the check of the staged files (SHA-256) and the
state's lock added 5,632 and 4,104 bytes.

## No network connection

`src/tron/gDesktopNet.h`. The game asks the OS for a route: a UDP socket is connected to an address of the documentation ranges
(192.0.2.1 and 2001:db8::1). A UDP connect sends no packet. The OS only looks in its routing table and answers at once (0.4 to 0.5 ms
in the Linux tests, with the socket). No route for IPv4 and none for IPv6, and no proxy set: offline. Anything else: online.

- The check at the start asks first, before any request. Offline: no request, and the game starts at once.
- The game watches the connection on a background thread (never in the frame, and not during a network game): offline, every 2 s in
  the first minute, every 10 s up to 5 minutes, then every minute; online, every 10 s. The page asks for a look at once when the
  player chooses something that needs the network (`host_net_check`), and the game answers each such look with `_net`, also when
  nothing changed.
- The updater's own check does not ask while offline (`no network connection: the check waits for it`, the status phase `offline`).
  When the connection comes back, the check runs at once (`the network connection is back: the check runs now`): download, checks,
  and the "desktop.N is ready" notice, as at any check. A check that got no answer (a route but no internet) also runs again at the
  next return of the connection.
- The page (`web/page/src/offline.ts`) gets `_net` (`{"online":false,"state":"offline"}`) at its start and at each change. Offline,
  Training stays as it is and gets the focus; Quick Play, the Server Browser and the Leaderboards stay in their places, quieter,
  and open nothing (Fortress and Tournaments, which the platform names, are left out until it answers; the next start still shows
  them as the platform said last); one line under the menu says "No internet connection. You can play offline." On hover and focus
  such a row says "Check the internet connection" under its label, a step brighter and with a quieter trail, never with a working
  row's look. A click or Enter asks the game to look: "Checking..." (at least 0.6 s, at most 4 s), then the page goes
  online by itself, or the row says "Still no internet connection." for 4 s (a screen reader hears it once) and is dimmed again. One
  look at a time: more clicks while it looks do nothing. The Settings, the
  Console, the Profile's name and the update and crash notices work as always. A platform that gave no answer at the start is asked
  again when the connection comes back (and every 10 s, then every minute, while the game says online). The device session in the OS
  password store stays: only a 401 from the platform ends it, never a call with no answer.
- The classic menus do not change.

What it gets wrong, and what then happens:

| Case | The answer | Then |
|---|---|---|
| Cable out, Wi-Fi off, airplane mode, a container with no network | offline | no wait, the offline state |
| A LAN with no internet, a captive portal, a router with no uplink | online (there is a route) | the time limits of the check at the start, as before; the page as with a platform that does not answer |
| A VPN that is down but keeps its routes, a firewall that blocks only this program | online | the same |
| A proxy on the LAN with no default route | `https_proxy`, `all_proxy` or the Windows proxy or PAC address set: unknown, which acts as online | the check runs as before. "Detect settings automatically" alone does not count |
| macOS with a proxy in System Settings only | offline if there is no route | the check at the start does not run on macOS anyway; the page shows the offline state |

A test build (`AA_DESKTOP_TEST_BUILD`) reads `RETROCYCLES_NET_TEST`: the path of a file whose first word is `offline` or `online`.
With no file, or another word, the real answer. A release build has no such override.

## Update and restart into the room

When a room refuses an old release, "Update and restart" (page or classic menus) gives the new release the room to go back to:

- `update/rejoin.txt`, written by the old game just before it starts the launcher, with exactly four lines: `rejoin 1`,
  `release N`, `written <seconds since 1970>`, and one target: `udp <host>:<port>` (a name or IPv4 address of letters, digits, `.`
  and `-`, or an IPv6 address in brackets; port 1 to 65535), `room <id>` (a room of the platform: the page joins it through the
  platform, as an invite link), or `match <event>/<match>/<active|main|backup>` (a tournament match: the page asks the platform for a
  new ticket). Ids are letters, digits, `-` and `_`, at most 64. Nothing else is accepted, so no other program on the PC can put a
  command into the game through this file: the worst it can do is name a server.
- The page names a tournament match or a room of the platform; with no name the game takes the UDP server it connected to last.
- At its start the game reads the file and removes it at once, whatever it holds. It uses it only if it names this release and is at
  most 300 s old. The page joins the room when it is ready; the classic menus connect before the main menu (where no page runs). A
  failed join shows the usual text.
- A release that fails its trial is rolled back. The old release finds the file for another release and removes it unused. "Update and
  restart" then says "desktop.N did not start on this computer" (or "no newer release is out yet") and does not restart again.

## Crash reports

The game writes one small text file per crash to `crashes/` in the player's user folder (`%APPDATA%\Retrocycles Desktop`,
`~/.retrocycles`, `~/Library/Application Support/Retrocycles Desktop`): `src/tron/gCrashCapture.h`. It has the format version,
`desktop.N`, the build id, the system and its version, the CPU, the GL renderer, the graphics tier, game or menu, the seconds since the
start, the exception code or signal, and up to 64 frames as module file name + offset. Nothing else: no memory, no paths, no names, no chat,
no tokens, no server addresses, no settings. The folder keeps the newest 5.

At the next start the game asks once (the page's notice, or the classic main menu). `CRASH_REPORTS`: 0 ask, 1 always send, 2 never
(the reports are deleted). A report goes to `POST /v1/desktop/crash` on the platform, with no sign-in token, and is deleted when the
platform answered or the player said no. A report without an answer waits for the next start. A build that is no release (no
`app/release.txt`) keeps its reports and sends none. No outside service gets a report.

The packages have stripped binaries. The release workflow attaches the binary before strip to the GitHub release `desktop.N` as a
file of its own, with no expiry: `retrocycles-<version>-symbols-windows-x64.exe.gz`, `-symbols-linux-x64.gz`, `-symbols-macos-arm64.gz`, `-symbols-macos-x64.gz`
(`gh release download desktop.N --pattern '*-symbols-*'`). They are in SHA256SUMS, and in no package and no manifest. Between the jobs
they travel as the artifacts `symbols-<system>` (90 days). `symbolize.sh <report> <that file, .gz or not>` gives function and line for each frame of the game's own module, after it
checks that the build id is the same: the GNU build id on Linux, the CodeView GUID and age of `ld --build-id` on Windows (a `.buildid`
section that strip keeps), the LC_UUID on macOS. A test build crashes on purpose with `DESKTOP_TEST_CRASH segv|abort|terminate|throw|throw-frame`.

## Refusals

Every one is logged in `update.log` and changes nothing but the floor (`highest`, set only by a manifest that verified): no keys, bad signature, unknown key, retired key, malformed manifest, other product, other channel, lower release than seen, expired, no package for this install, unsafe path, unsafe address (https only; http on 127.0.0.1 for tests), over the limits, no answer, oversized, truncated, wrong hash, not a zip, missing file, unlisted file, wrong file hash, a package that names another release, disk.

## Where the client reads

    https://github.com/nanubula/retrocycles.io/releases/download/desktop-channels/stable.json  (+ .minisig)
    https://github.com/nanubula/retrocycles.io/releases/download/desktop-channels/test.json    (+ .minisig)

`desktop-channels` is one permanent pre-release, made by the workflow. It is compiled in (`sg_channelsUrl`), so the repo name is part of every client. `RETROCYCLES_UPDATE_URL` overrides it in a test build (`TEST_BUILD=1`); a release ignores it. It needs the same signature.
Packages are on the release `desktop.N` of the same repo. All desktop releases are `--latest=false`, because the server updater reads `releases/latest` of this repo.

A client that reads between the two uploads of a channel file refuses and tries again at its next check. The signature goes first, so this ends in a refusal and never in a wrong acceptance.

## Versions

A release has one number, written two ways: the version that players read, and the N of `desktop.N` that the updater, the launcher, the
release keys and the crash reports use. `version.sh` turns one into the other, and no file names a version.

    N = major * 1000000 + minor * 10000 + fix * 100 + rebuild

| Version | N | |
|---|---|---|
| 0.9.0 | 90000 | new features: the minor number (0.10.0 is 100000) |
| 0.9.1 | 90100 | fixes only: the third number |
| 0.9.0.1 | 90001 | a data-only rebuild of 0.9.0 ("Tournament-day release"): the fourth number, only from `data_rebuild.sh` |
| 1.0.0 | 1000000 | |

Below 1.0.0 a release is a beta, and says so to players: "0.9.0 beta" in the release's title, the page, the installer and the update
notices. The files are `retrocycles-<version>-<id>`. On macOS `CFBundleShortVersionString` is the version, `CFBundleVersion` is N. Logs,
crash reports, the rooms and the platform keep `desktop.N`.

## Test to stable

1. Tag the release on the public repo: `bash desktop/release/version.sh tag 0.9.0`, then push the tag `desktop.N` that it makes. It refuses a version that is not above the last one. `desktop-release.yml` builds, signs and publishes a pre-release, and `test.json` names it.
2. Play it on the test channel.
3. Run `desktop-channels.yml` by hand with `promote`. It checks the signature of `test.json` with `update-keys.txt` (`verify_manifest.sh`) and
   the channel checks below, writes the release that it promotes to the log (`PROMOTE desktop.N`), copies the test manifest to `stable.json`
   with `channel: stable` and new dates, signs it, and makes the release a full release, still not "latest". The release also gets the file
   `manifest-stable.json`. The files are the same bytes, so a promotion rebuilds nothing.
   With no `release` input it promotes the release that `test.json` names, and that must be the newest release on test. To promote another
   release (for example the one before a bad test release), give `release: desktop.N`: the workflow then takes the `manifest-test.json` file
   of that release. Either way the release must not be lower than the release that is on stable now.

A player who downloads a test pre-release starts on the stable channel until they choose test. A channel behind the release that runs is no fault: the player stays until that channel passes it.

`desktop-channels.yml` also runs each Monday and renews the dates: a manifest expires after 30 days, so a stale mirror cannot hide newer releases.
It renews `test.json` and `stable.json` only, and only after each one verifies with `update-keys.txt` and passes the channel checks. Any other
file on the release is ignored. A manifest that does not verify, or has no `.minisig`, stops the job before anything is signed: the workflow
never signs what it did not sign before.
Before the first release, and before the first promotion, the missing files are skipped. **If this stops for 30 days every client refuses with "stale manifest" and keeps playing, but gets no updates.** The workflow's schedule needs to be on the default branch.
To sign a manifest again after it expired, run `desktop-channels.yml` by hand with `renew` and `allow_expired`. That run waits for the
reviewer of `desktop-release`.

## Channel checks

A valid signature only says that the workflow signed a manifest once. Every manifest that was ever signed is public, so before
`promote` or `renew` signs a channel file again, `check_channel.sh` compares it with the repository's own releases (through `gh`). It
refuses a channel file that:

1. is not a manifest of this product for this channel;
2. has expired (a manual `renew` with `allow_expired` admits it);
3. names a release that is lower than the newest release on the channel. On `test` that is the highest `desktop.N` release that is not a
   draft: each release goes to test first. On `stable` it is the highest full release, or the highest release with the file
   `manifest-stable.json`;
4. names a release that is not in the list;
5. is not the manifest of its own release: apart from `issued`, `expires` and `channel` it must be the same as the file
   `manifest-<channel>.json` of the release that it names (for `stable` without that file: `manifest-test.json`, where `promote` started).

`desktop-release.yml` does check 3 before it builds and again before it publishes anything: a run on a tag that is lower than the
newest release on its channel stops, and that channel does not change. A data-only rebuild of an older version, while the test channel
already has a newer release, therefore stops on the tag's own run. To put it on stable, run `desktop-release.yml` by hand on the tag with
channel `stable` (or promote it with `release: desktop.N` if it is on a release already).

The checks get their list from the releases, so whoever can edit the repository's releases can still make a check refuse (the channel
then expires and clients keep their release), but cannot make the workflow sign a release that is older than the newest on the channel,
unless that person also removes the newer releases. `test_verify_manifest.sh` tests the checks with throwaway keys and a list of releases from files.

## Tournament-day release (data-only rebuild)

On a tournament day the event's rooms can admit one release only: a rebuild of a source that is already out and tested, with new data and
no other change. Each release gets its own release key, derived from the secret and `desktop.N` (`l2_release_key.sh`), and its own shuffle
seed (`shuffle.py seed`, from the same secret and `desktop.N`). So a modified build that someone made from the older release does not work in those rooms until its author builds
again. Players restart once.

1. A few hours before check-in: `bash desktop/release/data_rebuild.sh tag desktop.K` makes the tag `desktop.N` (the next rebuild of
   the version of `desktop.K`: "Versions") on the commit of `desktop.K`. Push the tag. `desktop-release.yml` builds, tests and publishes it as every release, and its first job logs
   `DATA-ONLY REBUILD`. The source of `desktop.K` must already have `shuffle.py`.
2. Promote it to stable (`desktop-channels.yml`, `promote`).
3. On the organizer site, set `desktop.N` as the event's minimum release. While the event window is active, the event's rooms refuse older
   releases. The player sees "This room needs the newest Retrocycles release. Update and restart." and one button that downloads and checks
   the update now and restarts the game into it (`gDesktopUpdateNow`). The launcher waits for the old game to end, then swaps
   (`RETROCYCLES_RESTART_PID`: it waits for that process, at most 120 s; `RETROCYCLES_RESTART_WAIT`: then 30 s more for the folders).
   If the old game still runs after 120 s, nothing starts (`launcher.log`), so two games never run.
4. If the new release is bad: the organizer admits the release before it with one action.

The game recognizes the refusal by its text ("needs the newest Retrocycles release", or "release older than this room admits"), in the
page and in the classic menus. On macOS, and in a build that is no release, the text says to close the game and open it again.

There is one seed step: `shuffle.py seed desktop.N <file>`, in each package job of the workflow and in `data_rebuild.sh local`. The build
takes the file as `BUILD_SHUFFLE_SEED` (`desktop/integrity/README.md`, "Shuffle seed of a release"). The seed comes from
`DESKTOP_SHUFFLE_SEED` if it is set, else from `DESKTOP_L2_RELEASE_KEY` and the release id. So a data-only rebuild has a new release key and
a new seed. With neither secret, the step logs `SHUFFLE SEED SKIPPED` and the build has no shuffle. The Windows and Linux packages are built with
`SHUFFLE_LINK=1`: the game's own code is linked in the order of the seed. The macOS package is not.

To try it locally with throwaway keys: `data_rebuild.sh local <desktop.K or commit> <N> <out>` builds the Linux packages in Docker and runs
the release tests (unit tests, `test_verify_manifest.sh`, a signed manifest checked with the key list, the zips). Its results are in
`<out>/release-tests.txt`.

## Keys

`update-keys.txt`, oldest first: the current public key, then the next one. `embed_keys.py` compiles them in. Both verify. Once a client has seen a manifest from the next key, it refuses the older one for good.

To rotate: start signing with the next key. The next release lists `[next, a new next]`. A client older than that release still updates, as it already holds `next`. A client that never saw a release with the key signing now cannot update: it needs a new download. So keep the two-key overlap and do not skip releases when rotating.

When the secret changes to the next key, run `desktop-channels.yml` with `renew` at once, so that both channel files carry the next key's
signature. Remove a key from `update-keys.txt` only after that: a channel file still signed with a key that the list no longer holds (a retired
key) stops every promotion and renewal, and then the manifests expire. To recover, check the file by hand and sign it with a listed key.

This key is separate from the server release key. The workflow checks each signature with `update-keys.txt` before it publishes.

## Code signatures

The minisign signature of the manifest is what the updater trusts. Authenticode (Windows) and Developer ID with notarization (macOS)
are only for the first download: without them SmartScreen warns and Gatekeeper refuses the download. Today the project has neither
certificate, so the releases are not signed with them.

The repository variable `DESKTOP_SIGNING` (Settings, Secrets and variables, Actions, Variables) states which of these signatures a
release must have:

| Value | Then |
|---|---|
| not set, or `none` | each signing step without its secrets logs `AUTHENTICODE SKIPPED`, `DEVELOPER ID SKIPPED` or `NOTARIZATION SKIPPED` and the release goes on |
| `authenticode` | the Windows job stops if the Azure secrets are missing or give no token |
| `developer-id` | the macOS job stops if the certificate, the identity or the notary key is missing: no ad hoc signature, no release without notarization |
| `authenticode developer-id` | both (a comma also separates the words) |

Another word stops the release at its first job. Set the variable when the certificate secrets are in the `desktop-release`
environment, so that a later loss of a secret stops the release and does not publish an unsigned one. To publish one release
without them, run `desktop-release.yml` by hand with `allow_unsigned`: the first job then logs a warning. A tag push has no such input.
`sign_windows.sh` reads `REQUIRE_AUTHENTICODE=1`, `sign_mac.sh` and `notarize_mac.sh` read `REQUIRE_DEVELOPER_ID=1`: the workflow sets
them from the variable.

## Environments

The signing secrets are in two GitHub environments, not in the repository's secrets. A workflow can read an environment's secrets only in a job
that names the environment, and only on a branch or tag that the environment admits.

| Environment | Jobs | Secrets | Rules |
|---|---|---|---|
| `desktop-release` | `desktop-release.yml`: windows, linux, macos, release. `desktop-channels.yml` with `promote`, or with `renew` and `allow_expired` | `DESKTOP_MINISIGN_KEY`, `DESKTOP_L2_RELEASE_KEY`, `AZURE_CLIENT_ID`, `AZURE_CLIENT_SECRET`, `AZURE_TENANT_ID`, `AZURE_SIGNING_ENDPOINT`, `AZURE_SIGNING_ACCOUNT`, `AZURE_SIGNING_PROFILE`, `MAC_CERT_P12`, `MAC_CERT_PASSWORD`, `MAC_SIGN_IDENTITY`, `NOTARY_KEY_ID`, `NOTARY_ISSUER_ID`, `NOTARY_KEY`, `DESKTOP_INTEGRITY_URL`, `DESKTOP_INTEGRITY_ADMIN_KEY` | a required reviewer; tags `desktop.*` and the default branch |
| `desktop-channels` | `desktop-channels.yml` with `renew` (no `allow_expired`), and the Monday run | `DESKTOP_MINISIGN_KEY` only | no reviewer; the default branch only |

The Monday renewal runs with nobody there, and a reviewer would hold it until the manifests expire. So it has an environment of its own with
no reviewer, which only the default branch reaches, and only the one key that it needs. It signs only files that already verify with
`update-keys.txt` and pass the channel checks. Whoever can change the default branch can still reach that key, so protect the default branch.

A release asks the reviewer twice: once for the three package jobs (they wait together, one approval), then for the release job.

The maintainer's steps, once, in the repository's settings:

1. Environments, New environment `desktop-release`. Required reviewers: the maintainer. Prevent self-review off if the maintainer releases
   alone. Deployment branches and tags: selected, add the tag rule `desktop.*` and the default branch (a manual run starts from it).
2. Move each secret of the table into `desktop-release`: add it there, then delete the repository secret of the same name. A repository secret
   that is left stays readable by every workflow.
3. Environments, New environment `desktop-channels`. No reviewer. Deployment branches: selected, the default branch only. Add
   `DESKTOP_MINISIGN_KEY` there too (the same key).
4. Rules, Rulesets, New tag ruleset: target `desktop.*`, restrict creations, updates and deletions to the maintainer (bypass list), so that
   nobody else can push or move a release tag.
5. Protect the default branch (pull requests and a review), because the workflows that reach the secrets run from it.

All `uses:` in these workflows are GitHub's own actions (`actions/*`), pinned to a commit with the version in a comment. To update one, take
the commit of the new version's tag (`git ls-remote --tags https://github.com/actions/<name>.git`).

## Scripts

| File | What |
|---|---|
| `build_launcher.sh` | the launcher, for each system |
| `build_client_linux.sh` | the Linux game folder (`desktop/win/build_client_win.sh` for Windows), in `aa-sdl3-focal` (Ubuntu 20.04) |
| `build_page_host_linux.sh` | the WebKitGTK 4.1 page helper into the Linux game folders, in `aa-sdl3` (Ubuntu 22.04) |
| `check_glibc.sh` | no file of the Linux packages needs a newer glibc or libstdc++ than Ubuntu 20.04 has |
| `version.sh` | a release's version and its N, one from the other; `tag` makes the next release's tag |
| `deps.sh` | the versions, sums and configure options of libcurl, libxml2 and FreeType (and its font drivers), for both builds |
| `make_package.py` | `stage` the layout, `pack` the zip, tarball and sidecar json. The portable zip is also the update package: the client takes only what is under `app/`. |
| `package_release.sh` | all of one system's packages for one release |
| `installer.nsi` | the per-user installer. Both packages install as "Retrocycles" into one folder, so one replaces the other; an older "Retrocycles Classic" install (its shortcut, Apps & Features entry and files) is removed. It asks for no folder: it installs into `%LOCALAPPDATA%\Programs\Retrocycles`, or into the folder of the install that is there already, so that no other user of the computer can change the files that the launcher starts. `/D=<folder>` installs elsewhere. An install over an install keeps `update/launcher.log` (players often install again after a start that failed, and the log says what happened) and removes the rest of `update/`, `versions/` and `app.old/`. `/NOSHELL` and `/DATADIR=` are for tests. Uninstall removes what install and the updater added, and keeps player data unless `/REMOVEDATA` or the player says yes. Removing the data also removes our entries in the Windows Credential Manager: `Retrocycles device session` and every `Retrocycles classic login/*` (by that prefix), nothing else; `/CREDTEST=rc-test-<n>` uses a test's names instead. macOS and Linux have no uninstaller (the app is deleted by hand): there the sign-in and the kept logins stay in the keychain or the Secret Service until the player signs out or uses Delete Passwords. |
| `build_appimage.sh`, `AppRun` | an AppImage: copies `app/` to the player's folder on first run, then it is a normal install with the same updates |
| `make_manifest.py` | `new`, `promote`, `renew` |
| `sign_manifest.sh` | minisign, then a check against `update-keys.txt` |
| `verify_manifest.sh` | the check of a channel file and its `.minisig` against `update-keys.txt`, before `promote` and `renew` sign it again. `test_verify_manifest.sh` tests it with throwaway keys |
| `check_channel.sh`, `check_channel.py` | the channel checks against the repository's releases ("Channel checks"); `test_verify_manifest.sh` tests them |
| `sign_windows.sh` | Authenticode through jsign; without secrets it logs `AUTHENTICODE SKIPPED` and goes on, or stops if `DESKTOP_SIGNING` requires Authenticode ("Code signatures") |
| `symbolize.sh` | a crash report into functions and lines, with the release's kept binary ("Crash reports") |
| `l2_release_key.sh` | client integrity: the release's key as data, from `DESKTOP_L2_RELEASE_KEY`; without the secret it logs `L2 RELEASE KEY SKIPPED` |
| `record_image.sh` | client integrity: the code image of a package for the servers |
| `publish_integrity.py` | client integrity: the release on the platform's list; without the secrets it logs `INTEGRITY PUBLISH SKIPPED` |
| `shuffle.py` | client integrity: the shuffle seed of a release (`seed`), the build's `gIntegrityShuffle.inc` (`inc`), the link order (`link`); `desktop/integrity/README.md`, "Shuffle seed of a release" |
| `embed_integrity_keys.py`, `challenge-keys.txt` | client integrity: the platform's challenge public keys in the build |
| `data_rebuild.sh` | a data-only rebuild for a tournament day: `tag` the next release on a released source, or build and test it `local`ly |

## Linux: what the client needs from the system

The game downloads the resources a server names (maps and their DTDs) with libcurl (`--enable-curl`), HTTP and HTTPS only, and
parses them with libxml2. `build_client_linux.sh` links both static, at the versions of `deps.sh`, like the Windows client. TLS
is the system's GnuTLS (`libgnutls.so.30`), so the distribution updates it, and the certificates are the system's trust store
(curl's `--enable-ca-native`: Debian's `ca-certificates.crt`, Fedora's p11-kit trust). OpenSSL is no choice: Fedora 45 has
`libssl.so.4` and no `libssl.so.3`. curl's GnuTLS code hashes with nettle, which is linked static too, because the distributions
have different sonames (`libnettle.so.8`, `libnettle.so.9`). None of the three exports a symbol from the exe, so the system's
libcurl that the updater loads (`gDesktopUpdateFetch.cpp`) and the system's GnuTLS bind only to their own libraries. The build
stops if the exe needs a shared libcurl, libxml2 or nettle, or exports one of their symbols.

`app/lib` holds SDL3, SDL3_image, SDL3_mixer, libpng16 and libxmp. From the system the game needs the C and C++
libraries, zlib, GnuTLS, GL/GLES and X; the page helper needs WebKitGTK 4.1, or 4.0 on Ubuntu 20.04 and Debian 11
(`desktop/linux/page-host`). The game, the launcher and the 4.0 helper are built on Ubuntu 20.04 (`aa-sdl3-focal`), so the
packages need glibc 2.31 and the libstdc++ of GCC 10 or newer (`check_glibc.sh` checks it in the release). The 4.1
helper is built on 22.04, the oldest release with WebKitGTK 4.1. SDL3 there loads the player's libdecor for Wayland window
frames; Ubuntu 20.04 has none, so `aa-sdl3-focal` builds its headers. WebKit's sandbox
uses the system's bubblewrap and namespaces; where they cannot run, the helper finds out before WebKit starts and runs
the page without the sandbox.

## Downloads

Each file a build downloads has a fixed sha256, and each git clone a fixed commit. Any other content stops the build. Where the project
publishes its own sums, the pinned sum agrees with them. Where it does not, the sum is the one of the file as it was first downloaded.

| What | Where | The sum agrees with |
|---|---|---|
| zlib 1.4 | `desktop/win/build_client_win.sh` | zlib.net (SHA-256 on the download page) |
| libpng 1.6.59 | `build_client_win.sh`, `desktop/mac/build_deps_mac.sh` | first download; SourceForge's SHA-1 and MD5 agree |
| curl 8.23.0 | `deps.sh`, for `build_client_win.sh` and `build_client_linux.sh` | `curl-8.23.0.tar.xz.asc`, signed by Daniel Stenberg's key 27EDEAF22F3ABCEB50DB9A125CC908FDB71E12C2 |
| libxml2 2.15.4 | `deps.sh`, for `build_client_win.sh` and `build_client_linux.sh` | download.gnome.org `libxml2-2.15.4.sha256sum` |
| FreeType 2.15.0 | `deps.sh`, for `build_client_win.sh` and `build_client_linux.sh`; `build_deps_mac.sh` | first download; download.savannah.gnu.org and SourceForge give the same bytes (the `.sig` was not checked against a key) |
| WebView2 SDK 1.0.4314.35 | `build_client_win.sh` | the SHA-512 of nuget.org's catalog entry |
| SDL2, SDL3 and their _image and _mixer, mingw devel archives | `build_client_win.sh` | the digests of the GitHub release assets |
| SDL3, SDL3_image, SDL3_mixer sources | `build_deps_mac.sh`, `web/docker/sdl3.Dockerfile` | the commit of each release tag |
| libdecor 0.2.2 source (headers only, Ubuntu 20.04) | `web/docker/sdl3.Dockerfile` | the commit of the release tag |
| Khronos GLES and KHR headers | `build_deps_mac.sh` | first download, from one commit of each registry |
| Electron v42.0.0 darwin-arm64 and darwin-x64 (ANGLE) | `build_deps_mac.sh` | the release's `SHASUMS256.txt` |
| ANGLE's LICENSE | `build_deps_mac.sh` | first download, from one commit |
| appimagetool 1.9.1, type2-runtime 20251108 | `build_appimage.sh` | the digests of the GitHub release assets |
| jsign 7.6 | `desktop-release.yml` | the digest of the GitHub release asset; the same bytes as on Maven Central |
| ubuntu:22.04, the base of aa-build | `web/docker/build.Dockerfile` | the digest of the image index on Docker Hub (the Dockerfile says how to move it) |
| ubuntu:20.04, the base of aa-build-focal | `desktop-release.yml` (`BASE` of `web/docker/build.Dockerfile`) | the digest of the image index on Docker Hub |

A new version needs its new sum in the script, from the same source. `build_client_win.sh` and `build_client_linux.sh` (with a volume at `/out`) rebuild a library when its version changes.

Limits: the NSIS uninstaller is written at install time, so it is not Authenticode signed (the installer is). macOS: `desktop/mac/README.md`.

## Tests

- `src/test/gDesktopNet_test.cpp`: the offline decision, the OS's errors, the test override, the watcher's timing, and one real lookup
  (`RC_EXPECT_NET=offline` in a container with `--network none` makes it a check of the offline answer).
- `web/page/tests/offline.test.ts`: the page's `_net`, what works offline, the platform's next try.
- `src/test/gDesktopUpdate_test.cpp`: the manifest and each refusal, with signatures made in the test.
  Also the settings for the check at the start, the rejoin file (format, once, one release, age), and the download callback with PLAY NOW.
  Also the list of a staged release's files and the launcher's check of it (the C SHA-256 against the game's), and the state's writers
  (two threads, and the lock that the launcher takes).
- `desktop/launcher/test/launcher_test.sh`: the launcher with a fake game (`fake_game.c`) in scratch installs, on Linux or in Git Bash on
  Windows: the swap, the check of the staged files, the rollback, the commit after the game changed the state, the wait for the game
  that quits, and a start after a crash at each step of a swap and of a rollback (a test build, `-DGUPD_LAUNCHER_TEST`, stops at the
  step that `RETROCYCLES_LAUNCHER_CRASH` names). How to build both: the script's head.
- For a test of the whole flow, build a test client (`TEST_BUILD=1`) with `UPDATE_KEYS_FILE` pointing at a throwaway key list, serve the channel files from a local HTTP server (`RETROCYCLES_UPDATE_URL`, http on 127.0.0.1 only) and use scratch folders. Keys stay out of the repo.
