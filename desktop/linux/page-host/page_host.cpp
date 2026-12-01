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

/* retrocycles-page-host: the page of the Linux desktop client. The system's
   WebKitGTK 4.1 (GTK 3) draws the page into a GtkOffscreenWindow; this process copies what changed into the game's
   shared memory and sends the page's messages over the game's socket. It links nothing of the game and is built on the
   oldest supported base (Ubuntu 22.04), so it runs with each distro's own WebKitGTK and its security updates.

     retrocycles-page-host --check       the loader found every library: prints WebKitGTK's version, exits 0
     retrocycles-page-host <socket fd> <memory fd> <page folder> <data folder> <width> <height> <sandbox 0|1>

   The page is served from its folder as rcpage://desktop/ (a secure, CORS-enabled scheme of our own). The page talks
   to window.chrome.webview, the shape web/page/src/aa/host/desktop.ts knows from WebView2; a user script makes it
   from WebKit's script message handler. GTK runs on the main thread; a second thread reads the socket. The process
   ends with its socket, and with the game (PR_SET_PDEATHSIG). Messages: src/tron/gPageHostLinux.h. */

#include "gPageHostLinux.h"

#include <gtk/gtk.h>
#include <gdk/gdk.h>
#ifdef GDK_WINDOWING_X11
#include <gdk/gdkx.h>
#endif
#include <webkit2/webkit2.h>
#if WEBKIT_CHECK_VERSION( 2, 36, 0 )
// from WebKitGTK 2.36: null where the player's library is older
#pragma weak webkit_uri_scheme_response_new
#pragma weak webkit_uri_scheme_response_set_content_type
#pragma weak webkit_uri_scheme_response_set_http_headers
#pragma weak webkit_uri_scheme_request_finish_with_response
#endif

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

extern char ** environ;

static int sg_fd = -1;
static uint8_t * sg_shm = NULL;
static std::mutex sg_writeLock;

// one frame in the shared memory at a time: the game's ack frees it
static std::mutex sg_ackLock;
static std::condition_variable sg_ackDone;
static bool sg_ackPending = false;

static void Send( char type, void const * bytes, uint32_t length )
{
    std::lock_guard< std::mutex > lock( sg_writeLock );
    std::string out;
    gPageWireAppend( out, type, bytes, length );
    char const * at = out.data();
    size_t left = out.size();
    while ( left )
    {
        ssize_t const n = write( sg_fd, at, left );
        if ( n <= 0 )
            _exit( 0 );
        at += n;
        left -= n;
    }
}

static void Log( char const * format, ... ) __attribute__( ( format( printf, 1, 2 ) ) );
static void Log( char const * format, ... )
{
    char line[1024];
    va_list args;
    va_start( args, format );
    vsnprintf( line, sizeof( line ), format, args );
    va_end( args );
    Send( gPageWire_Log, line, static_cast< uint32_t >( strlen( line ) ) );
}

static char const * MimeOf( std::string const & path )
{
    static std::map< std::string, char const * > const types = {
        { "html", "text/html" }, { "js", "text/javascript" }, { "mjs", "text/javascript" }, { "css", "text/css" },
        { "json", "application/json" }, { "svg", "image/svg+xml" }, { "png", "image/png" }, { "jpg", "image/jpeg" },
        { "jpeg", "image/jpeg" }, { "webp", "image/webp" }, { "gif", "image/gif" }, { "ico", "image/x-icon" },
        { "woff2", "font/woff2" }, { "woff", "font/woff" }, { "ttf", "font/ttf" }, { "txt", "text/plain" },
        { "webm", "video/webm" }, { "mp4", "video/mp4" }, { "xml", "text/xml" }, { "wasm", "application/wasm" },
        { "mp3", "audio/mpeg" }, { "ogg", "audio/ogg" }, { "wav", "audio/wav" } };
    size_t const dot = path.rfind( '.' );
    auto const it = dot == std::string::npos ? types.end() : types.find( path.substr( dot + 1 ) );
    return it == types.end() ? "application/octet-stream" : it->second;
}

// window.chrome.webview over WebKit's message handler; __rcIn is the way in
static char const * const sg_shim =
    "window.__rcDesktop={host:'webkitgtk'};(function(){var L=[];window.chrome=window.chrome||{};"
    "window.chrome.webview={postMessage:function(m){window.webkit.messageHandlers.rc.postMessage(String(m));},"
    "addEventListener:function(t,f){if(t==='message')L.push(f);},"
    "removeEventListener:function(t,f){var i=L.indexOf(f);if(i>=0)L.splice(i,1);}};"
    "window.__rcIn=function(s){var e={data:s};L.slice().forEach(function(f){f(e);});};})();";

namespace
{
struct gPage
{
    std::string folder, data;
    std::string policy; // the page's Content-Security-Policy (content-security-policy.txt beside index.html)
    int width = 0, height = 0;
    bool sandbox = true;
    GtkWidget * window = NULL;
    WebKitWebView * view = NULL;
    guint buttons = 0;
    bool loadedOnce = false;
    bool visible = true;
    // rows damaged since the last copy; one copy per idle round
    int dirtyFirst = 0, dirtyLast = -1;
    bool publishQueued = false;
    int lastWidth = 0, lastHeight = 0;
};
gPage sg;
}

static void Publish()
{
    sg.publishQueued = false;
    if ( !sg.visible || sg.dirtyLast < sg.dirtyFirst )
        return;
    cairo_surface_t * surface = gtk_offscreen_window_get_surface( GTK_OFFSCREEN_WINDOW( sg.window ) );
    if ( !surface )
        return;
    cairo_surface_flush( surface );
    cairo_surface_t * image = surface;
    bool mapped = false;
    if ( cairo_surface_get_type( surface ) != CAIRO_SURFACE_TYPE_IMAGE )
    {
        image = cairo_surface_map_to_image( surface, NULL );
        mapped = true;
    }
    int const w = std::min( cairo_image_surface_get_width( image ), gPageWireMaxWidth );
    int const h = std::min( cairo_image_surface_get_height( image ), gPageWireMaxHeight );
    int first = sg.dirtyFirst, last = sg.dirtyLast;
    if ( w != sg.lastWidth || h != sg.lastHeight )
    {
        // a new size: all of it
        first = 0;
        last = h - 1;
        sg.lastWidth = w;
        sg.lastHeight = h;
    }
    first = std::max( first, 0 );
    last = std::min( last, h - 1 );
    sg.dirtyFirst = 0;
    sg.dirtyLast = -1;
    if ( w > 0 && first <= last && cairo_image_surface_get_format( image ) == CAIRO_FORMAT_ARGB32 )
    {
        // the game copies the last frame out before this one goes in; a game that hangs does not hang the page
        {
            std::unique_lock< std::mutex > lock( sg_ackLock );
            sg_ackDone.wait_for( lock, std::chrono::milliseconds( 200 ), [] { return !sg_ackPending; } );
            sg_ackPending = true;
        }
        int const stride = cairo_image_surface_get_stride( image );
        unsigned char const * from = cairo_image_surface_get_data( image ) + size_t( first ) * stride;
        uint8_t * to = sg_shm + size_t( first ) * w * 4;
        for ( int row = first; row <= last; ++row, from += stride, to += size_t( w ) * 4 )
            memcpy( to, from, size_t( w ) * 4 );
        gPageWireFrame const f = { w, h, first, last - first + 1 };
        Send( gPageWire_Frame, &f, sizeof( f ) );
    }
    if ( mapped )
        cairo_surface_unmap_image( surface, image );
}

static void Damaged( int y, int rows )
{
    if ( sg.dirtyLast < sg.dirtyFirst )
    {
        sg.dirtyFirst = y;
        sg.dirtyLast = y + rows - 1;
    }
    else
    {
        sg.dirtyFirst = std::min( sg.dirtyFirst, y );
        sg.dirtyLast = std::max( sg.dirtyLast, y + rows - 1 );
    }
    if ( !sg.publishQueued )
    {
        sg.publishQueued = true;
        g_idle_add_full( G_PRIORITY_HIGH_IDLE, []( gpointer ) -> gboolean { Publish(); return G_SOURCE_REMOVE; }, NULL, NULL );
    }
}

static void DamagedAll()
{
    Damaged( 0, 1 << 15 );
}

static void Serve( WebKitURISchemeRequest * request, gpointer )
{
    std::string path = webkit_uri_scheme_request_get_path( request );
    if ( path.empty() || path == "/" )
        path = "/index.html";
    gchar * bytes = NULL;
    gsize length = 0;
    if ( path.find( ".." ) != std::string::npos || !g_file_get_contents( ( sg.folder + path ).c_str(), &bytes, &length, NULL ) )
    {
        GError * error = g_error_new_literal( G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "not found" );
        webkit_uri_scheme_request_finish_error( request, error );
        g_error_free( error );
        return;
    }
    GInputStream * in = g_memory_input_stream_new_from_data( bytes, length, g_free );
    bool const html = path.size() > 5 && path.compare( path.size() - 5, 5, ".html" ) == 0;
#if WEBKIT_CHECK_VERSION( 2, 36, 0 )
    // the page's HTML with its Content-Security-Policy as a header too (the page has it as a <meta>). The response API
    // is from WebKitGTK 2.36: an older library has only the <meta>
    if ( html && !sg.policy.empty() && webkit_uri_scheme_response_new && webkit_uri_scheme_response_set_content_type &&
         webkit_uri_scheme_response_set_http_headers && webkit_uri_scheme_request_finish_with_response )
    {
        WebKitURISchemeResponse * response = webkit_uri_scheme_response_new( in, length );
        webkit_uri_scheme_response_set_content_type( response, MimeOf( path ) );
        SoupMessageHeaders * headers = soup_message_headers_new( SOUP_MESSAGE_HEADERS_RESPONSE );
        soup_message_headers_append( headers, "Content-Security-Policy", sg.policy.c_str() );
        webkit_uri_scheme_response_set_http_headers( response, headers ); // takes the headers
        webkit_uri_scheme_request_finish_with_response( request, response );
        g_object_unref( response );
        g_object_unref( in );
        return;
    }
#else
    (void)html;
#endif
    webkit_uri_scheme_request_finish( request, in, length, MimeOf( path ) );
    g_object_unref( in );
}

// the page's own origin
static bool Ours( char const * uri )
{
    return uri && strncmp( uri, "rcpage://desktop/", 17 ) == 0;
}

// the page and its frames never leave its origin. Links out of the page go to the player's own browser (the game opens
// them); any other navigation away is refused
static gboolean DecidePolicy( WebKitWebView *, WebKitPolicyDecision * decision, WebKitPolicyDecisionType type, gpointer )
{
    if ( type != WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION && type != WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION )
        return FALSE;
    WebKitNavigationAction * action = webkit_navigation_policy_decision_get_navigation_action( WEBKIT_NAVIGATION_POLICY_DECISION( decision ) );
    char const * uri = webkit_uri_request_get_uri( webkit_navigation_action_get_request( action ) );
    bool const window = type == WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION;
    if ( !window && Ours( uri ) )
        return FALSE;
    bool const out = window || webkit_navigation_action_get_navigation_type( action ) == WEBKIT_NAVIGATION_TYPE_LINK_CLICKED;
    if ( out && uri && ( strncmp( uri, "https://", 8 ) == 0 || strncmp( uri, "http://", 7 ) == 0 ) )
        Send( gPageWire_Url, uri, static_cast< uint32_t >( strlen( uri ) ) );
    webkit_policy_decision_ignore( decision );
    return TRUE;
}

// WebKit's sandbox, tried before WebKit starts: bubblewrap from this process, with the namespaces and mounts WebKit
// asks it for. Where it fails (no user namespaces, an AppArmor rule against them, a container without the
// capabilities, no bubblewrap), WebKit's own start of the sandbox would end this process. Empty: the sandbox can
// run; else why not, in bubblewrap's words
static std::string SandboxFails()
{
    // WebKit does not use bubblewrap in Flatpak and Snap
    if ( g_file_test( "/.flatpak-info", G_FILE_TEST_EXISTS ) || ( getenv( "SNAP" ) && getenv( "SNAP_NAME" ) && getenv( "SNAP_REVISION" ) ) )
        return std::string();
    if ( access( gPageWireBwrap, X_OK ) != 0 )
        return std::string( gPageWireBwrap ) + " is missing";
    // the proxy runs when there is a session bus
    char const * bus = getenv( "DBUS_SESSION_BUS_ADDRESS" );
    if ( bus && *bus && access( gPageWireDBusProxy, X_OK ) != 0 )
        return std::string( gPageWireDBusProxy ) + " is missing";
    bool x11 = false;
#ifdef GDK_WINDOWING_X11
    x11 = GDK_IS_X11_DISPLAY( gdk_display_get_default() );
#endif
    std::vector< std::string > args = gPageWireSandboxProbe( access( "/usr/bin/true", X_OK ) == 0 ? "/usr/bin/true" : "/bin/true",
                                                             gPageWireSandboxUnshareNet( x11, getenv( "DISPLAY" ) ) );
    std::vector< char * > argv;
    for ( std::string & arg : args )
        argv.push_back( &arg[0] );
    argv.push_back( NULL );
    int err[2];
    if ( pipe2( err, O_CLOEXEC ) != 0 )
        return "no pipe";
    int const null = open( "/dev/null", O_RDWR | O_CLOEXEC );
    gint64 const start = g_get_monotonic_time();
    pid_t const pid = fork();
    if ( pid == 0 )
    {
        dup2( null, 0 );
        dup2( null, 1 );
        dup2( err[1], 2 );
        execve( argv[0], &argv[0], environ );
        _exit( 127 );
    }
    close( err[1] );
    close( null );
    if ( pid < 0 )
    {
        close( err[0] );
        return "no process";
    }
    // its words until it ends, 2 s at most
    std::string words;
    gint64 const end = start + 2000000;
    for ( ;; )
    {
        int const left = static_cast< int >( ( end - g_get_monotonic_time() ) / 1000 );
        pollfd p = { err[0], POLLIN, 0 };
        if ( left <= 0 || poll( &p, 1, left ) <= 0 )
            break;
        char buffer[512];
        ssize_t const got = read( err[0], buffer, sizeof( buffer ) );
        if ( got <= 0 )
            break;
        if ( words.size() < 1024 )
            words.append( buffer, got );
    }
    close( err[0] );
    int status = 0;
    pid_t got = 0;
    while ( ( got = waitpid( pid, &status, WNOHANG ) ) == 0 && g_get_monotonic_time() < end )
        usleep( 1000 );
    if ( got == 0 )
    {
        kill( pid, SIGKILL );
        waitpid( pid, &status, 0 );
        return "bubblewrap did not end within 2 s";
    }
    fprintf( stderr, "retrocycles-page-host: sandbox check %.1f ms, exit %d\n", ( g_get_monotonic_time() - start ) / 1000.0, WIFEXITED( status ) ? WEXITSTATUS( status ) : -1 );
    if ( got == pid && WIFEXITED( status ) && WEXITSTATUS( status ) == 0 )
        return std::string();
    words = words.substr( 0, words.find( '\n' ) );
    return words.empty() ? "bubblewrap ended with " + std::to_string( WIFEXITED( status ) ? WEXITSTATUS( status ) : 128 + WTERMSIG( status ) ) : words;
}

static void Start()
{
    // GDK asks X about the pointer over a window that exists off-screen only: BadWindow, fatal by default and harmless here
#ifdef GDK_WINDOWING_X11
    if ( GDK_IS_X11_DISPLAY( gdk_display_get_default() ) )
        gdk_x11_display_error_trap_push( gdk_display_get_default() );
#endif
    sg.window = gtk_offscreen_window_new();
    GdkVisual * rgba = gdk_screen_get_rgba_visual( gtk_widget_get_screen( sg.window ) );
    if ( rgba )
        gtk_widget_set_visual( sg.window, rgba );
    gtk_widget_set_app_paintable( sg.window, TRUE );
    gtk_window_set_default_size( GTK_WINDOW( sg.window ), sg.width, sg.height );

    WebKitWebsiteDataManager * data = webkit_website_data_manager_new( "base-data-directory", ( sg.data + "/data" ).c_str(), "base-cache-directory",
                                                                     ( sg.data + "/cache" ).c_str(), NULL );
    WebKitWebContext * context = webkit_web_context_new_with_website_data_manager( data );
    // off by default in the 4.1 API; main tried it first
    webkit_web_context_set_sandbox_enabled( context, sg.sandbox );
    webkit_web_context_register_uri_scheme( context, "rcpage", &Serve, NULL, NULL );
    WebKitSecurityManager * security = webkit_web_context_get_security_manager( context );
    webkit_security_manager_register_uri_scheme_as_secure( security, "rcpage" );
    webkit_security_manager_register_uri_scheme_as_cors_enabled( security, "rcpage" );

    WebKitUserContentManager * content = webkit_user_content_manager_new();
    webkit_user_content_manager_register_script_message_handler( content, "rc" );
    g_signal_connect( content, "script-message-received::rc", G_CALLBACK( +[]( WebKitUserContentManager *, WebKitJavascriptResult * r, gpointer ) {
                          // only while the page is at its own origin
                          if ( !sg.view || !Ours( webkit_web_view_get_uri( sg.view ) ) )
                              return;
                          char * text = jsc_value_to_string( webkit_javascript_result_get_js_value( r ) );
                          Send( gPageWire_Message, text, static_cast< uint32_t >( strlen( text ) ) );
                          g_free( text );
                      } ),
                      NULL );
    WebKitUserScript * script = webkit_user_script_new( sg_shim, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME, WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, NULL, NULL );
    webkit_user_content_manager_add_script( content, script );
    webkit_user_script_unref( script );

    WebKitSettings * settings = webkit_settings_new();
    webkit_settings_set_enable_developer_extras( settings, FALSE );
    webkit_settings_set_enable_write_console_messages_to_stdout( settings, getenv( "RC_PAGE_HOST_VERBOSE" ) != NULL );
    sg.view = WEBKIT_WEB_VIEW( g_object_new( WEBKIT_TYPE_WEB_VIEW, "web-context", context, "user-content-manager", content, "settings", settings, NULL ) );
    GdkRGBA const clear = { 0, 0, 0, 0 };
    webkit_web_view_set_background_color( sg.view, &clear );
    gtk_container_add( GTK_CONTAINER( sg.window ), GTK_WIDGET( sg.view ) );

    g_signal_connect( sg.view, "web-process-terminated", G_CALLBACK( +[]( WebKitWebView *, WebKitWebProcessTerminationReason reason, gpointer ) {
                          Log( "the web process ended (reason %d)%s", static_cast< int >( reason ), sg.loadedOnce ? "" : " before the first load" );
                          _exit( gPageWireExitWebProcess );
                      } ),
                      NULL );
    g_signal_connect( sg.view, "load-failed", G_CALLBACK( +[]( WebKitWebView *, WebKitLoadEvent, char * uri, GError * e, gpointer ) -> gboolean {
                          Log( "load failed: %s: %s", uri, e->message );
                          return FALSE;
                      } ),
                      NULL );
    g_signal_connect( sg.view, "load-changed", G_CALLBACK( +[]( WebKitWebView *, WebKitLoadEvent event, gpointer ) {
                          if ( event != WEBKIT_LOAD_FINISHED )
                              return;
                          sg.loadedOnce = true;
                          Send( gPageWire_Loaded, NULL, 0 );
                      } ),
                      NULL );
    g_signal_connect( sg.view, "decide-policy", G_CALLBACK( &DecidePolicy ), NULL );
    // what would open a window of its own, which nobody would see: no context menu, no file chooser, no permission
    g_signal_connect( sg.view, "context-menu", G_CALLBACK( +[]( WebKitWebView *, WebKitContextMenu *, GdkEvent *, WebKitHitTestResult *, gpointer ) -> gboolean { return TRUE; } ), NULL );
    g_signal_connect( sg.view, "run-file-chooser", G_CALLBACK( +[]( WebKitWebView *, WebKitFileChooserRequest * r, gpointer ) -> gboolean {
                          webkit_file_chooser_request_cancel( r );
                          return TRUE;
                      } ),
                      NULL );
    g_signal_connect( sg.view, "permission-request", G_CALLBACK( +[]( WebKitWebView *, WebKitPermissionRequest * r, gpointer ) -> gboolean {
                          webkit_permission_request_deny( r );
                          return TRUE;
                      } ),
                      NULL );

    // a frame: GTK says what is damaged, we copy those rows of the off-screen window
    g_signal_connect( sg.window, "damage-event", G_CALLBACK( +[]( GtkWidget *, GdkEvent * e, gpointer ) -> gboolean {
                          GdkEventExpose const * x = reinterpret_cast< GdkEventExpose * >( e );
                          Damaged( x->area.y, x->area.height );
                          return FALSE;
                      } ),
                      NULL );
    // a new size: all of the new surface once, because a page that does not move sends no damage
    g_signal_connect( sg.window, "size-allocate", G_CALLBACK( +[]( GtkWidget *, GdkRectangle *, gpointer ) { DamagedAll(); } ), NULL );

    gtk_widget_set_size_request( GTK_WIDGET( sg.view ), sg.width, sg.height );
    gtk_widget_show_all( sg.window );
    webkit_web_view_load_uri( sg.view, "rcpage://desktop/index.html" );
}

// ---- what the game sends, on the GTK thread ---------------------------------------------------------------------

static GdkDevice * Device( bool keyboard )
{
    GdkSeat * seat = gdk_display_get_default_seat( gdk_display_get_default() );
    return seat ? ( keyboard ? gdk_seat_get_keyboard( seat ) : gdk_seat_get_pointer( seat ) ) : NULL;
}

static void Post( std::string const & text )
{
    std::string js;
    js.reserve( text.size() + 16 );
    js += "__rcIn(\"";
    for ( unsigned char c : text )
    {
        switch ( c )
        {
        case '"': js += "\\\""; break;
        case '\\': js += "\\\\"; break;
        case '\n': js += "\\n"; break;
        case '\r': js += "\\r"; break;
        default:
            if ( c < 0x20 )
            {
                char b[8];
                snprintf( b, sizeof( b ), "\\x%02x", c );
                js += b;
            }
            else
                js += static_cast< char >( c );
        }
    }
    // the line separators end a string in older JavaScript engines
    for ( size_t at = 0; ( at = js.find( "\xe2\x80\xa8", at ) ) != std::string::npos; )
        js.replace( at, 3, "\\u2028" );
    for ( size_t at = 0; ( at = js.find( "\xe2\x80\xa9", at ) ) != std::string::npos; )
        js.replace( at, 3, "\\u2029" );
    js += "\")";
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    // run_javascript is in every 4.1 release; evaluate_javascript only from 2.40
    webkit_web_view_run_javascript( sg.view, js.c_str(), NULL, NULL, NULL );
    G_GNUC_END_IGNORE_DEPRECATIONS
}

static void SetVisible( bool visible )
{
    sg.visible = visible;
    if ( visible )
    {
        gtk_widget_show( sg.window );
        DamagedAll();
    }
    else
        gtk_widget_hide( sg.window );
}

static void SetFocus( bool in )
{
    GdkWindow * window = gtk_widget_get_window( sg.window );
    if ( !window )
        return;
    GdkEvent * e = gdk_event_new( GDK_FOCUS_CHANGE );
    e->focus_change.window = GDK_WINDOW( g_object_ref( window ) );
    e->focus_change.in = in;
    e->focus_change.send_event = TRUE;
    gtk_window_set_focus( GTK_WINDOW( sg.window ), in ? GTK_WIDGET( sg.view ) : NULL );
    gtk_widget_event( sg.window, e );
    gdk_event_free( e );
    if ( in )
        gtk_widget_grab_focus( GTK_WIDGET( sg.view ) );
}

static void Key( gPageWireKey const & k )
{
    GdkWindow * window = gtk_widget_get_window( sg.window );
    if ( !window )
        return;
    GdkEvent * e = gdk_event_new( k.down ? GDK_KEY_PRESS : GDK_KEY_RELEASE );
    e->key.window = GDK_WINDOW( g_object_ref( window ) );
    e->key.send_event = FALSE;
    e->key.time = k.time;
    e->key.state = k.state;
    e->key.keyval = k.keyval;
    e->key.hardware_keycode = k.hardware;
    e->key.is_modifier = k.modifier;
    e->key.string = g_strdup( "" );
    if ( GdkDevice * d = Device( true ) )
        gdk_event_set_device( e, d );
    gtk_main_do_event( e );
    gdk_event_free( e );
}

static uint32_t Now()
{
    return static_cast< uint32_t >( g_get_monotonic_time() / 1000 );
}

static GdkEvent * PointerEvent( GdkEventType type )
{
    GdkWindow * window = gtk_widget_get_window( GTK_WIDGET( sg.view ) );
    if ( !window )
        return NULL;
    GdkEvent * e = gdk_event_new( type );
    e->any.window = GDK_WINDOW( g_object_ref( window ) );
    if ( GdkDevice * d = Device( false ) )
        gdk_event_set_device( e, d );
    return e;
}

static void Mouse( char type, gPageWireMouse const & m )
{
    GdkEvent * e = NULL;
    if ( type == gPageWire_Motion )
    {
        if ( !( e = PointerEvent( GDK_MOTION_NOTIFY ) ) )
            return;
        e->motion.time = Now();
        e->motion.x = e->motion.x_root = m.x;
        e->motion.y = e->motion.y_root = m.y;
        e->motion.state = sg.buttons;
    }
    else if ( type == gPageWire_Button )
    {
        guint const bit = m.button == 1 ? GDK_BUTTON1_MASK : m.button == 2 ? GDK_BUTTON2_MASK : m.button == 3 ? GDK_BUTTON3_MASK : 0;
        for ( int round = 0; round < ( m.down && m.clicks == 2 ? 2 : 1 ); ++round )
        {
            // GTK makes no double click of events it is handed: the second press of one comes as one more event
            if ( !( e = PointerEvent( !m.down ? GDK_BUTTON_RELEASE : round ? GDK_2BUTTON_PRESS : GDK_BUTTON_PRESS ) ) )
                return;
            e->button.time = Now();
            e->button.x = e->button.x_root = m.x;
            e->button.y = e->button.y_root = m.y;
            e->button.button = m.button;
            e->button.state = sg.buttons;
            gtk_widget_event( GTK_WIDGET( sg.view ), e );
            gdk_event_free( e );
        }
        if ( m.down )
            sg.buttons |= bit;
        else
            sg.buttons &= ~bit;
        return;
    }
    else
    {
        if ( !( e = PointerEvent( GDK_SCROLL ) ) )
            return;
        e->scroll.time = Now();
        e->scroll.x = e->scroll.x_root = m.x;
        e->scroll.y = e->scroll.y_root = m.y;
        e->scroll.direction = GDK_SCROLL_SMOOTH;
        e->scroll.delta_x = -m.dx;
        e->scroll.delta_y = -m.dy;
    }
    gtk_widget_event( GTK_WIDGET( sg.view ), e );
    gdk_event_free( e );
}

static void Resize( int w, int h )
{
    sg.width = std::max( 64, std::min( w, gPageWireMaxWidth ) );
    sg.height = std::max( 64, std::min( h, gPageWireMaxHeight ) );
    gtk_widget_set_size_request( GTK_WIDGET( sg.view ), sg.width, sg.height );
    // an off-screen window takes its size from here
    gtk_window_set_default_size( GTK_WINDOW( sg.window ), sg.width, sg.height );
    gtk_window_resize( GTK_WINDOW( sg.window ), sg.width, sg.height );
    gtk_container_check_resize( GTK_CONTAINER( sg.window ) );
    gtk_widget_queue_draw( sg.window );
}

static void Handle( char type, std::string const & bytes )
{
    switch ( type )
    {
    case gPageWire_Post: Post( bytes ); break;
    case gPageWire_Visible: if ( bytes.size() == 1 ) SetVisible( bytes[0] != 0 ); break;
    case gPageWire_Focus: if ( bytes.size() == 1 ) SetFocus( bytes[0] != 0 ); break;
    case gPageWire_Key:
        if ( bytes.size() == sizeof( gPageWireKey ) )
        {
            gPageWireKey k;
            memcpy( &k, bytes.data(), sizeof( k ) );
            Key( k );
        }
        break;
    case gPageWire_Motion:
    case gPageWire_Button:
    case gPageWire_Wheel:
        if ( bytes.size() == sizeof( gPageWireMouse ) )
        {
            gPageWireMouse m;
            memcpy( &m, bytes.data(), sizeof( m ) );
            Mouse( type, m );
        }
        break;
    case gPageWire_Resize:
        if ( bytes.size() == 2 * sizeof( int32_t ) )
        {
            int32_t size[2];
            memcpy( size, bytes.data(), sizeof( size ) );
            Resize( size[0], size[1] );
        }
        break;
    default: break;
    }
}

// the socket's thread: acks at once, the rest onto GTK's thread in order
static void Reader()
{
    gPageWireReader wire;
    char buffer[65536];
    for ( ;; )
    {
        ssize_t const got = read( sg_fd, buffer, sizeof( buffer ) );
        if ( got <= 0 )
            _exit( 0 );
        wire.Add( buffer, got );
        char type;
        std::string bytes;
        while ( wire.Next( type, bytes ) )
        {
            if ( type == gPageWire_Ack )
            {
                std::lock_guard< std::mutex > lock( sg_ackLock );
                sg_ackPending = false;
                sg_ackDone.notify_one();
                continue;
            }
            auto * call = new std::pair< char, std::string >( type, std::move( bytes ) );
            g_main_context_invoke_full( NULL, G_PRIORITY_HIGH, []( gpointer p ) -> gboolean {
                auto * c = static_cast< std::pair< char, std::string > * >( p );
                Handle( c->first, c->second );
                return G_SOURCE_REMOVE;
            }, call, []( gpointer p ) { delete static_cast< std::pair< char, std::string > * >( p ); } );
        }
        if ( wire.Broken() )
            _exit( 0 );
    }
}

int main( int argc, char ** argv )
{
    if ( argc == 2 && !strcmp( argv[1], "--check" ) )
    {
        // the loader got this far: every library is there
        printf( "WebKitGTK %u.%u.%u\n", webkit_get_major_version(), webkit_get_minor_version(), webkit_get_micro_version() );
        return 0;
    }
    if ( argc != 8 )
    {
        fprintf( stderr, "retrocycles-page-host: started by the game only\n" );
        return 2;
    }
    prctl( PR_SET_PDEATHSIG, SIGKILL );
    if ( getppid() == 1 )
        return 0;
    sg_fd = atoi( argv[1] );
    // the socket to the game stays ours: WebKit's own processes do not inherit it
    fcntl( sg_fd, F_SETFD, FD_CLOEXEC );
    int const memory = atoi( argv[2] );
    sg.folder = argv[3];
    sg.data = argv[4];
    {
        gchar * policy = NULL;
        if ( g_file_get_contents( ( sg.folder + "/content-security-policy.txt" ).c_str(), &policy, NULL, NULL ) && !strpbrk( policy, "\r\n" ) )
            sg.policy = policy;
        g_free( policy );
    }
    sg.width = std::max( 64, std::min( atoi( argv[5] ), gPageWireMaxWidth ) );
    sg.height = std::max( 64, std::min( atoi( argv[6] ), gPageWireMaxHeight ) );
    sg.sandbox = atoi( argv[7] ) != 0;
    void * map = mmap( NULL, gPageWireShmBytes, PROT_READ | PROT_WRITE, MAP_SHARED, memory, 0 );
    close( memory );
    if ( map == MAP_FAILED )
        return 5;
    sg_shm = static_cast< uint8_t * >( map );
    signal( SIGPIPE, SIG_IGN );

    if ( !gtk_init_check( NULL, NULL ) )
    {
        Log( "GTK found no display" );
        return 6;
    }
    char version[160];
    snprintf( version, sizeof( version ), "WebKitGTK %u.%u.%u, GDK %s", webkit_get_major_version(), webkit_get_minor_version(), webkit_get_micro_version(),
              G_OBJECT_TYPE_NAME( gdk_display_get_default() ) );
    Send( gPageWire_Hello, version, static_cast< uint32_t >( strlen( version ) ) );
    if ( sg.sandbox )
    {
        std::string const why = SandboxFails();
        if ( !why.empty() )
        {
            Log( "WebKit's sandbox cannot run on this system (%s): the page runs without it", why.c_str() );
            sg.sandbox = false;
        }
    }
    Start();
    std::thread( &Reader ).detach();
    gtk_main();
    return 0;
}
