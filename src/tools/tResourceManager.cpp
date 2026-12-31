#include "config.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <fstream>
#include <sys/types.h>

#include <string>
#include <vector>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <iostream>
#elif !defined(LIBCURL_PROTOCOL_HTTP)
#include <libxml/nanohttp.h>
#endif

#include "tConfiguration.h"
#include "tDirectories.h"
#include "tRecorder.h"
#include "tResourceManager.h"
#include "tString.h"

#include <ctype.h>

#ifdef LIBCURL_PROTOCOL_HTTP
#include <curl/curl.h>
#if defined(AA_PAGE_HOST) && !defined(__EMSCRIPTEN__)
// the desktop client: a map downloads on a thread of its own while the frames go on, and a second address holds copies
#define tRESOURCE_BACKGROUND
#include <atomic>
#include <chrono>
#include <map>
#include <memory>
#include <system_error>
#include <thread>
#endif
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/socket.h>
#include <netinet/in.h>
#endif

class tCurlGlobal
{
public:
    tCurlGlobal()
    {
        curl_global_init(CURL_GLOBAL_DEFAULT);
    };

    ~tCurlGlobal()
    {
        curl_global_cleanup();
    }
};

class tCurlLocal
{
private:
    CURL* _handle;

public:
    tCurlLocal()
    {
        // never cleaned up: a download on a background thread can still run while the program ends
        static tCurlGlobal & curlGlobal = *new tCurlGlobal;
        (void) curlGlobal;
        _handle = curl_easy_init();
    };

    ~tCurlLocal()
    {
        curl_easy_cleanup(_handle);
    }

    operator CURL*()
    {
        return _handle;
    }

    //! where the answer goes, with the byte limit
    struct Sink
    {
        std::ostream * out;
        size_t written;
        size_t maxBytes;
        bool tooLarge;
    };

    static size_t write_to_ostream(char* data, size_t size, size_t nmemb, void* sinkPointer)
    {
        Sink & sink = *static_cast<Sink*>(sinkPointer);
        size_t const bytes = size * nmemb;
        // past the limit: a short count makes curl stop with CURLE_WRITE_ERROR
        if ( bytes > sink.maxBytes - sink.written )
        {
            sink.tooLarge = true;
            return 0;
        }
        sink.out->write(data, bytes);
        sink.written += bytes;
        return bytes;
    }

    //! the address check before each connection
    struct SocketCheck
    {
        tResourceManager::FetchOptions const * options;
        bool refused;
    };

    static curl_socket_t open_checked_socket(void* checkPointer, curlsocktype purpose, struct curl_sockaddr* address)
    {
        SocketCheck & check = *static_cast<SocketCheck*>(checkPointer);
        tResourceManager::AddressKind kind = tResourceManager::Address_Refused;
        if ( purpose == CURLSOCKTYPE_IPCXN && address->family == AF_INET && address->addrlen >= sizeof(sockaddr_in) )
        {
            sockaddr_in const * in = reinterpret_cast<sockaddr_in const *>(&address->addr);
            kind = tResourceManager::ClassifyIPv4(reinterpret_cast<unsigned char const *>(&in->sin_addr));
        }
        else if ( purpose == CURLSOCKTYPE_IPCXN && address->family == AF_INET6 && address->addrlen >= sizeof(sockaddr_in6) )
        {
            sockaddr_in6 const * in6 = reinterpret_cast<sockaddr_in6 const *>(&address->addr);
            kind = tResourceManager::ClassifyIPv6(reinterpret_cast<unsigned char const *>(&in6->sin6_addr));
        }
        if ( !tResourceManager::AddressAllowed(kind, *check.options) )
        {
            check.refused = true;
            return CURL_SOCKET_BAD;
        }
        return socket(address->family, address->socktype, address->protocol);
    }
};
#endif

// server determined resource repository. The server sends it to its clients, and old clients
// can only fetch plain http: it stays http
tString tResourceManager::resRepoServer("http://resource.armagetronad.net/resource/");
// the nSettingItem is in gStuff.cpp

#if defined(LIBCURL_PROTOCOL_HTTP) || defined(__EMSCRIPTEN__)
// the official repository also serves https: fetch it that way, also when a server names it with http
static char const st_officialRepoHttp[] = "http://resource.armagetronad.net/";
static tString st_SecureRepository( tString const & repository )
{
    if ( !repository.StartsWith( st_officialRepoHttp ) )
        return repository;
    tString secure( "https://" );
    secure << repository.SubStr( 7 );
    return secure;
}
#define tRESOURCE_REPO_CLIENT "https://resource.armagetronad.net/resource/"
#else
static tString const & st_SecureRepository( tString const & repository )
{
    return repository;
}
#define tRESOURCE_REPO_CLIENT "http://resource.armagetronad.net/resource/"
#endif

// an empty file is never a resource: it is what a broken download left (an empty answer, a game that ended meanwhile)
static bool st_EmptyFile( char const * path )
{
    std::ifstream in( path, std::ios::binary );
    return in.good() && in.peek() == std::ifstream::traits_type::eof();
}

// client determined resource repository
tString tResourceManager::resRepoClient(tRESOURCE_REPO_CLIENT);
static tSettingItem<tString> conf_res_repo("RESOURCE_REPOSITORY_CLIENT", tResourceManager::resRepoClient);

#ifdef tRESOURCE_BACKGROUND
// where the desktop client looks for a map or its DTD when the official repository does not give it: this address, then
// <host>/<path> of the first one. 0: nowhere else (a configuration line cannot set an empty text)
static tString st_resourceCopies( "https://retrocycles.io/resource/" );
static tSettingItem<tString> st_resourceCopiesConf( "RESOURCE_REPOSITORY_COPIES", st_resourceCopies );
#endif

#ifndef DEDICATED
// game servers name the URLs the client fetches: by default only public internet addresses, checked at every
// connection (after each redirect and after the name lookup). A player on a LAN server can allow private ones
static bool st_resourcePrivateNetworks = false;
static tConfItem<bool> st_resourcePrivateNetworksConf("RESOURCE_PRIVATE_NETWORKS", st_resourcePrivateNetworks);
#endif

bool tResourceManager::AllowedScheme( char const * URI )
{
    if ( !URI )
        return false;
    // the scheme, lower case, up to the colon
    char scheme[8];
    size_t length = 0;
    while ( length < sizeof(scheme) - 1 && URI[length] && URI[length] != ':' )
    {
        scheme[length] = static_cast<char>( tolower( static_cast<unsigned char>( URI[length] ) ) );
        ++length;
    }
    scheme[length] = 0;
    if ( URI[length] != ':' || URI[length + 1] != '/' || URI[length + 2] != '/' )
        return false;
    return strcmp( scheme, "http" ) == 0 || strcmp( scheme, "https" ) == 0;
}

tResourceManager::AddressKind tResourceManager::ClassifyIPv4( unsigned char const * a )
{
    if ( a[0] == 0 )                                    // 0.0.0.0/8, "this network"
        return Address_Refused;
    if ( a[0] == 169 && a[1] == 254 )                   // link-local, cloud metadata
        return Address_Refused;
    if ( a[0] >= 224 )                                  // multicast, reserved, broadcast
        return Address_Refused;
    if ( a[0] == 192 && a[1] == 0 && a[2] == 0 )        // IETF protocol assignments
        return Address_Refused;
    if ( a[0] == 198 && ( a[1] & 0xfe ) == 18 )         // 198.18.0.0/15, benchmarking
        return Address_Refused;
    if ( a[0] == 127 )                                  // loopback
        return Address_Private;
    if ( a[0] == 10 )                                   // private
        return Address_Private;
    if ( a[0] == 172 && ( a[1] & 0xf0 ) == 16 )         // 172.16.0.0/12, private
        return Address_Private;
    if ( a[0] == 192 && a[1] == 168 )                   // private
        return Address_Private;
    if ( a[0] == 100 && ( a[1] & 0xc0 ) == 64 )         // 100.64.0.0/10, carrier grade NAT and VPNs
        return Address_Private;
    return Address_Public;
}

tResourceManager::AddressKind tResourceManager::ClassifyIPv6( unsigned char const * a )
{
    static unsigned char const zero[16] = { 0 };
    bool const firstTenZero = memcmp( a, zero, 10 ) == 0;

    // ::ffff:a.b.c.d, an IPv4 address
    if ( firstTenZero && a[10] == 0xff && a[11] == 0xff )
        return ClassifyIPv4( a + 12 );
    // 64:ff9b::a.b.c.d, NAT64 of an IPv4 address
    static unsigned char const nat64[12] = { 0x00, 0x64, 0xff, 0x9b, 0, 0, 0, 0, 0, 0, 0, 0 };
    if ( memcmp( a, nat64, 12 ) == 0 )
        return ClassifyIPv4( a + 12 );
    if ( memcmp( a, zero, 15 ) == 0 )
    {
        if ( a[15] == 1 )                               // ::1, loopback
            return Address_Private;
        return Address_Refused;                         // ::, unspecified (and ::0.0.0.x)
    }
    if ( firstTenZero && a[10] == 0 && a[11] == 0 )     // ::a.b.c.d, the old IPv4 compatible form
        return Address_Refused;
    if ( a[0] == 0xff )                                 // multicast
        return Address_Refused;
    if ( a[0] == 0xfe && ( a[1] & 0x80 ) == 0x80 )      // fe80::/10 link-local, fec0::/10 site-local
        return Address_Refused;
    if ( ( a[0] & 0xfe ) == 0xfc )                      // fc00::/7, unique local
        return Address_Private;
    return Address_Public;
}

bool tResourceManager::AddressAllowed( AddressKind kind, FetchOptions const & options )
{
    if ( !options.publicAddressesOnly )
        return true;
    switch ( kind )
    {
    case Address_Public:
        return true;
    case Address_Private:
        return options.allowPrivateAddresses;
    default:
        return false;
    }
}

#ifdef AA_PAGE_HOST
namespace
{
bool BrowserResourceLocal( char const * file )
{
    tString const path = tDirectories::Resource().GetReadPath( file );
    return path.Len() > 1 && !st_EmptyFile( path );
}

//! the DOCTYPE SYSTEM reference of an XML file, empty when none
std::string BrowserDoctypeSystem( char const * path )
{
    std::ifstream in( path, std::ios::binary );
    char buffer[4096];
    in.read( buffer, sizeof( buffer ) );
    std::string const head( buffer, static_cast< size_t >( in.gcount() ) );
    size_t const doctype = head.find( "<!DOCTYPE" );
    if ( doctype == std::string::npos )
        return std::string();
    size_t const system = head.find( "SYSTEM", doctype );
    if ( system == std::string::npos )
        return std::string();
    size_t const open = head.find_first_of( "\"'", system );
    if ( open == std::string::npos )
        return std::string();
    size_t const close = head.find( head[open], open + 1 );
    if ( close == std::string::npos )
        return std::string();
    return head.substr( open + 1, close - open - 1 );
}

//! "path(url)" (MAP_FILE with the download URL in brackets): the path is the resource, the URL is tried first
void SplitResource( std::string const & whole, std::string & path, std::string & inlineUrl )
{
    size_t const open = whole.find( '(' );
    path = whole.substr( 0, open );
    inlineUrl.clear();
    if ( open == std::string::npos )
        return;
    size_t const close = whole.find( ')', open + 1 );
    if ( close != std::string::npos )
        inlineUrl = whole.substr( open + 1, close - open - 1 );
}
}
#endif

#ifdef __EMSCRIPTEN__
/* The asynchronous fetch. One request at a time: fetch(url) in the page,
   the body written into the resource cache (tPathResource::GetWritePath,
   /aa/user/resource/automatic, an IDBFS mount set up by web/wasm/aa_api.js
   so it survives reloads) with FS.writeFile, then the mount is flushed.
   Status: 0 running, 1 done, 2 failed (network, CORS, non-2xx). The
   repository must allow the page's origin (Access-Control-Allow-Origin);
   the official one does not, so the page normally names a resource proxy
   (Module.__aaResourceProxy, set by aa_api.js setResourceProxy(): the
   deploy's /resource/ route, web/deploy/Caddyfile) and every URL is then
   requested as <proxy><host>/<path> instead (BrowserProxyUrl). */
EM_JS_DEPS(tResourceManager, "$UTF8ToString,$stringToNewUTF8");

EM_JS(void, tResourceFetchStart, (char const * urlPtr, char const * pathPtr), {
    var url = UTF8ToString(urlPtr);
    var path = UTF8ToString(pathPtr);
    var state = Module["__aaFetch"] = { status: 0, bytes: 0, error: "" };
    fetch(url, { mode: "cors", credentials: "omit", cache: "default" }).then(function (response) {
        if (!response.ok)
            throw new Error("HTTP " + response.status);
        return response.arrayBuffer();
    }).then(function (buffer) {
        // an empty answer is no resource: it must not stay in the cache as one
        if (!buffer.byteLength)
            throw new Error("the answer is empty");
        FS.writeFile(path, new Uint8Array(buffer));
        state.bytes = buffer.byteLength;
        state.status = 1;
        if (FS.syncfs)
            FS.syncfs(false, function (err) { if (err) console.log("BROWSER: resource cache sync failed: " + err); });
    }).catch(function (e) {
        state.error = String(e && e.message ? e.message : e);
        state.status = 2;
    });
});

EM_JS(int, tResourceFetchStatus, (), {
    var state = Module["__aaFetch"];
    return state ? state.status : 2;
});

EM_JS(int, tResourceFetchBytes, (), {
    var state = Module["__aaFetch"];
    return state ? state.bytes : 0;
});

EM_JS(char *, tResourceFetchError, (), {
    var state = Module["__aaFetch"];
    return stringToNewUTF8(state ? state.error : "no fetch");
});

// the resource proxy base set by the page ("" = fetch directly)
EM_JS(char *, tResourceProxyBase, (), {
    var base = Module["__aaResourceProxy"];
    return stringToNewUTF8(base ? String(base) : "");
});

// the page's origin ("http://host:port"; "" outside a page)
EM_JS(char *, tResourcePageOrigin, (), {
    var origin = (typeof location !== "undefined" && /^https?:$/.test(location.protocol)) ? location.origin : "";
    return stringToNewUTF8(origin);
});

namespace
{
// stdout (the browser console); the in-game console only on request
void BrowserResourceLog( std::string const & line )
{
    tConsole::BrowserLog( "resource " + line );
}

struct tBrowserFetch
{
    bool running = false;
    tString file;                       // the resource being fetched
    tString savePath;                   // where it goes
    std::vector< std::string > urls;    // candidates (original URLs), tried in order
    size_t next = 0;                    // index of the URL being fetched
    bool chained = false;               // this is the DTD of the map fetched before
};
tBrowserFetch st_fetch;

//! the URL to request: the original one, or through the resource proxy the
//! page configured: <base><host>/<path>, the scheme dropped (the proxy
//! picks https for a plain host, http for host:port; web/deploy/Caddyfile).
//! URLs on the page's own origin need no CORS and go direct.
std::string BrowserProxyUrl( std::string const & url, bool & proxied )
{
    proxied = false;
    char * basePtr = tResourceProxyBase();
    std::string base( basePtr );
    free( basePtr );
    size_t const scheme = url.find( "://" );
    if ( base.empty() || scheme == std::string::npos )
        return url;
    char * originPtr = tResourcePageOrigin();
    std::string const origin( originPtr );
    free( originPtr );
    if ( !origin.empty() && url.compare( 0, origin.size() + 1, origin + "/" ) == 0 )
        return url;
    if ( base[base.size() - 1] != '/' )
        base += '/';
    proxied = true;
    // http://host/path -> <base>host/path
    return base + url.substr( scheme + 3 );
}

void BrowserFetchNext()
{
    tBrowserFetch & f = st_fetch;
    bool proxied = false;
    std::string const request = BrowserProxyUrl( f.urls[f.next], proxied );
    BrowserResourceLog( std::string( static_cast< char const * >( f.file ) ) + " fetching from " + f.urls[f.next]
                        + ( proxied ? " via proxy " + request : std::string() ) );
    tResourceFetchStart( request.c_str(), f.savePath );
}
}

bool tResourceManager::BrowserPrefetchBegin( char const * uri, char const * spec )
{
    tBrowserFetch & f = st_fetch;
    if ( !spec || !spec[0] )
        return false;
    std::string path, inlineUrl;
    SplitResource( spec, path, inlineUrl );
    char const * file = path.c_str();
    if ( !file[0] || !tPath::IsValidPath( file ) )
        return false;
    // a fetch still marked running was left by a game that ended while it ran
    // (nothing polls it any more); the new one takes over. The old request may
    // still finish and cache its file, which does no harm.
    if ( f.running )
    {
        BrowserResourceLog( std::string( static_cast< char const * >( f.file ) ) + " fetch abandoned." );
        f.running = false;
    }
    if ( BrowserResourceLocal( file ) )
    {
        BrowserResourceLog( std::string( file ) + " cached." );
        return false;
    }
    tString const savePath = tDirectories::Resource().GetWritePath( file );
    if ( savePath.Len() <= 1 )
        return false;

    f = tBrowserFetch();
    f.file = file;
    f.savePath = savePath;
    if ( !inlineUrl.empty() )
        f.urls.push_back( inlineUrl );
    if ( uri && uri[0] && strcmp( "0", uri ) )
        f.urls.push_back( uri );
    tString const repoServer( st_SecureRepository( resRepoServer ) );
    tString const repoClient( st_SecureRepository( resRepoClient ) );
    if ( repoServer.Len() > 2 )
        f.urls.push_back( std::string( static_cast< char const * >( repoServer ) ) + file );
    if ( repoClient.Len() > 2 && repoClient != repoServer )
        f.urls.push_back( std::string( static_cast< char const * >( repoClient ) ) + file );
    if ( f.urls.empty() )
        return false;

    f.running = true;
    BrowserFetchNext();
    return true;
}

bool tResourceManager::BrowserPrefetchPoll()
{
    tBrowserFetch & f = st_fetch;
    if ( !f.running )
        return true;

    int const status = tResourceFetchStatus();
    if ( status == 0 )
        return false;

    if ( status == 2 )
    {
        char * error = tResourceFetchError();
        BrowserResourceLog( std::string( static_cast< char const * >( f.file ) ) + " fetch failed: " + error );
        free( error );
        if ( ++f.next < f.urls.size() )
        {
            BrowserFetchNext();
            return false;
        }
        remove( f.savePath );
        f.running = false;
        return true;
    }

    BrowserResourceLog( std::string( static_cast< char const * >( f.file ) ) + " fetched, " + std::to_string( tResourceFetchBytes() ) + " bytes." );

    // the map's DTD, if it is not local either
    std::string const dtd = f.chained ? std::string() : BrowserDoctypeSystem( f.savePath );
    f.running = false;
    if ( !dtd.empty() && dtd.find( "://" ) == std::string::npos && !BrowserResourceLocal( dtd.c_str() ) )
    {
        if ( BrowserPrefetchBegin( NULL, dtd.c_str() ) )
        {
            st_fetch.chained = true;
            return false;
        }
    }
    return true;
}

tString const & tResourceManager::BrowserPrefetchFile()
{
    static tString const none;
    return st_fetch.running ? st_fetch.file : none;
}
#endif

// a reason for the caller, never printed here (the caller may be a background thread)
static void st_FetchError( tString * error, char const * reason )
{
    if ( error )
        *error = reason;
}

tResourceManager::Result tResourceManager::FetchURI(const char* URI, std::ostream& o, FetchOptions const & options, tString * error)
{
    if ( !AllowedScheme( URI ) )
    {
        st_FetchError( error, "only http:// and https:// addresses are allowed" );
        return Result::ERROR_Uri;
    }
#ifdef __EMSCRIPTEN__
    {
        /* No blocking download in the event driven browser build: the
           asynchronous prefetch above runs before the map is needed and
           fills the cache; a resource that still is not there fails here
           and the caller falls back like it does natively. */
        (void) o;
        (void) options;
        st_FetchError( error, "no direct download in the browser" );
        return Result::ERROR_Uri;
    }
#elif defined(LIBCURL_PROTOCOL_HTTP)
    {
        tCurlLocal handle;
        if (nullptr == handle)
        {
            st_FetchError( error, "curl could not start" );
            return Result::ERROR_Unknown;
        }

        tCurlLocal::Sink sink = { &o, 0, options.maxBytes, false };
        tCurlLocal::SocketCheck check = { &options, false };

        // Set the URL to request
        curl_easy_setopt(handle, CURLOPT_URL, URI);
        // http and https only, also after a redirect
#if LIBCURL_VERSION_NUM >= 0x075500
        curl_easy_setopt(handle, CURLOPT_PROTOCOLS_STR, "http,https");
        curl_easy_setopt(handle, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
#else
        curl_easy_setopt(handle, CURLOPT_PROTOCOLS, (long)(CURLPROTO_HTTP | CURLPROTO_HTTPS));
        curl_easy_setopt(handle, CURLOPT_REDIR_PROTOCOLS, (long)(CURLPROTO_HTTP | CURLPROTO_HTTPS));
#endif
        // the answer goes to the stream, up to the byte limit
        curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, &tCurlLocal::write_to_ostream);
        curl_easy_setopt(handle, CURLOPT_WRITEDATA, &sink);
        curl_easy_setopt(handle, CURLOPT_MAXFILESIZE_LARGE, (curl_off_t)options.maxBytes);
        // activate failure on HTTP errors
        curl_easy_setopt(handle, CURLOPT_FAILONERROR, 1L);
        // redirects only if the caller allows them
        curl_easy_setopt(handle, CURLOPT_FOLLOWLOCATION, options.followRedirects ? 1L : 0L);
        curl_easy_setopt(handle, CURLOPT_MAXREDIRS, 5L);
        if ( options.publicAddressesOnly )
        {
            // every connection's address is checked; no proxy from the environment goes around the check
            curl_easy_setopt(handle, CURLOPT_OPENSOCKETFUNCTION, &tCurlLocal::open_checked_socket);
            curl_easy_setopt(handle, CURLOPT_OPENSOCKETDATA, &check);
            curl_easy_setopt(handle, CURLOPT_PROXY, "");
        }
        // no signals: the fetch can run on a background thread
        curl_easy_setopt(handle, CURLOPT_NOSIGNAL, 1L);
        // activate SSL verification
        curl_easy_setopt(handle, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(handle, CURLOPT_SSL_VERIFYHOST, 2L);
        // shorten timeouts (30s total; to connect 10s, less when the caller has another address)
        curl_easy_setopt(handle, CURLOPT_TIMEOUT, 30L);
        curl_easy_setopt(handle, CURLOPT_CONNECTTIMEOUT, options.connectSeconds);
        if ( options.stallSeconds > 0 )
        {
            curl_easy_setopt(handle, CURLOPT_LOW_SPEED_LIMIT, 1L);
            curl_easy_setopt(handle, CURLOPT_LOW_SPEED_TIME, options.stallSeconds);
        }
        // set user agent
        curl_easy_setopt(handle, CURLOPT_USERAGENT, "Armagetron Advanced"); // using that instead of the variable progtitle so servers always know what to expect
        // Perform the request
        CURLcode result = curl_easy_perform(handle);
        if ( sink.tooLarge || result == CURLE_FILESIZE_EXCEEDED )
        {
            st_FetchError( error, "the answer is larger than the limit" );
            return Result::ERROR_TooLarge;
        }
        if ( check.refused && result != CURLE_OK )
        {
            st_FetchError( error, "the address is not allowed" );
            return Result::ERROR_Refused;
        }
        long http_code = 0;
        curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &http_code);
        if (result != CURLE_OK)
        {
            st_FetchError( error, http_code == 404 ? "file not found (404)" : curl_easy_strerror(result) );
            bool const unreachable = result == CURLE_COULDNT_RESOLVE_HOST || result == CURLE_COULDNT_CONNECT ||
                                     result == CURLE_OPERATION_TIMEDOUT || result == CURLE_SSL_CONNECT_ERROR;
            return unreachable ? Result::ERROR_Unreachable : Result::ERROR_Unknown;
        }
        if ( http_code >= 300 && http_code < 400 )
        {
            st_FetchError( error, "redirect not followed" );
            return Result::ERROR_Refused;
        }
        // tCurlLocal cleans the handle up
    }
#else
#ifdef LIBXML_HTTP_ENABLED
    {
        void* ctxt = NULL;
        int len, rc;

        ctxt = xmlNanoHTTPOpen(URI, NULL);
        if (ctxt == NULL)
        {
            st_FetchError( error, "cannot reach the host" );
            return ERROR_Uri;
        }

        if ((rc = xmlNanoHTTPReturnCode(ctxt)) != 200)
        {
            xmlNanoHTTPClose(ctxt);
            st_FetchError( error, rc == 404 ? "file not found (404)" : "HTTP error" );
            return static_cast<tResourceManager::Result>(rc);
        }

        // xmlNanoHTTPFetchContent( ctxt, &buf, &len );
        char buf[10000];
        size_t written = 0;
        while ((len = xmlNanoHTTPRead(ctxt, buf, sizeof(buf))) > 0)
        {
            if ( static_cast<size_t>(len) > options.maxBytes - written )
            {
                xmlNanoHTTPClose(ctxt);
                st_FetchError( error, "the answer is larger than the limit" );
                return Result::ERROR_TooLarge;
            }
            written += len;
            o.write(buf, len);
        }

        xmlNanoHTTPClose(ctxt);
    }
#else
#error libcurl or libxml nanohttp required; configure should have told you. Please file a bug.
    return Result::ERROR_Unknown;
#endif
#endif
    return Result::RESULT_Ok;
}

// how the game fetches what a game server names: the client only from public addresses (RESOURCE_PRIVATE_NETWORKS
// allows private ones), the dedicated server from what its own configuration names
static tResourceManager::FetchOptions st_ResourceFetchOptions()
{
    tResourceManager::FetchOptions options( tResourceManager::MaxResourceBytes );
#ifndef DEDICATED
    options.publicAddressesOnly = true;
    options.allowPrivateAddresses = st_resourcePrivateNetworks;
#endif
    return options;
}

namespace
{
//! one resource to download: the addresses in order, and what each one gave
struct tResourceFetch
{
    struct Attempt
    {
        std::string url;
        tResourceManager::Result result;
        std::string error;
    };

    std::string file;                   // the resource
    std::string savePath;               // where it goes
    std::string part;                   // the download beside it
    std::vector< std::string > urls;
    tResourceManager::FetchOptions options;
    std::vector< Attempt > attempts;
    bool ok;

    tResourceFetch(): options( tResourceManager::MaxResourceBytes ), ok( false ) {}
};

//! the host of an address, lower case, with its port
std::string UrlHost( std::string const & url )
{
    size_t const scheme = url.find( "://" );
    if ( scheme == std::string::npos )
        return std::string();
    size_t const end = url.find_first_of( "/?#", scheme + 3 );
    std::string host = url.substr( scheme + 3, end == std::string::npos ? end : end - scheme - 3 );
    for ( size_t i = 0; i < host.size(); ++i )
        host[i] = static_cast< char >( tolower( static_cast< unsigned char >( host[i] ) ) );
    return host;
}

void AddUrl( std::vector< std::string > & urls, std::string const & url )
{
    for ( size_t i = 0; i < urls.size(); ++i )
    {
        if ( urls[i] == url )
            return;
    }
    urls.push_back( url );
}

//! the addresses in a list with semicolons, without the spaces around them
void AddUrls( std::vector< std::string > & urls, std::string const & list )
{
    size_t start = 0;
    while ( start <= list.size() )
    {
        size_t end = list.find( ';', start );
        if ( end == std::string::npos )
            end = list.size();
        size_t const first = list.find_first_not_of( ' ', start );
        if ( first != std::string::npos && first < end )
        {
            size_t const last = list.find_last_not_of( ' ', end - 1 );
            AddUrl( urls, list.substr( first, last - first + 1 ) );
        }
        start = end + 1;
    }
}

#ifdef tRESOURCE_BACKGROUND
char const st_officialHost[] = "resource.armagetronad.net";

//! the address of the copy of a map or DTD of the official repository, empty when there is none
std::string CopyUrl( std::string const & url )
{
    std::string base( static_cast< char const * >( st_resourceCopies ) );
    if ( base.empty() || base == "0" || UrlHost( url ) != st_officialHost || url.size() < 5 )
        return std::string();
    std::string const extension = url.substr( url.size() - 4 );
    if ( ( extension != ".xml" && extension != ".dtd" ) || url.find_first_of( "?#" ) != std::string::npos )
        return std::string();
    if ( base[base.size() - 1] != '/' )
        base += '/';
    size_t const path = url.find( '/', url.find( "://" ) + 3 );
    return path == std::string::npos ? std::string() : base + st_officialHost + url.substr( path );
}

// the hosts that did not answer, and when: for a while they are asked last. Main thread only
std::map< std::string, std::chrono::steady_clock::time_point > st_silentHosts;

bool Silent( std::string const & host )
{
    std::map< std::string, std::chrono::steady_clock::time_point >::iterator found = st_silentHosts.find( host );
    if ( found == st_silentHosts.end() )
        return false;
    if ( std::chrono::steady_clock::now() - found->second < std::chrono::minutes( 10 ) )
        return true;
    st_silentHosts.erase( found );
    return false;
}
#endif

}

std::vector< std::string > tResourceManager::ResourceUrls( std::string const & named, char const * file )
{
    std::vector< std::string > urls;
    AddUrls( urls, named );
    tString const repoServer( st_SecureRepository( resRepoServer ) );
    tString const repoClient( st_SecureRepository( resRepoClient ) );
    if ( repoServer.Len() > 2 )
        AddUrls( urls, std::string( static_cast< char const * >( repoServer ) ) + file );
    if ( repoClient.Len() > 2 )
        AddUrls( urls, std::string( static_cast< char const * >( repoClient ) ) + file );

#ifdef tRESOURCE_BACKGROUND
    size_t const first = urls.size();
    for ( size_t i = 0; i < first; ++i )
    {
        std::string const copy = CopyUrl( urls[i] );
        if ( !copy.empty() )
            AddUrl( urls, copy );
    }
    // the hosts that gave no answer a short time ago go last
    std::vector< std::string > answering, silent;
    for ( size_t i = 0; i < urls.size(); ++i )
        ( Silent( UrlHost( urls[i] ) ) ? silent : answering ).push_back( urls[i] );
    answering.insert( answering.end(), silent.begin(), silent.end() );
    urls.swap( answering );
#endif
    return urls;
}

namespace
{
void ReportStart( std::string const & url )
{
    con << tOutput( "$resource_downloading", url.c_str() );
}

void ReportEnd( tResourceFetch::Attempt const & attempt )
{
    if ( attempt.result == tResourceManager::RESULT_Ok )
    {
        con << "OK\n";
        return;
    }
    con << tOutput( "$resource_fetch_failed", attempt.url.c_str(), attempt.error.c_str() );
#ifndef DEDICATED
    if ( attempt.result == tResourceManager::ERROR_Refused )
        con << tOutput( "$resource_private_refused" );
#endif
}

//! downloads from one address
tResourceFetch::Attempt FetchFrom( tResourceFetch const & fetch, std::string const & url )
{
    // the answer goes beside the resource first and takes its name only when it is whole: a game that ends during the
    // download leaves no broken resource in the cache, which would be read from then on
    tResourceFetch::Attempt attempt;
    attempt.url = url;
    attempt.result = tResourceManager::ERROR_FileAccess;
    attempt.error = "the file could not be written";
    char const * const part = fetch.part.c_str();
    char const * const savePath = fetch.savePath.c_str();

    try
    {
        tResourceManager::FetchOptions options = fetch.options;
#ifdef tRESOURCE_BACKGROUND
        // the copy comes next: no long wait for a host that is down
        if ( UrlHost( url ) == st_officialHost && fetch.urls.size() > 1 )
        {
            options.connectSeconds = 4;
            options.stallSeconds = 5;
        }
#endif
        std::ofstream o( part, std::ios::out );
        tString error;
        tResourceManager::Result const result = tResourceManager::FetchURI( url.c_str(), o, options, &error );
        bool const empty = o.tellp() <= std::streampos( 0 );
        o.close();
        if ( result != tResourceManager::RESULT_Ok )
        {
            attempt.result = result;
            attempt.error = static_cast< char const * >( error );
        }
        else if ( o && empty )
        {
            attempt.result = tResourceManager::ERROR_Unknown;
            attempt.error = "the answer is empty";
        }
        else if ( o )
        {
            // rename does not replace a file on Windows
            remove( savePath );
            if ( rename( part, savePath ) == 0 )
            {
                attempt.result = tResourceManager::RESULT_Ok;
                attempt.error.clear();
                return attempt;
            }
        }
    }
    catch ( ... )
    {
    }
    remove( part );
    return attempt;
}

//! tries the addresses in order until one gives the resource. console: report each step (main thread only)
void Fetch( tResourceFetch & fetch, bool console )
{
    std::vector< std::string > silent;
    for ( size_t i = 0; i < fetch.urls.size() && !fetch.ok; ++i )
    {
        // a second address on a host that did not answer now is not worth another wait
        std::string const host = UrlHost( fetch.urls[i] );
        bool skip = false;
        for ( size_t k = 0; k < silent.size(); ++k )
            skip = skip || silent[k] == host;
        if ( skip )
            continue;

        if ( console )
            ReportStart( fetch.urls[i] );
        fetch.attempts.push_back( FetchFrom( fetch, fetch.urls[i] ) );
        tResourceFetch::Attempt const & attempt = fetch.attempts.back();
        if ( console )
            ReportEnd( attempt );
        fetch.ok = attempt.result == tResourceManager::RESULT_Ok;
        if ( attempt.result == tResourceManager::ERROR_Unreachable )
            silent.push_back( host );
    }
}

//! after a fetch, on the main thread: which hosts answer
void RememberHosts( tResourceFetch const & fetch )
{
#ifdef tRESOURCE_BACKGROUND
    for ( size_t i = 0; i < fetch.attempts.size(); ++i )
    {
        std::string const host = UrlHost( fetch.attempts[i].url );
        if ( fetch.attempts[i].result == tResourceManager::ERROR_Unreachable )
            st_silentHosts[host] = std::chrono::steady_clock::now();
        else
            st_silentHosts.erase( host );
    }
#else
    (void) fetch;
#endif
}

#ifdef tRESOURCE_BACKGROUND
//! a download on its own thread. The thread holds it too: a game that ends meanwhile only lets go of it
struct tBackgroundFetch: public tResourceFetch
{
    std::atomic< bool > done;
    bool chained;                       // the DTD of the map fetched before
    std::string dtd;                    // the DOCTYPE's file, when the download gave one

    tBackgroundFetch(): done( false ), chained( false ) {}
};
std::shared_ptr< tBackgroundFetch > st_background;

//! the downloads that just failed: the code that needs the file next reports them and does not wait for them again
struct tFailedFetch
{
    std::vector< tResourceFetch::Attempt > attempts;
    std::chrono::steady_clock::time_point when;
};
std::map< std::string, tFailedFetch > st_failedFetches;

//! true if the file just failed to download in the background; the console gets the reasons
bool TakeFailedFetch( char const * file )
{
    std::map< std::string, tFailedFetch >::iterator found = st_failedFetches.find( file );
    if ( found == st_failedFetches.end() )
        return false;
    tFailedFetch const failed = found->second;
    st_failedFetches.erase( found );
    if ( std::chrono::steady_clock::now() - failed.when > std::chrono::seconds( 10 ) )
        return false;
    for ( size_t i = 0; i < failed.attempts.size(); ++i )
    {
        ReportStart( failed.attempts[i].url );
        ReportEnd( failed.attempts[i] );
    }
    return true;
}
#endif
}

#ifdef tRESOURCE_BACKGROUND
bool tResourceManager::BrowserPrefetchBegin( char const * uri, char const * spec )
{
    // a recording holds what the game does frame by frame, not when a download ends: there the game waits for it
    if ( !spec || !spec[0] || tRecorder::IsRunning() )
        return false;
    std::string path, inlineUrl;
    SplitResource( spec, path, inlineUrl );
    if ( path.empty() || !tPath::IsValidPath( path.c_str() ) || BrowserResourceLocal( path.c_str() ) )
        return false;
    // still on its way from before (the player left the game and came back)
    if ( st_background && st_background->file == path )
        return true;
    tString const savePath = tDirectories::Resource().GetWritePath( path.c_str() );
    if ( savePath.Len() <= 1 )
        return false;

    std::string named = inlineUrl;
    if ( uri && uri[0] && strcmp( "0", uri ) )
        named += std::string( ";" ) + uri;

    std::shared_ptr< tBackgroundFetch > const fetch = std::make_shared< tBackgroundFetch >();
    fetch->file = path;
    fetch->savePath = static_cast< char const * >( savePath );
    // a download that was left can still write: each one has its own file
    static int count = 0;
    fetch->part = fetch->savePath + ".part" + std::to_string( ++count );
    fetch->urls = tResourceManager::ResourceUrls( named, path.c_str() );
    fetch->options = st_ResourceFetchOptions();
    if ( fetch->urls.empty() )
        return false;
    // here, not on the thread: the first use sets curl up
    tCurlLocal curl;
    try
    {
        std::thread( [fetch]
        {
            Fetch( *fetch, false );
            // read here: the first open of a new file can take a second on Windows (a virus scanner), which would be a
            // still frame in the game. The next open is quick
            if ( fetch->ok )
                fetch->dtd = BrowserDoctypeSystem( fetch->savePath.c_str() );
            fetch->done = true;
        } ).detach();
    }
    catch ( std::system_error const & )
    {
        return false;
    }
    st_failedFetches.erase( path );
    st_background = fetch;
    con << tOutput( "$resource_not_cached", path.c_str() );
    return true;
}

bool tResourceManager::BrowserPrefetchPoll()
{
    if ( !st_background )
        return true;
    if ( !st_background->done )
        return false;
    std::shared_ptr< tBackgroundFetch > const fetch = st_background;
    st_background.reset();
    RememberHosts( *fetch );
    if ( !fetch->ok )
    {
        tFailedFetch & failed = st_failedFetches[fetch->file];
        failed.attempts = fetch->attempts;
        failed.when = std::chrono::steady_clock::now();
        return true;
    }
    for ( size_t i = 0; i < fetch->attempts.size(); ++i )
    {
        ReportStart( fetch->attempts[i].url );
        ReportEnd( fetch->attempts[i] );
    }

    // the map's DTD, if it is not local either
    std::string const dtd = fetch->chained ? std::string() : fetch->dtd;
    if ( !dtd.empty() && dtd.find( "://" ) == std::string::npos && BrowserPrefetchBegin( NULL, dtd.c_str() ) )
    {
        st_background->chained = true;
        return false;
    }
    return true;
}

tString const & tResourceManager::BrowserPrefetchFile()
{
    static tString file;
    file = st_background ? st_background->file.c_str() : "";
    return file;
}
#elif defined(AA_PAGE_HOST) && !defined(__EMSCRIPTEN__)
// a desktop client without libcurl: every download waits in locateResource
bool tResourceManager::BrowserPrefetchBegin( char const *, char const * )
{
    return false;
}

bool tResourceManager::BrowserPrefetchPoll()
{
    return true;
}

tString const & tResourceManager::BrowserPrefetchFile()
{
    static tString const none;
    return none;
}
#endif

/*
Allows for the fetching and caching of ressources available on the web,
such as maps (xml), texture (jpg, gif, bmp), sound and models.
Nota: On some forums (such as forums3.armagetronad.net), it is possible
for the download link not give information about the filename or type,
ie: https://forums3.armagetronad.net/download/file.php?id=1191. This is
why the filename parameter is required.
Parameters:
uri: The full uri to obtain the ressource
filename: The filename to use for the local ressource
Return a file handle to the ressource
NOTE: There must be *at least* one directory level, even if it is ./
*/
tString tResourceManager::locateResource(const char *uri, const char *file) {
    tString filepath, a_uri = tString(), savepath;

    char * to_free = NULL; // string to delete later

    {
        char const *pos, *posb;
        char *nf;
        size_t l;

        // Step 1: If 'file' has an open paren, cut everything after it off
        if ( (pos = strchr(file, '(')) ) {
            l = (size_t)(pos - file);
            nf = (char*)malloc((l + 1) * sizeof(char));
            strncpy(nf, file, l);
            nf[l] = '\0';
            file = nf;
            to_free = nf;

            // Step 2: Extract URI, if any
            ++pos;
            if ( (posb = strchr(pos, ')')) ) {
                l = (size_t)(posb - pos);
                nf = (char*)malloc((l + 1) * sizeof(char));
                strncpy(nf, pos, l);
                nf[l] = '\0';
                a_uri << nf << ';';
                free( nf );
            }
        }
    }
    // Validate paths and determine detination savepath
    if (!file || file[0] == '\0') {
        con << tOutput( "$resource_no_filename" );
        free( to_free );
        return (tString) NULL;
    }
    if (file[0] == '/' || file[0] == '\\') {
        con << tOutput( "$resource_abs_path" );
        free( to_free );
        return (tString) NULL;
    }
    savepath = tDirectories::Resource().GetWritePath(file);
    if (savepath == "") {
        con << tOutput( "$resource_no_writepath" );
        free( to_free );
        return (tString) NULL;
    }

    // Do we have this file locally ?
    filepath = tDirectories::Resource().GetReadPath(file);

    if (filepath != "" && !st_EmptyFile(filepath))
    {
        if ( NULL != to_free )
            free( to_free );
        return filepath;
    }

    con << tOutput( "$resource_not_cached", file );
#ifdef tRESOURCE_BACKGROUND
    if ( TakeFailedFetch( file ) )
    {
        free( to_free );
        return (tString) NULL;
    }
#endif

    // Some sort of File not found
    if (uri && strcmp("0", uri))
        a_uri << uri << ';';

    tResourceFetch fetch;
    fetch.file = file;
    fetch.savePath = static_cast<char const *>(savepath);
    fetch.part = fetch.savePath + ".part";
    fetch.urls = ResourceUrls( std::string( static_cast<char const *>(a_uri) ), file );
    fetch.options = st_ResourceFetchOptions();
    Fetch( fetch, true );
    RememberHosts( fetch );

    if ( NULL != to_free )
        free( to_free );

    if (!fetch.ok)
        return (tString) NULL;
    return savepath;
}

FILE* tResourceManager::openResource(const char *uri, const char *file) {
    tString filepath;
    filepath = locateResource(uri, file);
    if ( filepath.Len() <= 1 )
        return NULL;
    return fopen((const char *)filepath, "r");
}

static void RInclude(std::istream& s)
{
    // forbid CASACL
    tCasaclPreventer preventer;

    tString file;
    s >> file;

    tString rclcl = tResourceManager::locateResource(NULL, file);
    if ( rclcl ) {
        std::ifstream rc(rclcl);
        tConfItemBase::LoadAll(rc, false );
        return;
    }

    con << tOutput( "$config_rinclude_not_found", file );
}

static tConfItemFunc s_RInclude("RINCLUDE",  &RInclude);

