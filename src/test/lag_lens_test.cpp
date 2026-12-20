// Unit tests of the lag lens's ring (tron/gLagLensRing): the fixed ring and its overflow, the 30 s window
// and the row cap of a snapshot, the rows' fields, the numbers, the frame pace, the spending in a window and the rule for
// a death the client did not foresee. No game code: `lag_lens_test` exits 0 when all pass.

#include "../tron/gLagLensRing.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace gLagLens;

static int checks = 0, failures = 0;

#define CHECK( x ) \
    do { \
        ++checks; \
        if ( !( x ) ) \
        { \
            ++failures; \
            std::printf( "FAILED line %d: %s\n", __LINE__, #x ); \
        } \
    } while ( 0 )

static bool Has( std::string const & text, std::string const & part )
{
    return text.find( part ) != std::string::npos;
}

static int Rows( std::string const & json )
{
    size_t const at = json.find( "\"rows\":[" );
    if ( at == std::string::npos )
        return -1;
    int rows = 0;
    for ( size_t i = at + 8; i < json.size(); ++i )
        if ( json[ i ] == '[' )
            ++rows;
    return rows;
}

static void TestNumbers()
{
    CHECK( Number( 1.5 ) == "1.5" );
    CHECK( Number( 2 ) == "2" );
    CHECK( Number( 123.45678 ) == "123.4568" );
    CHECK( Number( -0.00001 ) == "0" );
    CHECK( Number( -3.25 ) == "-3.25" );
    CHECK( Number( std::nan( "" ) ) == "null" );
    CHECK( Number( INFINITY ) == "null" );
}

static void TestRing()
{
    Ring ring;
    CHECK( ring.Count() == 0 );
    for ( int i = 0; i < Ring::kCapacity + 10; ++i )
        ring.Add( Kind_Frame, i * .001, float( i ) );
    // full: the oldest went
    CHECK( ring.Count() == Ring::kCapacity );
    CHECK( ring.At( 0 ).t == 10.f );
    CHECK( ring.At( Ring::kCapacity - 1 ).t == float( Ring::kCapacity + 9 ) );
    // a new sample's fields are not known
    Sample & s = ring.Add( Kind_Turn, 10, 1 );
    CHECK( std::isnan( s.v[ 0 ] ) && std::isnan( s.v[ kMaxFields - 1 ] ) );
    ring.Clear();
    CHECK( ring.Count() == 0 );
}

static void TestNewest()
{
    Ring ring;
    ring.Add( Kind_Sync, 1, 1 );
    ring.Add( Kind_Frame, 2, 2 );
    CHECK( ring.Newest( Kind_Sync, 0 ) && ring.Newest( Kind_Sync, 0 )->t == 1.f );
    // too old
    CHECK( ring.Newest( Kind_Sync, 1.5 ) == nullptr );
    CHECK( ring.Newest( Kind_Death, 0 ) == nullptr );
}

static void TestJson()
{
    Ring ring;
    // 40 s of frames at 20 a second, then one row of each other kind
    for ( int i = 0; i < 800; ++i )
    {
        Sample & f = ring.Add( Kind_Frame, 100 + i * .05, 10 + i * .05f );
        f.v[ 0 ] = .5f;
        f.v[ 1 ] = i * .01f;
    }
    double const end = 100 + 799 * .05;
    Sample & sync = ring.Add( Kind_Sync, end, 50 );
    sync.v[ 0 ] = 49.9f;
    sync.v[ 1 ] = 1;
    sync.v[ 2 ] = 1.25f;
    Sample & turn = ring.Add( Kind_Turn, end, 50.01f );
    turn.v[ 0 ] = 50;
    turn.v[ 1 ] = 0;
    turn.v[ 2 ] = 7.99f;
    Sample & death = ring.Add( Kind_Death, end, 50.02f );
    death.v[ 0 ] = 50;
    death.v[ 1 ] = 1;
    death.v[ 2 ] = 5;
    death.v[ 3 ] = 8;

    Header h;
    h.unixMs = 1766000000123LL;
    h.sys = end;
    h.why = "death";
    h.gameTime = 50.02;
    h.client = 3;
    h.player = 17;
    h.rubberMax = 5;
    h.rounds.push_back( std::make_pair( 1765999990000LL, 1.5 ) );
    std::string const json = ring.Json( h );
    CHECK( Has( json, "{\"v\":1,\"why\":\"death\",\"at\":1766000000123,\"gameTime\":50.02,\"client\":3,\"player\":17,\"rubberMax\":5" ) );
    CHECK( Has( json, "\"roundStem\":null,\"rounds\":[[1765999990000,1.5]]" ) );
    // the last 30 s only: 600 or 601 frames (the first one sits on the edge) and the three others
    CHECK( Rows( json ) >= 600 + 3 && Rows( json ) <= 601 + 3 );
    // the rows' fields: kind, age, time, then the kind's own
    CHECK( Has( json, "[1,0,50,49.9,1,1.25,null,null,null]" ) );
    CHECK( Has( json, "[2,0,50.01,50,0,7.99]" ) );
    CHECK( Has( json, "[3,0,50.02,50,1,5,8]" ) );
    CHECK( Has( json, "[0,1000," ) );
    CHECK( json.substr( json.size() - 3 ) == "]]}" );

    // a row cap keeps the newest
    std::string const capped = ring.Json( h, 10 );
    CHECK( Rows( capped ) == 10 );
    CHECK( Has( capped, "[3,0,50.02" ) );

    // rows after the snapshot's moment are not in it
    h.sys = end - 1;
    CHECK( !Has( ring.Json( h ), "[3," ) );

    // a stem from a server, quoted and kept to printable text
    h.roundStem = "20261220-101500-r7\"x";
    CHECK( Has( ring.Json( h ), "\"roundStem\":\"20261220-101500-r7\\\"x\"" ) );
}

static void TestSpentIn()
{
    Ring ring;
    Sample & a = ring.Add( Kind_Frame, 10, 1 );
    a.v[ 1 ] = 1;
    Sample & b = ring.Add( Kind_Frame, 10.5, 1.5 );
    b.v[ 1 ] = 1.5f;
    Sample & c = ring.Add( Kind_Turn, 10.8, 1.8f ); // no spent of its own kind's place
    c.v[ 2 ] = 9;
    // the oldest row inside the last second says 1.5
    CHECK( std::fabs( ring.SpentIn( 11.2, 1, 2 ) - .5f ) < 1e-6 );
    // a longer window reaches the first
    CHECK( std::fabs( ring.SpentIn( 11, 2, 2 ) - 1 ) < 1e-6 );
    // a new cycle (spent from 0 again) spends nothing here
    CHECK( ring.SpentIn( 11, 2, .2f ) == 0 );
    // nothing in the window
    CHECK( ring.SpentIn( 100, 1, 2 ) == 0 );
}

static void TestPace()
{
    Pace pace;
    int due = 0;
    // 1 s at 144 frames a second: about 20 samples
    for ( int i = 0; i < 144; ++i )
        if ( pace.Due( 5 + i / 144.0 ) )
            ++due;
    CHECK( due >= 19 && due <= 21 );
    // slow frames (10 a second): each one
    pace.Reset();
    due = 0;
    for ( int i = 0; i < 10; ++i )
        if ( pace.Due( 20 + i * .1 ) )
            ++due;
    CHECK( due == 10 );
    // the clock went back (a new timer): taken
    CHECK( pace.Due( 1 ) );
}

static void TestUnforeseenDeath()
{
    // the meter showed half left while grinding
    CHECK( UnforeseenDeath( 2.5f, 5, .5f ) );
    // the meter was nearly full: the client saw it coming
    CHECK( !UnforeseenDeath( 4.6f, 5, .5f ) );
    // no grinding: a zone, a kill by command, a crash the client never fought with rubber
    CHECK( !UnforeseenDeath( 0, 5, 0 ) );
    CHECK( !UnforeseenDeath( 1, 5, .05f ) );
    // no rubber at all in this room
    CHECK( !UnforeseenDeath( 0, 0, 1 ) );
    CHECK( !UnforeseenDeath( std::nanf( "" ), 5, 1 ) );
}

int main()
{
    TestNumbers();
    TestRing();
    TestNewest();
    TestJson();
    TestSpentIn();
    TestPace();
    TestUnforeseenDeath();
    std::printf( "lag_lens_test: %d checks, %d failed\n", checks, failures );
    return failures ? 1 : 0;
}
