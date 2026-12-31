#include "doctest.h"
#include "eTimer.h"
#include "nNetwork.h"
#include "tSysTime.h"
#include "tConfiguration.h"

#include <cmath>
#include <cstdio>
#include <functional>
#include <sstream>

// The client's estimate of the server's clock (eTimer::ProcessSync, eTimer::SyncTime), on a held clock:
// a server whose clock runs at 1, syncs as eTimer::WriteSync plans them, a fixed network delay, and a client
// whose frames, OS clock and pings a scenario can upset.
namespace
{
struct SyncSim
{
    double delay = .03;          // one way, seconds
    double frame = .002;         // the client's frame time
    double serverStart = 3;      // the server's round clock at real time 0 is -serverStart
    double now = 0;              // real time
    double clientClock = 0;      // the client's OS clock (tSysTimeFloat), moves with its frames
    double nextSync = 0;         // when the server sends the next sync (real time)
    double nextSend = 0;         // when the client sends its next reliable message (real time)
    struct Sent { double acked; double sentClock; };
    std::vector< Sent > unacked; // its messages, and when their acks reach its socket (real time)
    nPingBreakFilter & breaks = sn_PingBreakFilter(); // sn_Receive and nWaitForAck::Ackt use it
    bool filterBreaks = true;
    struct Packet { double arrives; REAL remote; REAL speed; };
    std::vector< Packet > inFlight;
    std::function< void( SyncSim & ) > event; // runs once a frame, before the frame
    double worstError = 0, worstFrom = 10;    // the largest |client - server| after worstFrom (the round start takes a few s)
    bool print = false;

    double serverHeld = -1;      // the server's clock stands here (it waits for players between two rounds); -1: it runs
    double heldCreep = 1E-7;     // how far the held clock moves from sync to sync

    double ServerTime( double t ) const { return serverHeld >= 0 ? serverHeld : t - serverStart; }

    // advances real time by dt; frames off: the client is stalled (its packets wait in the socket)
    void Step( double dt, bool frames = true, double clockStep = -1 )
    {
        now += dt;
        // the server
        while ( nextSync <= now )
        {
            // a held clock is not quite still: the server adds each frame's time to its start time, and the rounding shows
            if ( serverHeld >= 0 )
                serverHeld += heldCreep;
            REAL const remote = ServerTime( nextSync );
            inFlight.push_back( { nextSync + delay, remote, REAL( serverHeld >= 0 ? 0 : 1 ) } );
            nextSync += remote < 3 ? 3 / ( 6 - remote ) : 1;
        }
        if ( !frames )
            return;
        // the client's frame: its OS clock, then sn_Receive (every arrived sync; ReadSync keeps the last), then SyncTime
        double const step = clockStep >= 0 ? clockStep : dt;
        clientClock += step;
        tSysTimeHoldStep( step );
        tAdvanceFrame();
        nPingAverager & ping = sn_Connections[0].ping;
        breaks.Receive( clientClock );
        for ( size_t i = 0; i < unacked.size(); )
            if ( unacked[i].acked <= now )
            {
                if ( !filterBreaks || breaks.Usable( unacked[i].sentClock ) )
                    ping.Add( clientClock - unacked[i].sentClock );
                unacked.erase( unacked.begin() + i );
            }
            else
                ++i;
        if ( nextSend <= now )
        {
            unacked.push_back( { now + 2 * delay, clientClock } );
            nextSend = now + .1;
        }
        ping.Timestep( step );
        for ( size_t i = 0; i < inFlight.size(); )
            if ( inFlight[i].arrives <= now )
            {
                se_mainGameTimer->TestReceiveSync( inFlight[i].remote, inFlight[i].speed );
                inFlight.erase( inFlight.begin() + i );
            }
            else
                ++i;
        se_SyncGameTimer();
        double const error = se_GameTime() - ServerTime( now );
        if ( now > worstFrom && fabs( error ) > worstError )
            worstError = fabs( error );
    }

    // the client sets its clock for a new round. A connected client keeps the speed the server sent (eTimer::Reset sets
    // it to 1 only when it is no client, as in this test)
    static void ClientReset( REAL t )
    {
        REAL const speed = se_mainGameTimer->speed;
        se_mainGameTimer->Reset( t );
        se_mainGameTimer->speed = speed;
    }

    void Run( double until )
    {
        double nextPrint = std::floor( now ) + 1;
        while ( now < until )
        {
            if ( event )
                event( *this );
            Step( frame );
            if ( print && now >= nextPrint )
            {
                eTimer::Diag const d = se_mainGameTimer->GetDiag();
                std::printf( "t=%6.1f err=%+8.4f drift=%+8.5f off=%+8.4f smooth=%+8.4f ping=%.4f\n", now,
                             se_GameTime() - ServerTime( now ), d.drift, d.offset, d.smoothedOffset,
                             sn_Connections[0].ping.GetPing() );
                nextPrint += 1;
            }
        }
    }
};

struct SyncSimSetup
{
    SyncSimSetup()
    {
        sn_SetNetState( nSTANDALONE );
        tSysTimeHold( true );
        tAdvanceFrame();
        se_MakeGameTimer();
        se_mainGameTimer->TestClientStart();
        sn_Connections[0].ping.Reset();
        sn_PingBreakFilter() = nPingBreakFilter();
    }
    ~SyncSimSetup()
    {
        se_ClientHidden( false );
        sn_PingBreakFilter() = nPingBreakFilter();
        se_KillGameTimer();
        tSysTimeHold( false );
    }
};
}

// a scenario at 120 s into a steady game; the largest |client - server| clock error from 3 s after it to 240 s
static double sg_SyncWorst( std::function< void( SyncSim & ) > const & upset, bool print = false )
{
    SyncSimSetup setup;
    SyncSim sim;
    sim.Run( 120 );
    sim.print = print || getenv( "TIMER_SYNC_PRINT" );
    double const before = sim.worstError;
    upset( sim );
    sim.worstError = 0;
    sim.worstFrom = sim.now + 3;
    sim.Run( 240 );
    // steady before the upset: the client leads the server by about the one way delay
    CHECK( before < .1 );
    return sim.worstError;
}

// the client's frames stop for this long; its OS clock goes on
static void sg_SyncStall( SyncSim & sim, double seconds )
{
    for ( double t = 0; t < seconds; t += .002 )
        sim.Step( .002, false );
    sim.Step( .002, true, seconds + .002 );
}

// a tab at 60 fps: after 120 s it is hidden, and the client ticks every `tick` seconds for `seconds`, then the tab
// shows and runs at 60 fps again. The largest |client - server| clock error from 3 s after its return to 60 s after it
// (at 60 fps the client leads by 47 ms: the one way delay and the frame the sync waits)
static double sg_SyncHiddenWorst( double tick, double seconds )
{
    SyncSimSetup setup;
    SyncSim sim;
    sim.frame = 1 / 60.0;
    sim.print = getenv( "TIMER_SYNC_PRINT" );
    sim.Run( 120 );
    CHECK( sim.worstError < .055 );
    se_ClientHidden( true );
    sim.frame = tick;
    sim.Run( sim.now + seconds );
    se_ClientHidden( false );
    sim.frame = 1 / 60.0;
    sim.worstError = 0;
    sim.worstFrom = sim.now + 3;
    sim.Run( sim.now + 60 );
    return sim.worstError;
}

// rounds as a stock server plays them: it sets its clock to 0 and holds it there while it waits for players who chat,
// then sets it to -4 and lets it run. The client does the same with its own clock, clientLate seconds after the first
// sync of each step came in. Between two rounds the client draws `between` seconds per frame. The largest
// |client - server| clock error in a round, from 1 s after its start
static double sg_SyncRoundsWorst( double wait, double clientLate, double between, int rounds = 4 )
{
    SyncSimSetup setup;
    SyncSim sim;
    sim.frame = .0005;
    sim.worstFrom = 3;
    sim.print = getenv( "TIMER_SYNC_PRINT" );
    sim.Run( 60 );
    for ( int i = 0; i < rounds; ++i )
    {
        double const worst = sim.worstError;
        sim.serverHeld = 0;
        sim.nextSync = sim.now;
        sim.frame = between;
        sim.Run( sim.now + sim.delay + clientLate );
        SyncSim::ClientReset( 0 );
        sim.Run( sim.now + wait );
        sim.serverHeld = -1;
        sim.serverStart = sim.now + 4;
        sim.nextSync = sim.now;
        sim.Run( sim.now + sim.delay + clientLate );
        SyncSim::ClientReset( -4 );
        sim.frame = .0005;
        sim.worstError = worst;
        sim.worstFrom = sim.now + 5;
        sim.Run( sim.now + 44 );
    }
    return sim.worstError;
}

TEST_SUITE( "eTimer sync" )
{
    // "lagometers exploded and not going back to normal", "crazy speed": the first sync of the new round came in before
    // the client had set its own clock for it. The step between the two clocks (a whole round) went into the clock rate,
    // and the game ran at 2 to 3 times its speed, then backwards, for most of the round
    TEST_CASE( "a new round while the server waits for players who chat" )
    {
        CHECK( sg_SyncRoundsWorst( 5, .05, .011 ) < .05 );
        CHECK( sg_SyncRoundsWorst( 5, .05, .0005 ) < .05 );
        CHECK( sg_SyncRoundsWorst( .3, .05, .011 ) < .05 );
        CHECK( sg_SyncRoundsWorst( 5, 0, .011 ) < .05 );
        CHECK( sg_SyncRoundsWorst( 5, .7, .011 ) < .05 );
    }

    // the error a steady game has: the client leads by the one way delay (30 ms)
    TEST_CASE( "a steady game" )
    {
        CHECK( sg_SyncWorst( []( SyncSim & ){} ) < .04 );
    }

    // "the cycles race ahead in a straight line, then move only at each sync": a stall or a clock jump left the
    // client's estimate of the server's clock off by up to the whole break, for a minute (3 s stall: 0.36 s ahead;
    // OS clock 4 s on: 3.8 s ahead; 15 s stall, which the frame clock holds back: 14.9 s behind)
    TEST_CASE( "a 3 s stall" )
    {
        CHECK( sg_SyncWorst( []( SyncSim & s ){ sg_SyncStall( s, 3 ); } ) < .04 );
    }

    TEST_CASE( "the OS clock jumps 4 s on" )
    {
        CHECK( sg_SyncWorst( []( SyncSim & s ){ s.Step( .002, true, 4 ); } ) < .04 );
    }

    TEST_CASE( "a 15 s stall, which the frame clock holds back" )
    {
        CHECK( sg_SyncWorst( []( SyncSim & s ){ sg_SyncStall( s, 15 ); } ) < .04 );
    }

    // the acks of the messages sent before a stall come in after it: they measure the stall (here 3 s), and the ping
    // they made took the client's clock ahead of the server's
    TEST_CASE( "a 3 s stall: the ping leaves out the acks that waited for it" )
    {
        CHECK( sg_SyncWorst( []( SyncSim & s ){ sg_SyncStall( s, 3 ); } ) < .04 );
        CHECK( sn_Connections[0].ping.GetPing() < .07 );
    }

    TEST_CASE( "nPingBreakFilter" )
    {
        nPingBreakFilter f;
        for ( double t = 0; t < 1; t += .01 )
            f.Receive( t );
        CHECK( f.Usable( .5 ) );
        // a 3 s stall: what was sent before it is no measure; what is sent after it is
        f.Receive( 4 );
        CHECK( !f.Usable( .5 ) );
        CHECK( !f.Usable( .99 ) );
        CHECK( f.Usable( 4 ) );
        f.Receive( 4.2 );
        CHECK( f.Usable( 4 ) );
    }

    // a client under 4 fps: every gap between its receives is long, and still none is a stall; a real stall is
    TEST_CASE( "nPingBreakFilter at 3 fps" )
    {
        nPingBreakFilter f;
        for ( double t = 0; t < 10; t += .3 )
            f.Receive( t );
        CHECK( f.Usable( 1 ) );
        CHECK( f.Usable( 9.5 ) );
        f.Receive( 13 );
        CHECK( !f.Usable( 9.8 ) );
        CHECK( f.Usable( 13 ) );
    }

    // the same client: it takes the server's syncs and ping samples, and a stall still starts the estimate again
    TEST_CASE( "a client at 3 fps" )
    {
        SyncSimSetup setup;
        SyncSim sim;
        sim.frame = .3;
        sim.Run( 120 );
        CHECK( se_mainGameTimer->GetDiag().syncs > 50 );
        // it leads by about a frame (the sync is taken a frame late) and half its ping; without syncs it would be 3 s off
        CHECK( sim.worstError < .8 );
        CHECK( sn_Connections[0].ping.GetPing() < .45 );
        sg_SyncStall( sim, 3 );
        int const syncs = se_mainGameTimer->GetDiag().syncs;
        sim.worstError = 0;
        sim.worstFrom = sim.now + 3;
        sim.Run( 180 );
        CHECK( se_mainGameTimer->GetDiag().syncs > syncs + 30 );
        CHECK( sim.worstError < .8 );
    }

    // "turns claimed 100-500 ms ahead at round start": a short hitch while the round loads (under the break limit)
    // makes a few late acks, and the ping estimate jumps for some seconds. The clock took that ping and stayed ahead
    // for 20-40 s. Now it is normal after 5 s (TIMER_SYNC_PING, TIMER_SYNC_PING_LIVE)
    TEST_CASE( "a ping spike does not put the clock ahead" )
    {
        // both off by default while they are tested: on for this case, off again after it
        struct SyncPingOn
        {
            static void Set( char const * line )
            {
                tCurrentAccessLevel level( tAccessLevel_Owner, true );
                std::istringstream s( line );
                tConfItemBase::LoadLine( s );
            }
            SyncPingOn() { Set( "TIMER_SYNC_PING 1" ); Set( "TIMER_SYNC_PING_LIVE 1" ); }
            ~SyncPingOn() { Set( "TIMER_SYNC_PING 0" ); Set( "TIMER_SYNC_PING_LIVE 0" ); }
        } on;
        SyncSimSetup setup;
        SyncSim sim;
        sim.print = getenv( "TIMER_SYNC_PRINT" );
        // the round's first second, then the late acks of the hitch
        sim.Run( 1 );
        for ( int i = 0; i < 8; ++i )
            sn_Connections[0].ping.Add( .4 );
        // the old clock: 0.38 s ahead at 3 s, 0.13 s at 10 s, normal (the one way delay, 30 ms) after 20 s
        sim.worstFrom = 3;
        sim.Run( 6 );
        CHECK( sim.worstError < .1 );
        sim.worstError = 0;
        sim.Run( 60 );
        CHECK( sim.worstError < .045 );
    }

    // off (the default while it is tested): the clock as it was, ahead after the same spike
    TEST_CASE( "a ping spike with TIMER_SYNC_PING off: the old clock" )
    {
        SyncSimSetup setup;
        SyncSim sim;
        sim.Run( 1 );
        for ( int i = 0; i < 8; ++i )
            sn_Connections[0].ping.Add( .4 );
        sim.worstFrom = 3;
        sim.Run( 6 );
        CHECK( sim.worstError > .1 );
    }

    // "after tabbing back in, the other cycles race ahead and the lag meters explode for a round": a hidden tab ticks
    // from a timer, 10 times a second (a Worker) or once a second (a throttled setInterval), and each tick reads the
    // acks that waited in the socket since the last. Those ticks raised the frame time and receive gap averages, so
    // no gap was a break; the waits went into the ping, and the clock took the ping and ran ahead
    TEST_CASE( "a hidden tab at 10 ticks a second" )
    {
        CHECK( sg_SyncHiddenWorst( .1, 30 ) < .055 );
        CHECK( sn_Connections[0].ping.GetPing() < .1 );
    }

    TEST_CASE( "a hidden tab at 1 tick a second" )
    {
        CHECK( sg_SyncHiddenWorst( 1, 30 ) < .055 );
        CHECK( sn_Connections[0].ping.GetPing() < .1 );
    }

    // what the rate correction is for: it still follows a clock that runs fast
    TEST_CASE( "an OS clock 2 % fast" )
    {
        CHECK( sg_SyncWorst( []( SyncSim & s )
        {
            for ( int i = 0; i < 30000; ++i )
                s.Step( .002, true, .00204 );
        } ) < .1 );
    }
}
