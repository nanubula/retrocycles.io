// Unit tests of a round's views for the replay's "Player's view" (tron/gReplayView): the view file read, the
// state of a player's camera at a time (settings, mode, keys held), the events between two times, the glance held and the
// poses between. No game code: `replay_view_test` exits 0 when all pass.

#include "../tron/gReplayView.h"

#include <cmath>
#include <cstdio>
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

static Event ViewEvent( View const & v )
{
    Event e;
    e.type = Ev_View;
    e.view = v;
    return e;
}

static View Key( int player, float t, int key, bool down )
{
    View v;
    v.player = uint16_t( player );
    v.t = t;
    v.kind = ViewKind_Key;
    v.key = uint8_t( key );
    v.down = down ? 1 : 0;
    return v;
}

static View Mode( int player, float t, int mode )
{
    View v;
    v.player = uint16_t( player );
    v.t = t;
    v.kind = ViewKind_Mode;
    v.mode = uint8_t( mode );
    return v;
}

static View Setting( int player, float t, int setting, float value )
{
    View v;
    v.player = uint16_t( player );
    v.t = t;
    v.kind = ViewKind_Setting;
    v.setting = uint8_t( setting );
    v.value = value;
    return v;
}

static View Pose( int player, float t, float x, float yaw )
{
    View v;
    v.player = uint16_t( player );
    v.t = t;
    v.kind = ViewKind_Pose;
    v.x = x;
    v.y = 10;
    v.z = 3;
    v.yaw = yaw;
    v.pitch = -.2f;
    v.fov = 90;
    return v;
}

//! a view file as the room writes it: the round's start, then the views
static std::vector< uint8_t > File( std::vector< View > const & views, bool withRound = true )
{
    std::vector< Event > events;
    if ( withRound )
    {
        Event begin;
        begin.type = Ev_RoundBegin;
        begin.round.serial = 77;
        begin.round.map = "map.aamap.xml";
        events.push_back( begin );
    }
    for ( View const & v : views )
        events.push_back( ViewEvent( v ) );
    std::vector< uint8_t > out;
    WriteCompactFile( out, events );
    return out;
}

static void TestLoad()
{
    std::vector< View > views;
    views.push_back( Setting( 5, 1, ViewSetting_CustomBack, 30 ) );
    views.push_back( Mode( 5, 1, 1 ) );
    // a key a little before the frame that told the mode: the reader puts it in time order
    views.push_back( Key( 5, .9f, ViewKey_GlanceBack, true ) );
    views.push_back( Pose( 5, 1, 0, 0 ) );
    views.push_back( Key( 9, 2, ViewKey_GlanceLeft, true ) );
    std::vector< uint8_t > const file = File( views );

    gReplayView::Views v;
    std::string error;
    CHECK( v.Load( file.data(), file.size(), error ) );
    CHECK( v.Serial() == 77 );
    CHECK( v.Players() == std::vector< int >( { 5, 9 } ) );
    gReplayView::Track const * five = v.Of( 5 );
    CHECK( five && five->events.size() == 3 && five->poses.size() == 1 );
    CHECK( five && five->events[0].kind == ViewKind_Key && five->events[0].t == .9f );
    CHECK( v.Of( 6 ) == nullptr );

    // not a file, no round start, no views: refused, and what was there stays
    std::vector< uint8_t > junk( 40, 7 );
    CHECK( !v.Load( junk.data(), junk.size(), error ) && !error.empty() );
    std::vector< uint8_t > const noRound = File( views, false );
    CHECK( !v.Load( noRound.data(), noRound.size(), error ) );
    std::vector< uint8_t > const empty = File( std::vector< View >() );
    CHECK( !v.Load( empty.data(), empty.size(), error ) );
    CHECK( v.Serial() == 77 && v.Of( 5 ) );
    v.Clear();
    CHECK( v.Empty() );
}

static void TestState()
{
    gReplayView::Track track;
    // the first views: all settings, the mode; then changes
    track.events.push_back( Setting( 1, 2, ViewSetting_Fov, 80 ) );
    track.events.push_back( Setting( 1, 2, ViewSetting_CustomBack, 30 ) );
    track.events.push_back( Mode( 1, 2, 1 ) );
    track.events.push_back( Key( 1, 3, ViewKey_GlanceRight, true ) );
    track.events.push_back( Key( 1, 3.5f, ViewKey_ZoomIn, true ) );
    track.events.push_back( Setting( 1, 4, ViewSetting_CustomBack, 12 ) );
    track.events.push_back( Key( 1, 4.25f, ViewKey_GlanceRight, false ) );
    track.events.push_back( Mode( 1, 5, 4 ) );

    // before the first views: the first settings and mode count from the start
    gReplayView::State s = gReplayView::StateAt( track, 0 );
    CHECK( s.have[ ViewSetting_Fov ] && s.settings[ ViewSetting_Fov ] == 80 );
    CHECK( s.have[ ViewSetting_CustomBack ] && s.settings[ ViewSetting_CustomBack ] == 30 );
    CHECK( !s.have[ ViewSetting_GlanceMode ] );
    CHECK( s.mode == 1 && s.held == 0 );

    s = gReplayView::StateAt( track, 3.75 );
    CHECK( s.settings[ ViewSetting_CustomBack ] == 30 );
    CHECK( s.held == ( ( 1u << ViewKey_GlanceRight ) | ( 1u << ViewKey_ZoomIn ) ) );

    s = gReplayView::StateAt( track, 4.5 );
    CHECK( s.settings[ ViewSetting_CustomBack ] == 12 );
    CHECK( s.held == ( 1u << ViewKey_ZoomIn ) && s.mode == 1 );

    s = gReplayView::StateAt( track, 6 );
    CHECK( s.mode == 4 );

    // the events after one time up to another: the first not, the last yes
    std::vector< View > due;
    gReplayView::Between( track, 3, 4.25, due );
    CHECK( due.size() == 3 && due[0].key == ViewKey_ZoomIn && due[2].key == ViewKey_GlanceRight && due[2].down == 0 );
    gReplayView::Between( track, 5, 9, due );
    CHECK( due.empty() );
}

static void TestGlance()
{
    gReplayView::Track track;
    track.events.push_back( Key( 1, 1, ViewKey_GlanceLeft, true ) );
    track.events.push_back( Key( 1, 2, ViewKey_GlanceBack, true ) );
    track.events.push_back( Key( 1, 3, ViewKey_GlanceBack, false ) );
    track.events.push_back( Key( 1, 4, ViewKey_GlanceLeft, false ) );
    track.events.push_back( Key( 1, 4.5f, ViewKey_ZoomOut, true ) );
    CHECK( gReplayView::GlanceAt( track, .5 ) == -1 );
    CHECK( gReplayView::GlanceAt( track, 1.5 ) == ViewKey_GlanceLeft );
    // the last pressed shows; when it goes up, the one still held
    CHECK( gReplayView::GlanceAt( track, 2.5 ) == ViewKey_GlanceBack );
    CHECK( gReplayView::GlanceAt( track, 3.5 ) == ViewKey_GlanceLeft );
    // a zoom key is no glance
    CHECK( gReplayView::GlanceAt( track, 5 ) == -1 );
}

static void TestPose()
{
    gReplayView::Track track;
    track.poses.push_back( Pose( 1, 1, 0, 3.0f ) );
    track.poses.push_back( Pose( 1, 1.1f, 10, -3.0f ) );
    track.poses.push_back( Pose( 1, 3, 20, 0 ) );
    View p;
    CHECK( gReplayView::PoseAt( track, 1.05, p ) );
    CHECK( std::fabs( p.x - 5 ) < 1e-3f );
    // the yaw goes the short way round, over pi
    CHECK( std::fabs( std::fabs( p.yaw ) - float( M_PI ) ) < .01f );
    CHECK( gReplayView::PoseAt( track, 1, p ) && p.x == 0 );
    // a gap longer than half a second, before the first and after the last: none
    CHECK( !gReplayView::PoseAt( track, 2, p ) );
    CHECK( !gReplayView::PoseAt( track, .5, p ) );
    CHECK( !gReplayView::PoseAt( track, 4, p ) );
    CHECK( gReplayView::PoseAt( track, 2, p, 5 ) && std::fabs( p.x - ( 10 + 10 * .9f / 1.9f ) ) < 1e-3f );
}

int main()
{
    TestLoad();
    TestState();
    TestGlance();
    TestPose();
    std::printf( "replay_view_test: %d checks, %d failed\n", checks, failures );
    return failures ? 1 : 0;
}
