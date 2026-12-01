// Unit tests of the camera report's protocol (tron/gViewReport): the messages both ways, strict decoding of bad
// and short input, the room's rate limit, the pose filter and the client's collector (nothing before a request). No
// game code: `view_report_test` exits 0 when all pass.

#include "../tron/gViewReport.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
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

static View Key( float t, int key, bool down, bool eventClock = true )
{
    View v;
    v.t = t;
    v.kind = ViewKind_Key;
    v.key = uint8_t( key );
    v.down = down ? 1 : 0;
    v.eventClock = eventClock ? 1 : 0;
    return v;
}

static View Pose( float t, float x, float yaw )
{
    View v;
    v.t = t;
    v.kind = ViewKind_Pose;
    v.x = x;
    v.y = -300.5f;
    v.z = 2.25f;
    v.yaw = yaw;
    v.pitch = -.3f;
    v.fov = 92.5f;
    return v;
}

static std::vector< uint8_t > Sample()
{
    gView::Report r;
    r.player = 517;
    r.views.push_back( Key( 10.5f, ViewKey_GlanceRight, true ) );
    r.views.push_back( Key( 10.75f, ViewKey_GlanceRight, false, false ) );
    View mode;
    mode.t = 10.8f;
    mode.kind = ViewKind_Mode;
    mode.mode = 4;
    r.views.push_back( mode );
    View setting;
    setting.t = 10.9f;
    setting.kind = ViewKind_Setting;
    setting.setting = ViewSetting_Fov;
    setting.value = 85;
    r.views.push_back( setting );
    r.views.push_back( Pose( 11, 1234.5f, -1.5f ) );
    std::vector< uint8_t > out;
    CHECK( gView::EncodeReport( r, out ) );
    return out;
}

static void RoundTrip()
{
    std::vector< uint8_t > const bytes = Sample();
    gView::Report r;
    CHECK( gView::DecodeReport( bytes.data(), bytes.size(), r ) );
    CHECK( r.player == 517 && r.views.size() == 5 );
    if ( r.views.size() != 5 )
        return;
    for ( View const & v : r.views )
        CHECK( v.player == 517 );
    CHECK( r.views[0].kind == ViewKind_Key && r.views[0].key == ViewKey_GlanceRight && r.views[0].down == 1 && r.views[0].eventClock == 1 );
    CHECK( std::fabs( r.views[0].t - 10.5f ) < 1e-4f );
    CHECK( r.views[1].down == 0 && r.views[1].eventClock == 0 );
    // the hold time survives the millisecond steps
    CHECK( std::fabs( ( r.views[1].t - r.views[0].t ) - .25f ) < .0011f );
    CHECK( r.views[2].kind == ViewKind_Mode && r.views[2].mode == 4 );
    CHECK( r.views[3].kind == ViewKind_Setting && r.views[3].setting == ViewSetting_Fov && r.views[3].value == 85 );
    View const & p = r.views[4];
    CHECK( p.kind == ViewKind_Pose );
    CHECK( std::fabs( p.x - 1234.5f ) <= 1 / 128.f && std::fabs( p.y + 300.5f ) <= 1 / 128.f && std::fabs( p.z - 2.25f ) <= 1 / 128.f );
    CHECK( std::fabs( p.yaw + 1.5f ) < 1e-3f );
    CHECK( std::fabs( p.pitch + .3f ) < 1e-4f );
    CHECK( std::fabs( p.fov - 92.5f ) < .01f );
    // a pose is 18 bytes, a key 4: the sample is 8 + 4 + 4 + 4 + 8 + 18
    CHECK( bytes.size() == 46 );

    gView::Request q;
    q.periodMs = 250;
    q.poseRate = 10;
    std::vector< uint8_t > rb;
    gView::EncodeRequest( q, rb );
    gView::Request back;
    CHECK( gView::DecodeRequest( rb.data(), rb.size(), back ) && back.periodMs == 250 && back.poseRate == 10 );
    // a period or rate past the limits is brought inside them; 0 stays "stop"
    q.periodMs = 5;
    q.poseRate = 200;
    rb.clear();
    gView::EncodeRequest( q, rb );
    CHECK( gView::DecodeRequest( rb.data(), rb.size(), back ) && back.periodMs == gView::kMinPeriodMs && back.poseRate == gView::kMaxPoseRate );
    q.periodMs = 0;
    rb.clear();
    gView::EncodeRequest( q, rb );
    CHECK( gView::DecodeRequest( rb.data(), rb.size(), back ) && back.periodMs == 0 );
    rb.push_back( 0 );
    CHECK( !gView::DecodeRequest( rb.data(), rb.size(), back ) );
    rb.resize( 3 );
    CHECK( !gView::DecodeRequest( rb.data(), rb.size(), back ) );
    rb[0] = 2;
    rb.push_back( 0 );
    CHECK( !gView::DecodeRequest( rb.data(), rb.size(), back ) );
}

static void BadInput()
{
    std::vector< uint8_t > const good = Sample();
    gView::Report r;
    // every shorter message and a longer one: bad
    for ( size_t n = 0; n < good.size(); ++n )
        CHECK( !gView::DecodeReport( good.data(), n, r ) );
    std::vector< uint8_t > longer = good;
    longer.push_back( 0 );
    CHECK( !gView::DecodeReport( longer.data(), longer.size(), r ) );

    auto bad = [&]( size_t at, uint8_t value ) {
        std::vector< uint8_t > b = good;
        b[ at ] = value;
        gView::Report out;
        out.player = 1;
        bool const ok = gView::DecodeReport( b.data(), b.size(), out );
        // nothing is taken from a bad message
        return !ok && out.player == 1 && out.views.empty();
    };
    CHECK( bad( 0, 2 ) );                       // version
    CHECK( bad( 7, 0 ) );                       // no views
    CHECK( bad( 7, 6 ) );                       // more views than there are
    CHECK( bad( 7, 61 ) );                      // past the most
    CHECK( bad( 10, 7 ) );                      // a kind nobody knows
    CHECK( bad( 11, ViewKey_Count ) );          // a key nobody knows
    CHECK( bad( 19, 8 ) );                      // a mode past CAMERA_COUNT
    CHECK( bad( 23, ViewSetting_Count ) );      // a setting nobody knows
    // t0 not finite
    {
        std::vector< uint8_t > b = good;
        float const nan = std::numeric_limits< float >::quiet_NaN();
        uint32_t u;
        std::memcpy( &u, &nan, 4 );
        b[3] = uint8_t( u );
        b[4] = uint8_t( u >> 8 );
        b[5] = uint8_t( u >> 16 );
        b[6] = uint8_t( u >> 24 );
        CHECK( !gView::DecodeReport( b.data(), b.size(), r ) );
    }
    // the pose's pitch and fov past their ranges (the pose is the last 18 bytes)
    {
        std::vector< uint8_t > b = good;
        size_t const pitch = b.size() - 4;
        b[ pitch ] = 0xff;
        b[ pitch + 1 ] = 0x7f;
        CHECK( !gView::DecodeReport( b.data(), b.size(), r ) );
        b = good;
        b[ b.size() - 2 ] = 0xff;
        b[ b.size() - 1 ] = 0xff;
        CHECK( !gView::DecodeReport( b.data(), b.size(), r ) );
    }
    // a message past the size cap is not read at all
    std::vector< uint8_t > huge( gView::kMaxReportBytes + 1, 0 );
    huge[0] = 1;
    CHECK( !gView::DecodeReport( huge.data(), huge.size(), r ) );
    // every single byte changed to every value: never a crash, and what decodes stays inside the limits
    for ( size_t at = 0; at < good.size(); ++at )
        for ( int value = 0; value < 256; ++value )
        {
            std::vector< uint8_t > b = good;
            b[ at ] = uint8_t( value );
            gView::Report out;
            if ( gView::DecodeReport( b.data(), b.size(), out ) )
                for ( View const & v : out.views )
                    CHECK( std::isfinite( v.t ) && v.kind <= ViewKind_Pose && v.key < ViewKey_Count && v.mode < 8 && std::fabs( v.pitch ) <= 1.5709f &&
                           v.fov <= 180 );
        }

    // the encoder: nothing, too many, too long a span, not finite
    gView::Report e;
    std::vector< uint8_t > out;
    CHECK( !gView::EncodeReport( e, out ) );
    for ( int i = 0; i < gView::kMaxViews + 1; ++i )
        e.views.push_back( Key( float( i ) * .01f, 0, true ) );
    CHECK( !gView::EncodeReport( e, out ) );
    e.views.resize( 2 );
    e.views[1].t = 70;
    CHECK( !gView::EncodeReport( e, out ) );
    e.views[1].t = 1;
    e.views[1].value = std::numeric_limits< float >::infinity();
    CHECK( !gView::EncodeReport( e, out ) );
    CHECK( out.empty() );
    // the most views, all poses: inside the cap
    e.views.clear();
    for ( int i = 0; i < gView::kMaxViews; ++i )
        e.views.push_back( Pose( float( i ) * .1f, float( i ), 0 ) );
    CHECK( gView::EncodeReport( e, out ) && out.size() <= size_t( gView::kMaxReportBytes ) );
    // far away: the position is held at the largest one that goes
    e.views.resize( 1 );
    e.views[0].x = 1e9f;
    out.clear();
    CHECK( gView::EncodeReport( e, out ) );
    CHECK( gView::DecodeReport( out.data(), out.size(), r ) && r.views.size() == 1 && r.views[0].x > 131000 );
}

static void Rate()
{
    gView::RateLimit limit( 8, 150 );
    // a burst of two seconds' worth, then the steady rate
    int allowed = 0;
    for ( int i = 0; i < 40; ++i )
        if ( limit.Allow( 100, 1 ) )
            ++allowed;
    CHECK( allowed == 16 );
    CHECK( !limit.Allow( 100.05, 1 ) );
    CHECK( limit.Allow( 100.2, 1 ) );
    // a steady client at four reports a second is never limited
    gView::RateLimit steady( 8, 150 );
    bool all = true;
    for ( int i = 0; i < 400; ++i )
        all = steady.Allow( 50 + i * .25, 20 ) && all;
    CHECK( all );
    // too many views
    gView::RateLimit views( 8, 150 );
    CHECK( views.Allow( 0, 60 ) && views.Allow( 0, 60 ) && views.Allow( 0, 60 ) && views.Allow( 0, 60 ) && views.Allow( 0, 60 ) );
    CHECK( !views.Allow( 0, 60 ) );
    CHECK( views.Allow( 1, 60 ) );
    // a clock that steps back gives nothing extra
    gView::RateLimit back( 1, 10 );
    CHECK( back.Allow( 10, 1 ) && back.Allow( 10, 1 ) && !back.Allow( 10, 1 ) );
    CHECK( !back.Allow( 5, 1 ) );
}

static void Filter()
{
    gView::PoseFilter f;
    CHECK( f.Want( Pose( 0, 0, 0 ), 0, 10 ) );
    // too soon
    CHECK( !f.Want( Pose( 0, 5, 0 ), .05, 10 ) );
    // no change
    CHECK( !f.Want( Pose( 0, 0, 0 ), .2, 10 ) );
    CHECK( !f.Want( Pose( 0, .01f, .001f ), .3, 10 ) );
    // moved, turned
    CHECK( f.Want( Pose( 0, 1, 0 ), .4, 10 ) );
    CHECK( f.Want( Pose( 0, 1, .1f ), .5, 10 ) );
    // a turn across the half turn is small
    gView::PoseFilter wrap;
    CHECK( wrap.Want( Pose( 0, 0, 3.14f ), 0, 10 ) );
    CHECK( !wrap.Want( Pose( 0, 0, -3.1431f ), 1, 10 ) );
    // a rate of 0 keeps none
    gView::PoseFilter off;
    CHECK( !off.Want( Pose( 0, 0, 0 ), 0, 0 ) );
}

static void Collect()
{
    // the handshake: no request, nothing held, nothing to send
    gView::Collector c;
    CHECK( !c.On() );
    c.Add( Key( 1, ViewKey_GlanceBack, true ) );
    c.AddPose( Pose( 1, 0, 0 ), 1 );
    CHECK( c.Held() == 0 && !c.Due( 10, true ) );
    std::vector< uint8_t > out;
    CHECK( !c.Take( 3, 10, out ) && out.empty() );

    gView::Request q;
    q.periodMs = 250;
    q.poseRate = 10;
    c.SetRequest( q );
    CHECK( c.On() );
    c.Add( Key( 1, ViewKey_GlanceBack, true ) );
    c.Add( Key( 1.3f, ViewKey_GlanceBack, false ) );
    for ( int i = 0; i < 100; ++i )
        c.AddPose( Pose( 1 + i * .01f, float( i ), 0 ), 20 + i * .01 );
    // one second of frames at 100 a second: ten poses
    CHECK( c.Held() == 12 );
    CHECK( c.Due( 21, false ) );
    CHECK( c.Take( 3, 21, out ) );
    gView::Report r;
    CHECK( gView::DecodeReport( out.data(), out.size(), r ) && r.player == 3 && r.views.size() == 12 );
    CHECK( c.Held() == 0 );
    c.Add( Key( 2, ViewKey_ZoomIn, true ) );
    CHECK( !c.Due( 21.1, false ) && c.Due( 21.1, true ) && c.Due( 21.3, false ) );

    // more than one report holds: the oldest first, the rest stays
    for ( int i = 0; i < 100; ++i )
        c.Add( Key( 3 + i * .01f, ViewKey_LookLeft, i % 2 == 0 ) );
    out.clear();
    CHECK( c.Take( 3, 22, out ) && c.Held() == 101 - gView::kMaxViews );
    CHECK( gView::DecodeReport( out.data(), out.size(), r ) && r.views.size() == size_t( gView::kMaxViews ) && r.views[0].key == ViewKey_ZoomIn );

    // a cap on what is held: the oldest go and are counted
    for ( int i = 0; i < gView::kMaxHeld + 10; ++i )
        c.Add( Key( 4, ViewKey_LookUp, true ) );
    CHECK( c.Held() == size_t( gView::kMaxHeld ) && c.Lost() > 0 );

    // stop: what is held goes, and nothing more is kept
    gView::Request stop;
    stop.periodMs = 0;
    c.SetRequest( stop );
    CHECK( !c.On() && c.Held() == 0 );
    c.Add( Key( 5, ViewKey_LookUp, true ) );
    CHECK( c.Held() == 0 );
    // a new connection starts off
    c.SetRequest( q );
    c.Add( Key( 5, ViewKey_LookUp, true ) );
    c.Reset();
    CHECK( !c.On() && c.Held() == 0 );
}

int main()
{
    RoundTrip();
    BadInput();
    Rate();
    Filter();
    Collect();
    std::printf( "view_report_test: %d checks, %d failed\n", checks, failures );
    return failures ? 1 : 0;
}
