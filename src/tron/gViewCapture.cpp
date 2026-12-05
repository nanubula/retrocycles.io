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
#ifdef __EMSCRIPTEN__
#include "uKeyCodes.h"
#else
#include "rSDL.h"
#endif

#include <array>
#include <vector>

static_assert( gRecord::ViewKey_Count == 17 && gRecord::ViewKey_GlanceLeft == 3 && gRecord::ViewKey_MoveDown == 16, "eCamera::Act's key order" );
static_assert( gRecord::ViewSetting_Count == eCamera::kOwnSettings && gRecord::ViewSetting_StartCamera == 27 && gRecord::ViewSetting_LagOMeter == 31, "eCamera::OwnSetting's order" );

namespace
{
void HandleRequest( nMessage & m );
void HandleReport( nMessage & ) {}

nDescriptor s_reportDescriptor( gVIEW_REPORT_DESCRIPTOR, &HandleReport, "camera_report" );
nDescriptor s_requestDescriptor( gVIEW_REQUEST_DESCRIPTOR, &HandleRequest, "camera_request" );

//! the keys bound to each turn, brake and glance action (gRecord::ViewAction) of one player, in keymap order: a binding's slot is
//! its place here
typedef std::array< std::vector< int >, gRecord::ViewAction_Count > Bindings;

struct Local
{
    gView::Collector room;          //!< for the room, after its request
    gView::PoseFilter recording;    //!< for the client's own recording
    bool alive = false;             //!< the player's own cycle lived at the last frame
    uint16_t player = 0;            //!< its network id then
    Bindings bindings;              //!< the bindings the room has (with bindingsSent)
    bool bindingsSent = false;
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

//! the action of a binding (gRecord::ViewAction), -1 for any other
int ActionOf( uAction const * act )
{
    if ( !act )
        return -1;
    tString const & name = act->internalName;
    return name == "CYCLE_TURN_LEFT" ? gRecord::ViewAction_TurnLeft : name == "CYCLE_TURN_RIGHT" ? gRecord::ViewAction_TurnRight :
           name == "CYCLE_BRAKE" ? gRecord::ViewAction_Brake : name == "CYCLE_BRAKE_TOGGLE" ? gRecord::ViewAction_BrakeToggle :
           name == "GLANCE_FORWARD" ? gRecord::ViewAction_GlanceForward : name == "GLANCE_BACK" ? gRecord::ViewAction_GlanceBack :
           name == "GLANCE_RIGHT" ? gRecord::ViewAction_GlanceRight : name == "GLANCE_LEFT" ? gRecord::ViewAction_GlanceLeft : -1;
}

//! the turn, brake and glance bindings of local player slot
void BindingsOf( int slot, Bindings & out )
{
    for ( std::vector< int > & keys : out )
        keys.clear();
    for ( int sym = 0; sym < SDLK_NEWLAST; ++sym )
    {
        uBind * const bind = keymap[ sym ];
        int const action = bind ? ActionOf( bind->act ) : -1;
        if ( action >= 0 && bind->CheckPlayer( slot + 1 ) && out[ action ].size() < size_t( gView::kMaxSlots ) )
            out[ action ].push_back( sym );
    }
}

int DeviceOf( int sym )
{
    return sym > SDLK_LAST && sym < SDLK_NEWLAST ? gRecord::ViewDevice_Mouse : gRecord::ViewDevice_Keyboard;
}

//! rKeyOrigin.h's numbers as the record's trust
int TrustOf( int origin )
{
    switch ( origin )
    {
    case 0: return gRecord::ViewTrust_Hardware;
    case 1: return gRecord::ViewTrust_Injected;
    case 2: return gRecord::ViewTrust_Other;
    default: return gRecord::ViewTrust_Unknown;
    }
}

//! the physical key of a key binding (USB HID usage); -1 if not known
int UsageOf( int sym )
{
#ifdef __EMSCRIPTEN__
    // the page's keymap numbers are the physical keys' already (uKeyCodes.h)
    return gView::UsageOfCode( su_KeyCodeFromSym( sym ) );
#elif SDL_VERSION_ATLEAST(2,0,0)
    return sr_ScancodeFromKeysym( sym );
#else
    (void)sym;
    return -1;
#endif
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
    {
        l.room.SetRequest( r );
        // a new request: the bindings go again
        l.bindingsSent = false;
    }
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
        l.bindingsSent = false;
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

//! an input view of a command of this action, with the binding behind it (su_ActiveKeySym) if it is one of the action's
void AddInput( int slot, ePlayer const * config, int action, bool down, bool taken )
{
    Local & l = s_locals[ slot ];
    if ( !l.room.InputsWanted() )
        return;
    gRecord::View v = Stamped( config, gRecord::ViewKind_Input );
    v.action = uint8_t( action );
    v.down = down ? 1 : 0;
    v.taken = taken ? 1 : 0;
    v.slot = gRecord::kNoSlot;
    int const sym = su_ActiveKeySym();
    if ( sym >= 0 && sym < SDLK_NEWLAST && keymap[ sym ] && ActionOf( keymap[ sym ]->act ) == action )
    {
        Bindings now;
        BindingsOf( slot, now );
        std::vector< int > const & keys = now[ action ];
        for ( size_t k = 0; k < keys.size(); ++k )
            if ( keys[ k ] == sym )
                v.slot = uint8_t( k );
        v.device = uint8_t( DeviceOf( sym ) );
        v.trust = uint8_t( TrustOf( su_ActiveKeyOrigin() ) );
        double const age = su_KeyEventAge();
        if ( age >= 0 )
        {
            v.t = float( v.t - age );
            v.eventClock = 1;
        }
    }
    l.room.Add( v );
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
        // a glance: also an input view, with its binding (version 2 only), beside the key view below
        int const slot = Slot( player );
        if ( s_asked && slot >= 0 && key >= gRecord::ViewKey_GlanceForward && key <= gRecord::ViewKey_GlanceLeft )
            AddInput( slot, player, gRecord::ViewAction_GlanceForward + key, down, true );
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

//! all the turn and brake bindings, when the room has none of this life yet or they changed
void SendBindings( int slot, ePlayer const * config, bool newLife )
{
    Local & l = s_locals[ slot ];
    if ( !l.room.InputsWanted() )
        return;
    Bindings now;
    BindingsOf( slot, now );
    if ( l.bindingsSent && !newLife && now == l.bindings )
        return;
    l.bindings = now;
    l.bindingsSent = true;
    for ( int action = 0; action < gRecord::ViewAction_Count; ++action )
    {
        std::vector< int > const & keys = now[ action ];
        if ( keys.empty() )
        {
            gRecord::View v = Stamped( config, gRecord::ViewKind_Binding );
            v.action = uint8_t( action );
            v.slot = gRecord::kNoSlot;
            l.room.Add( v );
            continue;
        }
        for ( size_t i = 0; i < keys.size(); ++i )
        {
            gRecord::View v = Stamped( config, gRecord::ViewKind_Binding );
            v.action = uint8_t( action );
            v.slot = uint8_t( i );
            v.slots = uint8_t( keys.size() );
            v.device = uint8_t( DeviceOf( keys[ i ] ) );
            if ( v.device == gRecord::ViewDevice_Keyboard )
                gView::KeyPlace( UsageOf( keys[ i ] ), v.row, v.col );
            else
            {
                // mouse buttons 0-6, then the axes x+ x- y+ y- z+ z- as 7-12
                int const sym = keys[ i ];
                v.row = uint8_t( sym >= SDLK_MOUSE_BUTTON_1 ? sym - SDLK_MOUSE_BUTTON_1 : sym - SDLK_MOUSE_X_PLUS + MOUSE_BUTTONS );
            }
            l.room.Add( v );
        }
    }
}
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
            SendBindings( i, config, !l.alive );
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

void gViewCapture::Input( ePlayerNetID const * player, int action, bool down, bool taken )
{
    if ( sn_GetNetState() != nCLIENT || !s_asked || !player || action < 0 || action > gRecord::ViewAction_BrakeToggle )
        return;
    for ( int i = 0; i < MAX_PLAYERS; ++i )
    {
        ePlayer const * config = ePlayer::PlayerConfig( i );
        if ( !config || static_cast< ePlayerNetID const * >( config->netPlayer ) != player )
            continue;
        AddInput( i, config, action, down, taken );
        return;
    }
}

#else

void gViewCapture::Frame() {}
void gViewCapture::RoundEnd() {}
void gViewCapture::Input( ePlayerNetID const *, int, bool, bool ) {}

#endif
