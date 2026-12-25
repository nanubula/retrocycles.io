// Unit tests of the game record's format (tron/gRecordFormat) and the replay's round reader (tron/gReplayRound). No game code:
// `record_test` exits 0 when all pass. The hostile-input run is record_fuzz.

#include "../tron/gRecordFormat.h"
#include "../tron/gReplayRound.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <iterator>
#include <limits>
#include <random>
#include <string>
#include <vector>

using namespace gRecord;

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

static CycleState MakeState()
{
    CycleState c;
    c.player = 77;
    c.kind = Cycle_Turn;
    c.turnDir = -1;
    c.braking = 1;
    c.turns = 1234;
    c.t = 123.4567f;
    c.x = 100.125f;
    c.y = -44.0625f;
    c.dx = 0;
    c.dy = -1;
    c.distance = 5432.5f;
    c.speed = 31.5f;
    c.rubber = 1.5f;
    c.rubberMalus = .25f;
    c.brakeReservoir = .75f;
    return c;
}

//! the offset of a cycle frame's reserved floats from the frame's start
static size_t const kReservedAt = 3 + 7 + 40;

//! puts two floats into the reserved place of the cycle frame at frame: what another writer may leave there
static void FillReserved( std::vector< uint8_t > & b, size_t frame, float a, float c )
{
    std::memcpy( &b[ frame + kReservedAt ], &a, 4 );
    std::memcpy( &b[ frame + kReservedAt + 4 ], &c, 4 );
}

//! an event frame of a type this reader does not know
static void PutFrame( std::vector< uint8_t > & b, uint8_t type, size_t length )
{
    b.push_back( type );
    b.push_back( uint8_t( length ) );
    b.push_back( uint8_t( length >> 8 ) );
    for ( size_t i = 0; i < length; ++i )
        b.push_back( uint8_t( i * 37 + type ) );
}

static void RoundTrip()
{
    std::vector< uint8_t > b;
    CycleState c = MakeState();
    CHECK( Write( b, c ) );
    // the cycle frame's layout: 7 bytes, 10 floats, the 2 reserved floats (-1)
    {
        int type = 0;
        CHECK( FrameAt( b.data(), b.size(), type ) == kReservedAt + 8 && type == Ev_Cycle );
        float r[2];
        std::memcpy( r, &b[ kReservedAt ], 8 );
        CHECK( r[0] == -1 && r[1] == -1 );
    }
    CycleState spawn = c;
    spawn.spawnTime = -1e20f;
    spawn.life = 99;
    CHECK( Write( b, spawn, true ) );
    CHECK( WriteSettings( b, "CYCLE_SPEED 30\nMAP_FILE a/b.xml\n" ) );
    RoundBegin r;
    r.serial = 7;
    r.rounds = 3;
    r.singlePlayer = 1;
    r.unixTime = 1800000000LL;
    r.map = "Z-Man/fortress/for_old_clients-0.1.0.aamap.xml";
    CHECK( Write( b, r ) );
    Team t;
    t.id = 12;
    t.r = 15;
    t.score = -3;
    t.name = "Team blue";
    CHECK( Write( b, t ) );
    Player p;
    p.id = 77;
    p.team = 12;
    p.score = 42;
    p.ping = .05f;
    p.name = "0xff0000Vexa";
    CHECK( Write( b, p ) );
    Death d;
    d.player = 77;
    d.cause = Death_Frag;
    d.t = 20;
    d.reason = "FRAG someone";
    CHECK( Write( b, d ) );
    Zone z;
    z.id = 5;
    z.radiusSlope = -2.5f;
    z.effect = "fortress";
    CHECK( Write( b, z ) );
    Clock k;
    k.t = 9.5f;
    k.wall = 12345.678;
    CHECK( Write( b, k ) );
    RoundEnd e;
    e.t = 33;
    CHECK( Write( b, e ) );
    Text x;
    x.text = "hello";
    CHECK( Write( b, x ) );
    CHECK( WriteGone( b, Ev_PlayerGone, 77, 4 ) );
    CHECK( WriteSetupDone( b, 1 ) );

    EventReader reader( b.data(), b.size() );
    Event v;
    CHECK( reader.Next( v ) && v.type == Ev_Cycle );
    CHECK( std::memcmp( &v.cycle.t, &c.t, 4 ) == 0 && v.cycle.turns == 1234 && v.cycle.turnDir == -1 && v.cycle.x == c.x );
    v = Event();
    CHECK( reader.Next( v ) && v.type == Ev_Spawn && v.cycle.life == 99 && v.cycle.spawnTime == -1e20f );
    v = Event();
    CHECK( reader.Next( v ) && v.type == Ev_Settings && v.settings == "CYCLE_SPEED 30\nMAP_FILE a/b.xml\n" );
    v = Event();
    CHECK( reader.Next( v ) && v.type == Ev_RoundBegin && v.round.serial == 7 && v.round.rounds == 3 && v.round.unixTime == 1800000000LL && v.round.map == r.map );
    v = Event();
    CHECK( reader.Next( v ) && v.type == Ev_Team && v.team.score == -3 && v.team.name == "Team blue" );
    v = Event();
    CHECK( reader.Next( v ) && v.type == Ev_Player && v.player.score == 42 && v.player.name == p.name );
    v = Event();
    CHECK( reader.Next( v ) && v.type == Ev_Death && v.death.reason == d.reason );
    v = Event();
    CHECK( reader.Next( v ) && v.type == Ev_Zone && v.zone.radiusSlope == -2.5f && v.zone.effect == "fortress" );
    v = Event();
    CHECK( reader.Next( v ) && v.type == Ev_Clock && v.clock.wall == k.wall );
    v = Event();
    CHECK( reader.Next( v ) && v.type == Ev_RoundEnd && v.roundEnd.t == 33 );
    v = Event();
    CHECK( reader.Next( v ) && v.type == Ev_Text && v.text.text == "hello" );
    v = Event();
    CHECK( reader.Next( v ) && v.type == Ev_PlayerGone && v.id == 77 );
    v = Event();
    CHECK( reader.Next( v ) && v.type == Ev_SetupDone );
    v = Event();
    CHECK( !reader.Next( v ) && !reader.Bad() && reader.Consumed() == b.size() );
}

static void BadInput()
{
    // an unknown type is skipped
    std::vector< uint8_t > b;
    b.push_back( 200 );
    b.push_back( 2 );
    b.push_back( 0 );
    b.push_back( 1 );
    b.push_back( 2 );
    // the taken types, as any other type it does not know
    for ( uint8_t type : { 14, 15, 16 } )
        PutFrame( b, type, 9 );
    WriteSetupDone( b, 1 );
    {
        EventReader reader( b.data(), b.size() );
        Event v;
        CHECK( reader.Next( v ) && v.type == Ev_SetupDone && v.t == 1 && reader.Skipped() == 4 );
        CHECK( !reader.Next( v ) && !reader.Bad() && reader.Consumed() == b.size() );
    }

    // the reserved floats of a cycle frame are not read: any bits there give the same state
    {
        CycleState c = MakeState();
        std::vector< uint8_t > n;
        Write( n, c );
        FillReserved( n, 0, std::numeric_limits< float >::quiet_NaN(), 1e30f );
        EventReader reader( n.data(), n.size() );
        Event v;
        CHECK( reader.Next( v ) && v.type == Ev_Cycle && v.cycle.t == c.t && v.cycle.brakeReservoir == c.brakeReservoir );
    }

    // a NaN is bad input
    {
        CycleState c = MakeState();
        c.x = std::numeric_limits< float >::quiet_NaN();
        std::vector< uint8_t > n;
        Write( n, c );
        EventReader reader( n.data(), n.size() );
        Event v;
        CHECK( !reader.Next( v ) && reader.Bad() );
    }
    // a huge coordinate too
    {
        CycleState c = MakeState();
        c.y = 1e20f;
        std::vector< uint8_t > n;
        Write( n, c );
        EventReader reader( n.data(), n.size() );
        Event v;
        CHECK( !reader.Next( v ) && reader.Bad() );
    }
    // a bad turn direction
    {
        std::vector< uint8_t > n;
        Write( n, MakeState() );
        n[ 3 + 3 ] = 5;
        EventReader reader( n.data(), n.size() );
        Event v;
        CHECK( !reader.Next( v ) && reader.Bad() );
    }
    // a frame cut short is incomplete, not bad
    {
        std::vector< uint8_t > n;
        Write( n, MakeState() );
        EventReader reader( n.data(), n.size() - 1 );
        Event v;
        CHECK( !reader.Next( v ) && !reader.Bad() && reader.Consumed() == 0 );
    }
    // a string length past the frame's end is bad
    {
        std::vector< uint8_t > n;
        Team t;
        t.name = "abc";
        Write( n, t );
        n[ n.size() - 5 ] = 0xff;
        EventReader reader( n.data(), n.size() );
        Event v;
        CHECK( !reader.Next( v ) && reader.Bad() );
    }
    // a too long string does not get written
    {
        std::vector< uint8_t > n;
        Team t;
        t.name.assign( 5000, 'x' );
        CHECK( !Write( n, t ) && n.empty() );
    }
}

static void Files()
{
    std::vector< uint8_t > raw;
    for ( int i = 0; i < 1000; ++i )
    {
        CycleState c = MakeState();
        c.t = float( i );
        Write( raw, c );
    }
    std::vector< uint8_t > file;
    WriteFileHeader( file );
    // an event crosses the first block's end
    size_t cut = raw.size() / 2 + 7;
    CHECK( WriteBlock( file, raw.data(), cut ) );
    CHECK( WriteBlock( file, raw.data() + cut, raw.size() - cut ) );
    CHECK( file.size() < raw.size() / 2 );

    {
        std::vector< Event > events;
        FileResult r = ReadFile( file.data(), file.size(), events );
        CHECK( r.headerOk && !r.bad && !r.truncated && r.blocks == 2 && events.size() == 1000 && events[999].cycle.t == 999 );
    }
    // truncated anywhere: never bad data, some events, a flag
    for ( size_t size : { size_t( 0 ), size_t( 4 ), size_t( 8 ), size_t( 15 ), file.size() / 2, file.size() - 1 } )
    {
        std::vector< Event > events;
        FileResult r = ReadFile( file.data(), size, events );
        CHECK( ( !r.headerOk && size < 8 ) || r.truncated || size == 8 );
        CHECK( !r.bad );
    }
    // a flipped bit in a block: bad, by the CRC or zlib
    {
        std::vector< uint8_t > broken( file );
        broken[ 40 ] ^= 0x10;
        std::vector< Event > events;
        FileResult r = ReadFile( broken.data(), broken.size(), events );
        CHECK( r.bad );
    }
    // a wrong version
    {
        std::vector< uint8_t > broken( file );
        broken[ 4 ] = 99;
        std::vector< Event > events;
        CHECK( !ReadFile( broken.data(), broken.size(), events ).headerOk );
    }
    // a block that claims too much
    {
        std::vector< uint8_t > broken( file );
        broken[ 8 + 3 ] = 0xff;
        std::vector< Event > events;
        CHECK( ReadFile( broken.data(), broken.size(), events ).bad );
    }
}

static gRecord::Event CycleEvent( int player, float t )
{
    gRecord::Event e;
    e.type = gRecord::Ev_Cycle;
    e.cycle.player = uint16_t( player );
    e.cycle.t = t;
    return e;
}

static std::vector< std::pair< int, float > > Order( gRecord::EventQueue const & q )
{
    std::vector< std::pair< int, float > > out;
    for ( auto const & d : q.Items() )
        out.push_back( std::make_pair( d.e.type == gRecord::Ev_Cycle ? int( d.e.cycle.player ) : -d.e.type, d.at ) );
    return out;
}

static void Queue()
{
    using namespace gRecord;
    // two cycles out of order: by time
    {
        EventQueue q;
        q.Push( CycleEvent( 1, 2 ) );
        q.Push( CycleEvent( 2, 1 ) );
        q.Push( CycleEvent( 1, 3 ) );
        auto o = Order( q );
        CHECK( o.size() == 3 && o[0].first == 2 && o[1].first == 1 && o[1].second == 2 && o[2].second == 3 );
    }
    // one cycle that steps back in time: the order of the stream stays
    {
        EventQueue q;
        q.Push( CycleEvent( 1, 5 ) );
        q.Push( CycleEvent( 1, 4 ) );
        auto o = Order( q );
        CHECK( o.size() == 2 && o[0].second == 5 && o[1].second == 4 );
    }
    // a late state goes before other cycles, but never before its own cycle's earlier state
    {
        EventQueue q;
        q.Push( CycleEvent( 1, 5 ) );
        q.Push( CycleEvent( 2, 6 ) );
        q.Push( CycleEvent( 3, 7 ) );
        q.Push( CycleEvent( 1, 4 ) );
        auto o = Order( q );
        CHECK( o.size() == 4 && o[0].second == 5 && o[1].first == 1 && o[1].second == 4 && o[2].first == 2 && o[3].first == 3 );
    }
    // an event with no time stays after what came before it
    {
        EventQueue q;
        q.Push( CycleEvent( 1, 5 ) );
        Event p;
        p.type = Ev_Player;
        q.Push( std::move( p ) );
        q.Push( CycleEvent( 2, 5.5f ) );
        auto o = Order( q );
        CHECK( o.size() == 3 && o[0].first == 1 && o[1].first == -Ev_Player && o[2].first == 2 );
    }
    // the setup keeps the stream's order, whatever its times say
    {
        EventQueue q;
        Event begin;
        begin.type = Ev_RoundBegin;
        q.Push( std::move( begin ) );
        Event spawn;
        spawn.type = Ev_Spawn;
        spawn.cycle.t = 99;
        q.Push( std::move( spawn ) );
        Event zone;
        zone.type = Ev_Zone;
        zone.zone.t = 1;
        q.Push( std::move( zone ) );
        Event done;
        done.type = Ev_SetupDone;
        q.Push( std::move( done ) );
        q.Push( CycleEvent( 1, -3 ) );
        auto o = Order( q );
        CHECK( o.size() == 5 && o[0].first == -Ev_RoundBegin && o[1].first == -Ev_Spawn && o[2].first == -Ev_Zone && o[3].first == -Ev_SetupDone && o[4].first == 1 );
    }
    // a round end stays last; the next round's events do not go past it, nor past its start
    {
        EventQueue q;
        q.Push( CycleEvent( 1, 10 ) );
        Event end;
        end.type = Ev_RoundEnd;
        end.roundEnd.t = 11;
        q.Push( std::move( end ) );
        q.Push( CycleEvent( 2, 10.5f ) );
        Event begin;
        begin.type = Ev_RoundBegin;
        q.Push( std::move( begin ) );
        Event done;
        done.type = Ev_SetupDone;
        q.Push( std::move( done ) );
        q.Push( CycleEvent( 3, -4 ) );
        auto o = Order( q );
        CHECK( o.size() == 6 );
        CHECK( o[0].first == 1 && o[1].first == 2 && o[2].first == -Ev_RoundEnd && o[3].first == -Ev_RoundBegin && o[4].first == -Ev_SetupDone && o[5].first == 3 );
    }
    // a turn at its client's time, later than the room's clock at the round's end (seen in a live run): a player's
    // clock stops at the end, so the turn comes with the end. Before, it waited for a time that never came.
    {
        EventQueue q;
        Event begin;
        begin.type = Ev_RoundBegin;
        q.Push( std::move( begin ) );
        Event done;
        done.type = Ev_SetupDone;
        q.Push( std::move( done ) );
        q.Pop();
        q.Pop();
        q.Push( CycleEvent( 1, 12.0625f ) );
        q.Push( CycleEvent( 2, 12.1618f ) );
        Event end;
        end.type = Ev_RoundEnd;
        end.roundEnd.t = 12.1018f;
        q.Push( std::move( end ) );
        Event next;
        next.type = Ev_RoundBegin;
        q.Push( std::move( next ) );
        CHECK( q.FrontDue( 12.07f ) );
        q.Pop();
        CHECK( !q.FrontDue( 12.09f ) );
        CHECK( q.FrontDue( 12.1018f ) && q.Front().e.type == Ev_Cycle );
        q.Pop();
        CHECK( q.FrontDue( 12.1018f ) && q.Front().e.type == Ev_RoundEnd );
        q.Pop();
        // the next round's events wait for their own time again
        CHECK( q.Front().e.type == Ev_RoundBegin );
        q.Pop();
        Event done2;
        done2.type = Ev_SetupDone;
        q.Push( std::move( done2 ) );
        q.Pop();
        q.Push( CycleEvent( 1, 20 ) );
        CHECK( !q.FrontDue( 19 ) && q.FrontDue( 20 ) );
    }
    // a round with no end in the queue yet: no event comes before its time
    {
        EventQueue q;
        q.Push( CycleEvent( 1, 5 ) );
        Event next;
        next.type = Ev_RoundBegin;
        q.Push( std::move( next ) );
        CHECK( !q.FrontDue( 4 ) );
        q.Clear();
        CHECK( !q.FrontDue( 100 ) );
    }
}

// a round as a room writes it: settings, start, setup, clocks, states, a death, the end
static std::vector< uint8_t > MakeRound( float x, float length, bool end, int extraPlayers = 0 )
{
    std::vector< uint8_t > raw;
    WriteSettings( raw, "CYCLE_SPEED 30\nMAP_FILE Some/map-1.0.aamap.xml\n" );
    RoundBegin r;
    r.serial = 5;
    r.rounds = 2;
    r.map = "Some/map-1.0.aamap.xml";
    Write( raw, r );
    Team team;
    team.id = 10;
    team.name = "Team one";
    Write( raw, team );
    for ( int i = 0; i < 2 + extraPlayers; ++i )
    {
        Player p;
        p.id = uint16_t( 100 + i );
        p.team = 10;
        p.name = "Player " + std::to_string( i + 1 );
        Write( raw, p );
        CycleState c;
        c.player = p.id;
        c.x = x + i;
        c.dy = 1;
        c.speed = 20;
        Write( raw, c, true );
    }
    Zone z;
    z.id = 7;
    z.radiusOffset = 40;
    z.effect = "fortress";
    Write( raw, z );
    WriteSetupDone( raw, 0 );
    for ( int k = 0; k <= int( length / .05f ); ++k )
    {
        Clock clock;
        clock.t = k * .05f;
        Write( raw, clock );
        if ( k % 10 == 5 )
        {
            CycleState c;
            c.player = 100;
            c.kind = Cycle_Turn;
            c.turnDir = 1;
            c.t = clock.t;
            c.x = x;
            c.y = clock.t * 20;
            c.dx = 1;
            c.speed = 20;
            Write( raw, c );
        }
    }
    Death d;
    d.player = 101;
    d.t = length * .5f;
    d.x = x;
    Write( raw, d );
    if ( end )
    {
        RoundEnd e;
        e.t = length;
        e.winnerTeam = 10;
        Write( raw, e );
    }
    std::vector< uint8_t > file;
    WriteFileHeader( file );
    WriteBlock( file, raw.data(), raw.size() );
    return file;
}

static void ReplayRound()
{
    using gReplay::Round;
    std::string error;
    {
        std::vector< uint8_t > f = MakeRound( 250, 30, true );
        Round round;
        CHECK( gReplay::ReadRound( f.data(), f.size(), round, error ) );
        CHECK( round.ended && !round.partial && round.start == 0 && round.end == 30 );
        CHECK( round.players == 2 && round.teams == 1 && round.zones == 1 );
        CHECK( round.begin.serial == 5 && round.begin.map == "Some/map-1.0.aamap.xml" );
        CHECK( round.settings.find( "CYCLE_SPEED 30\n" ) != std::string::npos );
        // no clocks kept; the round's start first, its end last
        bool clocks = false;
        for ( auto const & e : round.events )
            clocks = clocks || e.type == Ev_Clock;
        CHECK( !clocks && round.events.front().type == Ev_RoundBegin && round.events.back().type == Ev_RoundEnd );
    }
    // a recording that stopped: the round ends with its last event
    {
        std::vector< uint8_t > f = MakeRound( 250, 30, false );
        Round round;
        CHECK( gReplay::ReadRound( f.data(), f.size(), round, error ) );
        CHECK( !round.ended && round.end > 29 && round.end <= 30 );
    }
    // a file cut short after the setup plays what it has
    {
        std::vector< uint8_t > f = MakeRound( 250, 30, true );
        f.resize( f.size() - 10 );
        Round round;
        // one block: cut, it holds nothing at all
        CHECK( !gReplay::ReadRound( f.data(), f.size(), round, error ) );
    }
    // numbers the game cannot use
    {
        std::vector< uint8_t > f = MakeRound( 2e6f, 30, true );
        Round round;
        CHECK( !gReplay::ReadRound( f.data(), f.size(), round, error ) );
        CHECK( error.find( "cannot take" ) != std::string::npos );
    }
    {
        std::vector< uint8_t > f = MakeRound( 250, 5 * 3600, true );
        Round round;
        CHECK( !gReplay::ReadRound( f.data(), f.size(), round, error ) );
    }
    {
        std::vector< uint8_t > f = MakeRound( 250, 10, true, 300 );
        Round round;
        CHECK( !gReplay::ReadRound( f.data(), f.size(), round, error ) );
    }
    // no round in it, and no file
    {
        std::vector< uint8_t > raw;
        WriteSettings( raw, "CYCLE_SPEED 30\n" );
        std::vector< uint8_t > f;
        WriteFileHeader( f );
        WriteBlock( f, raw.data(), raw.size() );
        Round round;
        CHECK( !gReplay::ReadRound( f.data(), f.size(), round, error ) );
        CHECK( !gReplay::ReadRound( f.data(), 0, round, error ) );
        CHECK( !gReplay::ReadRound( nullptr, 10, round, error ) );
    }
    // a zero direction
    {
        std::vector< uint8_t > raw;
        RoundBegin r;
        Write( raw, r );
        CycleState c;
        c.player = 1;
        Write( raw, c, true );
        WriteSetupDone( raw, 0 );
        std::vector< uint8_t > f;
        WriteFileHeader( f );
        WriteBlock( f, raw.data(), raw.size() );
        Round round;
        CHECK( !gReplay::ReadRound( f.data(), f.size(), round, error ) );
    }
    // a player leaves and dies at once, the leave written first: the death comes first
    {
        std::vector< uint8_t > raw;
        RoundBegin r;
        Write( raw, r );
        Player p;
        p.id = 3;
        Write( raw, p );
        CycleState c;
        c.player = 3;
        c.dy = 1;
        Write( raw, c, true );
        WriteSetupDone( raw, 0 );
        WriteGone( raw, Ev_PlayerGone, 3, 4.5f );
        Death d;
        d.player = 3;
        d.t = 4.5f;
        Write( raw, d );
        std::vector< uint8_t > f;
        WriteFileHeader( f );
        WriteBlock( f, raw.data(), raw.size() );
        Round round;
        CHECK( gReplay::ReadRound( f.data(), f.size(), round, error ) );
        size_t const n = round.events.size();
        CHECK( n >= 2 && round.events[ n - 2 ].type == Ev_Death && round.events[ n - 1 ].type == Ev_PlayerGone );
    }
    // two rounds in a file: the first one only
    {
        std::vector< uint8_t > a = MakeRound( 250, 10, false );
        std::vector< uint8_t > b = MakeRound( 250, 20, true );
        a.insert( a.end(), b.begin() + kFileHeaderSize, b.end() );
        Round round;
        CHECK( gReplay::ReadRound( a.data(), a.size(), round, error ) );
        CHECK( !round.ended && round.end <= 10 );
    }
}

// the compact public form: the same events back, on its grid; what a viewer does not need left out
static void Compact()
{
    std::vector< uint8_t > raw;
    WriteSettings( raw, "CYCLE_SPEED 30\n" );
    RoundBegin r;
    r.serial = 3;
    r.map = "a/b.xml";
    Write( raw, r );
    Player p;
    p.id = 5;
    p.ping = .08f;
    p.name = "Player 1";
    Write( raw, p );
    CycleState spawn;
    spawn.player = 5;
    spawn.x = 250;
    spawn.y = 50;
    spawn.dy = 1;
    spawn.speed = 20;
    spawn.spawnTime = -1e20f;
    Write( raw, spawn, true );
    WriteSetupDone( raw, 0 );
    Clock clock;
    clock.t = 2.5f;
    clock.wall = 99;
    Write( raw, clock );
    std::vector< CycleState > states;
    std::vector< size_t > cycleAt;
    float x = 250, y = 50, d = 0, t = 0;
    for ( int i = 0; i < 300; ++i )
    {
        CycleState c;
        c.player = 5;
        c.kind = uint8_t( i % 3 == 0 ? Cycle_Turn : Cycle_Sample );
        c.turnDir = int8_t( i % 3 == 0 ? ( i % 2 ? 1 : -1 ) : 0 );
        c.turns = uint16_t( i / 3 );
        t += .1234567f;
        d += 3.21f;
        y += 3.21f;
        c.t = t;
        c.x = x;
        c.y = y;
        c.dy = 1;
        c.distance = d;
        c.speed = 30 + i * .01f;
        c.rubber = .5f;
        c.brakeReservoir = .75f;
        cycleAt.push_back( raw.size() );
        Write( raw, c );
        states.push_back( c );
        if ( i == 150 )
        {
            // events of types the reader skips
            PutFrame( raw, 14, 9 );
            PutFrame( raw, 15, 10 );
            PutFrame( raw, 200, 3 );
            Write( raw, clock );
        }
    }
    Death death;
    death.player = 5;
    death.t = t;
    Write( raw, death );
    RoundEnd end;
    end.t = t;
    Write( raw, end );
    // the same stream with other bits in the reserved floats of its cycle frames
    std::vector< uint8_t > odd = raw;
    for ( size_t k = 0; k < cycleAt.size(); ++k )
        FillReserved( odd, cycleAt[k], states[k].t - .01f, states[k].t );
    std::vector< uint8_t > file;
    WriteFileHeader( file );
    WriteBlock( file, odd.data(), odd.size() );
    std::vector< Event > events;
    CHECK( !ReadFile( file.data(), file.size(), events ).bad );

    std::vector< uint8_t > compact;
    CHECK( WriteCompactFile( compact, events ) );
    {
        std::vector< uint8_t > cleanFile;
        WriteFileHeader( cleanFile );
        WriteBlock( cleanFile, raw.data(), raw.size() );
        std::vector< Event > clean;
        CHECK( !ReadFile( cleanFile.data(), cleanFile.size(), clean ).bad );
        std::vector< uint8_t > cleanCompact;
        CHECK( WriteCompactFile( cleanCompact, clean ) && cleanCompact == compact );
    }
    CHECK( compact.size() < file.size() / 2 );
    CHECK( FileVersion( compact.data(), compact.size() ) == kVersionCompact );
    std::vector< Event > back;
    FileResult const fr = ReadFile( compact.data(), compact.size(), back );
    CHECK( fr.headerOk && !fr.bad && !fr.truncated );
    // settings, begin, player, spawn, setup done, the start's clock, 300 states, death, end: no skipped types, other clocks
    CHECK( back.size() == 308 );
    size_t k = 0;
    int clocks = 0;
    float worst = 0;
    for ( Event const & e : back )
    {
        clocks += e.type == Ev_Clock;
        if ( e.type == Ev_Player )
            CHECK( e.player.ping == 0 && e.player.name == "Player 1" );
        if ( e.type == Ev_Clock )
            CHECK( e.clock.t == 2.5f && back[ &e - &back[0] - 1 ].type == Ev_SetupDone );
        if ( e.type != Ev_Cycle )
            continue;
        CycleState const & a = states[ k++ ];
        CycleState const & b = e.cycle;
        CHECK( a.kind == b.kind && a.turnDir == b.turnDir && a.turns == b.turns && a.player == b.player );
        worst = std::max( worst, std::fabs( a.x - b.x ) + std::fabs( a.y - b.y ) + std::fabs( a.distance - b.distance ) );
        CHECK( std::fabs( a.t - b.t ) <= .0006f && std::fabs( a.speed - b.speed ) <= .01f && std::fabs( a.brakeReservoir - b.brakeReservoir ) <= .003f );
    }
    CHECK( clocks == 1 && k == states.size() && worst < .01f );
    // the round reader takes it, with its start
    {
        gReplay::Round round;
        std::string error;
        CHECK( gReplay::ReadRound( compact.data(), compact.size(), round, error ) );
        CHECK( round.start == 2.5f && round.ended );
    }
    // written again from what it reads: the same bytes
    {
        std::vector< uint8_t > again;
        CHECK( WriteCompactFile( again, back ) );
        CHECK( again == compact );
    }
    // damaged: never good data
    for ( size_t cut : { size_t( 9 ), compact.size() / 2, compact.size() - 1 } )
    {
        std::vector< Event > some;
        FileResult const r2 = ReadFile( compact.data(), cut, some );
        CHECK( r2.truncated || r2.bad );
        CHECK( some.empty() );
    }
    {
        // a stream that claims more states than it holds
        std::vector< uint8_t > s;
        s.push_back( 1 );
        s.push_back( 0 );
        for ( int i = 0; i < 4; ++i )
            s.push_back( 0 );
        s.push_back( 0 );     // other events
        s.push_back( 0xff );  // cycle states: 127 + ...
        s.push_back( 0x7f );
        s.push_back( 0 );     // players
        std::vector< uint8_t > f;
        f.insert( f.end(), file.begin(), file.begin() + 4 );
        f.push_back( 2 );
        f.push_back( 0 );
        f.push_back( 0 );
        f.push_back( 0 );
        WriteBlock( f, s.data(), s.size() );
        std::vector< Event > none;
        CHECK( ReadFile( f.data(), f.size(), none ).bad && none.empty() );
    }
}

static gReplay::Spot MakeSpot( float x, float y, float dx, float dy )
{
    gReplay::Spot s;
    s.x = x;
    s.y = y;
    s.dx = dx;
    s.dy = dy;
    return s;
}

// a record without the arena's size: the size from the setup's spawns on the map's spawn points
static void ArenaSize()
{
    using gReplay::Spot;
    std::string value;
    CHECK( gReplay::SettingOf( "CYCLE_SPEED 30\nREAL_ARENA_SIZE_FACTOR 1\n", "REAL_ARENA_SIZE_FACTOR", value ) && value == "1" );
    CHECK( gReplay::SettingOf( "REAL_ARENA_SIZE_FACTOR 0.5\nREAL_ARENA_SIZE_FACTOR 2", "REAL_ARENA_SIZE_FACTOR", value ) && value == "2" );
    CHECK( !gReplay::SettingOf( "REAL_ARENA_SIZE_FACTOR_X 1\nARENA_SIZE_FACTOR 1\n", "REAL_ARENA_SIZE_FACTOR", value ) );
    CHECK( !gReplay::SettingOf( "", "REAL_ARENA_SIZE_FACTOR", value ) );

    // the fortress map (for_old_clients) as a server with SIZE_FACTOR 0 played it: five cycles a team,
    // the first on the point, the others set back from it
    std::vector< Spot > const fortress = { MakeSpot( 255, 50, 0, 1 ), MakeSpot( 245, 450, 0, -1 ) };
    std::vector< Spot > const spawns = { MakeSpot( 255, 50, 0, 1 ), MakeSpot( 252.246f, 47.797f, 0, 1 ), MakeSpot( 257.754f, 47.797f, 0, 1 ),
                                         MakeSpot( 249.493f, 45.594f, 0, 1 ), MakeSpot( 245, 450, 0, -1 ), MakeSpot( 247.754f, 452.203f, 0, -1 ),
                                         MakeSpot( 242.246f, 452.203f, 0, -1 ), MakeSpot( 239.493f, 454.406f, 0, -1 ) };
    CHECK( std::fabs( gReplay::SizeFromSpawns( fortress, spawns ) - 1 ) < 1e-4f );
    // the same at the default size (SIZE_FACTOR -2), the cycles in another order
    std::vector< Spot > half;
    for ( size_t i = spawns.size(); i > 0; --i )
    {
        Spot s = spawns[ i - 1 ];
        float const backX = s.x - ( s.dy > 0 ? 255 : 245 ), backY = s.y - ( s.dy > 0 ? 50 : 450 );
        s.x = ( s.dy > 0 ? 255 : 245 ) * .5f + backX;
        s.y = ( s.dy > 0 ? 50 : 450 ) * .5f + backY;
        half.push_back( s );
    }
    CHECK( std::fabs( gReplay::SizeFromSpawns( fortress, half ) - .5f ) < 1e-4f );
    // a set back cycle on the line from the origin (a point on an axis) is not taken for the first
    std::vector< Spot > const axis = { MakeSpot( 400, 0, 1, 0 ) };
    CHECK( std::fabs( gReplay::SizeFromSpawns( axis, { MakeSpot( 277.8f, 0, 1, 0 ), MakeSpot( 280, 0, 1, 0 ) } ) - .7f ) < 1e-4f );
    // no spawn on a point, points only at the origin, no spawns: not known
    CHECK( gReplay::SizeFromSpawns( fortress, { MakeSpot( 100, 100, 1, 0 ) } ) == 0 );
    CHECK( gReplay::SizeFromSpawns( { MakeSpot( 0, 0, 1, 0 ) }, { MakeSpot( 0, 0, 1, 0 ) } ) == 0 );
    CHECK( gReplay::SizeFromSpawns( fortress, {} ) == 0 );
    CHECK( gReplay::SizeFromSpawns( {}, spawns ) == 0 );
}

// the queue's push as it was before the tree (O(n) a push): the reference for the order of the tree
class ListQueue
{
public:
    void Push( Event && e )
    {
        if ( e.type == Ev_RoundBegin )
        {
            inSetup_ = true;
            lastDue_ = -1e9f;
            bounds_.push_back( std::numeric_limits< float >::infinity() );
        }
        float t = 0;
        bool const timed = !inSetup_ && EventTime( e, t );
        if ( e.type == Ev_RoundEnd )
            bounds_.push_back( e.roundEnd.t );
        if ( e.type == Ev_SetupDone )
            inSetup_ = false;
        EventQueue::Due d;
        if ( !timed )
        {
            d.at = lastDue_;
            d.e = std::move( e );
            items_.push_back( std::move( d ) );
            return;
        }
        if ( t > lastDue_ )
            lastDue_ = t;
        if ( e.type == Ev_RoundEnd )
            t = 1e30f;
        d.at = t;
        d.e = std::move( e );
        int const player = CyclePlayer( d.e );
        auto where = items_.end();
        while ( where != items_.begin() )
        {
            EventQueue::Due const & before = *std::prev( where );
            if ( before.at <= t || before.e.type == Ev_RoundBegin || before.e.type == Ev_SetupDone )
                break;
            if ( player >= 0 && CyclePlayer( before.e ) == player )
                break;
            --where;
        }
        items_.insert( where, std::move( d ) );
    }
    void Pop()
    {
        Event const & e = items_.front().e;
        if ( ( e.type == Ev_RoundBegin || e.type == Ev_RoundEnd ) && !bounds_.empty() )
            bounds_.pop_front();
        items_.pop_front();
    }
    bool FrontDue( float now ) const
    {
        if ( items_.empty() )
            return false;
        EventQueue::Due const & d = items_.front();
        float t = 0;
        if ( d.e.type == Ev_RoundEnd )
            return !EventTime( d.e, t ) || t <= now;
        if ( d.at <= now )
            return true;
        return !bounds_.empty() && bounds_.front() <= now;
    }
    void Clear()
    {
        items_.clear();
        bounds_.clear();
        inSetup_ = false;
        lastDue_ = -1e9f;
    }
    std::deque< EventQueue::Due > items_;

private:
    std::deque< float > bounds_;
    float lastDue_ = -1e9f;
    bool inSetup_ = false;
};

//! an event's identity for the order checks: its serial goes in the round's serial or a cycle's turns
static uint32_t SerialOf( Event const & e )
{
    return e.type == Ev_RoundBegin ? e.round.serial : e.type == Ev_Cycle || e.type == Ev_Spawn ? e.cycle.life : e.type == Ev_Death ? uint32_t( e.death.killer ) << 16 | e.death.cause
         : e.type == Ev_Zone ? e.zone.id : e.type == Ev_Player ? e.player.score : e.id;
}

static bool SameAt( float a, float b )
{
    return a == b || ( a != a && b != b );
}

static bool SameOrder( ListQueue const & list, EventQueue const & tree )
{
    std::vector< EventQueue::Due > const items = tree.Items();
    if ( items.size() != list.items_.size() || items.size() != tree.Size() )
        return false;
    for ( size_t i = 0; i < items.size(); ++i )
        if ( items[i].e.type != list.items_[i].e.type || SerialOf( items[i].e ) != SerialOf( list.items_[i].e ) || !SameAt( items[i].at, list.items_[i].at ) )
            return false;
    return true;
}

// the tree puts every event where the list put it, whatever comes: many cycles, times that step back, ties, events with
// no time, NaN, rounds, pops and clears between the pushes
static void QueueSameOrder()
{
    std::mt19937 rng( 12345 );
    auto rand = [&]( uint32_t n ) { return std::uniform_int_distribution< uint32_t >( 0, n - 1 )( rng ); };
    int differ = 0, compared = 0;
    for ( int run = 0; run < 400; ++run )
    {
        ListQueue list;
        EventQueue tree;
        uint32_t serial = 0;
        int const players = 1 + int( rand( 6 ) );
        int const spread = 1 + int( rand( 40 ) );
        int const steps = 50 + int( rand( 400 ) );
        float clock = 0;
        for ( int step = 0; step < steps; ++step )
        {
            uint32_t const what = rand( 100 );
            if ( what < 12 && !list.items_.empty() )
            {
                // pops: what the game does as time goes on
                int const n = 1 + int( rand( 4 ) );
                for ( int k = 0; k < n && !list.items_.empty(); ++k )
                {
                    if ( tree.Empty() )
                    {
                        ++differ;
                        break;
                    }
                    if ( tree.Empty() || tree.Front().e.type != list.items_.front().e.type || SerialOf( tree.Front().e ) != SerialOf( list.items_.front().e ) )
                        ++differ;
                    list.Pop();
                    tree.Pop();
                }
            }
            else if ( what < 13 )
            {
                list.Clear();
                tree.Clear();
            }
            else
            {
                Event e;
                uint32_t const kind = rand( 100 );
                // times near the clock, often the same, often earlier than the last
                clock += float( rand( 3 ) ) * .5f;
                float t = clock + float( int( rand( uint32_t( spread ) ) ) - spread / 2 ) * .25f;
                if ( rand( 50 ) == 0 )
                    t = std::numeric_limits< float >::quiet_NaN();
                ++serial;
                if ( kind < 45 )
                {
                    e.type = rand( 8 ) == 0 ? Ev_Spawn : Ev_Cycle;
                    e.cycle.player = uint16_t( 1 + rand( uint32_t( players ) ) );
                    e.cycle.t = t;
                    e.cycle.life = serial;
                }
                else if ( kind < 55 )
                {
                    e.type = Ev_Zone;
                    e.zone.t = t;
                    e.zone.id = uint16_t( serial );
                }
                else if ( kind < 60 )
                {
                    e.type = Ev_Death;
                    e.death.player = uint16_t( 1 + rand( uint32_t( players ) ) );
                    e.death.t = t;
                    e.death.killer = uint16_t( serial >> 16 );
                    e.death.cause = uint8_t( serial );
                }
                else if ( kind < 65 )
                {
                    e.type = rand( 2 ) ? Ev_ZoneGone : Ev_PlayerGone;
                    e.t = t;
                    e.id = uint16_t( serial );
                }
                else if ( kind < 75 )
                {
                    e.type = Ev_Player;
                    e.player.score = int32_t( serial );
                }
                else if ( kind < 80 )
                {
                    e.type = Ev_Clock;
                    e.id = uint16_t( serial );
                }
                else if ( kind < 85 )
                {
                    e.type = Ev_RoundBegin;
                    e.round.serial = serial;
                }
                else if ( kind < 92 )
                {
                    e.type = Ev_SetupDone;
                    e.id = uint16_t( serial );
                }
                else
                {
                    e.type = Ev_RoundEnd;
                    e.roundEnd.t = t;
                    e.id = uint16_t( serial );
                }
                Event copy = e;
                list.Push( std::move( e ) );
                tree.Push( std::move( copy ) );
            }
            ++compared;
            if ( !SameOrder( list, tree ) )
                ++differ;
            float const now = clock + float( int( rand( 9 ) ) - 4 );
            if ( list.FrontDue( now ) != tree.FrontDue( now ) )
                ++differ;
        }
    }
    CHECK( compared > 50000 );
    CHECK( differ == 0 );
}

// a long round of zone syncs whose times fall: the list took O(n) a push (hours for a million); the tree takes O(log n)
static void QueueFast()
{
    auto const began = std::chrono::steady_clock::now();
    EventQueue q;
    Event begin;
    begin.type = Ev_RoundBegin;
    q.Push( std::move( begin ) );
    Event done;
    done.type = Ev_SetupDone;
    q.Push( std::move( done ) );
    int const n = 300000;
    for ( int i = 0; i < n; ++i )
    {
        Event z;
        z.type = Ev_Zone;
        z.zone.id = uint16_t( i );
        z.zone.t = float( n - i ) * .001f;
        q.Push( std::move( z ) );
    }
    CHECK( q.Size() == size_t( n ) + 2 );
    q.Pop();
    q.Pop();
    // the earliest first
    CHECK( q.Front().e.type == Ev_Zone && q.Front().e.zone.id == uint16_t( n - 1 ) );
    float last = -1;
    bool ordered = true;
    for ( int i = 0; i < n; ++i )
    {
        ordered = ordered && q.Front().at >= last;
        last = q.Front().at;
        q.Pop();
    }
    CHECK( ordered && q.Empty() );
    double const seconds = std::chrono::duration< double >( std::chrono::steady_clock::now() - began ).count();
    std::printf( "queue: %d falling zone syncs pushed and popped in %.2f s\n", n, seconds );
    CHECK( seconds < 30 );
}

//! a compact file (version 2) of a raw stream, in blocks
static std::vector< uint8_t > CompactFileOf( std::vector< uint8_t > const & raw )
{
    std::vector< uint8_t > f = { 'R', 'C', 'G', 'R', 2, 0, 0, 0 };
    for ( size_t at = 0; at < raw.size(); at += Limits::kMaxBlockRaw )
        WriteBlock( f, raw.data() + at, std::min< size_t >( raw.size() - at, Limits::kMaxBlockRaw ) );
    return f;
}

static void PutVar( std::vector< uint8_t > & out, uint64_t n )
{
    while ( n >= 0x80 )
    {
        out.push_back( uint8_t( n | 0x80 ) );
        n >>= 7;
    }
    out.push_back( uint8_t( n ) );
}

static void PutZigzag( std::vector< uint8_t > & out, int64_t n )
{
    PutVar( out, ( uint64_t( n ) << 1 ) ^ uint64_t( n >> 63 ) );
}

//! the head of a compact stream: layout, no start, the counts
static std::vector< uint8_t > CompactHead( uint64_t others, uint64_t cycles, uint64_t players )
{
    std::vector< uint8_t > s = { 1, 0, 0, 0, 0, 0 };
    PutVar( s, others );
    PutVar( s, cycles );
    PutVar( s, players );
    return s;
}

// counts and sizes from the file are checked before anything is sized from them
static void CountLimits()
{
    // 8 MB of zeros (8 kB in the file) that claim 8 million other events: before, a vector of 8 million events (gigabytes)
    // was made, and the reader died of bad_alloc. Now refused at once, no memory asked for
    {
        std::vector< uint8_t > s = CompactHead( 8000000, 0, 0 );
        s.resize( 8000016 );
        std::vector< uint8_t > const f = CompactFileOf( s );
        CHECK( f.size() < 16 * 1024 );
        std::vector< Event > events;
        FileResult const r = ReadFile( f.data(), f.size(), events );
        CHECK( r.headerOk && r.bad && events.empty() );
        s = CompactHead( 0, 16000000, 1 );
        s.resize( 64 * 1024 );
        std::vector< uint8_t > const g = CompactFileOf( s );
        CHECK( ReadFile( g.data(), g.size(), events ).bad && events.empty() );
    }
    // more events than a round may have, in a stream long enough to hold them: too large, before any event is made
    {
        std::vector< uint8_t > s = CompactHead( Limits::kMaxEvents + 1, 0, 0 );
        s.resize( 4 * ( size_t( Limits::kMaxEvents ) + 1 ) + 16 );
        std::vector< uint8_t > const f = CompactFileOf( s );
        std::vector< Event > events;
        FileResult const r = ReadFile( f.data(), f.size(), events );
        CHECK( r.bad && r.tooLarge && events.empty() );
        gReplay::Round round;
        std::string error;
        CHECK( !gReplay::ReadRound( f.data(), f.size(), round, error ) && error == "too many events" );
    }
    // version 1: blocks of zeros inflate to more than kMaxRaw (each zero frame is an event of an unknown type): too large
    {
        std::vector< uint8_t > zeros( Limits::kMaxBlockRaw, 0 );
        std::vector< uint8_t > f;
        WriteFileHeader( f );
        std::vector< uint8_t > block;
        WriteBlock( block, zeros.data(), zeros.size() );
        size_t const blocks = size_t( Limits::kMaxRaw ) / Limits::kMaxBlockRaw + 1;
        for ( size_t i = 0; i < blocks; ++i )
            f.insert( f.end(), block.begin(), block.end() );
        CHECK( f.size() < 2u << 20 );
        std::vector< Event > events;
        FileResult const r = ReadFile( f.data(), f.size(), events );
        CHECK( r.bad && r.tooLarge && events.empty() );
        CHECK( r.blocks == blocks );
        gReplay::Round round;
        std::string error;
        CHECK( !gReplay::ReadRound( f.data(), f.size(), round, error ) && error == "too many events" );
    }
    // the same number of blocks of real events stays readable: the limit is on the inflated bytes, not the blocks
    {
        std::vector< uint8_t > raw;
        Clock c;
        Write( raw, c );
        std::vector< uint8_t > f;
        WriteFileHeader( f );
        for ( size_t i = 0; i < 300; ++i )
            WriteBlock( f, raw.data(), raw.size() );
        std::vector< Event > events;
        FileResult const r = ReadFile( f.data(), f.size(), events );
        CHECK( !r.bad && !r.tooLarge && events.size() == 300 );
    }
}

//! a compact stream of one spawn and one cycle state of player 7, with the state's 11 columns as given
static std::vector< uint8_t > SpawnAndState( CycleState const & spawn, std::vector< int64_t > const & columns )
{
    std::vector< uint8_t > s = CompactHead( 1, 1, 1 );
    s.push_back( 7 );
    s.push_back( 0 );
    PutVar( s, 0 );
    CHECK( Write( s, spawn, true ) );
    PutVar( s, 0 );     // slot
    s.push_back( 0 );   // flags: a sample
    for ( int64_t v : columns )
        PutZigzag( s, v );
    return CompactFileOf( s );
}

// sums and products of the compact form's numbers past int64: refused (before, undefined behaviour), by the reader and the
// writer; numbers inside the limits as before
static void CompactOverflow()
{
    CycleState spawn;
    spawn.player = 7;
    spawn.t = -9e7f;
    spawn.dx = 1;
    spawn.speed = 1e6f;
    // the time 1.8e11 ms on: speed (6.4e7) * time * 4 is past int64
    {
        std::vector< uint8_t > const f = SpawnAndState( spawn, { int64_t( 1.8e11 ), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } );
        std::vector< Event > events;
        FileResult const r = ReadFile( f.data(), f.size(), events );
        CHECK( r.bad && events.empty() );
    }
    // a delta at the end of int64
    for ( int c = 0; c < 11; ++c )
    {
        std::vector< int64_t > columns( 11, 0 );
        columns[ size_t( c ) ] = c % 2 ? std::numeric_limits< int64_t >::max() : std::numeric_limits< int64_t >::min();
        std::vector< uint8_t > const f = SpawnAndState( spawn, columns );
        std::vector< Event > events;
        FileResult const r = ReadFile( f.data(), f.size(), events );
        // the turns wrap at 16 bits (no limit there), every other column is refused
        CHECK( c == 1 ? !r.bad : r.bad );
    }
    // a second on from the spawn: read, with the distance that speed gives
    {
        std::vector< uint8_t > const f = SpawnAndState( spawn, { 1000, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } );
        std::vector< Event > events;
        FileResult const r = ReadFile( f.data(), f.size(), events );
        CHECK( !r.bad && events.size() == 2 && events[1].type == Ev_Cycle );
        CHECK( events.size() == 2 && std::fabs( events[1].cycle.distance - 1e6f ) < 1 && std::fabs( events[1].cycle.x - 1e6f ) < 1 );
    }
    // the writer: the same numbers cannot be written, nor a time that is not a number
    {
        std::vector< Event > events( 2 );
        events[0].type = Ev_Spawn;
        events[0].cycle = spawn;
        events[1].type = Ev_Cycle;
        events[1].cycle = spawn;
        events[1].cycle.t = 9e7f;
        std::vector< uint8_t > out;
        CHECK( !WriteCompactFile( out, events ) );
        events[1].cycle.t = std::numeric_limits< float >::quiet_NaN();
        CHECK( !WriteCompactFile( out, events ) );
        events[1].cycle.t = spawn.t;
        out.clear();
        CHECK( WriteCompactFile( out, events ) );
        std::vector< Event > back;
        CHECK( !ReadFile( out.data(), out.size(), back ).bad && back.size() == 2 );
    }
}

// the players' auths (Ev_Auths): a table read back, its limits, and the compact file keeps it
static void Auths()
{
    std::vector< Auth > table( 3 );
    table[0].player = 11;
    table[0].auth = "alpha@forums";
    table[1].player = 12;
    table[1].auth = "bravo@retrocycles.io";
    table[2].player = 13;   // none known any more
    std::vector< uint8_t > b;
    CHECK( WriteAuths( b, table ) );
    // u16 count, then u16 id and a string each
    CHECK( b.size() == 3 + 2 + ( 2 + 2 + 12 ) + ( 2 + 2 + 20 ) + ( 2 + 2 ) && b[0] == Ev_Auths && b[3] == 3 && b[4] == 0 );
    {
        EventReader reader( b.data(), b.size() );
        Event v;
        CHECK( reader.Next( v ) && v.type == Ev_Auths && v.auths.size() == 3 );
        CHECK( v.auths.size() == 3 && v.auths[0].player == 11 && v.auths[0].auth == "alpha@forums" && v.auths[1].auth == "bravo@retrocycles.io" &&
               v.auths[2].player == 13 && v.auths[2].auth.empty() );
        CHECK( ToText( v ) == "AUTHS 11=alpha@forums 12=bravo@retrocycles.io 13=" );
        // a reader reuses its event: the next table holds only its own entries
        std::vector< uint8_t > two = b;
        WriteAuths( two, std::vector< Auth >( 1, table[0] ) );
        EventReader again( two.data(), two.size() );
        CHECK( again.Next( v ) && again.Next( v ) && v.auths.size() == 1 );
    }
    // an auth longer than kMaxAuth is not written, nor read
    {
        std::vector< Auth > big( 1 );
        big[0].player = 1;
        big[0].auth.assign( Limits::kMaxAuth + 1, 'x' );
        std::vector< uint8_t > n;
        CHECK( !WriteAuths( n, big ) && n.empty() );
        big[0].auth.resize( Limits::kMaxAuth );
        CHECK( WriteAuths( n, big ) );
        n.push_back( 'x' );
        n[ 1 ] = uint8_t( n.size() - 3 );
        n[ 2 ] = uint8_t( ( n.size() - 3 ) >> 8 );
        n[ 3 + 2 + 2 ] = uint8_t( Limits::kMaxAuth + 1 );
        n[ 3 + 2 + 3 ] = uint8_t( ( Limits::kMaxAuth + 1 ) >> 8 );
        EventReader reader( n.data(), n.size() );
        Event v;
        CHECK( !reader.Next( v ) && reader.Bad() );
    }
    // a count past the frame's end is bad; bytes after the entries (a newer writer's) are not
    {
        std::vector< uint8_t > n = b;
        n[3] = 4;
        EventReader reader( n.data(), n.size() );
        Event v;
        CHECK( !reader.Next( v ) && reader.Bad() );
        n = b;
        n[3] = 2;
        EventReader fewer( n.data(), n.size() );
        CHECK( fewer.Next( v ) && v.auths.size() == 2 && !fewer.Next( v ) && !fewer.Bad() );
    }
    // in a compact file: kept in its place among the other events, and the replay reads the round
    {
        std::vector< Event > events;
        Event e;
        e.type = Ev_RoundBegin;
        e.round.serial = 4;
        events.push_back( e );
        e = Event();
        e.type = Ev_Player;
        e.player.id = 11;
        e.player.name = "alpha";
        events.push_back( e );
        e = Event();
        e.type = Ev_Auths;
        e.auths = table;
        events.push_back( e );
        e = Event();
        e.type = Ev_Spawn;
        e.cycle.player = 11;
        e.cycle.dx = 1;
        e.cycle.spawnTime = -1e20f;
        events.push_back( e );
        e = Event();
        e.type = Ev_SetupDone;
        events.push_back( e );
        e = Event();
        e.type = Ev_Cycle;
        e.cycle.player = 11;
        e.cycle.t = 1;
        e.cycle.x = 10;
        e.cycle.dx = 1;
        e.cycle.distance = 10;
        e.cycle.speed = 10;
        events.push_back( e );
        e = Event();
        e.type = Ev_Auths;
        e.auths = std::vector< Auth >( 1, table[1] );
        events.push_back( e );
        e = Event();
        e.type = Ev_RoundEnd;
        e.roundEnd.t = 2;
        events.push_back( e );
        std::vector< uint8_t > f;
        CHECK( WriteCompactFile( f, events ) );
        std::vector< Event > back;
        FileResult const r = ReadFile( f.data(), f.size(), back );
        CHECK( r.headerOk && !r.bad && back.size() == events.size() );
        std::vector< int > types;
        for ( Event const & x : back )
            types.push_back( x.type );
        std::vector< int > const want = { Ev_RoundBegin, Ev_Player, Ev_Auths, Ev_Spawn, Ev_SetupDone, Ev_Cycle, Ev_Auths, Ev_RoundEnd };
        CHECK( types == want );
        CHECK( back.size() > 6 && back[2].auths.size() == 3 && back[6].auths.size() == 1 && back[6].auths[0].auth == "bravo@retrocycles.io" );
        gReplay::Round round;
        std::string error;
        CHECK( gReplay::ReadRound( f.data(), f.size(), round, error ) );
    }
}

// a player's own view (Ev_View): every kind both ways, a kind of a newer writer, and the compact writer with it
static View ViewOf( int kind, float t )
{
    View v;
    v.player = 6;
    v.t = t;
    v.kind = uint8_t( kind );
    v.key = ViewKey_GlanceLeft;
    v.down = 1;
    v.eventClock = 1;
    v.mode = 4;
    v.setting = ViewSetting_GlanceMode;
    v.value = 2;
    v.x = 101.5f;
    v.y = -20.25f;
    v.z = 3;
    v.yaw = 1.25f;
    v.pitch = -.2f;
    v.fov = 90;
    return v;
}

static void Views()
{
    std::vector< uint8_t > raw;
    for ( int kind = ViewKind_Key; kind <= ViewKind_Pose; ++kind )
        CHECK( Write( raw, ViewOf( kind, 1 + kind ) ) );
    View up = ViewOf( ViewKind_Key, 5 );
    up.down = 0;
    up.eventClock = 0;
    CHECK( Write( raw, up ) );
    // a newer writer's kind with more bytes after it
    std::vector< uint8_t > newer;
    CHECK( Write( newer, ViewOf( 9, 6 ) ) );
    newer.push_back( 0xab );
    newer[1] = uint8_t( newer.size() - 3 );
    raw.insert( raw.end(), newer.begin(), newer.end() );

    EventReader reader( raw.data(), raw.size() );
    std::vector< Event > got;
    Event e;
    while ( reader.Next( e ) )
    {
        got.push_back( e );
        e = Event();
    }
    CHECK( !reader.Bad() && reader.Consumed() == raw.size() );
    CHECK( got.size() == 6 );
    if ( got.size() == 6 )
    {
        CHECK( got[0].type == Ev_View && got[0].view.kind == ViewKind_Key && got[0].view.key == ViewKey_GlanceLeft && got[0].view.down == 1 &&
               got[0].view.eventClock == 1 && got[0].view.player == 6 && got[0].view.t == 1 );
        CHECK( got[1].view.kind == ViewKind_Mode && got[1].view.mode == 4 );
        CHECK( got[2].view.kind == ViewKind_Setting && got[2].view.setting == ViewSetting_GlanceMode && got[2].view.value == 2 );
        CHECK( got[3].view.kind == ViewKind_Pose && got[3].view.x == 101.5f && got[3].view.y == -20.25f && got[3].view.z == 3 &&
               got[3].view.yaw == 1.25f && got[3].view.pitch == -.2f && got[3].view.fov == 90 );
        CHECK( got[4].view.down == 0 && got[4].view.eventClock == 0 );
        CHECK( got[5].view.kind == 9 && got[5].view.t == 6 );
        float t = 0;
        CHECK( EventTime( got[3], t ) && t == 4 );
        CHECK( ToText( got[3] ).compare( 0, 4, "VIEW" ) == 0 );
    }

    // bad numbers in a pose: the event is bad input
    std::vector< uint8_t > bad;
    View nan = ViewOf( ViewKind_Pose, 1 );
    nan.fov = std::numeric_limits< float >::quiet_NaN();
    CHECK( Write( bad, nan ) );
    EventReader badReader( bad.data(), bad.size() );
    CHECK( !badReader.Next( e ) && badReader.Bad() );
    // a short pose
    bad.clear();
    CHECK( Write( bad, ViewOf( ViewKind_Pose, 1 ) ) );
    bad.resize( bad.size() - 2 );
    bad[1] = uint8_t( bad.size() - 3 );
    EventReader shortReader( bad.data(), bad.size() );
    CHECK( !shortReader.Next( e ) && shortReader.Bad() );

    // the compact writer takes a round with views (it never fails on them), and gives them back
    std::vector< Event > round;
    Event begin;
    begin.type = Ev_RoundBegin;
    begin.round.serial = 8;
    begin.round.map = "a/b.xml";
    round.push_back( begin );
    Event done;
    done.type = Ev_SetupDone;
    round.push_back( done );
    for ( size_t i = 0; i + 1 < got.size(); ++i )
        round.push_back( got[i] );
    Event end;
    end.type = Ev_RoundEnd;
    end.roundEnd.t = 9;
    round.push_back( end );
    std::vector< uint8_t > file;
    CHECK( WriteCompactFile( file, round ) );
    std::vector< Event > back;
    FileResult const result = ReadFile( file.data(), file.size(), back );
    CHECK( result.headerOk && !result.bad && !result.truncated );
    size_t views = 0;
    for ( Event const & b : back )
        if ( b.type == Ev_View )
        {
            ++views;
            if ( b.view.kind == ViewKind_Pose )
                CHECK( b.view.x == 101.5f && b.view.fov == 90 );
        }
    CHECK( views == got.size() - 1 );
    // the newer kind too: the writer keeps what it knows of it
    round.insert( round.end() - 1, got.back() );
    file.clear();
    CHECK( WriteCompactFile( file, round ) );
}

// Ev_PingCharity: both ways, a bad "of", and never in a compact file
static void PingCharities()
{
    std::vector< uint8_t > raw;
    PingCharity player;
    player.of = 0;
    player.player = 12;
    player.t = 3.5f;
    player.value = 150;
    CHECK( Write( raw, player ) );
    PingCharity room;
    room.of = 1;
    room.t = 4;
    room.value = 70;
    CHECK( Write( raw, room ) );
    EventReader reader( raw.data(), raw.size() );
    Event e;
    CHECK( reader.Next( e ) && e.type == Ev_PingCharity && e.pingCharity.of == 0 && e.pingCharity.player == 12 && e.pingCharity.t == 3.5f &&
           e.pingCharity.value == 150 );
    float t = 0;
    CHECK( EventTime( e, t ) && t == 3.5f );
    CHECK( ToText( e ).compare( 0, 12, "PING_CHARITY" ) == 0 );
    e = Event();
    CHECK( reader.Next( e ) && e.pingCharity.of == 1 && e.pingCharity.value == 70 );
    CHECK( !reader.Next( e ) && !reader.Bad() );

    std::vector< uint8_t > bad;
    PingCharity odd = player;
    odd.of = 2;
    CHECK( Write( bad, odd ) );
    EventReader badReader( bad.data(), bad.size() );
    CHECK( !badReader.Next( e ) && badReader.Bad() );

    // the compact writer leaves it out (it is for the full record only)
    std::vector< Event > round;
    Event begin;
    begin.type = Ev_RoundBegin;
    begin.round.serial = 3;
    round.push_back( begin );
    Event done;
    done.type = Ev_SetupDone;
    round.push_back( done );
    Event charity;
    charity.type = Ev_PingCharity;
    charity.pingCharity = player;
    round.push_back( charity );
    Event end;
    end.type = Ev_RoundEnd;
    end.roundEnd.t = 9;
    round.push_back( end );
    std::vector< uint8_t > file;
    CHECK( WriteCompactFile( file, round ) );
    std::vector< Event > back;
    CHECK( ReadFile( file.data(), file.size(), back ).headerOk );
    bool any = false;
    for ( Event const & b : back )
        any = any || b.type == Ev_PingCharity;
    CHECK( !any && back.size() >= 3 );
}

// Ev_MapFile: a part both ways, bad parts, the split and the join, a compact round that holds a map and one without
static void MapFiles()
{
    // a part both ways
    {
        MapPart m;
        m.part = 1;
        m.parts = 3;
        m.bytes = std::string( "<?xml?>\0<Map/>", 14 );
        std::vector< uint8_t > b;
        CHECK( Write( b, m ) );
        EventReader reader( b.data(), b.size() );
        Event e;
        CHECK( reader.Next( e ) && e.type == Ev_MapFile && e.mapPart.part == 1 && e.mapPart.parts == 3 && e.mapPart.bytes == m.bytes );
        CHECK( ToText( e ).find( "MAP_FILE part=1/3" ) == 0 );
    }
    // bad parts: none written, none read
    {
        MapPart m;
        m.bytes = "x";
        std::vector< uint8_t > b;
        m.parts = 0;
        CHECK( !Write( b, m ) );
        m.parts = 2;
        m.part = 2;
        CHECK( !Write( b, m ) );
        m.part = 0;
        m.parts = Limits::kMaxMapParts + 1;
        CHECK( !Write( b, m ) );
        m.parts = 1;
        m.bytes.assign( Limits::kMaxMapPart + 1, 'x' );
        CHECK( !Write( b, m ) && b.empty() );
        // a frame of part 3 of 2 (one byte); as part 1 of 2 it reads
        PutFrame( b, Ev_MapFile, 7 );
        uint8_t const frame[7] = { 3, 0, 2, 0, 1, 0, 'x' };
        std::copy( frame, frame + 7, b.begin() + 3 );
        {
            EventReader reader( b.data(), b.size() );
            Event e;
            CHECK( !reader.Next( e ) && reader.Bad() );
        }
        b[3] = 1;
        EventReader reader( b.data(), b.size() );
        Event e;
        CHECK( reader.Next( e ) && e.mapPart.part == 1 && e.mapPart.bytes == "x" );
    }
    // the split: parts of at most kMaxMapPart, nothing for an empty file or one past kMaxMap
    {
        CHECK( SplitMap( "" ).empty() );
        CHECK( SplitMap( std::string( Limits::kMaxMap + 1, 'a' ) ).empty() );
        CHECK( SplitMap( "abc" ).size() == 1 && SplitMap( "abc" )[0].parts == 1 && SplitMap( "abc" )[0].bytes == "abc" );
        CHECK( SplitMap( std::string( Limits::kMaxMapPart, 'a' ) ).size() == 1 );
        std::string big;
        for ( int i = 0; i < Limits::kMaxMap; ++i )
            big += char( 'a' + i % 23 );
        std::vector< MapPart > parts = SplitMap( big );
        CHECK( parts.size() == size_t( Limits::kMaxMapParts ) );
        bool sized = true;
        for ( MapPart const & p : parts )
            sized = sized && p.bytes.size() <= size_t( Limits::kMaxMapPart ) && p.parts == parts.size();
        CHECK( sized );
        std::string back;
        CHECK( JoinMapParts( parts, back ) && back == big );
        // any order
        std::reverse( parts.begin(), parts.end() );
        CHECK( JoinMapParts( parts, back ) && back == big );
        // a part missing, twice, or of another count
        std::vector< MapPart > less( parts.begin() + 1, parts.end() );
        CHECK( !JoinMapParts( less, back ) && back.empty() );
        std::vector< MapPart > twice( parts );
        twice[1] = twice[0];
        CHECK( !JoinMapParts( twice, back ) );
        std::vector< MapPart > other( parts );
        other[2].parts = 3;
        CHECK( !JoinMapParts( other, back ) );
        CHECK( !JoinMapParts( std::vector< MapPart >(), back ) );
    }
    // a compact round with the map in its setup: the replay's round has the file, and no part among its events
    auto round = [&]( std::vector< MapPart > const & parts ) -> std::vector< uint8_t >
    {
        std::vector< Event > events;
        Event begin;
        begin.type = Ev_RoundBegin;
        begin.round.serial = 4;
        begin.round.map = "Some/custom-1.0.aamap.xml";
        events.push_back( begin );
        for ( MapPart const & p : parts )
        {
            Event e;
            e.type = Ev_MapFile;
            e.mapPart = p;
            events.push_back( e );
        }
        Event done;
        done.type = Ev_SetupDone;
        done.t = 0;
        events.push_back( done );
        Event end;
        end.type = Ev_RoundEnd;
        end.roundEnd.t = 9;
        events.push_back( end );
        std::vector< uint8_t > file;
        CHECK( WriteCompactFile( file, events ) );
        return file;
    };
    std::string const xml = "<?xml version=\"1.0\"?>\n<!DOCTYPE Resource SYSTEM \"map-0.2.8.0_rc4.dtd\">\n<Resource/>\n";
    std::string text;
    for ( int i = 0; i < 2000; ++i )
        text += xml;
    std::string error;
    {
        std::vector< uint8_t > f = round( SplitMap( text ) );
        // the blocks are deflated: the map takes far less than its size
        CHECK( f.size() < text.size() / 10 );
        gReplay::Round r;
        CHECK( gReplay::ReadRound( f.data(), f.size(), r, error ) );
        CHECK( r.mapFile == text && r.begin.map == "Some/custom-1.0.aamap.xml" );
        bool parts = false;
        for ( Event const & e : r.events )
            parts = parts || e.type == Ev_MapFile;
        CHECK( !parts && r.events.size() == 3 );
    }
    // an older round: no map file, the map by its path
    {
        std::vector< uint8_t > f = round( std::vector< MapPart >() );
        gReplay::Round r;
        CHECK( gReplay::ReadRound( f.data(), f.size(), r, error ) && r.mapFile.empty() );
    }
    // a part missing: the round plays, with the map by its path
    {
        std::vector< MapPart > parts = SplitMap( text );
        parts.pop_back();
        std::vector< uint8_t > f = round( parts );
        gReplay::Round r;
        CHECK( gReplay::ReadRound( f.data(), f.size(), r, error ) && r.mapFile.empty() );
    }
}

// the times of the states made to agree with their places (gReplayRound.h, RetimeRound)
void Retiming()
{
    auto const state = []( uint8_t type, CycleKind kind, float t, float distance )
    {
        Event e;
        e.type = type;
        e.cycle.player = 1;
        e.cycle.kind = kind;
        e.cycle.t = t;
        e.cycle.distance = distance;
        e.cycle.x = distance;
        e.cycle.speed = 30;
        return e;
    };
    auto const inOrder = []( gReplay::Round const & r, size_t from )
    {
        for ( size_t k = from + 1; k < r.events.size(); ++k )
        {
            CycleState const & a = r.events[k - 1].cycle, & b = r.events[k].cycle;
            // the order stands, and no two places have one time
            if ( b.t < a.t || ( b.t - a.t <= 1e-4f && b.distance - a.distance > .3f ) )
                return false;
        }
        return true;
    };
    // a turn each 0.4 s, stamped 60 ms early, but one of them on time with a sample 20 ms behind it
    {
        gReplay::Round r;
        r.ended = true;
        r.end = 100;
        r.events.push_back( state( Ev_Spawn, Cycle_Turn, 0, 0 ) );
        for ( int i = 1; i <= 40; ++i )
        {
            float const at = i * .1f;
            bool const turn = i % 4 == 0;
            r.events.push_back( state( Ev_Cycle, turn ? Cycle_Turn : Cycle_Sample, turn && i != 20 ? at - .06f : at, at * 30 ) );
            if ( i == 20 )
                r.events.push_back( state( Ev_Cycle, Cycle_Sample, at + .02f, ( at + .02f ) * 30 ) );
        }
        CHECK( gReplay::RetimeRound( r ) > 0 );
        CHECK( inOrder( r, 0 ) );
        for ( Event const & e : r.events )
            CHECK( std::fabs( e.cycle.t - e.cycle.distance / 30 ) < .03f );
    }
    // a file without the round's end: no state goes behind the last event
    {
        gReplay::Round r;
        r.events.push_back( state( Ev_Spawn, Cycle_Turn, 0, 0 ) );
        for ( int i = 1; i <= 20; ++i )
            r.events.push_back( state( Ev_Cycle, Cycle_Sample, i * .1f, i == 20 ? 61.2f : i * 3.f ) );
        r.end = 2;
        CHECK( gReplay::RetimeRound( r ) > 0 );
        CHECK( r.events.back().cycle.t <= r.end );
    }
    // a tournament's round: the spawn has a later time than the way after it, which keeps its times
    {
        gReplay::Round r;
        r.ended = true;
        r.end = 100;
        r.events.push_back( state( Ev_Spawn, Cycle_Turn, 13, 0 ) );
        for ( int i = 1; i <= 20; ++i )
            r.events.push_back( state( Ev_Cycle, Cycle_Sample, i * .1f, i * 3.f ) );
        gReplay::RetimeRound( r );
        CHECK( inOrder( r, 1 ) );
        CHECK( std::fabs( r.events[1].cycle.t - .1f ) < .05f && std::fabs( r.events[20].cycle.t - 2 ) < .05f );
    }
}

int main()
{
    MapFiles();
    Retiming();
    Views();
    PingCharities();
    Auths();
    ArenaSize();
    RoundTrip();
    BadInput();
    Files();
    Queue();
    ReplayRound();
    Compact();
    CountLimits();
    CompactOverflow();
    QueueSameOrder();
    QueueFast();
    std::printf( "%d checks, %d failed\n", checks, failures );
    return failures ? 1 : 0;
}
