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
}
