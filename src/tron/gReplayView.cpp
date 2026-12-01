// A round's views for the replay's "Player's view"; see gReplayView.h.

#include "gReplayView.h"

#include <algorithm>
#include <cmath>

namespace gReplayView
{
State::State()
{
    for ( int i = 0; i < gRecord::ViewSetting_Count; ++i )
    {
        settings[ i ] = 0;
        have[ i ] = false;
    }
}

bool Views::Load( uint8_t const * data, size_t size, std::string & error )
{
    std::vector< gRecord::Event > events;
    gRecord::FileResult const result = gRecord::ReadFile( data, size, events );
    if ( !result.headerOk )
    {
        error = "not a view file";
        return false;
    }
    bool haveRound = false;
    uint32_t serial = 0;
    std::map< int, Track > tracks;
    for ( gRecord::Event const & e : events )
    {
        if ( e.type == gRecord::Ev_RoundBegin && !haveRound )
        {
            haveRound = true;
            serial = e.round.serial;
        }
        else if ( e.type == gRecord::Ev_View && std::isfinite( e.view.t ) && e.view.kind <= gRecord::ViewKind_Pose )
        {
            Track & track = tracks[ e.view.player ];
            ( e.view.kind == gRecord::ViewKind_Pose ? track.poses : track.events ).push_back( e.view );
        }
    }
    if ( !haveRound )
    {
        error = "the view file has no round start";
        return false;
    }
    if ( tracks.empty() )
    {
        error = "the view file has no views";
        return false;
    }
    // the reports come in order, but the key times are the key events' own: a key can be a little before a frame's view
    auto byTime = []( gRecord::View const & a, gRecord::View const & b ) { return a.t < b.t; };
    for ( auto & t : tracks )
    {
        std::stable_sort( t.second.events.begin(), t.second.events.end(), byTime );
        std::stable_sort( t.second.poses.begin(), t.second.poses.end(), byTime );
    }
    serial_ = serial;
    tracks_.swap( tracks );
    return true;
}

void Views::Clear()
{
    serial_ = 0;
    tracks_.clear();
}

std::vector< int > Views::Players() const
{
    std::vector< int > out;
    for ( auto const & t : tracks_ )
        out.push_back( t.first );
    return out;
}

Track const * Views::Of( int player ) const
{
    auto const it = tracks_.find( player );
    return it == tracks_.end() ? nullptr : &it->second;
}

State StateAt( Track const & track, double t )
{
    State s;
    int firstMode = -1;
    for ( gRecord::View const & v : track.events )
    {
        bool const due = v.t <= t;
        switch ( v.kind )
        {
        case gRecord::ViewKind_Setting:
            if ( v.setting < gRecord::ViewSetting_Count && ( due || !s.have[ v.setting ] ) )
            {
                s.settings[ v.setting ] = v.value;
                s.have[ v.setting ] = true;
            }
            break;
        case gRecord::ViewKind_Mode:
            if ( firstMode < 0 )
                firstMode = v.mode;
            if ( due )
                s.mode = v.mode;
            break;
        case gRecord::ViewKind_Key:
            if ( due && v.key < gRecord::ViewKey_Count )
                s.held = v.down ? s.held | ( 1u << v.key ) : s.held & ~( 1u << v.key );
            break;
        }
    }
    if ( s.mode < 0 )
        s.mode = firstMode;
    return s;
}

void Between( Track const & track, double from, double to, std::vector< gRecord::View > & out )
{
    out.clear();
    for ( gRecord::View const & v : track.events )
        if ( v.t > from && v.t <= to )
            out.push_back( v );
}

int GlanceAt( Track const & track, double t )
{
    int glance = -1;
    unsigned held = 0;
    for ( gRecord::View const & v : track.events )
    {
        if ( v.t > t )
            break;
        if ( v.kind != gRecord::ViewKind_Key || v.key > gRecord::ViewKey_GlanceLeft )
            continue;
        if ( v.down )
        {
            held |= 1u << v.key;
            glance = v.key;
        }
        else
        {
            held &= ~( 1u << v.key );
            if ( glance == v.key )
            {
                // the newest other key still held
                glance = -1;
                for ( int k = 0; k <= gRecord::ViewKey_GlanceLeft; ++k )
                    if ( held & ( 1u << k ) )
                        glance = k;
            }
        }
    }
    return glance;
}

bool PoseAt( Track const & track, double t, gRecord::View & out, double maxGap )
{
    auto const & p = track.poses;
    auto const after = std::lower_bound( p.begin(), p.end(), t, []( gRecord::View const & v, double x ) { return v.t < x; } );
    if ( after == p.end() )
        return false;
    if ( after->t == t || after == p.begin() )
    {
        if ( after->t != t )
            return false;
        out = *after;
        return true;
    }
    gRecord::View const & a = *( after - 1 ), & b = *after;
    if ( b.t - a.t > maxGap )
        return false;
    double const u = ( t - a.t ) / ( b.t - a.t );
    auto mix = [u]( float x, float y ) { return float( x + ( y - x ) * u ); };
    out = a;
    out.t = float( t );
    out.x = mix( a.x, b.x );
    out.y = mix( a.y, b.y );
    out.z = mix( a.z, b.z );
    out.pitch = mix( a.pitch, b.pitch );
    out.fov = mix( a.fov, b.fov );
    double turn = std::remainder( double( b.yaw ) - a.yaw, 2 * M_PI );
    out.yaw = float( std::remainder( a.yaw + turn * u, 2 * M_PI ) );
    return true;
}
}
