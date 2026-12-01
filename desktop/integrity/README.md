# Client integrity

**Status: not in use yet.** Everything is off by default: a room runs it only when its operator sets it to `attested` (official builds only) or `tagged` (everyone plays, and the room logs what it found), and the platform answers nothing until client integrity is on there.

The client answers nothing unless the platform signed the hello for the address the client connected to. So the client signs, registers and runs nothing on an open room, on a server that the platform does not list for this check, or on a server that forwards a real room's messages. The platform can list a community server: see "A community server".

## What it stops

| Layer | What it proves | What it does not stop |
|---|---|---|
| L2 release key | The client holds this release's key. It is a release label and a version gate. | Anyone who tries: the key can be read from memory in minutes. |
| L3 challenges | The code and read-only data in memory match the official release. | A client that patches the fixed function to read an untouched copy. A program outside the client that presses keys. |
| Install key | One install can be revoked. | A player who registers a new install, up to the rate limits. Bans on the global ID must cover this. |

Cheat detection is the job of the server (L1). These checks only force a cheat to run outside the client.

## How it runs

1. A player joins a room that checks clients. The room sends `integrity_hello` (message 384): its own nonce and session, new for this connection, and the part that the platform signed ahead of time: the room id, the room's addresses and an expiry.
2. The client checks the platform's signature, that the address it connected to is in the hello, and the expiry. If one check fails, the client sends nothing, makes no install key and registers nothing.
3. The client answers with `integrity_answer` (385): its release id, its system, the address it connected to, a signature with the release key, its install id and a signature with the install key. Both signatures cover the address. A stock client ignores message 384, sends nothing, and the room removes it after 15 seconds.
4. The room checks that the address is one of its own, and it checks the signatures with the platform's release list. It asks the platform about the install.
5. The room makes random parameters: a nonce, image ranges and indices into the list of game state values. It asks the platform to sign them for this room, this session and 60 seconds, and it runs the fixed function itself over the official image. Then it sends `integrity_challenge` (386).
6. The client checks the signature, the room, the session, the expiry and replay, on the game thread. It runs the one fixed function on a thread of its own, and sends `integrity_result` (387).
7. The room compares. What a room does with a wrong answer is its operator's setting.
8. A room whose signed hello asks for it (`gINTEGRITY_HELLO_WANTS_INPUT`) also gets an input report (388) from the client about every 30 seconds: see "Input reports".

## The signed hello and the room's address

The platform signs a hello only for a room on its list of rooms that check clients, and only when the room has a UDP address on the platform. A server that is not on it gets no signed hello, so no client answers it.

### A community server

The platform's staff can list a moderated community server whose operator wants the official client only. It is off for every server until staff switch it on for that one. There the platform makes the nonce and the session, judges the answer and the results, and tells the server only "admit" or "refuse". The server passes the messages on and keeps nothing of them. A challenge there asks for no game state value, and its result never removes a player.

| What a hostile server tries | What happens |
|---|---|
| It sends its own hello, with no signature or its own key | The client stays silent: `bad signature` |
| It forwards a real room's hello to a player who connected to it | The client stays silent: `wrong address`. The hostile server gets no signature, and the install stays unregistered |
| A client signed for the forwarding server's address (a changed client), and that server gives the answer to the real room | The room refuses it: `connected through another address`. With the address text changed: `bad signature` |
| It sends challenges to a client with no hello | The client ignores them, and sends no refusal |
| It sends many hellos | The client looks at 4 on one connection, about 0.2 ms each. It answers one |

**What this does not stop.** A cheat on the player's own computer or router can redirect the room's real address to another server, so the client sees the real address. This is the case in which the player holds the release key anyway. The fix protects other players from a server, and it does not replace L1. A hello that leaked stays good at its own address until its expiry: 24 hours after a room leaves the list, or after its address goes to someone else. Rooms on the platform's list are trusted to run the check.

### The address the client compares

The client compares text: the address it connected to, as `a.b.c.d:port`, with the addresses in the hello. The game is IPv4 only. The platform signs the room's UDP address. A host name there goes through DNS at signing time, at most 4 addresses.

| How a player reaches the room | Result |
|---|---|
| The room's UDP address on the platform, directly, or through a VPN that sends all traffic | Works |
| A NAT or Docker port map, with the public address and port as the room's UDP address | Works: only what the client sees counts |
| A host name as the UDP address, a player who types the same name | Works while the player's DNS and the platform's DNS agree. The room renews once an hour. A name that points to other addresses by region fails for some players |
| A room's LAN address, or `127.0.0.1` on the room's own computer, when the UDP address is the public one | **Fails closed** |
| A second public address of a host, with only the first as the UDP address | **Fails closed** |
| A UDP forwarder or game tunnel with an address of its own | **Fails closed**: to the client it is the same as a forwarding server |

In a failed case the client stays silent. The room removes it from an `attested` room after 15 seconds, and tags it in a `tagged` room. The message tells the player to set the clock and to join from the server list.

**A room with no UDP address on the platform gets no signed hello at all.** That includes a room whose host had no public address at start. An `attested` room then removes every player, and a `tagged` room tags them. Check each tournament room's UDP address on the platform before you turn the check on.

### When the platform is down

The room gets its signed hello from the platform ahead of time, not for each player. A hello lasts 24 hours, so a short outage of the platform changes nothing for the client. A room that has no good signed hello sends none, and the client cannot be checked there.

The rule that a client answers only a platform-signed hello has no exception.

### A player's clock

The client compares each expiry with its own clock, with 9 minutes of slack. There is no check for a clock that is slow: a slow clock passes.

| Check | Clock may be fast by | What the player sees past that |
|---|---|---|
| Hello | About 23 hours (24 hours less what the room has held it, up to 1 hour; less during an outage), plus 9 minutes | A line about the clock in the console. The client stays silent, and the room removes it after 15 seconds |
| Challenge | 10 minutes: 60 seconds of life and 9 minutes of slack | The same line. Each refusal is a strike, as a cheat could say the same. Three strikes remove the player, with a message that says to set the clock |

So the real limit is 10 minutes fast. Windows and Linux keep the clock within seconds when time sync is on.

**A wider slack does not make a captured challenge good again.** The platform still signs a challenge for 60 seconds. The client remembers each challenge it answered until the client exits, also across reconnects. When the memory of 1024 is full, the oldest expiry leaves it, and every challenge with that expiry or an older one counts as seen. So the memory does not depend on the slack or on the clock. On the room's side nothing depends on the slack: a result fits only an open challenge of this connection, and it is good once. After the client restarts its memory is empty: a challenge can get one more answer inside its window, but only from the address in a good hello, and it reads only the public image and the player's own state.

The same slack applies to a hello: it stays good 9 minutes past its expiry for a client with a correct clock.

## What a challenge can ask for

**The client runs nothing that comes over the network**. There are no programs and no VM. A challenge holds parameters only: a nonce, a short list of image ranges (offset and length, from the start of the view), and indices into the fixed list of state values. The client has one fixed function, `gIntegrityRunCheck` in `gIntegrityProtocol.cpp`: it hashes those ranges with the nonce, reads those values, and replies. The room runs the same function over the official image.

A challenge can name two things, and it has no way to name an address.

- **The image view** (`gIntegrityImage.h`): the code and the read-only data of the executable, as one row of bytes. On Windows these are the executable sections and `.rdata`. On Linux they are the loaded segments that are not writable. No heap, no stack, no writable data, no libraries. The release key is in writable data, so no challenge can reach it.
- **The state list** (`gIntegrityState.h`): the player's own cycle (position, direction, speed, rubber, brakes) and six settings that the server sends to every client. The game thread copies these values before the worker thread starts.

The parser refuses each challenge over a limit, before any signature check: at most 16 ranges, at most 16 MiB in all, no empty range, at most 16 values, each one on the list. So a challenge cannot make the client do unbounded work. A range outside the view gives a fault with no hash and no values, and the room counts it as a wrong answer.

**What weakens, and what does not.** A fixed function is a slightly easier hook target than random programs: a cheat knows where the one function is, and what it reads. Random ranges and the sweep still reach every byte, so one changed byte still gives a wrong answer. A client patched to read an untouched copy beat both designs. What the change gives: the client has no interpreter to attack, and a leaked challenge key can only ask for a hash of the public image and the player's own state.

## Shuffle seed of a release

Each release has a shuffle seed: 32 random looking bytes that the release flow makes for that release and publishes with it, as the file
`desktop.N-shuffle-seed.txt` on the GitHub release (one line, 64 lowercase hex digits) and on the platform's release list. The seed is no
secret once the release is out, and nobody can know it before: the flow derives it from the release key's secret and the release id
(`desktop/release/shuffle.py seed`).

What the seed changes, from release to release:

| What | How | Where |
|---|---|---|
| The fixed function's hash | BLAKE2b with a key from the seed, and the place of each range before or after its bytes | `gIntegrityMixFromSeed` in `gIntegrityProtocol.cpp` |
| The order of the state list | A challenge's value index names another value of `gIntegrityState.h` in each release | the same |
| The values in an answer | Each one goes out under a mask from the seed | the same |
| The layout of `gIntegrityCheckRun` | The order of its members | `gIntegrityShuffle.inc`, written by `shuffle.py inc` |
| The order of the game's own code | With `SHUFFLE_LINK=1`: the members of the game's libraries are linked in an order from the seed. The Windows and Linux releases have it; the macOS release does not | `shuffle.py link`, in the build scripts |

The seed goes into the build as `src/tron/gIntegrityShuffle.inc`. The source has an empty one: a build from source has the identity (the
hash without a key, the list in its own order, no masks), the same as before seeds. The seed is in read-only data, so it is also part of the
image view. A room computes the same from the seed on the release list, so it needs no other data.

**To rebuild a release exactly**, take its seed file and give it to the build script: `BUILD_SHUFFLE_SEED=<file>` (and `SHUFFLE_LINK=1` for a Windows or
Linux release) for `build_client_win.sh`, `build_client_linux.sh` or `build_client_mac.sh`. Only the release key is not in the published
files: it is data in writable memory, and it is not part of the image view. There is no secret build setting and no obfuscation.

**What it does not do.** A seed changes how each release answers and where its code is. It does not hide anything: the seed is public, and a
client patched to read an untouched copy of its own release still answers right. It makes each bypass work for one release only, so that a
release made a few hours before an event needs new work.

## Input reports

A room whose signed hello has the flag `gINTEGRITY_HELLO_WANTS_INPUT` gets, about every 30 seconds, one report (388) from the desktop client:

- how many presses of the player's own turn and brake keys (the keys bound to `CYCLE_TURN_LEFT`, `CYCLE_TURN_RIGHT`, `CYCLE_BRAKE`,
  `CYCLE_BRAKE_TOGGLE`) came in that time, by where the system says each press came from: a keyboard device, a program (injected), the
  system, or unknown;
- how long these keys were held, counted in 8 bins (under 15, 30, 50, 80, 120, 200, 400 ms, longer).

Nothing else: not which key, no other keys, no text, no chat, no mouse, no other program, no window. The report is signed with the install
key over the room's id, the connection's session and the report's number, so it fits one room and one connection. The client counts only on
a connection with a good signed hello that asks for reports, and forgets the counts when the connection ends. Nothing goes to a file.

Where the origin comes from: on Windows, `GetCurrentInputMessageSource` while the game takes each keyboard message from its own window's queue
(`src/render/rKeyOrigin.cpp`). This is no keyboard hook: it sees only the messages that come to the game's window. SDL3 has no such mark of its
own. The key events come from SDL's raw keyboard (raw input for the foreground only, for exact key times; setting `RAW_KEYBOARD`), and each is
paired with the waiting message of the same key and direction (`src/render/rKeyOriginPairs`); an event with no message is "unknown". Linux and
macOS give no mark: their reports say "unknown" for every press, with `system` 0. The client does not use the keyboard device id that raw
input gives.

What it can tell: a program that sends keys with `SendInput` or a like call, the usual way of simple key bots and of macro tools. What it cannot
tell: a driver, a hardware device or a second computer that types like a keyboard. Remote desktop, on-screen keyboards and key remapping tools
can make presses "injected" or "system" for a person too, so a report is a note for the people who look, and never a reason to remove anyone by
itself.

## Which file goes where

The client's part is in this source: `src/tron/gIntegrityImage`, `gIntegrityProtocol` (with the fixed function), `gIntegrityNet`,
`gIntegrityState`, `gIntegrityClient` and `gIntegrityInput`, `src/render/rKeyOrigin`, the empty key files `gIntegrityReleaseKey.inc` and
`gIntegrityKeys.inc`, the empty `gIntegrityShuffle.inc`,
`src/test/gIntegrity_test.cpp`, this folder, the release scripts in `desktop/release/`, and section 8 of `platform-contract/README.md`
with its test vectors. The room's side and the platform's side are not in this source. A server built from it has the message numbers without a handler, so it ignores them.

The test environment variables `RETROCYCLES_INTEGRITY_LOG` and `RETROCYCLES_INTEGRITY_DUMP` in `gIntegrityClient.cpp` work only in a test
build (`AA_DESKTOP_TEST_BUILD`, `TEST_BUILD=1` of the build scripts). A release build ignores them. `RETROCYCLES_INTEGRITY_DUMP` writes the
image view, which a challenge can read anyway. `RETROCYCLES_INTEGRITY_LOG` writes each hello and challenge, the release id and the install id:
never the install key.

## Release flow

`desktop-release.yml` does this. Each step logs a clear line and goes on if its secret is absent.

| Step | Script | Secret | Without it |
|---|---|---|---|
| Release key as data | `l2_release_key.sh` | `DESKTOP_L2_RELEASE_KEY` | `L2 RELEASE KEY SKIPPED`: no key in the build |
| Challenge key list | `embed_integrity_keys.py` with `challenge-keys.txt` | none (public keys) | An empty list refuses every challenge |
| Shuffle seed | `shuffle.py seed`, then `BUILD_SHUFFLE_SEED` of the build scripts | `DESKTOP_L2_RELEASE_KEY` (or `DESKTOP_SHUFFLE_SEED`) | `SHUFFLE SEED SKIPPED`: the identity |
| Code image for the servers | `record_image.sh` | none | Always runs |
| Release list on the platform, with the shuffle seed | `publish_integrity.py` | `DESKTOP_INTEGRITY_URL`, `DESKTOP_INTEGRITY_ADMIN_KEY` | `INTEGRITY PUBLISH SKIPPED` |

Each release gets its own key, derived from the one secret. Only keys are secret. There are no secret build settings and no obfuscation.

The image of a release goes on its GitHub release (`desktop.N-<system>.image`), and the platform keeps a copy. A room reads the image from its own folder, else it fetches it from the platform. The file must have the hash on the release list. Without the file the room still checks L2 and flags the client: it sends no challenges.

## Keys

| Key | Where | Secret? |
|---|---|---|
| Release key | In each build, in writable data | Only until someone reads it |
| Challenge key | On the platform only. Its public key is in `desktop/release/challenge-keys.txt` | Yes |
| Install key | `integrity_install.txt` in the player's own var folder, made at the first room that sends a good signed hello with the flag that asks for an install id (`gINTEGRITY_HELLO_WANTS_INSTALL`), not at install. The file can be read by the player only (0600 on Linux and macOS) | It identifies an install, and can be revoked |

The challenge key also signs the hellos, with a domain string of its own, so that the bytes of one never fit the other. The platform removes an install that it has not seen for 365 days. A revoked install keeps its key and revocation, so that the key cannot come back as new, and loses its account, global id and reason. The client says its key again every 30 days, so a player who returns after a year gets the same id, with no new key.

Make keys with `integrity_tool newkey`. Keep them out of the repository.


## Tests

- `src/test/gIntegrity_test.cpp`: each refusal of the client, the formats, the fixed function, the shuffle (with a known answer for a fixed seed:
  order `060f09020007050c0b0e080d0104030a`, hash `02b1373e...91c997`, which `shuffle.py order` also gives for the order), input reports.
- `fuzz/run_fuzz.sh <seconds> <folder>`: libFuzzer, ASan and UBSan on the challenge parser, the other formats, the fixed function and the image reader.
- `integrity_tool bench <file>`: times the fixed function on this PC.
