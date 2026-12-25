// One round of a game record for the replay player; see gReplayRound.h.

#include "gReplayRound.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <new>
#include <set>

using namespace gRecord;

namespace gReplay
{
namespace
{
bool Coord( float v )
{
    return std::fabs( v ) <= RoundLimits::kMaxCoord;
}

bool Speed( float v )
{
    return std::fabs( v ) <= RoundLimits::kMaxSpeed;
}

bool Time( float v )
{
    return v >= RoundLimits::kMinTime && v <= RoundLimits::kMinTime + 2 * RoundLimits::kMaxLength;
}

//! a cycle state the game can take
bool CycleOk( CycleState const & c )
{
    float const length = std::sqrt( c.dx * c.dx + c.dy * c.dy );
    return Time( c.t ) && Coord( c.x ) && Coord( c.y ) && length > .01f && length < 1.5f && Speed( c.speed ) &&
           std::fabs( c.distance ) <= 1e7f && std::fabs( c.rubber ) <= 1e6f && std::fabs( c.rubberMalus ) <= 1e6f &&
           std::fabs( c.brakeReservoir ) <= 1e6f;
}

bool ZoneOk( Zone const & z )
{
    return Time( z.t ) && Time( z.referenceTime ) && Time( z.createTime ) && Coord( z.posOffset[0] ) && Coord( z.posOffset[1] ) &&
           Speed( z.posSlope[0] ) && Speed( z.posSlope[1] ) && Coord( z.radiusOffset ) && Speed( z.radiusSlope ) &&
           Speed( z.rotationOffset ) && Speed( z.rotationSlope ) && std::fabs( z.r ) <= 100 && std::fabs( z.g ) <= 100 &&
           std::fabs( z.b ) <= 100;
}

std::string Describe( char const * what, Event const & e )
{
    return std::string( what ) + ": " + ToText( e ).substr( 0, 160 );
}
}

namespace
{
bool ReadRoundCore( uint8_t const * data, size_t size, Round & round, std::string & error )
{
    round = Round();
    if ( !data || size == 0 )
    {
        error = "empty file";
        return false;
    }
    if ( size > RoundLimits::kMaxBytes )
    {
        error = "file too large";
        return false;
    }
    std::vector< Event > events;
    FileResult const file = ReadFile( data, size, events );
    if ( !file.headerOk )
    {
        error = "not a game record of a version this client reads";
        return false;
    }
    if ( file.tooLarge || events.size() > RoundLimits::kMaxEvents )
    {
        error = "too many events";
        return false;
    }

    std::set< uint16_t > players, teams, zones;
    std::vector< MapPart > mapParts;
    bool begun = false, setupDone = false, haveClock = false;
    float last = 0;
    bool haveLast = false;
    for ( size_t i = 0; i < events.size(); ++i )
    {
        Event & e = events[i];
        if ( !begun )
        {
            // what comes before the round's start: settings only
            if ( e.type == Ev_Settings )
                round.settings += e.settings + ( e.settings.empty() || e.settings[ e.settings.size() - 1 ] == '\n' ? "" : "\n" );
            else if ( e.type == Ev_RoundBegin )
            {
                begun = true;
                round.begin = e.round;
                round.events.push_back( std::move( e ) );
            }
            if ( round.settings.size() > 4u * Limits::kMaxSettings )
            {
                error = "too many settings";
                return false;
            }
            continue;
        }

        // one round a file: a second start ends it
        if ( e.type == Ev_RoundBegin )
            break;

        bool ok = true;
        float t = 0;
        switch ( e.type )
        {
        case Ev_Clock:
            if ( !Time( e.clock.t ) )
                ok = false;
            else if ( !haveClock )
            {
                haveClock = true;
                round.start = e.clock.t;
            }
            break;
        case Ev_Team:
            teams.insert( e.team.id );
            break;
        case Ev_Player:
            players.insert( e.player.id );
            if ( e.player.team )
                teams.insert( e.player.team );
            ok = std::isfinite( e.player.ping );
            break;
        case Ev_Spawn:
        case Ev_Cycle:
            ok = CycleOk( e.cycle ) && ( e.type == Ev_Cycle || e.cycle.spawnTime <= RoundLimits::kMaxLength * 2 );
            players.insert( e.cycle.player );
            break;
        case Ev_Death:
            ok = Time( e.death.t ) && Coord( e.death.x ) && Coord( e.death.y ) && std::fabs( e.death.distance ) <= 1e7f;
            break;
        case Ev_Zone:
            ok = ZoneOk( e.zone );
            zones.insert( e.zone.id );
            break;
        case Ev_ZoneGone:
        case Ev_PlayerGone:
        case Ev_SetupDone:
            ok = Time( e.t );
            if ( e.type == Ev_SetupDone )
            {
                setupDone = true;
                if ( !haveClock )
                    round.start = e.t;
            }
            break;
        case Ev_RoundEnd:
            ok = Time( e.roundEnd.t );
            break;
        case Ev_MapFile:
            // the setup's map file: kept apart, never an event of the world. One part too many and the parts do not
            // join (the round plays with the map by its path)
            if ( !setupDone && mapParts.size() <= size_t( Limits::kMaxMapParts ) )
                mapParts.push_back( std::move( e.mapPart ) );
            continue;
        default:
            break;
        }
        if ( !ok )
        {
            error = Describe( "an event the game cannot take", e );
            return false;
        }
        if ( int( players.size() ) > RoundLimits::kMaxPlayers || int( teams.size() ) > RoundLimits::kMaxTeams ||
             int( zones.size() ) > RoundLimits::kMaxZones )
        {
            error = "too many players, teams or zones";
            return false;
        }

        // kept: what builds the world. Clocks and text lines are not needed.
        if ( e.type == Ev_Clock || e.type == Ev_Text )
            continue;
        if ( EventTime( e, t ) && setupDone )
        {
            if ( !haveLast || t > last )
                last = t;
            haveLast = true;
        }
        bool const end = e.type == Ev_RoundEnd;
        if ( end )
        {
            round.ended = true;
            round.end = e.roundEnd.t;
        }
        round.events.push_back( std::move( e ) );
        if ( end )
            break;
    }

    if ( !begun )
    {
        error = file.bad || file.truncated ? "the file is damaged before the round's start" : "the file holds no round";
        return false;
    }
    if ( !setupDone )
    {
        error = "the file ends before the round's setup is complete";
        return false;
    }
    if ( !round.ended )
        round.end = haveLast && last > round.start ? last : round.start;
    if ( round.end < round.start )
        round.end = round.start;
    if ( round.end - round.start > RoundLimits::kMaxLength )
    {
        error = "the round is too long";
        return false;
    }
    // a player who leaves dies at the same moment, and the room writes the leave first: the death goes before it,
    // so it finds the cycle
    std::vector< Event > & kept = round.events;
    for ( size_t k = 0; k < kept.size(); ++k )
    {
        if ( kept[k].type != Ev_PlayerGone )
            continue;
        for ( size_t j = k + 1; j < kept.size() && j < k + 64; ++j )
        {
            Event const & d = kept[j];
            if ( d.type == Ev_Death && d.death.player == kept[k].id && d.death.t <= kept[k].t + 1e-3f )
            {
                std::rotate( kept.begin() + k, kept.begin() + j, kept.begin() + j + 1 );
                break;
            }
        }
    }

    if ( !mapParts.empty() && !JoinMapParts( mapParts, round.mapFile ) )
        round.mapFile.clear();
    round.partial = file.bad || file.truncated;
    round.players = int( players.size() );
    round.teams = int( teams.size() );
    round.zones = int( zones.size() );
    return true;
}
}

bool ReadRound( uint8_t const * data, size_t size, Round & round, std::string & error )
{
    try
    {
        return ReadRoundCore( data, size, round, error );
    }
    catch ( std::bad_alloc const & )
    {
        // a file inside the limits on a system short of memory: refused, and the game goes on
        round = Round();
        error = "not enough memory for this file";
        return false;
    }
}

bool SettingOf( std::string const & settings, std::string const & name, std::string & value )
{
    size_t at = 0;
    bool found = false;
    while ( at < settings.size() )
    {
        size_t end = settings.find( '\n', at );
        if ( end == std::string::npos )
            end = settings.size();
        // the last line wins, as when the lines are applied
        if ( end - at > name.size() && settings.compare( at, name.size(), name ) == 0 && settings[ at + name.size() ] == ' ' )
        {
            value = settings.substr( at + name.size() + 1, end - at - name.size() - 1 );
            found = true;
        }
        at = end + 1;
    }
    return found;
}

float SizeFromSpawns( std::vector< Spot > const & points, std::vector< Spot > const & spawns )
{
    float best = -1, size = 0;
    for ( Spot const & p : points )
    {
        float const p2 = p.x * p.x + p.y * p.y;
        float const pl = std::sqrt( p.dx * p.dx + p.dy * p.dy );
        if ( p2 < 1 || pl < 1e-3f )
            continue;
        // of the spawns that drive the point's way, the one most to the front: the others are set back from it
        Spot const * front = 0;
        float ahead = 0;
        for ( Spot const & s : spawns )
        {
            float const sl = std::sqrt( s.dx * s.dx + s.dy * s.dy );
            if ( sl < 1e-3f || ( p.dx * s.dx + p.dy * s.dy ) / ( pl * sl ) < .99f )
                continue;
            float const m = ( s.x * p.x + s.y * p.y ) / p2;
            float const ex = s.x - m * p.x, ey = s.y - m * p.y;
            // only the spawns of this point (near its line from the origin)
            if ( m < .01f || m > 100 || ex * ex + ey * ey > 100 * m * m )
                continue;
            float const a = ( s.x * p.dx + s.y * p.dy ) / pl;
            if ( !front || a > ahead )
            {
                front = &s;
                ahead = a;
            }
        }
        if ( !front )
            continue;
        float const m = ( front->x * p.x + front->y * p.y ) / p2;
        float const ex = front->x - m * p.x, ey = front->y - m * p.y;
        float const miss = std::sqrt( ex * ex + ey * ey );
        if ( best < 0 || miss < best )
        {
            best = miss;
            size = m;
        }
    }
    // the first cycle sits on its point
    return best >= 0 && best < .25f ? size : 0;
}

// *** the states' times made to agree with their places (RetimeRound)
// A cycle is drawn between two of its recorded states at the segment's mean speed (Interpolate), and is at each state
// at that state's time. The places and distances of a pickup round's states are good to 1/256 unit, but their times are
// not: a log's periodic sample is stamped up to ~16 ms off the time of its place and a logged turn's time is off by up
// to ~30 ms as well (the converter's EvenTimes, which keeps a logged turn at its time, leaves these next to the turns).
// Where two states are 5 to 30 ms apart, such an error makes that segment's speed 2 to 3 times the cycle's (or nearly
// nought), and a cycle followed by the camera hops for a frame or three, about every 1.5 s
// (every hop was one such segment of the record). Here, once a round is read, each life's state
// times are moved (positions, distances, speeds, turns, spawns and deaths stay). First, a life whose turns are all
// early or late against the samples next to them (by the median, more than kTurnNoise; 30-60 ms early for many players
// in some rounds, likely turns stamped at the client's time) has all its turns moved by that median. Then the times
// that agree best with the distance between the states at their recorded speeds, held to those times: the least squares
// of (t' - t) at each state plus kLam times (t'b - t'a - distance / mean speed) on each link (a link longer than kRef
// counts less: the speed changes along it). A link whose time and distance disagree by more than the noise (a cycle
// held by its rubber at a wall, a jump) is no link, and its states keep their times. The smoothing moves a state at
// most kMaxShift, never before the state before it, never past its life's death.
namespace retime
{
double const kLam = 40;         //!< a link's weight against a state's own time
double const kTol = .05;        //!< s: more between a link's time and its distance at its speeds is no noise ...
double const kTolShare = .25;   //!< ... plus this share of the link's time
double const kHoldTime = .04;   //!< s: a link this long that went less than kHoldShare of its speed's way is a hold
double const kHoldShare = .4;
double const kRef = .12;        //!< s: a link longer than this counts less, by the square
double const kMaxShift = .05;   //!< s: the most the smoothing moves a state (after the turns' move)
size_t const kTurnsMin = 5;     //!< a life's turns move together when it has this many next to samples ...
double const kTurnNoise = .008; //!< s: ... and their median is off by more than this ...
double const kTurnMost = .12;   //!< s: ... by that median, at most this
double const kTurnFar = .3;     //!< s: a sample further away from a turn than this does not count for the median

//! one life's states (its spawn first, if it has one); death: its death's time (infinity: none). The number moved
size_t RetimeLife( std::vector< CycleState * > const & st, bool spawned, double death )
{
    size_t const n = st.size();
    if ( n < 3 )
        return 0;
    std::vector< double > t( n ), gap( n, 0 ), weight( n, 0 );
    std::vector< bool > back( n, false );      // back[k]: the record has k before k-1
    std::vector< bool > linked( n, false );    // linked[k]: k-1 and k are linked
    for ( size_t k = 0; k < n; ++k )
    {
        t[k] = st[k]->t;
        back[k] = k > 0 && t[k] < t[k - 1];
    }
    // the turns' own clock: in some rounds a player's turns are all early against the samples around them, by 30 to
    // 60 ms (the turn at the client's time, its place at the server's), so that every turn
    // made its cycle surge and stand. A life whose turns are off by more than the noise in the median has them all
    // moved by that first
    {
        std::vector< double > off;
        for ( size_t k = 1; k < n; ++k )
        {
            CycleState const & a = *st[k - 1], & b = *st[k];
            double const v = ( double( a.speed ) + b.speed ) * .5, dd = double( b.distance ) - a.distance;
            double const dt = t[k] - t[k - 1];
            // a cycle that stood at a wall, and a long way at a speed that changed, say nothing about a turn's clock
            if ( v <= 5 || dt > kTurnFar || ( dt > kHoldTime && dd < kHoldShare * v * dt ) )
                continue;
            if ( b.kind == Cycle_Turn && a.kind != Cycle_Turn && !( spawned && k == 1 ) )
                off.push_back( t[k] - ( t[k - 1] + dd / v ) );
            else if ( a.kind == Cycle_Turn && b.kind != Cycle_Turn )
                off.push_back( t[k - 1] - ( t[k] - dd / v ) );
        }
        if ( off.size() >= kTurnsMin )
        {
            std::nth_element( off.begin(), off.begin() + off.size() / 2, off.end() );
            double const median = std::min( std::max( off[ off.size() / 2 ], -kTurnMost ), kTurnMost );
            // a turn that is less early (or late) than the others stays the way that lies between it and the next state
            // away from it: it must not pass that one, or two places have one time and the cycle jumps
            auto const way = [&st]( size_t k )    // seconds from state k-1 to k at their speeds
            {
                CycleState const & a = *st[k - 1], & b = *st[k];
                double const v = ( double( a.speed ) + b.speed ) * .5, dd = double( b.distance ) - a.distance;
                return v > 1 && dd > 0 ? dd / v : 0;
            };
            if ( median > kTurnNoise )
            {
                for ( size_t k = 0; k < n; ++k )
                    if ( st[k]->kind == Cycle_Turn )
                        t[k] = std::max( t[k] - median, k > 0 ? std::min( t[k], t[k - 1] + way( k ) ) : t[k] );
            }
            else if ( median < -kTurnNoise )
            {
                for ( size_t k = n; k-- > 0; )
                    if ( st[k]->kind == Cycle_Turn )
                        t[k] = std::min( t[k] - median, k + 1 < n ? std::max( t[k], t[k + 1] - way( k + 1 ) ) : t[k] - median );
            }
        }
    }
    for ( size_t k = 1; k < n; ++k )
    {
        CycleState const & a = *st[k - 1], & b = *st[k];
        double const dt = t[k] - t[k - 1], dd = double( b.distance ) - a.distance, v = ( double( a.speed ) + b.speed ) * .5;
        if ( v <= 1 || dd < 0 || dt < 0 )
            continue;
        if ( std::fabs( dd / v - dt ) > kTol + kTolShare * dt || ( dt > kHoldTime && dd < kHoldShare * v * dt ) )
            continue;
        linked[k] = true;
        gap[k] = dd / v;
        weight[k] = kLam * ( dt > kRef ? ( kRef / dt ) * ( kRef / dt ) : 1 );
    }
    std::vector< double > out( t );
    // each run of linked states: min sum (x - t)^2 + sum weight (x_k - x_k-1 - gap)^2, a tridiagonal system
    size_t first = 0;
    for ( size_t k = 1; k <= n; ++k )
    {
        if ( k < n && linked[k] )
            continue;
        size_t const m = k - first;
        if ( m >= 3 )
        {
            std::vector< double > lo( m, 0 ), mid( m, 0 ), up( m, 0 ), r( m, 0 );
            for ( size_t j = 0; j < m; ++j )
            {
                // the spawn keeps its time
                double const own = ( spawned && first + j == 0 ) ? 1e6 : 1;
                mid[j] = own;
                r[j] = own * t[first + j];
            }
            for ( size_t j = 1; j < m; ++j )
            {
                double const w = weight[first + j], g = gap[first + j];
                mid[j] += w;
                mid[j - 1] += w;
                lo[j] -= w;
                up[j - 1] -= w;
                r[j] += w * g;
                r[j - 1] -= w * g;
            }
            for ( size_t j = 1; j < m; ++j )
            {
                double const f = lo[j] / mid[j - 1];
                mid[j] -= f * up[j - 1];
                r[j] -= f * r[j - 1];
            }
            std::vector< double > x( m );
            x[m - 1] = r[m - 1] / mid[m - 1];
            for ( size_t j = m - 1; j > 0; --j )
                x[j - 1] = ( r[j - 1] - up[j - 1] * x[j] ) / mid[j - 1];
            for ( size_t j = 0; j < m; ++j )
            {
                double const was = t[first + j];
                out[first + j] = std::min( std::max( x[j], was - kMaxShift ), was + kMaxShift );
            }
        }
        first = k;
    }
    size_t moved = 0;
    for ( size_t k = 0; k < n; ++k )
    {
        if ( spawned && k == 0 )
            out[k] = t[k];
        // never before the state before it, unless the record has it so (tournament packs: a spawn with a later time
        // than the way after it, which must not wait for that time)
        if ( k > 0 && out[k] < out[k - 1] && !back[k] )
            out[k] = out[k - 1];
        if ( out[k] > death )
            out[k] = std::max( death, k > 0 ? out[k - 1] : death );
        float const now = float( out[k] );
        if ( now != st[k]->t )
        {
            st[k]->t = now;
            ++moved;
        }
    }
    return moved;
}
}

size_t RetimeRound( Round & round )
{
    struct Open
    {
        std::vector< CycleState * > states;
        bool spawned = false;
    };
    std::map< uint16_t, Open > open;
    size_t moved = 0;
    double const none = std::numeric_limits< double >::infinity();
    for ( Event & e : round.events )
    {
        if ( e.type == Ev_Spawn )
        {
            Open & o = open[ e.cycle.player ];
            moved += retime::RetimeLife( o.states, o.spawned, e.cycle.t );
            o = Open();
            o.spawned = true;
            o.states.push_back( &e.cycle );
        }
        else if ( e.type == Ev_Cycle )
            open[ e.cycle.player ].states.push_back( &e.cycle );
        else if ( e.type == Ev_Death )
        {
            auto const it = open.find( e.death.player );
            if ( it != open.end() )
            {
                moved += retime::RetimeLife( it->second.states, it->second.spawned, e.death.t );
                open.erase( it );
            }
        }
    }
    // without an end in the file the last event is the end (ReadRound): a state behind it would never be played
    for ( auto & o : open )
        moved += retime::RetimeLife( o.second.states, o.second.spawned, round.ended ? none : double( round.end ) );
    return moved;
}
}
