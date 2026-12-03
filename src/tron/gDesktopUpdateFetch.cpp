// See gDesktopUpdateFetch.h.

#include "gDesktopUpdateCore.h"
#include "gDesktopUpdateFetch.h"

#include <cstring>
#include <vector>

#ifdef WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#else
#include <dlfcn.h>
#endif

#ifdef WIN32
static bool FetchWin( std::string const & url, std::function< bool( char const *, size_t ) > const & sink, int limitMs )
{
    int const size = MultiByteToWideChar( CP_UTF8, 0, url.c_str(), -1, nullptr, 0 );
    std::wstring wide( size_t( size > 0 ? size : 1 ), L'\0' );
    MultiByteToWideChar( CP_UTF8, 0, url.c_str(), -1, &wide[0], size );
    URL_COMPONENTS parts;
    memset( &parts, 0, sizeof( parts ) );
    parts.dwStructSize = sizeof( parts );
    wchar_t host[256], path[2048];
    parts.lpszHostName = host;
    parts.dwHostNameLength = 256;
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = 2048;
    if ( !WinHttpCrackUrl( wide.c_str(), 0, 0, &parts ) )
        return false;
    bool const secure = parts.nScheme == INTERNET_SCHEME_HTTPS;

    bool good = false;
    HINTERNET session = WinHttpOpen( L"Retrocycles-Desktop-Updater", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0 );
    if ( !session )
        return false;
    // resolve, connect, send, receive: a stuck server costs this thread a while, and no frame
    // a time limit (the check at the start) applies to each step: the caller stops the whole check at its own limit
    if ( limitMs > 0 )
        WinHttpSetTimeouts( session, limitMs, limitMs, limitMs, limitMs );
    else
        WinHttpSetTimeouts( session, 15000, 15000, 30000, 30000 );
    HINTERNET connection = WinHttpConnect( session, host, parts.nPort, 0 );
    HINTERNET request = connection ? WinHttpOpenRequest( connection, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0 ) : nullptr;
    if ( request && WinHttpSendRequest( request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0 ) && WinHttpReceiveResponse( request, nullptr ) )
    {
        DWORD status = 0, length = sizeof( status );
        WinHttpQueryHeaders( request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &length, WINHTTP_NO_HEADER_INDEX );
        if ( status == 200 )
        {
            std::vector< char > buffer( 65536 );
            good = true;
            while ( true )
            {
                DWORD got = 0;
                if ( !WinHttpReadData( request, buffer.data(), DWORD( buffer.size() ), &got ) )
                {
                    good = false;
                    break;
                }
                if ( got == 0 )
                    break;
                if ( !sink( buffer.data(), got ) )
                {
                    good = false;
                    break;
                }
            }
        }
    }
    if ( request )
        WinHttpCloseHandle( request );
    if ( connection )
        WinHttpCloseHandle( connection );
    WinHttpCloseHandle( session );
    return good;
}

static bool PostWin( std::string const & url, std::string const & body, std::string const & bearer, std::string & response, long & status )
{
    int const size = MultiByteToWideChar( CP_UTF8, 0, url.c_str(), -1, nullptr, 0 );
    std::wstring wide( size_t( size > 0 ? size : 1 ), L'\0' );
    MultiByteToWideChar( CP_UTF8, 0, url.c_str(), -1, &wide[0], size );
    URL_COMPONENTS parts;
    memset( &parts, 0, sizeof( parts ) );
    parts.dwStructSize = sizeof( parts );
    wchar_t host[256], path[2048];
    parts.lpszHostName = host;
    parts.dwHostNameLength = 256;
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = 2048;
    if ( !WinHttpCrackUrl( wide.c_str(), 0, 0, &parts ) )
        return false;
    bool const secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
    bool good = false;
    HINTERNET session = WinHttpOpen( L"Retrocycles-Desktop", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0 );
    if ( !session )
        return false;
    WinHttpSetTimeouts( session, 10000, 10000, 15000, 15000 );
    HINTERNET connection = WinHttpConnect( session, host, parts.nPort, 0 );
    HINTERNET request = connection ? WinHttpOpenRequest( connection, L"POST", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0 ) : nullptr;
    if ( request )
    {
        DWORD noRedirects = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        WinHttpSetOption( request, WINHTTP_OPTION_REDIRECT_POLICY, &noRedirects, sizeof( noRedirects ) );
        std::wstring headers = L"Content-Type: application/json\r\n";
        if ( !bearer.empty() )
            headers += L"Authorization: Bearer " + std::wstring( bearer.begin(), bearer.end() ) + L"\r\n";
        if ( WinHttpSendRequest( request, headers.c_str(), DWORD( -1 ), const_cast< char * >( body.data() ), DWORD( body.size() ), DWORD( body.size() ), 0 ) && WinHttpReceiveResponse( request, nullptr ) )
        {
            DWORD code = 0, length = sizeof( code );
            WinHttpQueryHeaders( request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &length, WINHTTP_NO_HEADER_INDEX );
            status = long( code );
            good = true;
            char buffer[ 4096 ];
            DWORD got = 0;
            while ( response.size() < 65536 && WinHttpReadData( request, buffer, sizeof( buffer ), &got ) && got )
                response.append( buffer, got );
        }
    }
    if ( request )
        WinHttpCloseHandle( request );
    if ( connection )
        WinHttpCloseHandle( connection );
    WinHttpCloseHandle( session );
    return good;
}
static bool StreamWin( std::string const & url, std::vector< std::string > const & headers, std::function< bool( char const *, size_t ) > const & sink, int quietMs )
{
    int const size = MultiByteToWideChar( CP_UTF8, 0, url.c_str(), -1, nullptr, 0 );
    std::wstring wide( size_t( size > 0 ? size : 1 ), L'\0' );
    MultiByteToWideChar( CP_UTF8, 0, url.c_str(), -1, &wide[0], size );
    URL_COMPONENTS parts;
    memset( &parts, 0, sizeof( parts ) );
    parts.dwStructSize = sizeof( parts );
    wchar_t host[256], path[2048];
    parts.lpszHostName = host;
    parts.dwHostNameLength = 256;
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = 2048;
    if ( !WinHttpCrackUrl( wide.c_str(), 0, 0, &parts ) )
        return false;
    bool const secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
    bool good = false;
    HINTERNET session = WinHttpOpen( L"Retrocycles-Desktop", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0 );
    if ( !session )
        return false;
    // the receive limit is the quiet one: a stream answers each heartbeat
    WinHttpSetTimeouts( session, 15000, 15000, 15000, quietMs );
    HINTERNET connection = WinHttpConnect( session, host, parts.nPort, 0 );
    HINTERNET request = connection ? WinHttpOpenRequest( connection, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0 ) : nullptr;
    if ( request )
    {
        DWORD noRedirects = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        WinHttpSetOption( request, WINHTTP_OPTION_REDIRECT_POLICY, &noRedirects, sizeof( noRedirects ) );
        std::wstring extra;
        for ( std::string const & h : headers )
            extra += std::wstring( h.begin(), h.end() ) + L"\r\n";
        if ( WinHttpSendRequest( request, extra.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : extra.c_str(), extra.empty() ? 0 : DWORD( -1 ), WINHTTP_NO_REQUEST_DATA, 0, 0, 0 ) && WinHttpReceiveResponse( request, nullptr ) )
        {
            DWORD status = 0, length = sizeof( status );
            WinHttpQueryHeaders( request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &length, WINHTTP_NO_HEADER_INDEX );
            if ( status == 200 )
            {
                good = true;
                std::vector< char > buffer( 16384 );
                while ( true )
                {
                    DWORD got = 0;
                    if ( !WinHttpReadData( request, buffer.data(), DWORD( buffer.size() ), &got ) )
                    {
                        good = false;
                        break;
                    }
                    if ( got == 0 )
                        break;
                    if ( !sink( buffer.data(), got ) )
                    {
                        good = false;
                        break;
                    }
                }
            }
        }
    }
    if ( request )
        WinHttpCloseHandle( request );
    if ( connection )
        WinHttpCloseHandle( connection );
    WinHttpCloseHandle( session );
    return good;
}

#else
// libcurl if the system has it: a client must not fail to start for its updater. No libcurl: no updates, and it says so in update.log.
namespace
{
typedef void * ( *CurlInit )();
typedef int ( *CurlSetopt )( void *, int, ... );
typedef int ( *CurlPerform )( void * );
typedef void ( *CurlCleanup )( void * );
typedef int ( *CurlGetinfo )( void *, int, ... );
struct Curl
{
    CurlInit init = nullptr;
    CurlSetopt setopt = nullptr;
    CurlPerform perform = nullptr;
    CurlCleanup cleanup = nullptr;
    CurlGetinfo getinfo = nullptr;
    void * ( *slistAppend )( void *, char const * ) = nullptr;
    void ( *slistFree )( void * ) = nullptr;
    bool Load()
    {
#ifdef __APPLE__
        // the system's own (Apple's TLS and the system's certificates)
        void * library = dlopen( "/usr/lib/libcurl.4.dylib", RTLD_NOW | RTLD_LOCAL );
#else
        void * library = dlopen( "libcurl.so.4", RTLD_NOW | RTLD_LOCAL );
        if ( !library )
            library = dlopen( "libcurl-gnutls.so.4", RTLD_NOW | RTLD_LOCAL );
#endif
        if ( !library )
            return false;
        init = reinterpret_cast< CurlInit >( dlsym( library, "curl_easy_init" ) );
        setopt = reinterpret_cast< CurlSetopt >( dlsym( library, "curl_easy_setopt" ) );
        perform = reinterpret_cast< CurlPerform >( dlsym( library, "curl_easy_perform" ) );
        cleanup = reinterpret_cast< CurlCleanup >( dlsym( library, "curl_easy_cleanup" ) );
        getinfo = reinterpret_cast< CurlGetinfo >( dlsym( library, "curl_easy_getinfo" ) );
        slistAppend = reinterpret_cast< void * ( * )( void *, char const * ) >( dlsym( library, "curl_slist_append" ) );
        slistFree = reinterpret_cast< void ( * )( void * ) >( dlsym( library, "curl_slist_free_all" ) );
        return init && setopt && perform && cleanup && getinfo && slistAppend && slistFree;
    }
};
// the numbers from curl.h: its ABI keeps them
enum
{
    OPT_URL = 10002,
    OPT_WRITEFUNCTION = 20011,
    OPT_WRITEDATA = 10001,
    OPT_FOLLOWLOCATION = 52,
    OPT_MAXREDIRS = 68,
    OPT_CONNECTTIMEOUT = 78,
    OPT_LOW_SPEED_LIMIT = 19,
    OPT_LOW_SPEED_TIME = 20,
    OPT_NOSIGNAL = 99,
    OPT_USERAGENT = 10018,
    OPT_REDIR_PROTOCOLS = 182,
    OPT_POSTFIELDS = 10015,
    OPT_POSTFIELDSIZE = 60,
    OPT_HTTPHEADER = 10023,
    OPT_TIMEOUT = 13,
    OPT_TIMEOUT_MS = 155,
    OPT_CONNECTTIMEOUT_MS = 156,
    INFO_RESPONSE_CODE = 0x200002,
    PROTO_HTTPS = 2
};
typedef std::function< bool( char const *, size_t ) > Sink;
size_t CurlWrite( char * data, size_t size, size_t count, void * sink )
{
    return ( *static_cast< Sink const * >( sink ) )( data, size * count ) ? size * count : 0;
}
}

static bool FetchCurl( std::string const & url, std::function< bool( char const *, size_t ) > const & sink, int limitMs )
{
    static Curl curl;
    static bool const loaded = curl.Load();
    if ( !loaded )
        return false;
    void * handle = curl.init();
    if ( !handle )
        return false;
    // the body only of a 200: an error page is no package. The write function learns that from this wrapper.
    Sink wrapped = sink;
    curl.setopt( handle, OPT_URL, url.c_str() );
    curl.setopt( handle, OPT_WRITEFUNCTION, CurlWrite );
    curl.setopt( handle, OPT_WRITEDATA, &wrapped );
    curl.setopt( handle, OPT_FOLLOWLOCATION, 1L );
    curl.setopt( handle, OPT_MAXREDIRS, 5L );
    curl.setopt( handle, OPT_REDIR_PROTOCOLS, long( PROTO_HTTPS ) );
    if ( limitMs > 0 )
    {
        curl.setopt( handle, OPT_CONNECTTIMEOUT_MS, long( limitMs ) );
        curl.setopt( handle, OPT_TIMEOUT_MS, long( limitMs ) );
    }
    else
        curl.setopt( handle, OPT_CONNECTTIMEOUT, 15L );
    curl.setopt( handle, OPT_LOW_SPEED_LIMIT, 1L );
    curl.setopt( handle, OPT_LOW_SPEED_TIME, 30L );
    curl.setopt( handle, OPT_NOSIGNAL, 1L );
    curl.setopt( handle, OPT_USERAGENT, "Retrocycles-Desktop-Updater" );
    int const result = curl.perform( handle );
    long status = 0;
    curl.getinfo( handle, INFO_RESPONSE_CODE, &status );
    curl.cleanup( handle );
    return result == 0 && status == 200;
}

static bool PostCurl( std::string const & url, std::string const & body, std::string const & bearer, std::string & response, long & status )
{
    static Curl curl;
    static bool const loaded = curl.Load();
    if ( !loaded )
        return false;
    void * handle = curl.init();
    if ( !handle )
        return false;
    void * headers = curl.slistAppend( nullptr, "Content-Type: application/json" );
    if ( !bearer.empty() )
        headers = curl.slistAppend( headers, ( "Authorization: Bearer " + bearer ).c_str() );
    Sink sink = [ &response ]( char const * data, size_t size )
    {
        if ( response.size() + size > 65536 )
            return false;
        response.append( data, size );
        return true;
    };
    curl.setopt( handle, OPT_URL, url.c_str() );
    curl.setopt( handle, OPT_HTTPHEADER, headers );
    curl.setopt( handle, OPT_POSTFIELDS, body.c_str() );
    curl.setopt( handle, OPT_POSTFIELDSIZE, long( body.size() ) );
    curl.setopt( handle, OPT_WRITEFUNCTION, CurlWrite );
    curl.setopt( handle, OPT_WRITEDATA, &sink );
    curl.setopt( handle, OPT_CONNECTTIMEOUT, 10L );
    curl.setopt( handle, OPT_TIMEOUT, 20L );
    curl.setopt( handle, OPT_NOSIGNAL, 1L );
    curl.setopt( handle, OPT_USERAGENT, "Retrocycles-Desktop" );
    int const result = curl.perform( handle );
    curl.getinfo( handle, INFO_RESPONSE_CODE, &status );
    curl.cleanup( handle );
    curl.slistFree( headers );
    return result == 0;
}
static bool StreamCurl( std::string const & url, std::vector< std::string > const & headers, std::function< bool( char const *, size_t ) > const & sink, int quietMs )
{
    static Curl curl;
    static bool const loaded = curl.Load();
    if ( !loaded )
        return false;
    void * handle = curl.init();
    if ( !handle )
        return false;
    void * list = nullptr;
    for ( std::string const & h : headers )
        list = curl.slistAppend( list, h.c_str() );
    Sink wrapped = sink;
    curl.setopt( handle, OPT_URL, url.c_str() );
    if ( list )
        curl.setopt( handle, OPT_HTTPHEADER, list );
    curl.setopt( handle, OPT_WRITEFUNCTION, CurlWrite );
    curl.setopt( handle, OPT_WRITEDATA, &wrapped );
    curl.setopt( handle, OPT_CONNECTTIMEOUT, 15L );
    // no total limit: a quiet stream ends after quietMs without a byte
    curl.setopt( handle, OPT_LOW_SPEED_LIMIT, 1L );
    curl.setopt( handle, OPT_LOW_SPEED_TIME, long( quietMs / 1000 > 0 ? quietMs / 1000 : 1 ) );
    curl.setopt( handle, OPT_NOSIGNAL, 1L );
    curl.setopt( handle, OPT_USERAGENT, "Retrocycles-Desktop" );
    int const result = curl.perform( handle );
    long status = 0;
    curl.getinfo( handle, INFO_RESPONSE_CODE, &status );
    curl.cleanup( handle );
    if ( list )
        curl.slistFree( list );
    return result == 0 && status == 200;
}

#endif

bool gDesktopUpdate::HttpPostJson( std::string const & url, std::string const & body, std::string const & bearer, std::string & response, long & status )
{
    response.clear();
    status = 0;
    if ( !gDesktopUpdate::SafeUrl( url ) )
        return false;
#ifdef WIN32
    return PostWin( url, body, bearer, response, status );
#else
    return PostCurl( url, body, bearer, response, status );
#endif
}

bool gDesktopUpdate::HttpGetStream( std::string const & url, std::vector< std::string > const & headers, std::function< bool( char const *, size_t ) > const & sink, int quietMs )
{
    if ( !gDesktopUpdate::SafeUrl( url ) )
        return false;
#ifdef WIN32
    return StreamWin( url, headers, sink, quietMs );
#else
    return StreamCurl( url, headers, sink, quietMs );
#endif
}

bool gDesktopUpdate::HttpFetch( std::string const & url, std::function< bool( char const *, size_t ) > const & sink, int limitMs )
{
    if ( !gDesktopUpdate::SafeUrl( url ) )
        return false;
#ifdef WIN32
    return FetchWin( url, sink, limitMs );
#else
    return FetchCurl( url, sink, limitMs );
#endif
}

