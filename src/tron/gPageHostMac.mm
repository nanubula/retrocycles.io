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

/* The page over the game window on macOS: a WKWebView with a clear background, the topmost
   subview of the SDL window's content view. The game draws its frames (ANGLE's OpenGL or Metal layer) below it as if
   nothing were there. Hidden, the view is out of the window's compositing.

   The page is the same as on Windows (gPageHostWin32.cpp). A script at document start gives it WebView2's names:
   window.chrome.webview.postMessage and its "message" events, over a WKScriptMessageHandler and callAsyncJavaScript.
   Its files come from the page folder through a WKURLSchemeHandler. WKWebView takes no handler for https, so the origin
   is rcdesktop://desktop.retrocycles.invalid, not Windows' https://desktop.retrocycles.invalid (desktop/mac/README.md).

   Input: SDL sees every key and mouse event of the window, whichever view has the focus. While the page has the input,
   sr_SDL3InputToPage drops them before the game (rSDL3.cpp), and the webview is the first responder. While the game has
   it, the webview lets every click through (hitTest) and the SDL view is the first responder.

   Built only on macOS, as Objective-C++ with ARC (src/Makefile.am). */

#include "gPageHost.h"

#ifdef __APPLE__

#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
#include <SDL3/SDL.h>

#include <spawn.h>
#include <cstdio>

extern char ** environ;
// rSDL3.cpp
extern bool sr_SDL3InputToPage;

static char const * const sg_scheme = "rcdesktop";
static char const * const sg_host = "desktop.retrocycles.invalid";

static gPageHostState sg_state = gPageHost_Off;
static std::string sg_error;
#ifdef AA_DESKTOP_TEST_BUILD
static std::string sg_testBrowser;
#endif
static bool sg_visible = false, sg_input = false;
// the mouse only (gPageHostSetPointer): the keys stay with the game
static bool sg_pointer = false;

static void sg_Fail( std::string const & why )
{
    sg_state = gPageHost_Failed;
    sg_error = why;
    printf( "NATIVE: page host failed: %s\n", why.c_str() );
    fflush( stdout );
}

static NSString * sg_String( std::string const & text )
{
    NSString * s = [[NSString alloc] initWithBytes:text.data() length:text.size() encoding:NSUTF8StringEncoding];
    if ( !s )
        s = [[NSString alloc] initWithBytes:text.data() length:text.size() encoding:NSISOLatin1StringEncoding];
    return s ? s : @"";
}

void gPageHostOpenUrl( std::string const & url, std::string const & testCommand )
{
#ifdef AA_DESKTOP_TEST_BUILD
    // first: a test names its browser before any link can open the player's own
    if ( !testCommand.empty() )
        sg_testBrowser = testCommand;
#else
    (void)testCommand;
#endif
    if ( url.compare( 0, 8, "https://" ) != 0 && url.compare( 0, 7, "http://" ) != 0 )
        return;
#ifdef AA_DESKTOP_TEST_BUILD
    if ( !sg_testBrowser.empty() )
    {
        // the command and the address in single quotes, as one shell line
        std::string quoted = "'";
        for ( char c : url )
            quoted += c == '\'' ? std::string( "'\\''" ) : std::string( 1, c );
        quoted += "'";
        std::string const line = sg_testBrowser + " " + quoted;
        char const * argv[] = { "/bin/sh", "-c", line.c_str(), nullptr };
        pid_t child = 0;
        if ( posix_spawn( &child, "/bin/sh", nullptr, nullptr, const_cast< char ** >( argv ), environ ) != 0 )
        {
            printf( "NATIVE: the test command did not start\n" );
            fflush( stdout );
        }
        return;
    }
#endif
    NSURL * address = [NSURL URLWithString:sg_String( url )];
    if ( address )
        [[NSWorkspace sharedWorkspace] openURL:address];
}

// the webview that lets clicks through while the game has the input
@interface gRcWebView : WKWebView
@property ( nonatomic ) BOOL takesInput;
// the clicks only: a click does not make it the first responder, so the keys stay with the game
@property ( nonatomic ) BOOL takesKeys;
@end

@implementation gRcWebView
- ( NSView * )hitTest:( NSPoint )point
{
    return self.takesInput ? [super hitTest:point] : nil;
}
- ( BOOL )acceptsFirstMouse:( NSEvent * )event
{
    return YES;
}
- ( BOOL )acceptsFirstResponder
{
    return self.takesKeys ? [super acceptsFirstResponder] : NO;
}
@end

// the page's files: rcdesktop://desktop.retrocycles.invalid/<path> from the page folder, nothing outside it
@interface gRcFiles : NSObject < WKURLSchemeHandler >
@property ( nonatomic, copy ) NSString * folder;
@property ( nonatomic, copy ) NSString * policy; //!< the page's Content-Security-Policy; "" if it has none
@end

static NSString * sg_MimeType( NSString * extension )
{
    static NSDictionary * types = @{
        @"html" : @"text/html; charset=utf-8", @"htm" : @"text/html; charset=utf-8", @"js" : @"text/javascript; charset=utf-8",
        @"mjs" : @"text/javascript; charset=utf-8", @"css" : @"text/css; charset=utf-8", @"json" : @"application/json",
        @"map" : @"application/json", @"txt" : @"text/plain; charset=utf-8", @"svg" : @"image/svg+xml", @"png" : @"image/png",
        @"jpg" : @"image/jpeg", @"jpeg" : @"image/jpeg", @"webp" : @"image/webp", @"gif" : @"image/gif", @"ico" : @"image/x-icon",
        @"woff2" : @"font/woff2", @"woff" : @"font/woff", @"ttf" : @"font/ttf", @"otf" : @"font/otf", @"wasm" : @"application/wasm",
        @"mp3" : @"audio/mpeg", @"ogg" : @"audio/ogg", @"wav" : @"audio/wav", @"mp4" : @"video/mp4", @"webm" : @"video/webm",
        @"xml" : @"application/xml", @"webmanifest" : @"application/manifest+json"
    };
    NSString * type = types[ extension.lowercaseString ];
    return type ? type : @"application/octet-stream";
}

@implementation gRcFiles
- ( void )webView:( WKWebView * )webView startURLSchemeTask:( id< WKURLSchemeTask > )task
{
    NSURL * url = task.request.URL;
    NSString * path = url.path.length ? url.path : @"/index.html";
    if ( [path hasSuffix:@"/"] )
        path = [path stringByAppendingString:@"index.html"];
    NSData * body = nil;
    NSString * file = nil;
    if ( [url.host isEqualToString:@( sg_host )] && ![path containsString:@".."] )
    {
        file = [self.folder stringByAppendingPathComponent:path];
        // a link out of the folder never resolves
        NSString * real = file.stringByResolvingSymlinksInPath;
        if ( [real hasPrefix:[self.folder.stringByResolvingSymlinksInPath stringByAppendingString:@"/"]] )
            body = [NSData dataWithContentsOfFile:real];
    }
    NSInteger const status = body ? 200 : 404;
    if ( !body )
        body = [NSData data];
    NSMutableDictionary * headers = [NSMutableDictionary dictionaryWithDictionary:@{
        @"Content-Type" : body.length || status == 200 ? sg_MimeType( file.pathExtension ? file.pathExtension : @"" ) : @"text/plain",
        @"Content-Length" : [NSString stringWithFormat:@"%lu", ( unsigned long )body.length],
        @"Cache-Control" : @"no-cache"
    }];
    // the page's Content-Security-Policy (desktop/win/build_page.sh writes it beside index.html, which has it as a <meta> too)
    if ( !self.policy )
    {
        NSString * policy = [NSString stringWithContentsOfFile:[self.folder stringByAppendingPathComponent:@"content-security-policy.txt"]
                                                      encoding:NSUTF8StringEncoding error:nil];
        NSCharacterSet * lineEnds = [NSCharacterSet newlineCharacterSet];
        self.policy = policy && [policy rangeOfCharacterFromSet:lineEnds].location == NSNotFound ? policy : @"";
    }
    NSString * extension = file.pathExtension.lowercaseString;
    if ( status == 200 && self.policy.length && ( [extension isEqualToString:@"html"] || [extension isEqualToString:@"htm"] ) )
        headers[ @"Content-Security-Policy" ] = self.policy;
    NSHTTPURLResponse * response = [[NSHTTPURLResponse alloc] initWithURL:url statusCode:status HTTPVersion:@"HTTP/1.1" headerFields:headers];
    [task didReceiveResponse:response];
    [task didReceiveData:body];
    [task didFinish];
}
- ( void )webView:( WKWebView * )webView stopURLSchemeTask:( id< WKURLSchemeTask > )task
{
}
@end

// the page's messages, its links and its navigation
@interface gRcDelegate : NSObject < WKScriptMessageHandler, WKNavigationDelegate, WKUIDelegate >
@end

// the page's own origin: rcdesktop://desktop.retrocycles.invalid
static bool sg_Own( NSString * scheme, NSString * host )
{
    return [scheme isEqualToString:@( sg_scheme )] && [host isEqualToString:@( sg_host )];
}

@implementation gRcDelegate
- ( void )userContentController:( WKUserContentController * )controller didReceiveScriptMessage:( WKScriptMessage * )message
{
    // only the page itself: its top frame, at its own origin
    WKFrameInfo * frame = message.frameInfo;
    if ( !frame.isMainFrame || !sg_Own( frame.securityOrigin.protocol, frame.securityOrigin.host ) )
        return;
    if ( ![message.body isKindOfClass:[NSString class]] )
        return;
    NSString * text = message.body;
    if ( [message.name isEqualToString:@"pagelog"] )
    {
        // test builds only (the script below): the page's errors on stdout
        printf( "NATIVE: page says: %s\n", text.UTF8String );
        fflush( stdout );
        return;
    }
    char const * utf8 = text.UTF8String;
    if ( utf8 )
        gPageHostOnMessage( utf8 );
}

// a link that opens a new window goes to the player's own browser
- ( WKWebView * )webView:( WKWebView * )webView
    createWebViewWithConfiguration:( WKWebViewConfiguration * )configuration
               forNavigationAction:( WKNavigationAction * )action
                    windowFeatures:( WKWindowFeatures * )features
{
    NSString * address = action.request.URL.absoluteString;
    if ( address.UTF8String )
        gPageHostOpenUrl( address.UTF8String, std::string() );
    return nil;
}

// the page and its frames never leave its origin: a clicked link to another address goes to the player's browser
- ( void )webView:( WKWebView * )webView
    decidePolicyForNavigationAction:( WKNavigationAction * )action
                    decisionHandler:( void ( ^ )( WKNavigationActionPolicy ) )decisionHandler
{
    NSURL * url = action.request.URL;
    bool const own = sg_Own( url.scheme, url.host ) || [url.scheme isEqualToString:@"about"];
    if ( own )
    {
        decisionHandler( WKNavigationActionPolicyAllow );
        return;
    }
    if ( action.targetFrame.mainFrame && action.navigationType == WKNavigationTypeLinkActivated && url.absoluteString.UTF8String )
        gPageHostOpenUrl( url.absoluteString.UTF8String, std::string() );
    decisionHandler( WKNavigationActionPolicyCancel );
}

- ( void )webView:( WKWebView * )webView didFailProvisionalNavigation:( WKNavigation * )navigation withError:( NSError * )error
{
    // a navigation the policy above cancelled, or one the next replaced
    if ( ( [error.domain isEqualToString:NSURLErrorDomain] && error.code == NSURLErrorCancelled ) ||
         ( [error.domain isEqualToString:@"WebKitErrorDomain"] && error.code == 102 ) )
        return;
    sg_Fail( std::string( "the page did not load: " ) + ( error.localizedDescription.UTF8String ? error.localizedDescription.UTF8String : "?" ) );
}

- ( void )webViewWebContentProcessDidTerminate:( WKWebView * )webView
{
    sg_Fail( "the page's web process ended" );
}
@end

static NSWindow * sg_window = nil;
static gRcWebView * sg_webview = nil;
static gRcDelegate * sg_delegate = nil;
static gRcFiles * sg_files = nil;

// WebView2's names over WebKit's: the page needs no change (web/page/src/aa/host/desktop.ts)
static NSString * const sg_bridgeScript =
    @"(function(){"
     "var listeners=[];"
     "window.__rcDesktop={host:'wkwebview'};"
     "window.chrome=window.chrome||{};"
     "window.chrome.webview={"
     "postMessage:function(m){window.webkit.messageHandlers.rc.postMessage(String(m));},"
     "addEventListener:function(t,f){if(t==='message'&&listeners.indexOf(f)<0)listeners.push(f);},"
     "removeEventListener:function(t,f){var i=listeners.indexOf(f);if(t==='message'&&i>=0)listeners.splice(i,1);}"
     "};"
     "Object.defineProperty(window,'__rcDeliver',{value:function(text){"
     "var e={data:text};listeners.slice().forEach(function(f){try{f(e);}catch(x){setTimeout(function(){throw x;});}});"
     "}});"
     "})();";

#ifdef AA_DESKTOP_TEST_BUILD
// a test build prints what the page reports: its errors, and whether it runs in a secure context
static NSString * const sg_testScript =
    @"(function(){"
     "var say=function(t){try{window.webkit.messageHandlers.pagelog.postMessage(String(t));}catch(x){}};"
     "window.addEventListener('error',function(e){say('error: '+e.message+' at '+e.filename+':'+e.lineno);});"
     "window.addEventListener('unhandledrejection',function(e){say('rejection: '+(e.reason&&e.reason.message||e.reason));});"
     "var err=console.error;console.error=function(){say('console.error: '+Array.prototype.join.call(arguments,' '));return err.apply(console,arguments);};"
     "say('origin '+location.origin+' secure '+window.isSecureContext+' subtle '+!!(window.crypto&&crypto.subtle)+' storage '+!!window.localStorage);"
     "})();";
#endif

bool gPageHostAvailable( std::string & why )
{
    if ( !NSClassFromString( @"WKWebView" ) )
    {
        why = "WebKit is missing";
        return false;
    }
    return true;
}

bool gPageHostStart( void * window, std::string const & folder, std::string const & dataFolder )
{
    // WebKit keeps its data (local storage) in the app's own place, ~/Library/WebKit/<bundle id>; dataFolder is Windows'
    (void)dataFolder;
    @autoreleasepool
    {
        sg_window = ( __bridge NSWindow * )SDL_GetPointerProperty( SDL_GetWindowProperties( static_cast< SDL_Window * >( window ) ), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr );
        if ( !sg_window )
            return sg_Fail( "no window" ), false;
        sg_delegate = [gRcDelegate new];
        sg_files = [gRcFiles new];
        sg_files.folder = sg_String( folder );

        WKWebViewConfiguration * configuration = [WKWebViewConfiguration new];
        [configuration setURLSchemeHandler:sg_files forURLScheme:@( sg_scheme )];
        WKUserContentController * content = configuration.userContentController;
        [content addScriptMessageHandler:sg_delegate name:@"rc"];
        [content addUserScript:[[WKUserScript alloc] initWithSource:sg_bridgeScript injectionTime:WKUserScriptInjectionTimeAtDocumentStart forMainFrameOnly:YES]];
#ifdef AA_DESKTOP_TEST_BUILD
        [content addScriptMessageHandler:sg_delegate name:@"pagelog"];
        [content addUserScript:[[WKUserScript alloc] initWithSource:sg_testScript injectionTime:WKUserScriptInjectionTimeAtDocumentStart forMainFrameOnly:YES]];
#endif
        configuration.preferences.tabFocusesLinks = NO;

        NSView * parent = sg_window.contentView;
        sg_webview = [[gRcWebView alloc] initWithFrame:parent.bounds configuration:configuration];
        sg_webview.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        sg_webview.navigationDelegate = sg_delegate;
        sg_webview.UIDelegate = sg_delegate;
        sg_webview.allowsMagnification = NO;
        sg_webview.allowsBackForwardNavigationGestures = NO;
        // clear: the game shows through wherever the page draws nothing
        [sg_webview setValue:@NO forKey:@"drawsBackground"];
        if ( @available( macOS 12.0, * ) )
            sg_webview.underPageBackgroundColor = NSColor.clearColor;
#ifdef AA_DESKTOP_TEST_BUILD
        if ( @available( macOS 13.3, * ) )
            sg_webview.inspectable = YES;
        printf( "NATIVE: test build: the page is inspectable\n" );
        fflush( stdout );
#endif
        sg_webview.hidden = !sg_visible;
        sg_webview.takesInput = sg_input || sg_pointer;
        sg_webview.takesKeys = sg_input;
        [parent addSubview:sg_webview positioned:NSWindowAbove relativeTo:nil];

        NSString * start = [NSString stringWithFormat:@"%s://%s/index.html", sg_scheme, sg_host];
        if ( ![sg_webview loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:start]]] )
            return sg_Fail( "navigation refused" ), false;
    }
    sg_error.clear();
    sg_state = gPageHost_Up;
    gPageHostSetVisible( sg_visible );
    gPageHostSetInput( sg_input );
    return true;
}

gPageHostState gPageHostGetState()
{
    return sg_state;
}

std::string const & gPageHostError()
{
    return sg_error;
}

void gPageHostPost( std::string const & text )
{
    if ( !sg_webview )
        return;
    // the argument is passed as a value, never pasted into the script
    [sg_webview callAsyncJavaScript:@"if(window.__rcDeliver)window.__rcDeliver(t);"
                          arguments:@{ @"t" : sg_String( text ) }
                            inFrame:nil
                     inContentWorld:WKContentWorld.pageWorld
                  completionHandler:nil];
}

void gPageHostKeepSize( bool )
{
}

void gPageHostSetVisible( bool visible )
{
    sg_visible = visible;
    if ( sg_webview )
        sg_webview.hidden = !visible;
}

void gPageHostSetInput( bool page )
{
    sg_input = page;
    if ( !sg_webview )
        return;
    // SDL keeps a key down whose release the other side gets: its next press would count as a repeat and be dropped
    SDL_ResetKeyboard();
    sr_SDL3InputToPage = page;
    sg_webview.takesKeys = page;
    sg_webview.takesInput = page || sg_pointer;
    if ( page )
        [sg_window makeFirstResponder:sg_webview];
    else
        [sg_window makeFirstResponder:sg_window.contentView];
}

void gPageHostSetPointer( bool pointer )
{
    sg_pointer = pointer;
    if ( sg_webview )
        sg_webview.takesInput = sg_input || pointer;
}

void gPageHostSetFullscreen( bool )
{
    // a fullscreen window has its own space: the menu bar and the Dock stay away whichever view has the focus
}

void gPageHostResize( int, int )
{
    // width and height are pixels; the view follows the content view in points by itself (autoresizingMask)
    if ( sg_webview )
        sg_webview.frame = sg_window.contentView.bounds;
}

void gPageHostStop()
{
    sr_SDL3InputToPage = false;
    if ( sg_webview )
    {
        [sg_webview stopLoading];
        [sg_webview.configuration.userContentController removeAllScriptMessageHandlers];
        sg_webview.navigationDelegate = nil;
        sg_webview.UIDelegate = nil;
        [sg_webview removeFromSuperview];
    }
    sg_webview = nil;
    sg_delegate = nil;
    sg_files = nil;
    if ( sg_window )
        [sg_window makeFirstResponder:sg_window.contentView];
    sg_visible = false;
    sg_input = false;
    sg_pointer = false;
    sg_error.clear();
    sg_state = gPageHost_Off;
}

#endif
