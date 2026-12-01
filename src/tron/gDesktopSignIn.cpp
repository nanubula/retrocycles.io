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

#include "gDesktopSignIn.h"

#include <cctype>

std::string gDesktopSignInOrigin( std::string const & url )
{
    size_t const colon = url.find( "://" );
    if ( colon == std::string::npos )
        return std::string();
    std::string scheme = url.substr( 0, colon );
    for ( char & c : scheme )
        c = static_cast< char >( std::tolower( static_cast< unsigned char >( c ) ) );
    if ( scheme != "http" && scheme != "https" )
        return std::string();
    size_t const start = colon + 3;
    size_t end = url.find_first_of( "/?#", start );
    if ( end == std::string::npos )
        end = url.size();
    std::string authority = url.substr( start, end - start );
    if ( authority.empty() || authority.find_first_of( "@\\ \t\r\n" ) != std::string::npos )
        return std::string();
    for ( char & c : authority )
        c = static_cast< char >( std::tolower( static_cast< unsigned char >( c ) ) );
    size_t const port = authority.rfind( ':' );
    if ( port != std::string::npos && authority.find( ']', port ) == std::string::npos )
    {
        std::string const number = authority.substr( port + 1 );
        if ( ( scheme == "https" && number == "443" ) || ( scheme == "http" && number == "80" ) || number.empty() )
            authority.resize( port );
    }
    if ( authority.empty() || authority[0] == ':' )
        return std::string();
    return scheme + "://" + authority;
}

#ifndef __EMSCRIPTEN__

#include <algorithm>
#include <cctype>
#include <cstring>

#ifdef WIN32
#ifndef WINVER
#define WINVER 0x0A00
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
typedef int sg_socklen;
static void sg_CloseSocket( long long s )
{
    closesocket( static_cast< SOCKET >( s ) );
}
static bool sg_WouldBlock()
{
    return WSAGetLastError() == WSAEWOULDBLOCK;
}
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef socklen_t sg_socklen;
#ifndef MSG_NOSIGNAL
// macOS: SO_NOSIGPIPE on each socket instead (sg_NonBlocking)
#define MSG_NOSIGNAL 0
#endif
static void sg_CloseSocket( long long s )
{
    close( static_cast< int >( s ) );
}
static bool sg_WouldBlock()
{
    return errno == EAGAIN || errno == EWOULDBLOCK;
}
#endif

static void sg_NonBlocking( long long s )
{
#ifdef WIN32
    u_long on = 1;
    ioctlsocket( static_cast< SOCKET >( s ), FIONBIO, &on );
#else
    fcntl( static_cast< int >( s ), F_SETFL, fcntl( static_cast< int >( s ), F_GETFL, 0 ) | O_NONBLOCK );
#ifdef __APPLE__
    // macOS has no MSG_NOSIGNAL: a browser that closed early must not end the game with SIGPIPE
    int const on = 1;
    setsockopt( static_cast< int >( s ), SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof( on ) );
#endif
#endif
}

// a browser may open spare connections that never send anything
static size_t const sg_maxConnections = 8;
static size_t const sg_maxRequest = 8192;
static double const sg_connectionSeconds = 5;

gDesktopSignInListener::gDesktopSignInListener()
    : result_( Off ), listen_( -1 ), port_( 0 ), refused_( 0 ), until_( 0 )
{
}

gDesktopSignInListener::~gDesktopSignInListener()
{
    Stop();
}

void gDesktopSignInListener::Stop()
{
    Close( false );
}

void gDesktopSignInListener::Close( bool keepResult )
{
    if ( listen_ != -1 )
        sg_CloseSocket( listen_ );
    listen_ = -1;
    for ( Connection const & connection : connections_ )
        sg_CloseSocket( connection.socket );
    connections_.clear();
    std::fill( state_.begin(), state_.end(), '\0' );
    state_.clear();
    if ( !keepResult )
    {
        result_ = Off;
        code_.clear();
        port_ = 0;
    }
}

bool gDesktopSignInListener::Start( std::string const & state, double seconds, double now )
{
    Stop();
    refused_ = 0;
#ifdef WIN32
    WSADATA wsa;
    WSAStartup( MAKEWORD( 2, 2 ), &wsa );
#endif
    long long const s = static_cast< long long >( socket( AF_INET, SOCK_STREAM, 0 ) );
#ifdef WIN32
    if ( static_cast< SOCKET >( s ) == INVALID_SOCKET )
#else
    if ( s < 0 )
#endif
    {
        result_ = Failed;
        return false;
    }
#ifdef WIN32
    // no other program may bind this port beside us and read the code
    BOOL exclusive = TRUE;
    setsockopt( static_cast< SOCKET >( s ), SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast< char const * >( &exclusive ), sizeof( exclusive ) );
#endif
    sockaddr_in address;
    memset( &address, 0, sizeof( address ) );
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl( INADDR_LOOPBACK );
    address.sin_port = 0;
    sg_socklen length = sizeof( address );
#ifdef WIN32
    SOCKET const native = static_cast< SOCKET >( s );
#else
    int const native = static_cast< int >( s );
#endif
    if ( bind( native, reinterpret_cast< sockaddr * >( &address ), sizeof( address ) ) != 0 || listen( native, 8 ) != 0
         || getsockname( native, reinterpret_cast< sockaddr * >( &address ), &length ) != 0 )
    {
        sg_CloseSocket( s );
        result_ = Failed;
        return false;
    }
    sg_NonBlocking( s );
    listen_ = s;
    port_ = ntohs( address.sin_port );
    state_ = state;
    until_ = now + seconds;
    result_ = Waiting;
    return true;
}

bool gDesktopSignInListener::SameSecret( std::string const & a, std::string const & b )
{
    if ( a.size() != b.size() )
        return false;
    unsigned char difference = 0;
    for ( size_t i = 0; i < a.size(); ++i )
        difference |= static_cast< unsigned char >( a[i] ^ b[i] );
    return difference == 0;
}

// the values are ours (base64url), nothing that needs decoding
static std::string sg_Param( std::string const & query, char const * name )
{
    std::string const wanted = std::string( name ) + "=";
    size_t at = 0;
    while ( at <= query.size() )
    {
        size_t const end = std::min( query.find( '&', at ), query.size() );
        if ( query.compare( at, wanted.size(), wanted ) == 0 )
            return query.substr( at + wanted.size(), end - at - wanted.size() );
        at = end + 1;
    }
    return std::string();
}

bool gDesktopSignInListener::ParseRequestLine( std::string const & line, std::string & code, std::string & state, std::string & error )
{
    char const * const start = "GET /callback?";
    if ( line.compare( 0, strlen( start ), start ) != 0 )
        return false;
    size_t const end = line.find( ' ', strlen( start ) );
    if ( end == std::string::npos || line.compare( end, 6, " HTTP/" ) != 0 )
        return false;
    std::string const query = line.substr( strlen( start ), end - strlen( start ) );
    code = sg_Param( query, "code" );
    state = sg_Param( query, "state" );
    error = sg_Param( query, "error" );
    return !state.empty() && ( !code.empty() || !error.empty() );
}

bool gDesktopSignInListener::HostMatches( std::string const & request, int port )
{
    std::string lower = request;
    std::transform( lower.begin(), lower.end(), lower.begin(), []( unsigned char c ) { return static_cast< char >( tolower( c ) ); } );
    size_t const at = lower.find( "\r\nhost:" );
    if ( at == std::string::npos )
        return false;
    size_t begin = at + 7;
    while ( begin < lower.size() && lower[begin] == ' ' )
        ++begin;
    size_t const end = lower.find( "\r\n", begin );
    if ( end == std::string::npos )
        return false;
    return lower.compare( begin, end - begin, "127.0.0.1:" + std::to_string( port ) ) == 0;
}

void gDesktopSignInListener::Answer( Connection & connection, int status, char const * body )
{
    std::string const text = std::string( "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\"><title>Retrocycles</title>"
                                          "<style>body{font-family:system-ui,sans-serif;background:#000;color:#f2efe6;display:grid;place-items:center;height:100vh;margin:0}</style>"
                                          "</head><body><p>" ) + body + "</p></body></html>";
    std::string const answer = "HTTP/1.1 " + std::to_string( status ) + ( status == 200 ? " OK" : status == 400 ? " Bad Request" : " Not Found" )
                               + "\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer"
                                 "\r\nContent-Security-Policy: default-src 'none'; style-src 'unsafe-inline'\r\nConnection: close\r\nContent-Length: "
                               + std::to_string( text.size() ) + "\r\n\r\n" + text;
#ifdef WIN32
    send( static_cast< SOCKET >( connection.socket ), answer.data(), static_cast< int >( answer.size() ), 0 );
#else
    send( static_cast< int >( connection.socket ), answer.data(), answer.size(), MSG_NOSIGNAL );
#endif
}

void gDesktopSignInListener::Handle( Connection & connection, std::string const & request )
{
    size_t const lineEnd = request.find( "\r\n" );
    std::string code, state, error;
    if ( lineEnd == std::string::npos || !ParseRequestLine( request.substr( 0, lineEnd ), code, state, error ) )
    {
        ++refused_;
        Answer( connection, 404, "Not found." );
        return;
    }
    if ( !HostMatches( request, port_ ) || !SameSecret( state, state_ ) )
    {
        ++refused_;
        Answer( connection, 400, "This is not the sign-in the game is waiting for." );
        return;
    }
    if ( !error.empty() )
    {
        Answer( connection, 200, "Sign-in stopped. You can go back to the game." );
        result_ = Cancelled;
        return;
    }
    code_ = code;
    Answer( connection, 200, "You are signed in. You can go back to the game." );
    result_ = GotCode;
}

void gDesktopSignInListener::Poll( double now )
{
    if ( result_ != Waiting )
        return;
    if ( now >= until_ )
    {
        result_ = TimedOut;
        Close( true );
        return;
    }
#ifdef WIN32
    SOCKET const listener = static_cast< SOCKET >( listen_ );
#else
    int const listener = static_cast< int >( listen_ );
#endif
    for ( ;; )
    {
        sockaddr_in from;
        sg_socklen length = sizeof( from );
        auto const accepted = accept( listener, reinterpret_cast< sockaddr * >( &from ), &length );
#ifdef WIN32
        if ( accepted == INVALID_SOCKET )
#else
        if ( accepted < 0 )
#endif
            break;
        long long const s = static_cast< long long >( accepted );
        // bound to the loopback address, so only this machine can get here
        if ( connections_.size() >= sg_maxConnections )
        {
            sg_CloseSocket( connections_.front().socket );
            connections_.erase( connections_.begin() );
        }
        sg_NonBlocking( s );
        connections_.push_back( Connection{ s, std::string(), now } );
    }
    for ( size_t i = 0; i < connections_.size() && result_ == Waiting; )
    {
        Connection & connection = connections_[i];
        char buffer[2048];
        bool closed = false;
#ifdef WIN32
        int const got = recv( static_cast< SOCKET >( connection.socket ), buffer, sizeof( buffer ), 0 );
#else
        long const got = recv( static_cast< int >( connection.socket ), buffer, sizeof( buffer ), 0 );
#endif
        if ( got > 0 )
            connection.request.append( buffer, static_cast< size_t >( got ) );
        else if ( got == 0 || !sg_WouldBlock() )
            closed = true;
        if ( connection.request.find( "\r\n\r\n" ) != std::string::npos )
        {
            Handle( connection, connection.request );
            closed = true;
        }
        else if ( connection.request.size() > sg_maxRequest || now - connection.since > sg_connectionSeconds )
            closed = true;
        if ( closed )
        {
            sg_CloseSocket( connection.socket );
            connections_.erase( connections_.begin() + static_cast< long >( i ) );
        }
        else
            ++i;
    }
    if ( result_ != Waiting )
        Close( true );
}

#endif // __EMSCRIPTEN__
