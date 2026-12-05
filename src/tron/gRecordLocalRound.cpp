// A round of the client's own recording; see gRecordLocalRound.h.

#include "gRecordLocalRound.h"
#include "gReplayRound.h"

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace gRecord;

namespace gRecordLocal
{
namespace
{
float Dist( Vec const & a, Vec const & b )
{
    float const dx = a.x - b.x, dy = a.y - b.y;
    return std::sqrt( dx * dx + dy * dy );
}

bool SameDir( Vec const & a, Vec const & b )
{
    float const la = std::sqrt( a.x * a.x + a.y * a.y ), lb = std::sqrt( b.x * b.x + b.y * b.y );
    if ( la < 1e-6f || lb < 1e-6f )
        return true;
    return ( a.x * b.x + a.y * b.y ) / ( la * lb ) > .9999f;
}

int DefaultTurnDir( Vec const & from, Vec const & to, void * )
{
    // eAxis: the windings go clockwise, and a turn by +1 goes to the next one
    return from.x * to.y - from.y * to.x < 0 ? 1 : -1;
}

bool Finite( Sync const & s )
{
    return std::isfinite( s.t ) && std::isfinite( s.pos.x ) && std::isfinite( s.pos.y ) && std::isfinite( s.dir.x ) &&
           std::isfinite( s.dir.y ) && std::isfinite( s.speed ) && std::isfinite( s.distance ) && std::isfinite( s.rubber ) &&
           std::isfinite( s.malus ) && std::isfinite( s.reservoir ) && std::isfinite( s.lastTurn.x ) && std::isfinite( s.lastTurn.y );
}

CycleState StateOf( uint16_t player, Sync const & s )
{
    CycleState c;
    c.player = player;
    c.kind = Cycle_Sample;
    c.braking = s.braking ? 1 : 0;
    c.turns = s.turns;
    c.t = s.t;
    c.x = s.pos.x;
    c.y = s.pos.y;
    c.dx = s.dir.x;
    c.dy = s.dir.y;
    c.distance = s.distance;
    c.speed = s.speed;
    c.rubber = s.rubber;
    c.rubberMalus = s.malus;
    c.brakeReservoir = s.reservoir;
    return c;
}

bool SameTeam( Team const & a, Team const & b )
{
    return a.r == b.r && a.g == b.g && a.b == b.b && a.score == b.score && a.name == b.name;
}

bool SamePlayer( Player const & a, Player const & b )
{
    return a.team == b.team && a.r == b.r && a.g == b.g && a.b == b.b && a.score == b.score && a.name == b.name;
}

bool SameZone( gRecord::Zone const & a, gRecord::Zone const & b )
{
    return a.r == b.r && a.g == b.g && a.b == b.b && a.referenceTime == b.referenceTime && a.posOffset[0] == b.posOffset[0] &&
           a.posOffset[1] == b.posOffset[1] && a.posSlope[0] == b.posSlope[0] && a.posSlope[1] == b.posSlope[1] &&
           a.radiusOffset == b.radiusOffset && a.radiusSlope == b.radiusSlope && a.rotationOffset == b.rotationOffset &&
           a.rotationSlope == b.rotationSlope && a.effect == b.effect;
}

//! a state of a cycle's path before it is written: a sync, or a corner
struct Step
{
    float distance = 0;
    int order = 0;          //!< at one distance: the corner (0) before the sample (1)
    bool corner = false;
    bool timed = false;     //!< a corner with its own time (a wall's)
    Sync s;
};
}

RoundBuilder::RoundBuilder( uint32_t serial, int64_t unixTime ): serial_( serial ), unixTime_( unixTime ) {}

void RoundBuilder::SetInfo( std::string const & map, std::string const & settings )
{
    map_ = map;
    settings_ = settings;
}

bool RoundBuilder::Count()
{
    if ( ++count_ > RoundLimits::kMaxItems )
        ok_ = false;
    return ok_;
}

void RoundBuilder::Add( float t, Event && e )
{
    if ( !Count() )
        return;
    Item item;
    item.t = t;
    item.seq = seq_++;
    item.e = std::move( e );
    items_.push_back( std::move( item ) );
}

void RoundBuilder::View( gRecord::View const & view )
{
    if ( !Count() )
        return;
    views_.push_back( view );
}

bool RoundBuilder::FinishView( std::vector< uint8_t > & out ) const
{
    out.clear();
    if ( views_.empty() )
        return true;
    std::vector< gRecord::View > views( views_ );
    std::stable_sort( views.begin(), views.end(), []( gRecord::View const & a, gRecord::View const & b ) { return a.t < b.t; } );
    std::vector< Event > events;
    Event begin;
    begin.type = Ev_RoundBegin;
    begin.round.serial = serial_;
    begin.round.unixTime = unixTime_;
    begin.round.map = map_;
    events.push_back( begin );
    for ( gRecord::View const & v : views )
    {
        Event e;
        e.type = Ev_View;
        e.view = v;
        events.push_back( e );
    }
    return WriteCompactFile( out, events );
}

void RoundBuilder::Team( float t, gRecord::Team const & team )
{
    for ( gRecord::Team & known : teams_ )
        if ( known.id == team.id )
        {
            if ( SameTeam( known, team ) )
                return;
            known = team;
            Event e;
            e.type = Ev_Team;
            e.team = team;
            Add( t, std::move( e ) );
            return;
        }
    teams_.push_back( team );
    Event e;
    e.type = Ev_Team;
    e.team = team;
    Add( t, std::move( e ) );
}

void RoundBuilder::Player( float t, gRecord::Player const & player )
{
    Event e;
    e.type = Ev_Player;
    e.player = player;
    e.player.ping = 0;
    for ( gRecord::Player & known : players_ )
        if ( known.id == player.id )
        {
            if ( SamePlayer( known, player ) )
                return;
            known = player;
            Add( t, std::move( e ) );
            return;
        }
    players_.push_back( player );
    Add( t, std::move( e ) );
}

bool RoundBuilder::HasPlayer( uint16_t id ) const
{
    for ( gRecord::Player const & known : players_ )
        if ( known.id == id )
            return true;
    return false;
}

void RoundBuilder::PlayerGone( float t, uint16_t id )
{
    for ( size_t i = 0; i < players_.size(); ++i )
        if ( players_[i].id == id )
        {
            players_.erase( players_.begin() + i );
            auths_.erase( id );
            Event e;
            e.type = Ev_PlayerGone;
            e.id = id;
            e.t = t;
            Add( t, std::move( e ) );
            return;
        }
}

void RoundBuilder::Auths( float t, std::map< uint16_t, std::string > const & auths )
{
    Event e;
    e.type = Ev_Auths;
    for ( auto const & a : auths )
    {
        if ( !a.first || a.second.empty() || a.second.size() > Limits::kMaxAuth )
            continue;
        auto const known = auths_.find( a.first );
        if ( known != auths_.end() && known->second == a.second )
            continue;
        auths_[ a.first ] = a.second;
        Auth entry;
        entry.player = a.first;
        entry.auth = a.second;
        e.auths.push_back( entry );
    }
    if ( !e.auths.empty() )
        Add( t, std::move( e ) );
}

void RoundBuilder::Zone( gRecord::Zone const & zone )
{
    for ( gRecord::Zone & known : zones_ )
        if ( known.id == zone.id )
        {
            if ( SameZone( known, zone ) )
                return;
            known = zone;
            Event e;
            e.type = Ev_Zone;
            e.zone = zone;
            Add( zone.t, std::move( e ) );
            return;
        }
    zones_.push_back( zone );
    Event e;
    e.type = Ev_Zone;
    e.zone = zone;
    Add( zone.t, std::move( e ) );
}

void RoundBuilder::ZoneGone( float t, uint16_t id )
{
    for ( size_t i = 0; i < zones_.size(); ++i )
        if ( zones_[i].id == id )
        {
            zones_.erase( zones_.begin() + i );
            Event e;
            e.type = Ev_ZoneGone;
            e.id = id;
            e.t = t;
            Add( t, std::move( e ) );
            return;
        }
}

int RoundBuilder::NewLife( uint16_t player, bool riding )
{
    if ( !Count() )
        return -1;
    Life life;
    life.player = player;
    life.riding = riding;
    life.serial = uint32_t( lives_.size() + 1 );
    life.seq = seq_++;
    lives_.push_back( std::move( life ) );
    return int( lives_.size() ) - 1;
}

void RoundBuilder::LifeSync( int life, Sync const & sync )
{
    if ( life < 0 || size_t( life ) >= lives_.size() || !Finite( sync ) || !Count() )
        return;
    lives_[ life ].syncs.push_back( sync );
}

void RoundBuilder::DropLife( int life )
{
    if ( life < 0 || size_t( life ) >= lives_.size() )
        return;
    lives_[ life ].syncs.clear();
    lives_[ life ].walls.clear();
}

void RoundBuilder::LifeWall( int life, WallStart const & wall )
{
    if ( life < 0 || size_t( life ) >= lives_.size() || !Count() )
        return;
    if ( !std::isfinite( wall.t ) || !std::isfinite( wall.distance ) || !std::isfinite( wall.pos.x ) || !std::isfinite( wall.pos.y ) ||
         !std::isfinite( wall.dir.x ) || !std::isfinite( wall.dir.y ) )
        return;
    lives_[ life ].walls.push_back( wall );
}

void RoundBuilder::SetupDone( float t, bool joined )
{
    if ( setupDone_ )
        return;
    setupDone_ = true;
    joined_ = joined;
    setupT_ = t;
    setupSeq_ = seq_++;
}

void RoundBuilder::Credit( float t, uint16_t victim, uint16_t killer, uint8_t cause )
{
    if ( !std::isfinite( t ) || !victim || credits_.size() > 10000 )
        return;
    DeathCredit c;
    c.t = t;
    c.victim = victim;
    c.killer = killer;
    c.cause = cause;
    credits_.push_back( c );
}

bool RoundBuilder::Finish( float endT, uint16_t winnerTeam, std::vector< uint8_t > & out, std::string & why, TurnDirFunc turnDir,
                           void * turnData, BuildStats * statsOut )
{
    events_.clear();
    for ( DeathCredit & c : credits_ )
        c.used = false;
    BuildStats stats;
    if ( !ok_ )
    {
        why = "the round is too large";
        return false;
    }
    if ( !setupDone_ )
    {
        why = "the round was not set up";
        return false;
    }
    if ( !turnDir )
        turnDir = &DefaultTurnDir;

    // the timed part, by time; ties keep the order things came in
    struct Out
    {
        float t;
        uint64_t seq;
        int sub;
        Event e;
    };
    std::vector< Out > timed;
    std::vector< Event > setupSpawns;
    float setupT = setupT_;

    for ( Life const & life : lives_ )
    {
        // the syncs in the order of the cycle's path: a message that came late and is behind the last one is dropped
        std::vector< Sync > syncs;
        bool dead = false;
        Sync death;
        for ( Sync const & s : life.syncs )
        {
            if ( !s.alive )
            {
                dead = true;
                death = s;
                break;
            }
            if ( !syncs.empty() && ( s.distance < syncs.back().distance - 1e-3f || s.t < syncs.back().t - 1e-3f ) )
                continue;
            syncs.push_back( s );
        }
        // the server turns a cycle back to a late turn command's time: a sync sent before that shows the cycle past the
        // corner on the old line. The next sync with more turns says where the corner is; what lies beyond it goes.
        if ( syncs.size() > 1 )
        {
            std::vector< Sync > kept;
            uint16_t nextTurns = syncs.back().turns;
            float nextCorner = syncs.back().distance - Dist( syncs.back().pos, syncs.back().lastTurn );
            kept.push_back( syncs.back() );
            for ( size_t k = syncs.size() - 1; k > 0; --k )
            {
                Sync const & s = syncs[ k - 1 ];
                if ( k - 1 > 0 && s.turns < nextTurns && s.distance > nextCorner + 1e-3f )
                    continue;
                kept.push_back( s );
                nextTurns = s.turns;
                nextCorner = s.distance - Dist( s.pos, s.lastTurn );
            }
            std::reverse( kept.begin(), kept.end() );
            syncs.swap( kept );
        }
        if ( syncs.empty() )
            continue;
        ++stats.lives;

        // a cycle that rode before the recording began: its walls up to the first sync, back as far as each one ends
        // where the next one starts (the last where the sync is), make the trail that stands when the recording begins
        bool riding = false;
        if ( life.riding )
        {
            std::vector< WallStart > before;
            for ( WallStart const & w : life.walls )
                if ( w.distance < syncs.front().distance - 1e-3f && w.t <= syncs.front().t )
                    before.push_back( w );
            std::stable_sort( before.begin(), before.end(), []( WallStart const & a, WallStart const & b ) { return a.distance < b.distance; } );
            size_t from = before.size();
            Vec end = syncs.front().pos;
            float endDistance = syncs.front().distance;
            while ( from > 0 )
            {
                WallStart const & w = before[ from - 1 ];
                float const len = std::sqrt( w.dir.x * w.dir.x + w.dir.y * w.dir.y );
                if ( len < 1e-6f )
                    break;
                float const along = ( endDistance - w.distance ) / len;
                if ( Dist( Vec( w.pos.x + w.dir.x * along, w.pos.y + w.dir.y * along ), end ) > .5f )
                    break;
                end = w.pos;
                endDistance = w.distance;
                --from;
            }
            if ( from < before.size() )
            {
                // the walls that turn (a wall in the direction of the one before it is no turn)
                int turned = 0;
                for ( size_t k = from + 1; k < before.size(); ++k )
                    if ( !SameDir( before[ k - 1 ].dir, before[k].dir ) )
                        ++turned;
                WallStart const & w = before[ from ];
                Sync start = syncs.front();
                start.t = w.t;
                start.pos = w.pos;
                start.dir = w.dir;
                start.distance = w.distance;
                start.turns = uint16_t( std::max( 0, int( syncs.front().turns ) - turned ) );
                start.lastTurn = w.pos;
                start.rubber = start.malus = 0;
                syncs.insert( syncs.begin(), start );
                riding = true;
            }
        }

        Sync const & first = syncs.front();
        std::vector< Step > steps;
        for ( size_t k = 1; k < syncs.size(); ++k )
        {
            Step st;
            st.distance = syncs[k].distance;
            st.order = 1;
            st.s = syncs[k];
            steps.push_back( st );
        }

        // corners from the server's walls: a wall that starts in another direction than the one before it
        std::vector< WallStart > walls = life.walls;
        std::stable_sort( walls.begin(), walls.end(), []( WallStart const & a, WallStart const & b ) { return a.distance < b.distance; } );
        std::vector< Step > corners;
        Vec dir = first.dir;
        for ( WallStart const & w : walls )
        {
            if ( w.distance <= first.distance + 1e-3f )
            {
                dir = w.dir;
                continue;
            }
            if ( SameDir( dir, w.dir ) )
                continue;
            dir = w.dir;
            Step st;
            st.distance = w.distance;
            st.corner = true;
            st.timed = true;
            st.s.t = w.t;
            st.s.pos = w.pos;
            st.s.dir = w.dir;
            st.s.distance = w.distance;
            corners.push_back( st );
            ++stats.cornersFromWalls;
        }
        // corners from the syncs: the turn count went up; the last turn's place, if no wall gave it
        for ( size_t k = 1; k < syncs.size(); ++k )
        {
            Sync const & s = syncs[k];
            if ( s.turns <= syncs[ k - 1 ].turns )
                continue;
            float const d = s.distance - Dist( s.pos, s.lastTurn );
            bool known = false;
            for ( Step const & c : corners )
                if ( std::fabs( c.distance - d ) < .5f )
                    known = true;
            int const jumped = int( s.turns ) - int( syncs[ k - 1 ].turns );
            if ( !known )
            {
                if ( d > syncs[ k - 1 ].distance - 1e-3f && !SameDir( syncs[ k - 1 ].dir, s.dir ) )
                {
                    Step st;
                    st.distance = d;
                    st.corner = true;
                    st.s.pos = s.lastTurn;
                    st.s.dir = s.dir;
                    st.s.distance = d;
                    corners.push_back( st );
                    ++stats.cornersFromSyncs;
                }
                else
                    ++stats.lostCorners;
            }
            // more turns than corners between the two syncs: the ones between were not seen
            int found = 0;
            for ( Step const & c : corners )
                if ( c.distance > syncs[ k - 1 ].distance - 1e-3f && c.distance <= s.distance + 1e-3f )
                    ++found;
            if ( jumped > found )
                stats.lostCorners += jumped - found;
        }
        std::sort( corners.begin(), corners.end(), []( Step const & a, Step const & b ) { return a.distance < b.distance; } );
        steps.insert( steps.end(), corners.begin(), corners.end() );
        std::stable_sort( steps.begin(), steps.end(), []( Step const & a, Step const & b ) {
            return a.distance < b.distance || ( a.distance == b.distance && a.order < b.order );
        } );

        // the corners' times and states from the syncs round them
        for ( size_t k = 0; k < steps.size(); ++k )
        {
            Step & c = steps[k];
            if ( !c.corner )
                continue;
            Sync const * before = &first;
            for ( size_t j = k; j > 0; --j )
                if ( !steps[ j - 1 ].corner )
                {
                    before = &steps[ j - 1 ].s;
                    break;
                }
            Sync const * after = 0;
            for ( size_t j = k + 1; j < steps.size(); ++j )
                if ( !steps[j].corner )
                {
                    after = &steps[j].s;
                    break;
                }
            float u = 0;
            if ( after && after->distance > before->distance + 1e-4f )
                u = std::min( 1.f, std::max( 0.f, ( c.distance - before->distance ) / ( after->distance - before->distance ) ) );
            if ( !c.timed )
            {
                if ( after )
                    c.s.t = before->t + ( after->t - before->t ) * u;
                else
                    c.s.t = before->t + ( before->speed > .01f ? ( c.distance - before->distance ) / before->speed : 0 );
            }
            Sync const & next = after ? *after : *before;
            c.s.speed = next.speed;
            c.s.rubber = before->rubber + ( next.rubber - before->rubber ) * u;
            c.s.malus = next.malus;
            c.s.reservoir = before->reservoir + ( next.reservoir - before->reservoir ) * u;
            c.s.braking = before->braking;
        }

        // the spawn
        CycleState spawn = StateOf( life.player, first );
        spawn.spawnTime = first.t - ( first.speed > .01f ? first.distance / first.speed : 0 );
        if ( !( spawn.spawnTime >= first.t - 100 ) )
            spawn.spawnTime = first.t - 100;
        if ( spawn.spawnTime > first.t )
            spawn.spawnTime = first.t;
        spawn.life = life.serial;
        Event se;
        se.type = Ev_Spawn;
        se.cycle = spawn;
        if ( life.seq < setupSeq_ || ( riding && first.t < setupT_ ) )
        {
            setupSpawns.push_back( se );
            if ( !joined_ && first.t < setupT )
                setupT = first.t;
        }
        else
            timed.push_back( Out{ first.t, life.seq, 0, se } );

        // the states
        CycleState prev = spawn;
        int sub = 1;
        for ( Step const & st : steps )
        {
            CycleState c = StateOf( life.player, st.s );
            if ( c.t < prev.t )
                c.t = prev.t;
            if ( st.corner )
            {
                c.kind = Cycle_Turn;
                c.turnDir = int8_t( turnDir( Vec( prev.dx, prev.dy ), st.s.dir, turnData ) );
                c.turns = uint16_t( prev.turns + 1 );
                ++stats.corners;
            }
            else
            {
                if ( c.t == prev.t && c.distance == prev.distance && c.dx == prev.dx && c.dy == prev.dy )
                    continue;
                // a sync from before a turn the server put in later (it turns a cycle back to a late command's time):
                // the cycle as it was before the turn, past the corner on the old line
                if ( c.turns < prev.turns )
                    continue;
                if ( c.braking != prev.braking )
                    c.kind = Cycle_Brake;
                ++stats.samples;
            }
            Event e;
            e.type = Ev_Cycle;
            e.cycle = c;
            timed.push_back( Out{ c.t, life.seq, sub++, e } );
            prev = c;
        }

        if ( dead )
        {
            Event e;
            e.type = Ev_Death;
            e.death.player = life.player;
            e.death.t = std::max( death.t, prev.t );
            e.death.x = death.pos.x;
            e.death.y = death.pos.y;
            e.death.distance = std::max( death.distance, prev.distance );
            // what the server's text said about it
            DeathCredit * best = 0;
            for ( DeathCredit & c : credits_ )
                if ( !c.used && c.victim == life.player && std::fabs( c.t - death.t ) <= kCreditWindow &&
                     ( !best || std::fabs( c.t - death.t ) < std::fabs( best->t - death.t ) ) )
                    best = &c;
            if ( best )
            {
                best->used = true;
                e.death.killer = best->killer;
                e.death.cause = best->cause;
                ++stats.credited;
            }
            timed.push_back( Out{ e.death.t, life.seq, sub++, e } );
            ++stats.deaths;
        }
    }

    // the world's events: before the setup's end in the setup, the rest by time
    std::vector< Event > setup;
    for ( Item & item : items_ )
    {
        if ( item.seq < setupSeq_ )
            setup.push_back( item.e );
        else
            timed.push_back( Out{ item.t, item.seq, 0, item.e } );
    }
    // sorted by index: an event is large, and a sort of them is a lot of code in the browser's build
    std::vector< size_t > order( timed.size() );
    for ( size_t i = 0; i < order.size(); ++i )
        order[i] = i;
    std::sort( order.begin(), order.end(), [&timed]( size_t a, size_t b ) {
        Out const & x = timed[a];
        Out const & y = timed[b];
        if ( x.t != y.t )
            return x.t < y.t;
        if ( x.seq != y.seq )
            return x.seq < y.seq;
        if ( x.sub != y.sub )
            return x.sub < y.sub;
        return a < b;
    } );

    float last = setupT;
    for ( Out const & o : timed )
        if ( o.t > last )
            last = o.t;
    if ( endT < last )
        endT = last;
    if ( endT - setupT > RoundLimits::kMaxLength )
    {
        why = "the round is too long";
        return false;
    }

    // the record: settings, the round's start, its setup, its events, its end
    if ( !settings_.empty() )
    {
        Event e;
        e.type = Ev_Settings;
        e.settings = settings_;
        events_.push_back( e );
    }
    {
        Event e;
        e.type = Ev_RoundBegin;
        e.round.serial = serial_;
        e.round.unixTime = unixTime_;
        e.round.map = map_;
        events_.push_back( e );
    }
    // the map file, so a replay has the very arena (a map of a server's own repository may not be found later)
    for ( MapPart & part : SplitMap( mapFile_ ) )
    {
        Event e;
        e.type = Ev_MapFile;
        e.mapPart = std::move( part );
        events_.push_back( std::move( e ) );
    }
    // teams before the players that name them, then zones, the auths in one table, then the cycles
    std::map< uint16_t, std::string > setupAuths;
    for ( Event & e : setup )
        if ( e.type == Ev_Team )
            events_.push_back( e );
    for ( Event & e : setup )
    {
        if ( e.type == Ev_Auths )
            for ( Auth const & a : e.auths )
                setupAuths[ a.player ] = a.auth;
        else if ( e.type == Ev_PlayerGone )
            setupAuths.erase( e.id );
        if ( e.type != Ev_Team && e.type != Ev_Auths )
            events_.push_back( e );
    }
    if ( !setupAuths.empty() )
    {
        Event e;
        e.type = Ev_Auths;
        for ( auto const & a : setupAuths )
        {
            Auth entry;
            entry.player = a.first;
            entry.auth = a.second;
            e.auths.push_back( entry );
        }
        events_.push_back( e );
    }
    for ( Event & e : setupSpawns )
        events_.push_back( e );
    {
        Event e;
        e.type = Ev_SetupDone;
        e.t = setupT;
        events_.push_back( e );
    }
    for ( size_t i : order )
        events_.push_back( std::move( timed[i].e ) );
    {
        Event e;
        e.type = Ev_RoundEnd;
        e.roundEnd.t = endT;
        e.roundEnd.winnerTeam = winnerTeam;
        events_.push_back( e );
    }

    std::vector< uint8_t > file;
    if ( !WriteCompactFile( file, events_ ) )
    {
        why = "an event could not be written";
        return false;
    }
    // what the player cannot read is not kept
    gReplay::Round check;
    if ( !gReplay::ReadRound( file.data(), file.size(), check, why ) )
        return false;
    out.swap( file );
    if ( statsOut )
        *statsOut = stats;
    return true;
}

char const * ZoneKindOfColor( float r, float g, float b )
{
    struct Kind
    {
        float r, g, b;
        char const * name;
    };
    static Kind const kinds[] = {
        { 1, 10.5f / 15, 3.f / 15, "rubber" },   // gRubberZoneHack (COLOR_RUBBERZONE_RED/GREEN/BLUE 15 10.5 3)
        { 0, .5f, 1, "blast" },                  // gBlastZoneHack
        { 0, 1.5f, 1, "speed" },                 // gSpeedZoneHack
        { 1, .5f, .5f, "soccer" },               // gSoccerZoneHack
    };
    for ( Kind const & k : kinds )
        if ( std::fabs( r - k.r ) < .01f && std::fabs( g - k.g ) < .01f && std::fabs( b - k.b ) < .01f )
            return k.name;
    return 0;
}

// A name must start with one of the prefixes or be one of the names, and must not hold one of the words of `denied`.
// The client knows the server's arena and speed factors only as REAL_ARENA_SIZE_FACTOR and REAL_CYCLE_SPEED_FACTOR
// (SIZE_FACTOR and SPEED_FACTOR are the server's own): without them a replay builds the arena at the default size.
bool SettingAllowed( std::string const & name )
{
    static char const * const allowedPrefixes[] = { "CYCLE_", "WALLS_", "WIN_ZONE_", "FORTRESS_", "BASE_", "ZONE_", "SHOT_", "TEAM_",
                                                     "SCORE_", "LIMIT_", "RESPAWN_", "EXPLOSION_" };
    static char const * const allowedNames[] = { "MAP_FILE", "REAL_ARENA_SIZE_FACTOR", "REAL_CYCLE_SPEED_FACTOR", "SIZE_FACTOR",
                                                  "SPEED_FACTOR", "DOUBLEBIND_TIME", "GAME_TYPE", "FINISH_TYPE", "ARENA_AXES",
                                                  "STRICT_AXES_SPAWN" };
    static char const * const denied[] = { "PASSWORD", "SECRET", "TOKEN", "KEY", "URI", "URL", "ACCESS", "ADMIN", "AUTH", "LOGIN",
                                           "SERVER_NAME", "IP", "PORT", "MASTER", "PLATFORM" };
    for ( char const * word : denied )
        if ( name.find( word ) != std::string::npos && name != "MAP_FILE" )
            return false;
    for ( char const * exact : allowedNames )
        if ( name == exact )
            return true;
    for ( char const * prefix : allowedPrefixes )
        if ( name.compare( 0, std::strlen( prefix ), prefix ) == 0 )
            return true;
    return false;
}
}
