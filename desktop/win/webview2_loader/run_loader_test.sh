#!/bin/bash
# Runs the loader's tests on the Windows host from Git Bash. Nothing shows on screen. <folder> holds what build_loader_test.sh built.
#   run_loader_test.sh <folder> [runs, default 3]
dir=$(cd "$1" && pwd); runs=${2:-3}
win() { cygpath -w "$1"; }
fail=0
check() { if [ "$2" = 0 ]; then echo "PASS $1"; else echo "FAIL $1"; fail=1; fi; }
ARGS='--remote-debugging-port=19377 --host-resolver-rules="MAP * ~NOTFOUND, EXCLUDE localhost, EXCLUDE 127.0.0.1"'

# the plain path, with a planted WebView2Loader.dll beside the exe and in the working folder
rm -rf "$dir/plain" && mkdir -p "$dir/plain"
cp "$dir/loader_test.exe" "$dir/plain/"
cp "$dir/fake_loader.dll" "$dir/plain/WebView2Loader.dll"
for i in $(seq 1 "$runs"); do
  (cd "$dir/plain" && ./loader_test.exe real "$(win "$dir/plain/data$i")") | tee "$dir/plain/run$i.txt"
  check "real run $i" "${PIPESTATUS[0]}"
  grep -q "composition controller hr=0x00000000 ok" "$dir/plain/run$i.txt"; check "composition controller $i" $?
  grep -q "WebView2Loader.dll in this process: no" "$dir/plain/run$i.txt"; check "no loader DLL in the process $i" $?
done
[ ! -e "$dir/plain/WebView2Loader.dll.loaded" ]; check "the planted DLL was not loaded" $?
(cd "$dir/plain" && ./loader_test.exe plant-control); check "control: that DLL can be loaded and says so" $?
[ -e "$dir/plain/WebView2Loader.dll.loaded" ]; check "control: it left its mark" $?

# the arguments, through the options
for i in $(seq 1 "$runs"); do
  (cd "$dir/plain" && WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS="$ARGS" ./loader_test.exe real "$(win "$dir/plain/argd$i")" 19377 8 > "$dir/plain/args$i.txt" 2>&1 &
   sleep 6
   powershell -NoProfile -Command "(Get-CimInstance Win32_Process -Filter \"Name='msedgewebview2.exe'\" | Where-Object { \$_.CommandLine -like '*argd$i*' -and \$_.CommandLine -like '*host-resolver-rules*' } | Measure-Object).Count" > "$dir/plain/procs$i.txt"
   wait)
  cat "$dir/plain/args$i.txt"
  grep -q "options: from the variable" "$dir/plain/args$i.txt"; check "options used $i" $?
  grep -q '"Browser"' "$dir/plain/args$i.txt"; check "debug port answers $i" $?
  [ "$(tr -d '\r\n' < "$dir/plain/procs$i.txt")" != 0 ]; check "the browser process has --host-resolver-rules $i" $?
done

# a release build ignores the variable: no options, no debug port, no browser process with the arguments
cp "$dir/loader_test_release.exe" "$dir/plain/"
(cd "$dir/plain" && WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS="$ARGS" ./loader_test_release.exe real "$(win "$dir/plain/reld")" 19377 8 > "$dir/plain/release.txt" 2>&1 &
 sleep 6
 powershell -NoProfile -Command "(Get-CimInstance Win32_Process -Filter \"Name='msedgewebview2.exe'\" | Where-Object { \$_.CommandLine -like '*reld*' -and \$_.CommandLine -like '*host-resolver-rules*' } | Measure-Object).Count" > "$dir/plain/relprocs.txt"
 wait)
cat "$dir/plain/release.txt"
grep -q "composition controller hr=0x00000000 ok" "$dir/plain/release.txt"; check "release build: composition controller" $?
grep -q "options: none" "$dir/plain/release.txt"; check "release build: no options from the variable" $?
grep -q "debug port 19377: NO ANSWER" "$dir/plain/release.txt"; check "release build: no debug port" $?
[ "$(tr -d '\r\n' < "$dir/plain/relprocs.txt")" = 0 ]; check "release build: no browser process has --host-resolver-rules" $?

# a PC without a good runtime
for c in none stale old junk noentry good; do
  d="$dir/sim-$c"; rm -rf "$d"; mkdir -p "$d/rt/157.0.4341.42/EBWebView/x64"
  [ "$c" = junk ] && echo "this is no DLL" > "$d/rt/157.0.4341.42/EBWebView/x64/EmbeddedBrowserWebView.dll"
  [ "$c" = noentry ] && cp "$dir/fake_loader.dll" "$d/rt/157.0.4341.42/EBWebView/x64/EmbeddedBrowserWebView.dll"
  "$dir/loader_test.exe" "sim-$c" "$(win "$d")"; check "sim-$c" $?
done
echo; [ $fail = 0 ] && echo "ALL PASS" || echo "SOME FAILED"
exit $fail
