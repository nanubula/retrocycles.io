#!/bin/bash
# Builds the loader's tests in the aa-win image. /w: this folder. /out: the volume with the WebView2 SDK (build_client_win.sh
# fetched it). /dist: where they go. /compat: desktop/win/compat.
# loader_test is built as a test build (AA_DESKTOP_TEST_BUILD): it reads WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS.
# loader_test_release is the same source as a release build: it must ignore the variable.
set -e
H=x86_64-w64-mingw32; D=/out/deps
update-alternatives --set $H-g++ /usr/bin/$H-g++-posix >/dev/null
update-alternatives --set $H-gcc /usr/bin/$H-gcc-posix >/dev/null
$H-g++ -O1 -std=gnu++17 -I/w -I/compat -I$D/webview2/build/native/include -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -DAA_DESKTOP_TEST_BUILD /w/loader_test.cpp -o /dist/loader_test.exe -static -lole32 -luuid -lwinhttp -ladvapi32
$H-g++ -O1 -std=gnu++17 -I/w -I/compat -I$D/webview2/build/native/include -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 /w/loader_test.cpp -o /dist/loader_test_release.exe -static -lole32 -luuid -lwinhttp -ladvapi32
$H-gcc -O1 -shared /w/fake_loader.c -o /dist/fake_loader.dll -static-libgcc
$H-gcc -O1 -shared /w/stub_runtime.c -o /dist/stub_runtime.dll -static-libgcc
ls -la /dist
