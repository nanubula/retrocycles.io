// The client's side of the camera reports; see gViewCapture.h.

#include "gViewCapture.h"

#ifndef DEDICATED

#include "gViewReport.h"
#include "gRecordLocal.h"

#include "eCamera.h"
#include "eGameObject.h"
#include "ePlayer.h"
#include "eTimer.h"
#include "nNetwork.h"
#include "tSysTime.h"
#include "uInput.h"
#include "tConfiguration.h"

#include <vector>

static_assert( gRecord::ViewKey_Count == 17 && gRecord::ViewKey_GlanceLeft == 3 && gRecord::ViewKey_MoveDown == 16, "eCamera::Act's key order" );
static_assert( gRecord::ViewSetting_Count == eCamera::kOwnSettings && gRecord::ViewSetting_StartCamera == 27 && gRecord::ViewSetting_LagOMeter == 31, "eCamera::OwnSetting's order" );

namespace
{
void HandleRequest( nMessage & m );
void HandleReport( nMessage & ) {}

nDescriptor s_reportDescriptor( gVIEW_REPORT_DESCRIPTOR, &HandleReport, "camera_report" );
nDescriptor s_requestDescriptor( gVIEW_REQUEST_DESCRIPTOR, &HandleRequest, "camera_request" );

struct Local
{
    gView::Collector room;          //!< for the room, after its request
    gView::PoseFilter recording;    //!< for the client's own recording
    bool alive = false;             //!< the player's own cycle lived at the last frame
    uint16_t player = 0;            //!< its network id then
};
Local s_locals[ MAX_PLAYERS ];
// the most poses a second the own recording keeps (0-10; 0: none). The replay rebuilds the view from the keys, modes and
// settings; poses are for tests of that rebuild
int s_localPoses = 0;
tSettingItem< int > s_localPosesConf( "RECORD_LOCAL_VIEW_POSES", s_localPoses );
bool s_asked = false;               //!< a request to send came on this connection

int Slot( ePlayer const * player )
{
    for ( int i = 0; i < MAX_PLAYERS; ++i )
        if ( ePlayer::PlayerConfig( i ) == player )
            return i;
    return -1;
}

//! the player's own cycle lives
bool Alive( ePlayer const * player )
{
    ePlayerNetID const * net = player ? static_cast< ePlayerNetID const * >( player->netPlayer ) : 0;
    return net && net->Object() && net->Object()->Alive();
}

bool RecordingWanted()
{
    return gRecordLocal::ViewWanted();
}

void Send( uint16_t player, std::vector< uint8_t > const & bytes )
{
    nMessage * const m = new nMessage( s_reportDescriptor );
    m->Write( static_cast< unsigned short >( bytes.size() ) );
    for ( size_t i = 0; i < bytes.size(); i += 2 )
        m->Write( static_cast< unsigned short >( bytes[ i ] | ( i + 1 < bytes.size() ? bytes[ i + 1 ] << 8 : 0 ) ) );
    m->Send( 0 );
}

void Flush( Local & l, double now, bool force )
{
    std::vector< uint8_t > bytes;
    while ( l.room.Due( now, force ) )
    {
        bytes.clear();
        if ( l.room.Take( l.player, now, bytes ) )
            Send( l.player, bytes );
        // a forced flush sends all; else one report a period
        if ( !force )
            break;
    }
}

void HandleRequest( nMessage & m )
{
    if ( sn_GetNetState() != nCLIENT || m.SenderID() != 0 || m.End() )
        return;
    unsigned short length = 0;
    m.Read( length );
    if ( length > 64 || size_t( m.DataLen() ) != 1 + ( size_t( length ) + 1 ) / 2 )
        return;
    std::vector< uint8_t > bytes;
    for ( size_t i = 0; i < length; i += 2 )
    {
        unsigned short word = 0;
        m.Read( word );
        bytes.push_back( uint8_t( word ) );
        if ( i + 1 < length )
            bytes.push_back( uint8_t( word >> 8 ) );
    }
    gView::Request r;
    if ( !gView::DecodeRequest( bytes.data(), bytes.size(), r ) )
        return;
    s_asked = r.periodMs > 0;
    for ( Local & l : s_locals )
        l.room.SetRequest( r );
}

// a new connection: nothing is sent until its room asks
void LoginLogout()
{
    if ( nCallbackLoginLogout::User() != 0 )
        return;
    s_asked = false;
    for ( Local & l : s_locals )
    {
        l.room.Reset();
        l.recording.Reset();
        l.alive = false;
    }
}
nCallbackLoginLogout s_loginLogout( &LoginLogout );

gRecord::View Stamped( ePlayer const * player, int kind )
{
    gRecord::View v;
    ePlayerNetID const * net = static_cast< ePlayerNetID const * >( player->netPlayer );
    v.player = net ? net->ID() : 0;
    v.t = se_GameTime();
    v.kind = uint8_t( kind );
    return v;
}

class Sink: public eCameraViewSink
{
public:
    Sink() { eCamera::viewSink = this; }

    bool Wanted( ePlayer const * player ) override
    {
        return ( s_asked || RecordingWanted() ) && Alive( player );
    }

    void Key( ePlayer const * player, int key, bool down ) override
    {
        gRecord::View v = Stamped( player, gRecord::ViewKind_Key );
        v.key = uint8_t( key );
        v.down = down ? 1 : 0;
        double const age = su_KeyEventAge();
        if ( age >= 0 )
        {
            v.t = float( v.t - age );
            v.eventClock = 1;
        }
        Take( player, v );
    }

    void Mode( ePlayer const * player, int mode ) override
    {
        gRecord::View v = Stamped( player, gRecord::ViewKind_Mode );
        v.mode = uint8_t( mode );
        Take( player, v );
    }

    void Setting( ePlayer const * player, int setting, float value ) override
    {
        gRecord::View v = Stamped( player, gRecord::ViewKind_Setting );
        v.setting = uint8_t( setting );
        v.value = value;
        Take( player, v );
    }

    void Pose( ePlayer const * player, float x, float y, float z, float yaw, float pitch, float fov ) override
    {
        int const slot = Slot( player );
        if ( slot < 0 )
            return;
        gRecord::View v = Stamped( player, gRecord::ViewKind_Pose );
        v.x = x;
        v.y = y;
        v.z = z;
        v.yaw = yaw;
        v.pitch = pitch;
        v.fov = fov;
        double const now = tSysTimeFloat();
        Local & l = s_locals[ slot ];
        if ( s_asked )
            l.room.AddPose( v, now );
        if ( RecordingWanted() && l.recording.Want( v, now, s_localPoses < 0 ? 0 : s_localPoses > gView::kMaxPoseRate ? int( gView::kMaxPoseRate ) : s_localPoses ) )
            gRecordLocal::View( v );
    }

private:
    void Take( ePlayer const * player, gRecord::View const & v )
    {
        int const slot = Slot( player );
        if ( slot < 0 )
            return;
        if ( s_asked )
            s_locals[ slot ].room.Add( v );
        if ( RecordingWanted() )
            gRecordLocal::View( v );
    }
};
Sink s_sink;
}

void gViewCapture::Frame()
{
    if ( sn_GetNetState() != nCLIENT || !s_asked )
        return;
    double const now = tSysTimeFloat();
    for ( int i = 0; i < MAX_PLAYERS; ++i )
    {
        Local & l = s_locals[ i ];
        ePlayer const * config = ePlayer::PlayerConfig( i );
        bool const alive = Alive( config );
        if ( alive )
        {
            l.player = static_cast< ePlayerNetID const * >( config->netPlayer )->ID();
            Flush( l, now, false );
        }
        // the death: what is held goes at once
        else if ( l.alive )
            Flush( l, now, true );
        l.alive = alive;
    }
}

void gViewCapture::RoundEnd()
{
    if ( sn_GetNetState() != nCLIENT || !s_asked )
        return;
    double const now = tSysTimeFloat();
    for ( Local & l : s_locals )
        if ( l.player )
            Flush( l, now, true );
}

#else

void gViewCapture::Frame() {}
void gViewCapture::RoundEnd() {}

#endif
