// Unit tests of the camera report's protocol (tron/gViewReport): the messages both ways, strict decoding of bad
// and short input, the room's rate limit, the pose filter and the client's collector (nothing before a request); version 2
// with the inputs and bindings, and version 1 bytes as before. No game code: `view_report_test` exits 0 when all pass.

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
    CHECK( bad( 0, 0 ) );                       // version
    CHECK( bad( 0, 3 ) );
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

static View Input( float t, int action, bool down, int slot, int device, int trust )
{
    View v;
    v.t = t;
    v.kind = ViewKind_Input;
    v.action = uint8_t( action );
    v.down = down ? 1 : 0;
    v.eventClock = 1;
    v.taken = 1;
    v.slot = uint8_t( slot );
    v.device = uint8_t( device );
    v.trust = uint8_t( trust );
    return v;
}

static View Binding( float t, int action, int slot, int slots, int device, int row, int col )
{
    View v;
    v.t = t;
    v.kind = ViewKind_Binding;
    v.action = uint8_t( action );
    v.slot = uint8_t( slot );
    v.slots = uint8_t( slots );
    v.device = uint8_t( device );
    v.row = uint8_t( row );
    v.col = uint8_t( col );
    return v;
}

static std::vector< uint8_t > SampleInputs()
{
    gView::Report r;
    r.version = gView::kVersionInput;
    r.player = 517;
    r.views.push_back( Key( 10.5f, ViewKey_GlanceRight, true ) );
    r.views.push_back( Input( 10.6f, ViewAction_TurnLeft, true, 1, ViewDevice_Keyboard, ViewTrust_Hardware ) );
    View api = Input( 10.7f, ViewAction_TurnRight, true, kNoSlot, ViewDevice_None, ViewTrust_Unknown );
    api.eventClock = 0;
    r.views.push_back( api );
    View up = Input( 10.8f, ViewAction_Brake, false, 0, ViewDevice_Keyboard, ViewTrust_Injected );
    up.taken = 0;
    r.views.push_back( up );
    r.views.push_back( Binding( 10.9f, ViewAction_TurnLeft, 1, 2, ViewDevice_Keyboard, ViewRow_Home, 3 ) );
    r.views.push_back( Binding( 10.9f, ViewAction_Brake, 0, 1, ViewDevice_Mouse, 2, 0 ) );
    r.views.push_back( Binding( 10.9f, ViewAction_BrakeToggle, kNoSlot, 0, ViewDevice_None, 0, 0 ) );
    std::vector< uint8_t > out;
    CHECK( gView::EncodeReport( r, out ) );
    return out;
}

// version 2: requests and reports both ways; version 1 stays byte for byte what it was
static void Version2()
{
    // the requests: version 1 is the old four bytes, version 2 adds the flags
    gView::Request q;
    q.periodMs = 250;
    q.poseRate = 10;
    std::vector< uint8_t > rb;
    gView::EncodeRequest( q, rb );
    CHECK( rb == std::vector< uint8_t >( { 1, 0xfa, 0, 10 } ) );
    gView::Request back;
    CHECK( gView::DecodeRequest( rb.data(), rb.size(), back ) && back.version == 1 && back.flags == 0 );
    q.version = gView::kVersionInput;
    q.flags = gView::kFlagInputs;
    rb.clear();
    gView::EncodeRequest( q, rb );
    CHECK( rb == std::vector< uint8_t >( { 2, 0xfa, 0, 10, 1 } ) );
    CHECK( gView::DecodeRequest( rb.data(), rb.size(), back ) && back.version == 2 && back.flags == gView::kFlagInputs && back.periodMs == 250 );
    // flags a newer room sets are not taken; a version 2 request without its flags, or with more, is bad
    rb[4] = 0xff;
    CHECK( gView::DecodeRequest( rb.data(), rb.size(), back ) && back.flags == gView::kFlagInputs );
    rb.pop_back();
    CHECK( !gView::DecodeRequest( rb.data(), rb.size(), back ) );
    rb.push_back( 1 );
    rb.push_back( 0 );
    CHECK( !gView::DecodeRequest( rb.data(), rb.size(), back ) );

    // a version 1 report: the bytes of before (a glance right, down, the key event's own time, at 10.5 for player 517)
    gView::Report one;
    one.player = 517;
    one.views.push_back( Key( 10.5f, ViewKey_GlanceRight, true ) );
    std::vector< uint8_t > oneBytes;
    CHECK( gView::EncodeReport( one, oneBytes ) );
    CHECK( oneBytes == std::vector< uint8_t >( { 1, 5, 2, 0, 0, 0x28, 0x41, 1, 0, 0, 0, 0xc2 } ) );
    // version 1 cannot say an input or a binding
    one.views.push_back( Input( 10.6f, ViewAction_TurnLeft, true, 0, ViewDevice_Keyboard, ViewTrust_Hardware ) );
    std::vector< uint8_t > none;
    CHECK( !gView::EncodeReport( one, none ) && none.empty() );

    // version 2 both ways
    std::vector< uint8_t > const bytes = SampleInputs();
    // a key 4, an input 6, a binding 9: 8 + 4 + 3 * 6 + 3 * 9
    CHECK( bytes.size() == 57 && bytes[0] == 2 );
    gView::Report r;
    CHECK( gView::DecodeReport( bytes.data(), bytes.size(), r ) && r.version == 2 && r.player == 517 && r.views.size() == 7 );
    if ( r.views.size() != 7 )
        return;
    View const & a = r.views[1];
    CHECK( a.kind == ViewKind_Input && a.action == ViewAction_TurnLeft && a.down == 1 && a.eventClock == 1 && a.taken == 1 && a.slot == 1 &&
           a.device == ViewDevice_Keyboard && a.trust == ViewTrust_Hardware && a.player == 517 );
    CHECK( std::fabs( a.t - 10.6f ) < 1e-3f );
    CHECK( r.views[2].slot == kNoSlot && r.views[2].device == ViewDevice_None && r.views[2].eventClock == 0 && r.views[2].action == ViewAction_TurnRight );
    CHECK( r.views[3].down == 0 && r.views[3].taken == 0 && r.views[3].trust == ViewTrust_Injected && r.views[3].action == ViewAction_Brake );
    View const & b = r.views[4];
    CHECK( b.kind == ViewKind_Binding && b.action == ViewAction_TurnLeft && b.slot == 1 && b.slots == 2 && b.device == ViewDevice_Keyboard &&
           b.row == ViewRow_Home && b.col == 3 );
    CHECK( r.views[5].device == ViewDevice_Mouse && r.views[5].row == 2 && r.views[5].col == 0 );
    CHECK( r.views[6].slots == 0 && r.views[6].slot == kNoSlot && r.views[6].action == ViewAction_BrakeToggle );
    // the camera's views decode the same in version 2
    std::vector< uint8_t > camera = Sample();
    camera[0] = 2;
    gView::Report rc;
    CHECK( gView::DecodeReport( camera.data(), camera.size(), rc ) && rc.version == 2 && rc.views.size() == 5 );

    // bad input: whole message dropped
    auto bad = [&]( std::vector< uint8_t > const & from, size_t at, uint8_t value ) {
        std::vector< uint8_t > x = from;
        x[ at ] = value;
        gView::Report out;
        out.player = 1;
        bool const ok = gView::DecodeReport( x.data(), x.size(), out );
        return !ok && out.player == 1 && out.views.empty();
    };
    // the first input is at 12: u16 ms, kind, flags, slot, device
    size_t const in = 12 + 3;
    CHECK( bytes[ 12 + 2 ] == ViewKind_Input );
    CHECK( bad( bytes, 0, 1 ) );                    // an input in a version 1 message
    CHECK( bad( bytes, in, 0x80 | 0x08 ) );         // a flag bit nobody knows
    CHECK( bad( bytes, in, 0x80 | 0x10 ) );
    CHECK( bad( bytes, in + 1, 16 ) );              // a slot past the most
    CHECK( bad( bytes, in + 2, 5 ) );               // a device nobody knows
    CHECK( bad( bytes, in + 2, 0x81 ) );            // device byte bits nobody knows
    CHECK( bad( bytes, in + 2, 0x08 | 1 ) );
    // the first binding is at 12 + 3 * 6: u16 ms, kind, action, slot, slots, device, row, col
    size_t const bi = 12 + 3 * 6 + 3;
    CHECK( bytes[ bi - 1 ] == ViewKind_Binding );
    CHECK( bad( bytes, bi, ViewAction_Count ) );    // an action nobody knows
    CHECK( bad( bytes, bi + 1, 2 ) );               // slot 2 of 2
    CHECK( bad( bytes, bi + 2, 17 ) );              // more slots than one action has
    CHECK( bad( bytes, bi + 3, 0 ) );               // a binding with no device
    CHECK( bad( bytes, bi + 4, ViewRow_Count ) );   // a row nobody knows
    // every shorter message: bad
    for ( size_t n = 0; n < bytes.size(); ++n )
        CHECK( !gView::DecodeReport( bytes.data(), n, r ) );
    // every single byte changed to every value: never a crash, and what decodes stays inside the limits
    for ( size_t at = 0; at < bytes.size(); ++at )
        for ( int value = 0; value < 256; ++value )
        {
            std::vector< uint8_t > x = bytes;
            x[ at ] = uint8_t( value );
            gView::Report out;
            if ( gView::DecodeReport( x.data(), x.size(), out ) )
                for ( View const & v : out.views )
                {
                    CHECK( std::isfinite( v.t ) && v.kind <= ViewKind_Binding && v.action < ViewAction_Count && v.device < ViewDevice_Count &&
                           v.trust < ViewTrust_Count && ( v.slot < gView::kMaxSlots || v.slot == kNoSlot ) && v.slots <= gView::kMaxSlots );
                    if ( out.version == 1 )
                        CHECK( v.kind <= ViewKind_Pose );
                }
        }
    // a glance: its key view as before, its input and binding beside it
    gView::Report g;
    g.version = gView::kVersionInput;
    g.player = 9;
    g.views.push_back( Key( 3, ViewKey_GlanceLeft, true ) );
    g.views.push_back( Input( 3, ViewAction_GlanceLeft, true, 1, ViewDevice_Keyboard, ViewTrust_Hardware ) );
    g.views.push_back( Binding( 3, ViewAction_GlanceForward, 0, 1, ViewDevice_Keyboard, ViewRow_Home, 1 ) );
    g.views.push_back( Binding( 3, ViewAction_GlanceBack, kNoSlot, 0, ViewDevice_None, 0, 0 ) );
    std::vector< uint8_t > gb;
    CHECK( gView::EncodeReport( g, gb ) );
    // the glance's input byte: action 7 | taken | own time | down
    CHECK( gb.size() == 8 + 4 + 6 + 9 + 9 && gb[ 12 + 3 ] == ( 7 | 0x20 | 0x40 | 0x80 ) );
    gView::Report gr;
    CHECK( gView::DecodeReport( gb.data(), gb.size(), gr ) && gr.views.size() == 4 );
    if ( gr.views.size() == 4 )
    {
        CHECK( gr.views[0].kind == ViewKind_Key && gr.views[0].key == ViewKey_GlanceLeft && gr.views[0].down == 1 );
        CHECK( gr.views[1].kind == ViewKind_Input && gr.views[1].action == ViewAction_GlanceLeft && gr.views[1].slot == 1 &&
               gr.views[1].trust == ViewTrust_Hardware && gr.views[1].down == 1 );
        CHECK( gr.views[2].kind == ViewKind_Binding && gr.views[2].action == ViewAction_GlanceForward && gr.views[2].row == ViewRow_Home &&
               gr.views[2].col == 1 );
        CHECK( gr.views[3].action == ViewAction_GlanceBack && gr.views[3].slots == 0 );
    }
    // a glance input or binding in version 1: not encoded, not decoded
    g.version = gView::kVersion;
    std::vector< uint8_t > none1;
    CHECK( !gView::EncodeReport( g, none1 ) && none1.empty() );
    gb[0] = 1;
    CHECK( !gView::DecodeReport( gb.data(), gb.size(), gr ) );
    // the glance's key view alone in version 1: the bytes of before
    g.views.resize( 1 );
    CHECK( gView::EncodeReport( g, none1 ) && none1.size() == 12 && none1[0] == 1 && none1[11] == ( ViewKey_GlanceLeft | 0x40 | 0x80 ) );

    // the encoder takes nothing outside the limits
    gView::Report e;
    e.version = gView::kVersionInput;
    e.views.push_back( Input( 1, ViewAction_Count, true, 0, ViewDevice_Keyboard, 0 ) );
    std::vector< uint8_t > out;
    CHECK( !gView::EncodeReport( e, out ) );
    e.views[0] = Binding( 1, ViewAction_Brake, 1, 1, ViewDevice_Keyboard, 2, 3 );
    CHECK( !gView::EncodeReport( e, out ) && out.empty() );
    e.version = 3;
    e.views[0] = Key( 1, 0, true );
    CHECK( !gView::EncodeReport( e, out ) );
}

// the collector: a version 1 room never gets an input or binding, and gets the bytes of before; a version 2 room that
// asked for the inputs gets them
static void CollectInputs()
{
    gView::Collector c;
    gView::Request q;
    q.periodMs = 250;
    q.poseRate = 0;
    c.SetRequest( q );
    CHECK( c.On() && !c.InputsWanted() );
    c.Add( Key( 10.5f, ViewKey_GlanceRight, true ) );
    c.Add( Input( 10.6f, ViewAction_TurnLeft, true, 0, ViewDevice_Keyboard, ViewTrust_Hardware ) );
    c.Add( Binding( 10.6f, ViewAction_TurnLeft, 0, 1, ViewDevice_Keyboard, 2, 3 ) );
    CHECK( c.Held() == 1 );
    std::vector< uint8_t > out;
    CHECK( c.Take( 517, 20, out ) );
    CHECK( out == std::vector< uint8_t >( { 1, 5, 2, 0, 0, 0x28, 0x41, 1, 0, 0, 0, 0xc2 } ) );

    // version 2 without the flag: still the camera only, in version 2
    q.version = gView::kVersionInput;
    c.SetRequest( q );
    CHECK( !c.InputsWanted() );
    c.Add( Input( 11, ViewAction_TurnLeft, true, 0, ViewDevice_Keyboard, ViewTrust_Hardware ) );
    CHECK( c.Held() == 0 );
    q.flags = gView::kFlagInputs;
    c.SetRequest( q );
    CHECK( c.InputsWanted() );
    for ( int i = 0; i < 40; ++i )
        c.Add( Input( 11 + i * .1f, i % 4, i % 2 == 0, 0, ViewDevice_Keyboard, ViewTrust_Hardware ) );
    c.Add( Binding( 15, ViewAction_TurnLeft, 0, 1, ViewDevice_Keyboard, 2, 3 ) );
    CHECK( c.Held() == 41 );
    out.clear();
    CHECK( c.Take( 517, 30, out ) && c.Held() == 0 && out[0] == 2 );
    gView::Report r;
    CHECK( gView::DecodeReport( out.data(), out.size(), r ) && r.views.size() == 41 && r.views[40].kind == ViewKind_Binding );
    // ten seconds at 20 inputs a second, with poses: one report a period never drops one
    unsigned long long const lost = c.Lost();
    q.poseRate = 10;
    c.SetRequest( q );
    size_t sent = 0;
    for ( int frame = 0; frame < 1000; ++frame )
    {
        double const now = 100 + frame * .01;
        if ( frame % 5 == 0 )
            c.Add( Input( float( now ), ViewAction_TurnLeft, frame % 10 == 0, 0, ViewDevice_Keyboard, ViewTrust_Hardware ) );
        c.AddPose( Pose( float( now ), float( frame ), 0 ), now );
        if ( c.Due( now, false ) )
        {
            out.clear();
            if ( c.Take( 517, now, out ) && gView::DecodeReport( out.data(), out.size(), r ) )
                for ( View const & v : r.views )
                    sent += v.kind == ViewKind_Input;
        }
    }
    out.clear();
    if ( c.Take( 517, 200, out ) && gView::DecodeReport( out.data(), out.size(), r ) )
        for ( View const & v : r.views )
            sent += v.kind == ViewKind_Input;
    CHECK( sent == 200 && c.Lost() == lost );
}

// a key's place from its physical key, as the bindings summary gives it
static void Places()
{
    uint8_t row = 0, col = 0;
    auto place = [&]( char const * code, int wantRow, int wantCol ) {
        return gView::KeyPlace( gView::UsageOfCode( code ), row, col ) && row == wantRow && col == wantCol;
    };
    CHECK( place( "KeyD", ViewRow_Home, 3 ) && place( "KeyF", ViewRow_Home, 4 ) && place( "KeyJ", ViewRow_Home, 7 ) && place( "KeyK", ViewRow_Home, 8 ) );
    CHECK( place( "KeyQ", ViewRow_Top, 1 ) && place( "KeyP", ViewRow_Top, 10 ) && place( "KeyZ", ViewRow_Bottom, 2 ) && place( "IntlBackslash", ViewRow_Bottom, 1 ) );
    CHECK( place( "Backquote", ViewRow_Number, 0 ) && place( "Digit1", ViewRow_Number, 1 ) && place( "Digit0", ViewRow_Number, 10 ) );
    CHECK( place( "Space", ViewRow_Space, 3 ) && place( "ControlLeft", ViewRow_Space, 0 ) && place( "ControlRight", ViewRow_Space, 7 ) );
    CHECK( place( "Escape", ViewRow_Function, 0 ) && place( "F1", ViewRow_Function, 1 ) && place( "F12", ViewRow_Function, 12 ) );
    CHECK( place( "ArrowLeft", ViewRow_Arrows, 0 ) && place( "ArrowUp", ViewRow_Arrows, 1 ) && place( "ArrowDown", ViewRow_Arrows, 2 ) &&
           place( "ArrowRight", ViewRow_Arrows, 3 ) );
    CHECK( place( "Insert", ViewRow_Navigation, 3 ) && place( "PageDown", ViewRow_Navigation, 8 ) );
    CHECK( place( "NumLock", ViewRow_Numpad, 0 ) && place( "Numpad1", ViewRow_Numpad, 6 ) && place( "Numpad0", ViewRow_Numpad, 15 ) );
    CHECK( gView::UsageOfCode( "KeyA" ) == 0x04 && gView::UsageOfCode( "Digit1" ) == 0x1e && gView::UsageOfCode( "F13" ) == -1 );
    CHECK( gView::UsageOfCode( "Nothing" ) == -1 && gView::UsageOfCode( "" ) == -1 && gView::UsageOfCode( nullptr ) == -1 && gView::UsageOfCode( "Key" ) == -1 );
    CHECK( !gView::KeyPlace( -1, row, col ) && row == ViewRow_Unknown && col == ViewRow_Unknown );
    CHECK( !gView::KeyPlace( 0x80, row, col ) );
}

int main()
{
    RoundTrip();
    BadInput();
    Rate();
    Filter();
    Collect();
    Version2();
    CollectInputs();
    Places();
    std::printf( "view_report_test: %d checks, %d failed\n", checks, failures );
    return failures ? 1 : 0;
}
