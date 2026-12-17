/*
SPDX-License-Identifier: GPL-2.0-or-later

This file is part of the browser and platform additions to Armagetron Advanced.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

/* The browser's glue for gBrowser.cpp and gBrowserApi.cpp: everything that talks to
   Emscripten or the page's JS directly. The desktop client's counterpart is gBrowserDesktop.cpp. */

#include "gBrowser.h"
#include "gBrowserQuality.h"

#ifdef __EMSCRIPTEN__

#include "eTimer.h"
#include "gGame.h"
#include "gLook.h"
#include "nNetwork.h"
#include "rRender.h"
#ifdef AA_GLES2
#include "rGLES2.h"
#endif
#include "rScreen.h"
#include "rSDL.h"
#include "rSysdep.h"
#include "tConfiguration.h"
#include "tConsole.h"
#include "tDirectories.h"
#include "tSysTime.h"

#include <emscripten.h>

#include <cstdlib>
#include <fstream>
#include <string>

EM_JS_DEPS(gBrowserWasm, "$UTF8ToString");

// the one way into JS: Module.__aaEmit(type, jsonText), installed by aa_api.js
EM_JS(void, gBrowserEmitJs, (char const * type, char const * json), {
    if (typeof Module !== "undefined" && typeof Module.__aaEmit === "function")
        Module.__aaEmit(UTF8ToString(type), UTF8ToString(json));
});

void gBrowserHostEmit( char const * type, std::string const & json )
{
    gBrowserEmitJs( type, json.c_str() );
}

double gBrowserHostNow()
{
    return emscripten_get_now();
}

static void BrowserLog( std::string const & line )
{
    gBrowserLog( line );
}

namespace
{

//! the page's "#ws://host:port" fragment
std::string BrowserUrlFromLocation()
{
    char * hash = static_cast< char * >( EM_ASM_PTR({
        if (typeof location === "undefined" || !location.hash)
            return 0;
        return stringToNewUTF8(location.hash.substring(1));
    }) );

    if ( !hash )
        return std::string();

    std::string url( hash );
    free( hash );

    // a server only: the page's own anchors (#match-..., #watch-...) are no server
    if ( url.compare( 0, 5, "ws://" ) != 0 && url.compare( 0, 6, "wss://" ) != 0 )
        return std::string();

    return url;
}

}

//! seconds between two status lines
static REAL const sg_browserStatusInterval = 5;

//! frames that reached the buffer swap since the last status line
static int sg_browserSwaps = 0;
static void BrowserCountSwap()
{
    ++sg_browserSwaps;
}
static rPerFrameTask sg_browserSwapTask( &BrowserCountSwap );

/* Hidden tab: requestAnimationFrame stops, so the frame callback would not
   run and the connection would time out. The page side (BrowserInstallVisibility
   below) starts a timer while document.hidden and calls aa_background_tick()
   from it: a full frame without rendering (sr_glOut off; the game already
   knows how to run blind, it is the native "window deactivated" path minus
   the texture unload). Timers of a hidden tab are throttled to 1 Hz on the
   main thread and, after a few minutes, to one per minute; a Worker's are
   not, so the ticks come from a Worker when the browser has one and from
   setInterval otherwise. */
static bool sg_browserHidden = false;
static int sg_browserBackgroundTicks = 0;
static int sg_browserBackgroundTicksTotal = 0;
static double sg_browserHiddenSince = 0;

void BrowserVisibility( bool hidden )
{
    if ( hidden == sg_browserHidden )
        return;
    sg_browserHidden = hidden;
    // the background ticks are no measure of the frame time or the ping, and the return is a break in the clock
    se_ClientHidden( hidden );
    if ( hidden )
    {
        sg_browserHiddenSince = tRealSysTimeFloat();
        sg_browserBackgroundTicksTotal = 0;
        sr_glOut = false;
        BrowserLog( "visibility hidden, ticking from a timer without rendering." );
    }
    else
    {
        sr_glOut = true;
        BrowserLog( "visibility visible after " + std::to_string( tRealSysTimeFloat() - sg_browserHiddenSince )
                    + " s, " + std::to_string( sg_browserBackgroundTicksTotal ) + " background ticks." );
    }
}

// installs the visibilitychange handler and the background ticker on the page
EM_JS(void, BrowserInstallVisibility, (), {
    if (typeof document === "undefined")
        return;
    var ticker = null;
    var interval = 100; // ms between background ticks: 10 simulation steps per second
    function tick() {
        if (document.hidden)
            Module["_aa_background_tick"]();
    }
    function start() {
        if (ticker)
            return;
        try {
            var source = "setInterval(function(){postMessage(0)}," + interval + ")";
            var worker = new Worker(URL.createObjectURL(new Blob([source], { type: "text/javascript" })));
            worker.onmessage = tick;
            ticker = { stop: function() { worker.terminate(); } };
        } catch (e) {
            var id = setInterval(tick, interval);
            ticker = { stop: function() { clearInterval(id); } };
        }
    }
    function stop() {
        if (ticker)
            ticker.stop();
        ticker = null;
    }
    document.addEventListener("visibilitychange", function() {
        var hidden = document.hidden ? 1 : 0;
        if (hidden)
            start();
        else
            stop();
        Module["_aa_visibility"](hidden);
    });
    if (document.hidden) {
        start();
        Module["_aa_visibility"](1);
    }
});

//! one status line every few seconds, from the animation frame callback:
//! what the harness uses to see that the game state arrived and how fast
//! frames come
void BrowserStatus()
{
    static double next = 0;
    static double last = 0;
    static int frames = 0;
    ++frames;

    double const now = tRealSysTimeFloat();
    if ( now < next )
        return;
    next = now + sg_browserStatusInterval;

    std::string line = "status netstate=" + std::to_string( static_cast< int >( sn_GetNetState() ) );
    if ( se_mainGameTimer )
    {
        line += " gametime=" + std::to_string( se_GameTime() );
        line += " fps=" + std::to_string( se_mainGameTimer->FPS() );
        line += " synced=" + std::to_string( se_mainGameTimer->IsSynced() ? 1 : 0 );
    }
    else
    {
        line += " gametime=none";
    }
    if ( sn_GetNetState() == nCLIENT )
        line += " ping=" + std::to_string( sn_Connections[0].ping.GetPing() * 1000 ) + "ms";

    // animation frames since the last line and their average wall clock
    // duration (the number the FPS() sample above only approximates), and how
    // many of them rendered
    if ( last > 0 && frames > 0 )
        line += " frames=" + std::to_string( frames ) + " avg_ms=" + std::to_string( ( now - last ) * 1000 / frames )
              + " swaps=" + std::to_string( sg_browserSwaps ) + " glout=" + std::to_string( sr_glOut ? 1 : 0 )
              + " hidden=" + std::to_string( sg_browserHidden ? 1 : 0 ) + " bgticks=" + std::to_string( sg_browserBackgroundTicks );
    {
        // canvas backing store (device pixels) and the pixel ratio behind it
        int width = 0, height = 0;
        sdlshim_GetCanvasSize( &width, &height );
        char ratio[16];
        snprintf( ratio, sizeof( ratio ), "%.2f", sdlshim_GetDevicePixelRatio() );
        line += " size=" + std::to_string( width ) + "x" + std::to_string( height ) + " dpr=" + ratio;
        // the offscreen frame's sample count (BROWSER_MSAA as applied, 0 on WebGL 1)
        line += " msaa=" + std::to_string( sdlshim_GetMultisample() );
        // BROWSER_BLOOM as applied, with its intensity
        line += " bloom=" + gLookBloomStatus();
        line += gBrowserQualityStatus();
    }
    {
        // audio: device state (0 none, 1 suspended, 2 running, 3 closed), mixer
        // callbacks in the window and how many of them were not silence
        int audioState = 0, audioCallbacks = 0, audioNonSilent = 0;
        sdlshim_GetAudioStats( &audioState, &audioCallbacks, &audioNonSilent );
        line += " audio=" + std::to_string( audioState ) + "/" + std::to_string( audioCallbacks ) + "/" + std::to_string( audioNonSilent );
    }
#ifdef AA_GLES2
    // the GL layer's counters of the last rendered frame (src/render/rGLES2.h)
    {
        rGLES2Stats const & stats = sr_GLES2LastFrameStats();
        line += " draws=" + std::to_string( stats.draws ) + " blocks=" + std::to_string( stats.begins )
              + " verts=" + std::to_string( stats.vertices )
              + " breaks=" + std::to_string( stats.stateBreaks ) + " glcalls=" + std::to_string( stats.immediateCalls )
              + " webgl=" + std::to_string( sr_GLES2ContextVersion() );
    }
#endif
    last = now;
    frames = 0;
    sg_browserSwaps = 0;
    sg_browserBackgroundTicks = 0;

    BrowserLog( line );
}

void gBrowserHostFrameBegin( gBrowserFrameKind kind )
{
    sr_BrowserFrameBegin();
    sdlshim_FrameCheck();
    gBrowserQualityFrame( sr_glOut && !sg_browserHidden, kind );
    gLookFrame();
    BrowserStatus();
}

void gBrowserHostFrameEnd()
{
}

void gBrowserHostPersist( std::string const & settings )
{
    {
        // closed before the sync below (an open stream's buffer is not on the mount yet)
        std::ofstream autoexec;
        if ( tDirectories::Var().Open( autoexec, "autoexec.cfg", std::ios::out, true ) )
            autoexec << "# written by the browser client on every save: settings that are not part of user.cfg\n"
                     << settings;
    }

    // flush the IDBFS mount; a no-op on a plain MEMFS directory
    EM_ASM({
        if (typeof FS === "undefined" || !FS.syncfs)
            return;
        FS.syncfs(false, function(err) {
            if (err)
                console.log("BROWSER: persist sync failed: " + err);
        });
    });
}

/* Uncapped frame rate (UNCAPPED_FPS 1): what a native client does with vsync
   off. requestAnimationFrame runs once per display refresh; with the low
   latency canvas (sdl_shim.cpp) every frame the game draws reaches the screen
   as soon as it is drawn, so frames between two refreshes are not wasted: the
   scanout picks up the newest one, like a native front buffer. The frames
   come from a MessageChannel loop (a macrotask with no timer clamp; a
   setTimeout carries the wait when MAX_FPS asks for one) while a game runs
   and the tab is visible; the animation frame callback stands aside
   meanwhile and restarts the loop when it has ended (setting turned off,
   tab hidden - the background ticker takes over - or no game).
   The loop also keeps its own animation frame chain: a loop with no wait
   (MAX_FPS unlimited, or frames slower than MAX_FPS asks) never left the
   browser a turn for its refresh, so the animation frames came late (144 ->
   30 a second on a 144 Hz display) and so did the page's own drawing; where
   there is no low latency canvas (Firefox, Safari) the canvas reaches the
   screen only on those refreshes, so fewer frames were shown than without
   UNCAPPED_FPS. When a refresh is overdue (a quarter of an interval past
   due), the loop waits for that animation frame and goes on from it. */
static bool sg_browserUncapped = false;
static tConfItem<bool> sg_browserUncappedConf( "UNCAPPED_FPS", sg_browserUncapped );
static bool sg_browserUncappedRunning = false;
static double sg_browserUncappedLast = 0;

static bool BrowserUncappedWanted()
{
    return sg_browserUncapped && !sg_browserHidden &&
           ( gBrowserSessionRunning() );
}

EM_JS(void, BrowserStartUncappedLoop, (), {
    if (Module.__aaUncapped)
        return;
    var channel = new MessageChannel();
    // the refresh: the last animation frame's time and the interval, the
    // shortest one seen (late frames only stretch it slowly back up, so a
    // starved stretch does not teach the loop to yield less)
    var lastFrame = performance.now();
    var interval = 1000 / 60;
    var waiting = false;
    function onFrame(t) {
        if (Module.__aaUncapped !== channel)
            return;
        var d = t - lastFrame;
        lastFrame = t;
        if (d > 1 && d < interval)
            interval = d;
        else if (d > interval && d < 100)
            interval += (d - interval) * .02;
        requestAnimationFrame(onFrame);
        if (waiting)
        {
            waiting = false;
            step();
        }
    }
    function schedule(ms) {
        if (ms > 1.5)
            setTimeout(step, ms);
        else if (performance.now() - lastFrame > interval * 1.25)
            waiting = true;
        else
            channel.port2.postMessage(0);
    }
    function step() {
        if (Module.__aaUncapped !== channel)
            return;
        var wait = Module["_aa_uncapped_tick"]();
        if (wait < 0)
        {
            Module.__aaUncapped = null;
            return;
        }
        schedule(wait);
    }
    channel.port1.onmessage = step;
    Module.__aaUncapped = channel;
    requestAnimationFrame(onFrame);
    schedule(0);
});

//! the animation frame callback
static void BrowserAnimationFrame()
{
    if ( sg_browserUncappedRunning )
        return;
    if ( BrowserUncappedWanted() )
    {
        sg_browserUncappedRunning = true;
        sg_browserUncappedLast = 0;
        BrowserLog( "uncapped frames on (MAX_FPS " + std::to_string( sr_maxFPS ) + ")." );
        BrowserStartUncappedLoop();
        return;
    }
    gBrowserFrame( gFrame_Display );
}

extern "C"
{
//! one step of the uncapped loop: the ms to wait before the next call, or -1
//! when the loop is to end (the animation frame callback takes over again)
EMSCRIPTEN_KEEPALIVE double aa_uncapped_tick()
{
    if ( !BrowserUncappedWanted() )
    {
        sg_browserUncappedRunning = false;
        BrowserLog( "uncapped frames off." );
        return -1;
    }
    double const now = emscripten_get_now();
    if ( sr_maxFPS > 0 )
    {
        double const due = sg_browserUncappedLast + 1000.0 / sr_maxFPS;
        if ( now < due - .05 )
            return due - now;
    }
    sg_browserUncappedLast = now;
    gBrowserFrame( gFrame_Uncapped );
    return 0;
}

//! from the page's visibilitychange handler (BrowserInstallVisibility)
EMSCRIPTEN_KEEPALIVE void aa_visibility( int hidden )
{
    BrowserVisibility( hidden != 0 );
}

//! one frame from the background timer while the tab is hidden
EMSCRIPTEN_KEEPALIVE void aa_background_tick()
{
    if ( !sg_browserHidden )
        return;
    ++sg_browserBackgroundTicks;
    ++sg_browserBackgroundTicksTotal;
    gBrowserFrame( gFrame_Display );
}
}

void gBrowserStart()
{
    static bool registered = false;
    if ( registered )
        return;
    registered = true;

    gBrowserApiInit();
    gBrowserInstallInputWake();
    BrowserInstallVisibility();
    gBrowserApiReady();

    // the harness path: "#ws://host:port/" in the page's location
    // (with ?transport=websocket the game packets go over the signalling socket)
    std::string const url = BrowserUrlFromLocation();
    bool const websocket = EM_ASM_INT({
        return typeof location !== "undefined" && new URLSearchParams(location.search).get("transport") === "websocket" ? 1 : 0;
    });
    if ( !url.empty() )
        gBrowserConnect( url, websocket ? "{\"iceServers\":[],\"transport\":\"websocket\"}" : "" );
    else
        BrowserLog( "idle, waiting for connect()." );

    gBrowserApiStateChanged();

    // one frame per animation frame (or the uncapped loop, above); unwinds
    // main() and keeps the runtime alive
    emscripten_set_main_loop( &BrowserAnimationFrame, 0, 1 );
}

#endif // __EMSCRIPTEN__
