#include "doctest.h"

#include "gDesktopNet.h"

#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <string>
#include <thread>

// The desktop client's "is there a connection at all" (gDesktopNet.h): the decision, the error numbers, the test override, the
// watcher's timing, and one real lookup on the machine that runs the tests. RC_EXPECT_NET=offline (a container with --network none)
// or online makes the real lookup a check too.
using namespace gDesktopNet;

TEST_CASE( "gDesktopNet: offline only when no family has a route and no proxy is set" )
{
    CHECK( Decide( Route::None, Route::None, false ) == State::Offline );
    CHECK( Decide( Route::None, Route::None, true ) == State::Unknown );
    CHECK( Decide( Route::Some, Route::None, false ) == State::Online );
    CHECK( Decide( Route::None, Route::Some, false ) == State::Online );
    CHECK( Decide( Route::Some, Route::Some, true ) == State::Online );
    CHECK( Decide( Route::Some, Route::Unknown, false ) == State::Online );
    // an answer that says neither is never "offline"
    CHECK( Decide( Route::Unknown, Route::None, false ) == State::Unknown );
    CHECK( Decide( Route::None, Route::Unknown, false ) == State::Unknown );
    CHECK( Decide( Route::Unknown, Route::Unknown, false ) == State::Unknown );
}

TEST_CASE( "gDesktopNet: the OS's errors" )
{
    CHECK( Classify( ENETUNREACH, false ) == Failure::NoRoute );
    CHECK( Classify( EHOSTUNREACH, false ) == Failure::NoRoute );
    CHECK( Classify( EAFNOSUPPORT, true ) == Failure::NoFamily );
    CHECK( Classify( EPROTONOSUPPORT, true ) == Failure::NoFamily );
    // from connect, "no such family" is no answer about routes
    CHECK( Classify( EAFNOSUPPORT, false ) == Failure::Other );
    CHECK( Classify( EACCES, false ) == Failure::Other );
    CHECK( Classify( EPERM, false ) == Failure::Other );
    CHECK( Classify( EMFILE, true ) == Failure::Other );
    CHECK( Classify( 0, false ) == Failure::Other );
    CHECK( FromFailure( Failure::NoRoute ) == Route::None );
    CHECK( FromFailure( Failure::NoFamily ) == Route::None );
    CHECK( FromFailure( Failure::Other ) == Route::Unknown );
}

TEST_CASE( "gDesktopNet: a test's override" )
{
    CHECK( ParseOverride( "offline\n" ) == State::Offline );
    CHECK( ParseOverride( "  online" ) == State::Online );
    CHECK( ParseOverride( "offline extra words" ) == State::Offline );
    CHECK( ParseOverride( "" ) == State::Unknown );
    CHECK( ParseOverride( "Offline" ) == State::Unknown );
    CHECK( ParseOverride( "offline-ish" ) == State::Unknown );
    CHECK( ParseOverride( "unknown" ) == State::Unknown );
    CHECK( std::string( Name( State::Offline ) ) == "offline" );
    CHECK( std::string( Name( State::Online ) ) == "online" );
    CHECK( std::string( Name( State::Unknown ) ) == "unknown" );
}

TEST_CASE( "gDesktopNet: the watcher looks quickly at first, then less often" )
{
    CHECK( NextCheckMs( State::Offline, 0 ) == 2000 );
    CHECK( NextCheckMs( State::Offline, 59.9 ) == 2000 );
    CHECK( NextCheckMs( State::Offline, 60 ) == 10000 );
    CHECK( NextCheckMs( State::Offline, 299 ) == 10000 );
    CHECK( NextCheckMs( State::Offline, 300 ) == 60000 );
    CHECK( NextCheckMs( State::Offline, 86400 ) == 60000 );
    CHECK( NextCheckMs( State::Online, 0 ) == 10000 );
    CHECK( NextCheckMs( State::Unknown, 1000 ) == 10000 );
}

TEST_CASE( "gDesktopNet: a real lookup is quick and agrees with the decision" )
{
    auto const t0 = std::chrono::steady_clock::now();
    Route const v4 = LookUp( false );
    Route const v6 = LookUp( true );
    State const now = Now();
    double const ms = std::chrono::duration< double, std::milli >( std::chrono::steady_clock::now() - t0 ).count();
    MESSAGE( "v4 " << int( v4 ) << ", v6 " << int( v6 ) << ", " << std::string( Name( now ) ) << ", " << ms << " ms" );
    CHECK( ms < 100 );
    // a Linux machine answers for IPv4 (no route or a route), never with "unknown"
    CHECK( v4 != Route::Unknown );
    CHECK( now == Decide( v4, v6, ProxySet() ) );
    if ( char const * const expect = getenv( "RC_EXPECT_NET" ) )
    {
        if ( std::string( expect ) == "offline" )
        {
            CHECK( v4 == Route::None );
            CHECK( v6 == Route::None );
            CHECK( now == State::Offline );
        }
        else if ( std::string( expect ) == "online" )
            CHECK( now == State::Online );
    }
}

TEST_CASE( "gDesktopNet: the watcher's first answer is the lookup's" )
{
    StartWatch();
    StartWatch();
    CHECK( Current() == Now() );
    unsigned const version = Version();
    CheckSoon();
    SetInGame( true );
    SetInGame( false );
    // nothing changed on the machine: the same answer, the same version
    CHECK( Version() >= version );
    CHECK( Current() == Now() );
}

TEST_CASE( "gDesktopNet: a check the page asked for is answered, also when nothing changed" )
{
    StartWatch();
    unsigned const before = Answered();
    CheckSoon();
    bool answered = false;
    for ( int i = 0; i < 200 && !answered; ++i )
    {
        answered = Answered() != before;
        if ( !answered )
            std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
    }
    CHECK( answered );
}
