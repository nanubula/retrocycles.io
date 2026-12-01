// See gDesktopNet.h.

#include "gDesktopNet.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

#ifdef WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winhttp.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace gDesktopNet
{

State Decide( Route v4, Route v6, bool proxy )
{
    if ( v4 == Route::Some || v6 == Route::Some )
        return State::Online;
    if ( v4 == Route::None && v6 == Route::None )
        return proxy ? State::Unknown : State::Offline;
    return State::Unknown;
}

Route FromFailure( Failure failure )
{
    return failure == Failure::Other ? Route::Unknown : Route::None;
}

Failure Classify( int error, bool fromSocket )
{
#ifdef WIN32
    if ( error == WSAENETUNREACH || error == WSAEHOSTUNREACH )
        return Failure::NoRoute;
    if ( fromSocket && ( error == WSAEAFNOSUPPORT || error == WSAEPROTONOSUPPORT ) )
        return Failure::NoFamily;
#else
    if ( error == ENETUNREACH || error == EHOSTUNREACH )
        return Failure::NoRoute;
    if ( fromSocket && ( error == EAFNOSUPPORT || error == EPROTONOSUPPORT ) )
        return Failure::NoFamily;
#endif
    return Failure::Other;
}

char const * Name( State state )
{
    switch ( state )
    {
    case State::Offline:
        return "offline";
    case State::Online:
        return "online";
    default:
        return "unknown";
    }
}

State ParseOverride( std::string const & text )
{
    std::istringstream in( text );
    std::string word;
    in >> word;
    if ( word == "offline" )
        return State::Offline;
    if ( word == "online" )
        return State::Online;
    return State::Unknown;
}

int NextCheckMs( State state, double secondsInState )
{
    if ( state != State::Offline )
        return 10000;
    if ( secondsInState < 60 )
        return 2000;
    if ( secondsInState < 300 )
        return 10000;
    return 60000;
}

// ---- the OS ----

#ifdef WIN32
static void StartWinsock()
{
    static bool done = false;
    static std::mutex mutex;
    std::lock_guard< std::mutex > lock( mutex );
    if ( done )
        return;
    WSADATA data;
    done = WSAStartup( MAKEWORD( 2, 2 ), &data ) == 0;
}
#endif

Route LookUp( bool ipv6 )
{
#ifdef WIN32
    StartWinsock();
    typedef SOCKET Socket;
    Socket const bad = INVALID_SOCKET;
#else
    typedef int Socket;
    Socket const bad = -1;
#endif
    // documentation addresses (RFC 5737, RFC 3849): nothing is sent there, only the route is looked up
    sockaddr_storage address;
    memset( &address, 0, sizeof( address ) );
    socklen_t length = 0;
    if ( ipv6 )
    {
        sockaddr_in6 * const a = reinterpret_cast< sockaddr_in6 * >( &address );
        a->sin6_family = AF_INET6;
        a->sin6_port = htons( 9 );
        static unsigned char const bytes[16] = { 0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };
        memcpy( &a->sin6_addr, bytes, 16 );
        length = sizeof( sockaddr_in6 );
    }
    else
    {
        sockaddr_in * const a = reinterpret_cast< sockaddr_in * >( &address );
        a->sin_family = AF_INET;
        a->sin_port = htons( 9 );
        a->sin_addr.s_addr = htonl( 0xC0000201u ); // 192.0.2.1
        length = sizeof( sockaddr_in );
    }
    Socket const s = socket( ipv6 ? AF_INET6 : AF_INET, SOCK_DGRAM, IPPROTO_UDP );
    if ( s == bad )
    {
#ifdef WIN32
        return FromFailure( Classify( WSAGetLastError(), true ) );
#else
        return FromFailure( Classify( errno, true ) );
#endif
    }
    Route route = Route::Some;
    if ( connect( s, reinterpret_cast< sockaddr * >( &address ), length ) != 0 )
    {
#ifdef WIN32
        route = FromFailure( Classify( WSAGetLastError(), false ) );
#else
        route = FromFailure( Classify( errno, false ) );
#endif
    }
#ifdef WIN32
    closesocket( s );
#else
    close( s );
#endif
    return route;
}

std::string LookUpIPv4( std::string const & host )
{
#ifdef WIN32
    StartWinsock();
#endif
    addrinfo hints;
    memset( &hints, 0, sizeof( hints ) );
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo * found = NULL;
    if ( host.empty() || getaddrinfo( host.c_str(), NULL, &hints, &found ) != 0 || !found )
        return std::string();
    std::string ip;
    if ( found->ai_family == AF_INET && found->ai_addr )
    {
        unsigned char bytes[4];
        memcpy( bytes, &reinterpret_cast< sockaddr_in * >( found->ai_addr )->sin_addr, 4 );
        ip = std::to_string( bytes[0] ) + "." + std::to_string( bytes[1] ) + "." + std::to_string( bytes[2] ) + "." + std::to_string( bytes[3] );
    }
    freeaddrinfo( found );
    return ip;
}

bool ProxySet()
{
    static char const * const names[] = { "https_proxy", "HTTPS_PROXY", "all_proxy", "ALL_PROXY" };
    for ( char const * name : names )
    {
        char const * const value = getenv( name );
        if ( value && *value )
            return true;
    }
#ifdef WIN32
    // a proxy or a PAC address that is set by hand. "Detect settings automatically" (on by default) does not count: it needs a network.
    WINHTTP_CURRENT_USER_IE_PROXY_CONFIG config;
    memset( &config, 0, sizeof( config ) );
    bool set = false;
    if ( WinHttpGetIEProxyConfigForCurrentUser( &config ) )
    {
        set = ( config.lpszProxy && *config.lpszProxy ) || ( config.lpszAutoConfigUrl && *config.lpszAutoConfigUrl );
        if ( config.lpszProxy )
            GlobalFree( config.lpszProxy );
        if ( config.lpszProxyBypass )
            GlobalFree( config.lpszProxyBypass );
        if ( config.lpszAutoConfigUrl )
            GlobalFree( config.lpszAutoConfigUrl );
    }
    return set;
#else
    return false;
#endif
}

State Now()
{
#ifdef AA_DESKTOP_TEST_BUILD
    // a test build only: a file the test writes, so that "no internet" can be tested without taking the PC's network away
    if ( char const * const path = getenv( "RETROCYCLES_NET_TEST" ) )
    {
        std::ifstream in( path, std::ios::binary );
        std::stringstream text;
        text << in.rdbuf();
        State const forced = ParseOverride( text.str() );
        if ( forced != State::Unknown )
            return forced;
    }
#endif
    Route const v4 = LookUp( false );
    Route const v6 = v4 == Route::Some ? Route::Unknown : LookUp( true );
    if ( v4 == Route::Some )
        return State::Online;
    // the proxy settings only when no route was found: the usual answer costs two system calls and nothing more
    return Decide( v4, v6, ( v4 == Route::None && v6 == Route::None ) ? ProxySet() : false );
}

// ---- the watcher ----

namespace
{
struct Watch
{
    std::mutex mutex;
    std::condition_variable wake;
    bool soon = false;
    std::vector< std::function< void( State ) > > listeners;
    std::atomic< int > state{ int( State::Online ) };
    std::atomic< unsigned > version{ 1 };
    std::atomic< unsigned > answered{ 0 };
    std::atomic< bool > inGame{ false };
    bool started = false;
};

Watch & TheWatch()
{
    // never destroyed: the thread is not joined
    static Watch * watch = new Watch;
    return *watch;
}

void Tell( Watch & watch, State state )
{
    std::vector< std::function< void( State ) > > listeners;
    {
        std::lock_guard< std::mutex > lock( watch.mutex );
        listeners = watch.listeners;
    }
    for ( auto const & listener : listeners )
        listener( state );
}

void Run( Watch * watch )
{
#ifdef WIN32
    SetThreadPriority( GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN );
#endif
    auto since = std::chrono::steady_clock::now();
    while ( true )
    {
        State const last = State( watch->state.load() );
        double const seconds = std::chrono::duration< double >( std::chrono::steady_clock::now() - since ).count();
        bool asked = false;
        {
            std::unique_lock< std::mutex > lock( watch->mutex );
            watch->wake.wait_for( lock, std::chrono::milliseconds( NextCheckMs( last, seconds ) ), [watch] { return watch->soon; } );
            asked = watch->soon;
            watch->soon = false;
        }
        if ( watch->inGame.load() )
            continue;
        State const now = Now();
        if ( now != last )
        {
            watch->state = int( now );
            ++watch->version;
            since = std::chrono::steady_clock::now();
            Tell( *watch, now );
        }
        if ( asked )
            ++watch->answered;
    }
}
} // namespace

void StartWatch()
{
    Watch & watch = TheWatch();
    {
        std::lock_guard< std::mutex > lock( watch.mutex );
        if ( watch.started )
            return;
        watch.started = true;
    }
    watch.state = int( Now() );
    ++watch.version;
    std::thread( Run, &watch ).detach();
}

State Current()
{
    return State( TheWatch().state.load() );
}

unsigned Version()
{
    return TheWatch().version.load();
}

unsigned Answered()
{
    return TheWatch().answered.load();
}

void SetInGame( bool inGame )
{
    TheWatch().inGame = inGame;
}

void CheckSoon()
{
    Watch & watch = TheWatch();
    {
        std::lock_guard< std::mutex > lock( watch.mutex );
        watch.soon = true;
    }
    watch.wake.notify_all();
}

void OnChange( std::function< void( State ) > const & listener )
{
    Watch & watch = TheWatch();
    std::lock_guard< std::mutex > lock( watch.mutex );
    watch.listeners.push_back( listener );
}

} // namespace gDesktopNet
