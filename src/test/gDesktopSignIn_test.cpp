#include "doctest.h"
#include "gDesktopSignIn.h"

#ifndef WIN32

#include <arpa/inet.h>
#include <cstdio>
#include <cstring>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

// The loopback listener of the desktop sign-in, over real sockets on 127.0.0.1.
namespace
{
int Connect( int port )
{
    int const s = socket( AF_INET, SOCK_STREAM, 0 );
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl( INADDR_LOOPBACK );
    address.sin_port = htons( static_cast< unsigned short >( port ) );
    REQUIRE( connect( s, reinterpret_cast< sockaddr * >( &address ), sizeof( address ) ) == 0 );
    return s;
}

std::string Ask( gDesktopSignInListener & listener, std::string const & target, std::string host = "" )
{
    if ( host.empty() )
        host = "127.0.0.1:" + std::to_string( listener.Port() );
    int const s = Connect( listener.Port() );
    std::string const request = "GET " + target + " HTTP/1.1\r\nHost: " + host + "\r\nUser-Agent: test\r\n\r\n";
    REQUIRE( send( s, request.data(), request.size(), 0 ) == static_cast< long >( request.size() ) );
    std::string answer;
    char buffer[1024];
    for ( int i = 0; i < 200; ++i )
    {
        listener.Poll( 10 );
        long const got = recv( s, buffer, sizeof( buffer ), MSG_DONTWAIT );
        if ( got > 0 )
            answer.append( buffer, static_cast< size_t >( got ) );
        else if ( got == 0 )
            break;
        usleep( 1000 );
    }
    close( s );
    return answer;
}
}

TEST_SUITE( "gDesktopSignIn" )
{
    TEST_CASE( "the right state brings the code once, and the socket closes" )
    {
        gDesktopSignInListener listener;
        REQUIRE( listener.Start( "the-state", 60, 0 ) );
        CHECK( listener.GetResult() == gDesktopSignInListener::Waiting );
        int const port = listener.Port();
        CHECK( port > 1023 );
        std::string const answer = Ask( listener, "/callback?code=the-code&state=the-state" );
        CHECK( answer.find( "HTTP/1.1 200" ) == 0 );
        CHECK( answer.find( "go back to the game" ) != std::string::npos );
        CHECK( answer.find( "the-code" ) == std::string::npos );
        CHECK( answer.find( "Cache-Control: no-store" ) != std::string::npos );
        CHECK( listener.GetResult() == gDesktopSignInListener::GotCode );
        CHECK( listener.Code() == "the-code" );

        // the listener is gone: nothing else gets in
        int const s = socket( AF_INET, SOCK_STREAM, 0 );
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl( INADDR_LOOPBACK );
        address.sin_port = htons( static_cast< unsigned short >( port ) );
        CHECK( connect( s, reinterpret_cast< sockaddr * >( &address ), sizeof( address ) ) != 0 );
        close( s );
    }

    TEST_CASE( "a wrong state is refused and the wait goes on" )
    {
        gDesktopSignInListener listener;
        REQUIRE( listener.Start( "the-state", 60, 0 ) );
        std::string const answer = Ask( listener, "/callback?code=stolen&state=guess" );
        CHECK( answer.find( "HTTP/1.1 400" ) == 0 );
        CHECK( listener.GetResult() == gDesktopSignInListener::Waiting );
        CHECK( listener.Code().empty() );
        CHECK( listener.Refused() == 1 );
        // no state at all, a shorter one, another path, another method's look
        CHECK( Ask( listener, "/callback?code=stolen" ).find( "HTTP/1.1 404" ) == 0 );
        CHECK( Ask( listener, "/callback?code=stolen&state=the-stat" ).find( "HTTP/1.1 400" ) == 0 );
        CHECK( Ask( listener, "/other?code=x&state=the-state" ).find( "HTTP/1.1 404" ) == 0 );
        CHECK( listener.GetResult() == gDesktopSignInListener::Waiting );
        // the real one still works
        Ask( listener, "/callback?code=real&state=the-state" );
        CHECK( listener.GetResult() == gDesktopSignInListener::GotCode );
        CHECK( listener.Code() == "real" );
    }

    TEST_CASE( "another Host is refused, as a rebinding page would send" )
    {
        gDesktopSignInListener listener;
        REQUIRE( listener.Start( "the-state", 60, 0 ) );
        CHECK( Ask( listener, "/callback?code=x&state=the-state", "evil.example" ).find( "HTTP/1.1 400" ) == 0 );
        CHECK( Ask( listener, "/callback?code=x&state=the-state", "localhost:" + std::to_string( listener.Port() ) ).find( "HTTP/1.1 400" ) == 0 );
        CHECK( listener.GetResult() == gDesktopSignInListener::Waiting );
    }

    TEST_CASE( "the browser's page can stop the attempt, with the right state only" )
    {
        gDesktopSignInListener listener;
        REQUIRE( listener.Start( "the-state", 60, 0 ) );
        CHECK( Ask( listener, "/callback?error=cancelled&state=guess" ).find( "HTTP/1.1 400" ) == 0 );
        CHECK( listener.GetResult() == gDesktopSignInListener::Waiting );
        Ask( listener, "/callback?error=cancelled&state=the-state" );
        CHECK( listener.GetResult() == gDesktopSignInListener::Cancelled );
        CHECK( listener.Code().empty() );
    }

    TEST_CASE( "after its time the socket closes" )
    {
        gDesktopSignInListener listener;
        REQUIRE( listener.Start( "the-state", 60, 0 ) );
        listener.Poll( 59 );
        CHECK( listener.GetResult() == gDesktopSignInListener::Waiting );
        int const port = listener.Port();
        listener.Poll( 60 );
        CHECK( listener.GetResult() == gDesktopSignInListener::TimedOut );
        int const s = socket( AF_INET, SOCK_STREAM, 0 );
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl( INADDR_LOOPBACK );
        address.sin_port = htons( static_cast< unsigned short >( port ) );
        CHECK( connect( s, reinterpret_cast< sockaddr * >( &address ), sizeof( address ) ) != 0 );
        close( s );
    }

    TEST_CASE( "it listens on the loopback address only" )
    {
        gDesktopSignInListener listener;
        REQUIRE( listener.Start( "the-state", 60, 0 ) );
        // a connection to the machine's other addresses is not ours: the bound address says so
        FILE * table = fopen( "/proc/net/tcp", "r" );
        if ( table )
        {
            char line[512];
            char wanted[32];
            snprintf( wanted, sizeof( wanted ), "0100007F:%04X", listener.Port() );
            bool found = false;
            while ( fgets( line, sizeof( line ), table ) )
                found = found || strstr( line, wanted ) != nullptr;
            fclose( table );
            CHECK( found );
        }
    }
}

#endif // WIN32

TEST_CASE( "the sign-in compares origins: scheme, host and port" )
{
    CHECK( gDesktopSignInOrigin( "https://retrocycles.io/#desktop-signin&port=5000" ) == "https://retrocycles.io" );
    CHECK( gDesktopSignInOrigin( "HTTPS://RetroCycles.IO:443/x" ) == "https://retrocycles.io" );
    CHECK( gDesktopSignInOrigin( "http://localhost:5173?x" ) == "http://localhost:5173" );
    CHECK( gDesktopSignInOrigin( "http://localhost:80/" ) == "http://localhost" );
    CHECK( gDesktopSignInOrigin( "https://[::1]:8443/" ) == "https://[::1]:8443" );
    CHECK( gDesktopSignInOrigin( "https://retrocycles.io.example.com/" ) == "https://retrocycles.io.example.com" );
    CHECK( gDesktopSignInOrigin( "https://retrocycles.io@example.com/" ).empty() );
    CHECK( gDesktopSignInOrigin( "file:///etc/passwd" ).empty() );
    CHECK( gDesktopSignInOrigin( "javascript://retrocycles.io/%0aalert(1)" ).empty() );
    CHECK( gDesktopSignInOrigin( "https:///x" ).empty() );
    CHECK( gDesktopSignInOrigin( "https://retrocycles.io\\x/" ).empty() );
    CHECK( gDesktopSignInOrigin( "retrocycles.io" ).empty() );
}
