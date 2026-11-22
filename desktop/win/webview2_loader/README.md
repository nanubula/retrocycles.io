# The WebView2 loader

`webview2_loader.hh` starts the installed WebView2 runtime from inside our exe. The package has no `WebView2Loader.dll`, and a planted one is never loaded.

**Source:** [webview/webview](https://github.com/webview/webview) commit `f244320ab0d82fdab98a094e02996fc26d0ffd0c`, MIT (`LICENSE`, also shipped beside the exe as `LICENSE-webview.txt`):
`core/include/webview/detail/platform/windows/webview2/loader.hh`, and the parts it needs of `detail/native_library.hh`, `detail/platform/windows/reg_key.hh` and `detail/platform/windows/version.hh`.

**Changes from upstream:**

- All in one file. Only what the loader uses is kept.
- The run-time search for `WebView2Loader.dll` and the macros for it are gone. There is no code path that loads it.
- The embedded (fixed-version) runtime path is gone: no `browser_dir` argument. Only the installed runtime is found.
- A runtime DLL with no `CreateWebViewEnvironmentWithOptionsInternal`, or one that does not load, returns a failure. Upstream returned success and the handler never ran.
- The runtime DLL stays loaded after the call. Upstream frees its handle while the runtime's call is still in progress.
- A registry entry whose DLL file is missing counts as no runtime.

**Limits:** it calls the runtime's undocumented `CreateWebViewEnvironmentWithOptionsInternal`. A runtime change can break it. Then the client plays with the classic menus. Preview channels and WebView2 registry policies are not read.

**Environment variables:** the loader reads none. `webview2_env_options.h` is ours: it reads `WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS` for test runs, and only in a test build (`AA_DESKTOP_TEST_BUILD`, from `TEST_BUILD=1` of `build_client_win.sh`). The runtime DLL and its browser processes read the variable too, with no options from us (runtime 157.0.4341.42). So a release build removes every `WEBVIEW2_*` variable from its own environment before the runtime starts: the variable can open a debug port.

**Tests, hidden, nothing on screen:** `build_loader_test.sh` builds into a folder you mount at `/dist`. `run_loader_test.sh <folder>` runs them on the Windows host. They touch only a temporary key under `HKCU\Software`, which they remove.

- `loader_test_release.exe`: the same source as a release build. With the variable set it starts the composition controller with no options, and no debug port opens.
- `loader_test.exe`: environment, Environment3, composition controller, with and without arguments, with a planted DLL beside it, and with no runtime, a stale entry, an old runtime, a broken DLL and a DLL with no entry point (`RegOverridePredefKey` in that process only).
- `fake_loader.c` and `stub_runtime.c`: a DLL with no entry point, and a runtime that refuses, fails or never answers, for the cases in which the client must end in the classic menus.
