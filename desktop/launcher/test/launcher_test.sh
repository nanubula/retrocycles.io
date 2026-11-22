#!/bin/bash
# The launcher's swap, trial, commit and rollback, and what a start after a crash at each step does (desktop/release/README.md). With a
# fake game (fake_game.c) in scratch installs. Linux, or Git Bash on Windows with both built for Windows.
#   launcher_test.sh <launcher built with -DGUPD_LAUNCHER_TEST> <fake game>
# Build both, from the repository root:
#   Linux:   gcc -O2 -std=gnu11 -Wall -Wextra -Isrc/tron -DGUPD_LAUNCHER_TEST -o /tmp/launcher desktop/launcher/launcher.c \
#              src/tron/gDesktopUpdateState.c src/tron/gDesktopUpdateDisk.c src/tron/gDesktopLink.c
#            gcc -O2 -o /tmp/fake_game desktop/launcher/test/fake_game.c
#   Windows: the same with x86_64-w64-mingw32-gcc, -municode -mwindows for the launcher and -mwindows for the fake game, names *.exe
# The test build stops at a step when RETROCYCLES_LAUNCHER_CRASH names it (CrashPoint in launcher.c), with exit code 99.
set -u
LAUNCHER=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
GAME=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
EXE=""
case "$LAUNCHER" in *.exe) EXE=.exe ;; esac
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
pass=0
fail=0
R=""

# check <what> <command...>
check() {
  local what=$1
  shift
  if "$@"; then
    pass=$((pass + 1))
  else
    fail=$((fail + 1))
    echo "FAIL: $what"
    [ -f "$R/update/launcher.log" ] && sed 's/^/    launcher.log: /' "$R/update/launcher.log"
    [ -f "$R/update/state.txt" ] && sed 's/^/    state.txt: /' "$R/update/state.txt"
    [ -f "$R/runs.txt" ] && sed 's/^/    runs.txt: /' "$R/runs.txt"
  fi
}
app_is() { [ "$(head -n 1 "$R/app/release.txt" 2> /dev/null | tr -d '\r')" = "desktop.$1" ]; }
no_app() { [ ! -d "$R/app" ]; }
state_has() { grep -qx "$1" "$R/update/state.txt"; }
state_lacks() { ! grep -q "^$1 " "$R/update/state.txt"; }
logged() { grep -qF "$1" "$R/update/launcher.log"; }
ran() { [ "$(grep -cx "game desktop.$1" "$R/runs.txt" 2> /dev/null)" = "$2" ]; }
no_dir() { [ ! -e "$R/$1" ]; }
is_dir() { [ -d "$R/$1" ]; }
same() { [ "$1" = "$2" ]; }

# fresh <name>: an empty install with the launcher in its root
fresh() {
  R=$WORK/$1
  mkdir -p "$R/update" "$R/versions"
  cp "$LAUNCHER" "$R/launcher$EXE"
}
# release <N> <folder under the root> <behave.txt lines...>
release() {
  local n=$1 d=$R/$2
  shift 2
  mkdir -p "$d/data"
  printf 'desktop.%s\ntest\n' "$n" > "$d/release.txt"
  cp "$GAME" "$d/armagetronad$EXE"
  printf 'data of desktop.%s\n' "$n" > "$d/data/a.txt"
  head -c 300000 /dev/urandom > "$d/data/big.bin"
  printf '%s\n' "$@" > "$d/behave.txt"
}
# list <N> <folder under the root>: update/pending.files, as the game writes it from the manifest (gDesktopUpdateDisk.h)
list() {
  local n=$1 d=$R/$2
  {
    printf 'desktop.%s\n' "$n"
    (cd "$d" && find . -type f | sed 's#^\./##' | LC_ALL=C sort | while read -r p; do
      printf '%s %s %s\n' "$(sha256sum "$p" | cut -d' ' -f1)" "$(stat -c %s "$p")" "$p"
    done)
  } > "$R/update/pending.files"
}
state() { printf '%s\n' "$@" > "$R/update/state.txt"; }
# run [VAR=value...]: one start of the launcher; its exit code in $code
run() {
  (cd "$R" && env RETROCYCLES_LAUNCHER_TIMEOUT=10 "$@" "./launcher$EXE")
  code=$?
}
# a staged release 5 over an installed 4, both of which start
staged() {
  fresh "$1"
  release 4 app started
  release 5 versions/desktop.5 started
  list 5 versions/desktop.5
  state "pending 5" "highest 5"
}
# release 5 on trial over 4, and 5 fails at its start
on_trial() {
  fresh "$1"
  release 5 app "exit 3"
  release 4 versions/desktop.4 started
  state "trying 5" "trying_from 4" "attempts 1" "highest 5"
}

echo "-- a whole staged release is swapped in and kept"
staged whole
run
check "whole: desktop.5 in app" app_is 5
check "whole: desktop.5 ran" ran 5 1
check "whole: desktop.4 kept as the one before" state_has "previous 4"
check "whole: nothing on trial" state_lacks trying
check "whole: desktop.4 in versions" is_dir versions/desktop.4
check "whole: the list is gone" no_dir update/pending.files

echo "-- a power cut after \"pending 5\" left a file of zeros: refused, the old release starts"
staged zeros
head -c 300000 /dev/zero > "$R/versions/desktop.5/data/big.bin"
run
check "zeros: desktop.4 in app" app_is 4
check "zeros: desktop.4 ran" ran 4 1
check "zeros: desktop.5 never ran" ran 5 0
check "zeros: desktop.5 removed" no_dir versions/desktop.5
check "zeros: nothing pending" state_lacks pending
check "zeros: the reason is logged" logged "desktop.5 is not whole (wrong hash: data/big.bin)"
check "zeros: the list is gone" no_dir update/pending.files

echo "-- a file cut short, a missing file, no list, a list of another release, a list cut short"
staged short
head -c 1000 /dev/urandom > "$R/versions/desktop.5/data/big.bin"
run
check "short: refused" logged "desktop.5 is not whole (wrong size: data/big.bin)"
check "short: desktop.4 in app" app_is 4
staged missing
rm "$R/versions/desktop.5/data/a.txt"
run
check "missing: refused" logged "desktop.5 is not whole (missing file: data/a.txt)"
check "missing: desktop.4 in app" app_is 4
staged nolist
rm "$R/update/pending.files"
run
check "no list: refused" logged "desktop.5 is not whole (no list of its files)"
check "no list: desktop.4 in app" app_is 4
staged otherlist
sed -i 's/^desktop\.5$/desktop.6/' "$R/update/pending.files"
run
check "other list: refused" logged "desktop.5 is not whole (the list of its files is for another release)"
check "other list: desktop.4 in app" app_is 4
staged cutlist
head -c -1 "$R/update/pending.files" > "$R/cut" && mv "$R/cut" "$R/update/pending.files"
run
check "cut list: refused" logged "desktop.5 is not whole (a damaged list of its files)"
check "cut list: desktop.4 in app" app_is 4
staged unsafe
printf '%s 1 ../x\n' "$(printf '%064d' 0)" >> "$R/update/pending.files"
run
check "unsafe name: refused" logged "desktop.5 is not whole (an unsafe name in the list of its files)"

echo "-- a crash after the state says trying 5, before the swap: the next start finishes the swap"
staged swapsaved
run RETROCYCLES_LAUNCHER_CRASH=swap-saved
check "swap-saved: stopped there" same "$code" 99
check "swap-saved: desktop.4 still in app" app_is 4
check "swap-saved: trying 5 on the disk" state_has "trying 5"
run
check "swap-saved: desktop.5 in app after the next start" app_is 5
check "swap-saved: kept" state_has "previous 4"

echo "-- a crash between the two renames of the swap: the next start puts desktop.5 in app"
staged swaphalf
run RETROCYCLES_LAUNCHER_CRASH=swap-half
check "swap-half: stopped there" same "$code" 99
check "swap-half: no app" no_app
run
check "swap-half: desktop.5 in app after the next start" app_is 5
check "swap-half: kept" state_has "previous 4"

echo "-- a crash after the rollback's state, before its swap: the next start goes on back to desktop.4"
on_trial rbsaved
run RETROCYCLES_LAUNCHER_CRASH=rollback-saved
check "rollback-saved: stopped there" same "$code" 99
check "rollback-saved: desktop.5 is bad on the disk before any rename" state_has "bad 5"
check "rollback-saved: desktop.5 still in app" app_is 5
run
check "rollback-saved: desktop.4 in app" app_is 4
check "rollback-saved: desktop.4 ran" ran 4 1
check "rollback-saved: desktop.5 ran once only" ran 5 1
check "rollback-saved: the notice" state_has "rolled_back 5"
check "rollback-saved: nothing on trial" state_lacks trying
check "rollback-saved: desktop.5 removed" no_dir versions/desktop.5

echo "-- a crash between the two renames of the rollback: the next start puts desktop.4 in app"
on_trial rbhalf
run RETROCYCLES_LAUNCHER_CRASH=swap-half
check "rollback half: stopped there" same "$code" 99
check "rollback half: no app" no_app
run
check "rollback half: desktop.4 in app" app_is 4
check "rollback half: desktop.4 ran" ran 4 1
check "rollback half: desktop.5 ran once only" ran 5 1
check "rollback half: bad" state_has "bad 5"
check "rollback half: the notice" state_has "rolled_back 5"

echo "-- a crash after the rollback's swap, before its last state: the next start does not swap desktop.5 in again"
on_trial rbswapped
run RETROCYCLES_LAUNCHER_CRASH=rollback-swapped
check "rollback-swapped: stopped there" same "$code" 99
check "rollback-swapped: desktop.4 in app" app_is 4
run
check "rollback-swapped: desktop.4 still in app" app_is 4
check "rollback-swapped: desktop.4 ran" ran 4 1
check "rollback-swapped: desktop.5 ran once only" ran 5 1
check "rollback-swapped: the notice" state_has "rolled_back 5"
check "rollback-swapped: nothing on trial" state_lacks trying
check "rollback-swapped: desktop.5 removed" no_dir versions/desktop.5

echo "-- a rollback with no crash"
on_trial rb
run
check "rollback: desktop.4 in app" app_is 4
check "rollback: desktop.5 then desktop.4 ran" ran 4 1
check "rollback: bad" state_has "bad 5"
check "rollback: the notice" state_has "rolled_back 5"

echo "-- the game clears the rollback notice during the trial: the commit does not write it back"
fresh notice
release 4 app started
release 5 versions/desktop.5 clear_rolled_back started "sleep 300"
list 5 versions/desktop.5
state "pending 5" "highest 5" "rolled_back 3" "bad 3"
run
check "notice: desktop.5 kept" state_has "previous 4"
check "notice: the game's change stays" state_lacks rolled_back
check "notice: the bad list stays" state_has "bad 3"

echo "-- update and restart: the launcher waits for the game that quits, longer than the swap's own wait"
staged restart
# the old game runs from app/ (on Windows its open exe holds the folder) for 5 s; the swap alone gives up after 2 s + 3 s
(cd "$R/app" && FAKE_GAME_RUNS_MS=5000 "./armagetronad$EXE") &
old=$!
pid=$old
sleep 0.5
[ -r "/proc/$old/winpid" ] && pid=$(cat "/proc/$old/winpid")
run RETROCYCLES_RESTART_WAIT=2 RETROCYCLES_RESTART_PID=$pid
wait "$old" 2> /dev/null
check "restart: it waited" logged "waits for the game that quits (process $pid)"
check "restart: the old game ended, then desktop.5 started, and no other game" same "$(tr -d '\r' < "$R/runs.txt" | tr '\n' ' ')" "game desktop.4 ended desktop.4 game desktop.5 "
check "restart: desktop.5 in app" app_is 5

echo "-- update and restart: a game that does not quit in time: nothing starts"
staged restartlong
sleep 30 &
old=$!
pid=$old
[ -r "/proc/$old/winpid" ] && pid=$(cat "/proc/$old/winpid")
run RETROCYCLES_RESTART_WAIT=1 RETROCYCLES_RESTART_PID=$pid
kill "$old" 2> /dev/null
wait "$old" 2> /dev/null
check "restart long: logged" logged "the game that quits still runs after 4 s: nothing starts"
check "restart long: no game started" no_dir runs.txt
check "restart long: still pending" state_has "pending 5"
check "restart long: desktop.4 in app" app_is 4

echo "-- state writes leave no temporary files"
check "no temporary files" same "$(find "$WORK" -name '*.tmp' | wc -l | tr -d ' ')" 0

echo "launcher tests: $pass passed, $fail failed"
[ "$fail" = 0 ]
