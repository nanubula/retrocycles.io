/*

*************************************************************************

ArmageTron -- Just another Tron Lightcycle Game in 3D.
Copyright (C) 2000  Manuel Moos (manuel@moosnet.de)

**************************************************************************

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU Geeneral Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
  
***************************************************************************

*/

#include "rSDL.h"

#include "eSensor.h"
#include "eCamera.h"
#include "eSound.h"
#include "rScreen.h"
#include "eGameObject.h"
#include "uInputQueue.h"
//#include "eTess.h"
#include "eTimer.h"
#include "tConfiguration.h"
#include "rSysdep.h"
#include "tConsole.h"
#include "ePlayer.h"
#include "eAdvWall.h"
#include "nConfig.h"
#include "eFloor.h"
#include "eGrid.h"
#include "eDebugLine.h"
#include "tMath.h"
#include "eNetGameObject.h"
#include "nObserver.h"
#include <cmath>
#include <cstdlib>
#include <string>

// camera visibility settings
static REAL se_hitCacheSpeed = 1; // the speed the hit cache for external visibility targets recovers from hits

static REAL se_visibilityWallDistance = .5f; // the distance the visibility targets keep from walls

static REAL se_visibilitySpeed = 40; // speed with wich the visibility targets is brought into view
static REAL se_visibilityExtension = 1; // distance (measured in seconds, gets multiplied by speed) of the visibility targets from the watched object
static REAL se_visibilitySidewaysSkew = .5; // extra forward component of the sideways visibility targets
static bool se_visibilityLowerWall = true; // flag indicating whether walls should be lowerd when they block the view
static bool se_visibilityLowerWallSmart = false; // same specially for the smart camera

static tSettingItem<REAL> se_viscs("CAMERA_VISIBILITY_RECOVERY_SPEED", se_hitCacheSpeed );

// a room may forbid 0.4's HUD camera: this client has no such camera, so it keeps the value it is sent, with no
// warning, and changes nothing with it
static bool se_forbidHudCamera = true;
static nSettingItem<bool> se_forbidHudCameraConf("FORBID_HUD_CAMERA", se_forbidHudCamera);
static tSettingItem<REAL> se_viswd("CAMERA_VISIBILITY_WALL_DISTANCE", se_visibilityWallDistance );
static tSettingItem<REAL> se_viss("CAMERA_VISIBILITY_CLIP_SPEED", se_visibilitySpeed );
static tSettingItem<REAL> se_vise("CAMERA_VISIBILITY_EXTENSION", se_visibilityExtension );
static tSettingItem<REAL> se_vissk("CAMERA_VISIBILITY_SIDESKEW", se_visibilitySidewaysSkew );
static tSettingItem<bool> se_vislw("CAMERA_VISIBILITY_LOWER_WALL", se_visibilityLowerWall );
static tSettingItem<bool> se_vislws("CAMERA_VISIBILITY_LOWER_WALL_SMART", se_visibilityLowerWallSmart );

//static bool se_customGlance = true; // use the custom camera settings for glancing in the smart camera
//static tSettingItem<bool> se_cg("CAMERA_SMART_GLANCE_CUSTOM", se_customGlance );

// allow cameras [player independent; gets transferred over the network]
static bool forbid_camera[CAMERA_COUNT];

class eInitForbidCamera
{
public:
    eInitForbidCamera()
    {
        // allow all cameras
        for ( int i = CAMERA_COUNT-1; i>=0; --i )
        {
            forbid_camera[i] = false;
        }

        // except the server custom camera
        forbid_camera[ CAMERA_SERVER_CUSTOM ] = true;
    }
};
static eInitForbidCamera se_initForbid;

// forbid smart camerea
static nSettingItem<bool> a_s
("CAMERA_FORBID_SMART",
 forbid_camera[CAMERA_SMART]);

// forbid internal camerea
static nSettingItem<bool> a_i
("CAMERA_FORBID_IN",
 forbid_camera[CAMERA_IN]);

// forbid mer camera
static nSettingItem<bool> cafmer("CAMERA_FORBID_MER", forbid_camera[CAMERA_MER]);

// forbid custom camerea
static nSettingItem<bool> a_c
("CAMERA_FORBID_CUSTOM",
 forbid_camera[CAMERA_CUSTOM]);

// forbid custom camerea
static nSettingItem<bool> a_sc
("CAMERA_FORBID_SERVER_CUSTOM",
 forbid_camera[CAMERA_SERVER_CUSTOM]);

// forbid free camerea
static nSettingItem<bool> a_f
("CAMERA_FORBID_FREE",
 forbid_camera[CAMERA_FREE]);

// forbid fixed ext. camerea
static nSettingItem<bool> a_fe
("CAMERA_FORBID_FOLLOW",
 forbid_camera[CAMERA_FOLLOW]);



// override custom glance settings with server glance settings
static bool se_overrideCustom=false;
static nSettingItem<bool> a_ocg
("CAMERA_OVERRIDE_CUSTOM_GLANCE",
 se_overrideCustom);

// override custom glance settings with server glance settings when using the server custom camera
static bool se_overrideCustomServerCustom=false;
static nSettingItem<bool> a_ocgs
("CAMERA_OVERRIDE_CUSTOM_GLANCE_SERVER_CUSTOM",
 se_overrideCustomServerCustom);

// forbid custom glancing alltogether
static bool se_forbidCustomGlance=false;
static nSettingItem<bool> a_fcg
("CAMERA_FORBID_CUSTOM_GLANCE",
 se_forbidCustomGlance);

// the server can turn off the 0.4 HUD's map (cockpit/cMap.cpp), as for 0.4 clients
bool stc_forbidHudMap = false;
static nSettingItem<bool> fcs("FORBID_HUD_MAP", stc_forbidHudMap);

#ifndef DEDICATED
#include "rGL.h"
#endif

static REAL lastTime=0;
static const REAL rimDistance = 0.01f;
static const REAL rimDistanceHeight = 0.1f;

REAL se_cameraRise=0;
REAL se_cameraZ=10;

REAL eCamera::nearFloor = 0;
static eCamera::AfterWorld se_afterWorld[4] = { 0, 0, 0, 0 };
void eCamera::AddAfterWorld( AfterWorld step )
{
    for ( int i = 0; i < 4; ++i )
        if ( se_afterWorld[i] == step )
            return;
    for ( int i = 0; i < 4; ++i )
        if ( !se_afterWorld[i] )
        {
            se_afterWorld[i] = step;
            return;
        }
}

// List<eCamera> se_cameras;

uActionCamera eCamera::se_moveBack("MOVE_BACK",
                                   -10,
                                   uAction::uINPUT_ANALOG);

uActionCamera eCamera::se_moveForward("MOVE_FORWARD",
                                      -20,
                                      uAction::uINPUT_ANALOG);

uActionCamera eCamera::se_moveDown("MOVE_DOWN",
                                   -30,
                                   uAction::uINPUT_ANALOG);

uActionCamera eCamera::se_moveUp("MOVE_UP",
                                 -40,
                                 uAction::uINPUT_ANALOG);


uActionCamera eCamera::se_moveRight("MOVE_RIGHT",
                                    -50,
                                    uAction::uINPUT_ANALOG);

uActionCamera eCamera::se_moveLeft("MOVE_LEFT",
                                   -60,
                                   uAction::uINPUT_ANALOG);

uActionCamera eCamera::se_zoomOut("ZOOM_OUT",
                                  -70,
                                  uAction::uINPUT_ANALOG);

uActionCamera eCamera::se_zoomIn("ZOOM_IN",
                                 -80,
                                 uAction::uINPUT_ANALOG);


uActionCamera eCamera::se_glanceForward("GLANCE_FORWARD",-85);

uActionCamera eCamera::se_glanceBack("GLANCE_BACK",-90);

uActionCamera eCamera::se_glanceRight("GLANCE_RIGHT",-100);

uActionCamera eCamera::se_glanceLeft("GLANCE_LEFT",-110);

uActionCamera eCamera::se_lookDown("BANK_DOWN",
                                   -120,
                                   uAction::uINPUT_ANALOG);

uActionCamera eCamera::se_lookUp("BANK_UP",
                                 -130,
                                 uAction::uINPUT_ANALOG);

uActionCamera eCamera::se_lookRight("LOOK_RIGHT",
                                    -140,
                                    uAction::uINPUT_ANALOG);

uActionCamera eCamera::se_lookLeft("LOOK_LEFT",
                                   -150,
                                   uAction::uINPUT_ANALOG);


uActionCamera eCamera::se_switchView("SWITCH_VIEW", -160);

uActionTooltip eCamera::se_glanceBackTooltip( eCamera::se_glanceBack, 1 );
uActionTooltip eCamera::se_glanceForwardTooltip( eCamera::se_glanceForward, 1 );
uActionTooltip eCamera::se_glanceRightTooltip( eCamera::se_glanceRight, 1 );
uActionTooltip eCamera::se_glanceLeftTooltip( eCamera::se_glanceLeft, 1 );
uActionTooltip eCamera::se_switchViewTooltip( eCamera::se_switchView, 1 );


static REAL s_startFollowX = -30, s_startFollowY = -30, s_startFollowZ = 80;
static REAL s_startSmartX = 10, s_startSmartY = 30, s_startSmartZ = 2;
static REAL s_startFreeX =  10, s_startFreeY = -70, s_startFreeZ = 100;

static tSettingItem<REAL> s_foX("CAMERA_FOLLOW_START_X", s_startFollowX);
static tSettingItem<REAL> s_smX("CAMERA_SMART_START_X", s_startSmartX);
static tSettingItem<REAL> s_frX("CAMERA_FREE_START_X", s_startFreeX);

static tSettingItem<REAL> s_foY("CAMERA_FOLLOW_START_Y", s_startFollowY);
static tSettingItem<REAL> s_smY("CAMERA_SMART_START_Y", s_startSmartY);
static tSettingItem<REAL> s_frY("CAMERA_FREE_START_Y", s_startFreeY);

static tSettingItem<REAL> s_foZ("CAMERA_FOLLOW_START_Z", s_startFollowZ);
static tSettingItem<REAL> s_smZ("CAMERA_SMART_START_Z", s_startSmartZ);
static tSettingItem<REAL> s_frZ("CAMERA_FREE_START_Z", s_startFreeZ);

// the free camera's start turn (degrees, relative to looking at the watched cycle) and pitch (0: it looks at the cycle)
static REAL s_startFreeRotate = 0, s_startFreePitch = 0;
static tSettingItem<REAL> s_frR("CAMERA_FREE_START_ROTATE", s_startFreeRotate);
static tSettingItem<REAL> s_frP("CAMERA_FREE_START_PITCH", s_startFreePitch);

// mercam configuration
static REAL mercamxydist = 20;
static REAL mercamz = 16;

static tSettingItem<REAL> s_mercamxydist("CAMERA_MER_XYDIST",mercamxydist);
static tSettingItem<REAL> s_mercamz("CAMERA_MER_Z",mercamz);

// glancing configuration of 0.4. CAMERA_GLANCE_MODE -1 (the default) keeps this game's own glance (CAMERA_GLANCE_SNAP,
// CAMERA_GLANCE_FORWARD_SNAP, CAMERA_GLANCE_HOLD, CAMERA_GLANCE_TAKEOVER and the custom glance camera); 0, 1 and 2 are 0.4's
// ways to turn the camera to a glance, and any higher number turns it at once. The other settings here apply to 0.4's glance
// only. They are all saved in user.cfg (the Settings page sets them); no stock .cfg file sets them at the start.
static int glanceMode = -1;
static REAL glanceAngularVelocity = 4*M_PI; //!< angular velocity if target direction perpendicular to current one
static bool se_glanceReturn = true;     // if true, releasing glance keys automatically glances forward
static bool se_glanceStacking = false;  // if true, subsequent glances stack: pressing left twice quickly glances back etc.
static REAL se_glanceReturnStop = 0.99; // cosine of the angle between driving direction and glance direction the return glance will automatically stop and return control to the regular camera logic for all but the smart camera
static REAL se_glanceReturnStopSmart = 0; // same for the smart camera
static REAL const se_glanceSnap04 = -.5; // if the cosine the angle between glance target and current glance is smaller than this, the glance snaps instantly to the target (0.4's default of its CAMERA_GLANCE_SNAP)
static REAL glanceAngularVelocityBonus = 12.; //!< factor to glanceAngularVelocity for glances larger than M_PI_2
static REAL smartcamGlancingBack = 20;
static REAL smartcamGlancingHeight = 10;

static tConfItem<int>  s_glanceMode("CAMERA_GLANCE_MODE",glanceMode);
static tConfItem<REAL> s_glanceRotSpeed("CAMERA_GLANCE_ANGULAR_VELOCITY",glanceAngularVelocity);
static tConfItem<bool>  s_glanceReturn("CAMERA_GLANCE_RETURN",se_glanceReturn);

// the custom and in-cycle cameras turn to the cycle model's heading (0.2.9, 0.4) instead of the driving direction
static bool se_followModelTurn = false;
static tConfItem<bool> se_followModelTurnConf( "CAMERA_FOLLOW_MODEL_TURN", se_followModelTurn );
static tConfItem<REAL>  s_glanceReturnStop("CAMERA_GLANCE_RETURN_STOP",se_glanceReturnStop);
static tConfItem<REAL>  s_glanceReturnStopSmart("CAMERA_GLANCE_RETURN_STOP_SMART",se_glanceReturnStopSmart);
static tConfItem<bool>  s_glanceStacking("CAMERA_GLANCE_STACKING",se_glanceStacking);
static tConfItem<REAL> s_glanceRotSpeedBonus("CAMERA_GLANCE_ANGULAR_VELOCITY_BONUS",glanceAngularVelocityBonus);
static tConfItem<REAL> s_smartcamGlanceBack("CAMERA_SMART_GLANCING_BACK",smartcamGlancingBack);
static tConfItem<REAL> s_smartcamGlanceHeight("CAMERA_SMART_GLANCING_HEIGHT",smartcamGlancingHeight);

// 3D: the distance between the camera's two eyes (0: one picture) and the colours each eye draws (bits: red 1, green 2, blue 4)
static float se_cameraEyeDistance = 0; // .1 to .5 appear to be good values
static tSettingItem<float> secced("CAMERA_EYE_DISTANCE", se_cameraEyeDistance);

static int se_cameraEye1Color = 1; // 001b (bgR)
static tSettingItem<int> sece1ca("CAMERA_EYE_1_COLOR", se_cameraEye1Color);
static tSettingItem<int> sece1cb("CAMERA_EYE_1_COLOUR", se_cameraEye1Color);

static int se_cameraEye2Color = 6; // 110b (BGr)
static tSettingItem<int> sece2ca("CAMERA_EYE_2_COLOR", se_cameraEye2Color);
static tSettingItem<int> sece2cb("CAMERA_EYE_2_COLOUR", se_cameraEye2Color);

// custom camera displacement
static REAL s_customBack = 30, s_customRise = 20, s_customBackSpeed = 0, s_customRiseSpeed = 0 , s_customPitch = -.7, s_customZoom = 0.5, s_customTurnSpeed=40, s_customTurnSpeed180 = 2;
static REAL s_glanceBack = 30, s_glanceRise = 20, s_glanceBackSpeed = 0, s_glanceRiseSpeed = 0 , s_glancePitch = -.7;
static REAL s_serverCustomBack = 30, s_serverCustomRise = 20, s_serverCustomBackSpeed = 0, s_serverCustomRiseSpeed = 0, s_serverCustomPitch = -.7, s_serverCustomTurnSpeed=-1, s_serverCustomTurnSpeed180 = 2;
static REAL s_serverGlanceBack = 30, s_serverGlanceRise = 20, s_serverGlanceBackSpeed = 0, s_serverGlanceRiseSpeed = 0, s_serverGlancePitch = -.7;

// a replay's camera: one fixed custom camera, the same on every screen (the stock one of
// config/settings_visual.cfg), the glance the same; the player's own camera settings stay as they are and
// apply in the player's own games
static REAL const s_replayBack = 6, s_replayRise = 4, s_replayBackSpeed = .5, s_replayRiseSpeed = .4, s_replayPitch = -.58;
static REAL const s_replayTurnSpeed = 4, s_replayTurnSpeed180 = 4, s_replayFov = 90;

// a replay's player's view (eCamera::ReplayOwnSettings): the game's cameras take the player's own settings, not the
// replay's stock ones
static bool se_replayOwn = false;
static REAL se_replayOwnFov = 90;
static int se_replayOwnFovVersion = 0;

//! the replay's stock camera settings apply (not in a game, and not in a player's view)
static bool ReplayStock()
{
    return se_replayMode && !se_replayOwn;
}

// a replay's camera as one viewer wants it (REPLAY_CAMERA_VIEW, set by the page): the viewer's own camera settings
// ("Use my own camera") or the copy a clip keeps of its maker's (web/page/src/platform/clipsModel.ts ClipView).
// Entries "<key>=<number>" split by ";"; a key left out keeps the replay's stock value, "" is the stock camera.
// The camera's mode is the page's choice (gReplay::Camera); never saved
namespace
{
struct ReplayView
{
    REAL back = s_replayBack, rise = s_replayRise, backSpeed = s_replayBackSpeed, riseSpeed = s_replayRiseSpeed;
    REAL pitch = s_replayPitch, zoom = -1, turn = s_replayTurnSpeed, turn180 = s_replayTurnSpeed180;
    REAL glanceBack = s_replayBack, glanceRise = s_replayRise, glanceBackSpeed = s_replayBackSpeed;
    REAL glanceRiseSpeed = s_replayRiseSpeed, glancePitch = s_replayPitch, fov = s_replayFov, inTurn = -1;
};

class eReplayViewConf: public tConfItemLine
{
public:
    eReplayViewConf( char const * title, tString & s ): tConfItemBase( title ), tConfItemLine( title, s ) {}
    bool Save() override { return false; }
};
tString se_replayViewText;
eReplayViewConf se_replayViewConf( "REPLAY_CAMERA_VIEW", se_replayViewText );

std::string se_replayViewParsed;
ReplayView se_replayView;
int se_replayViewVersion = 0;   // one up at each change: the cameras take the new field of view once
int se_replayFovVersion = -1;   // the version whose field of view the viewer's camera has

REAL ReplayValue( REAL v, REAL low, REAL high, REAL stock )
{
    return std::isfinite( v ) ? ( v < low ? low : v > high ? high : v ) : stock;
}

//! the view as REPLAY_CAMERA_VIEW says now (read again when it changes)
ReplayView const & ReplayViewNow()
{
    std::string const text( static_cast< char const * >( se_replayViewText ) );
    if ( text == se_replayViewParsed )
        return se_replayView;
    se_replayViewParsed = text;
    se_replayViewVersion++;
    ReplayView v;
    // the ranges are wider than the page's (the Camera tab's sliders): a sane camera, whatever the text says
    struct Key { char const * name; REAL ReplayView::* value; REAL low, high; };
    static Key const keys[] = {
        { "back", &ReplayView::back, 0, 1000 }, { "rise", &ReplayView::rise, -100, 1000 },
        { "back_speed", &ReplayView::backSpeed, 0, 10 }, { "rise_speed", &ReplayView::riseSpeed, -10, 10 },
        { "pitch", &ReplayView::pitch, -100, 100 }, { "zoom", &ReplayView::zoom, 0, 10 },
        { "turn", &ReplayView::turn, 0, 1000 }, { "turn_180", &ReplayView::turn180, 0, 100 },
        { "glance_back", &ReplayView::glanceBack, 0, 1000 }, { "glance_rise", &ReplayView::glanceRise, -100, 1000 },
        { "glance_back_speed", &ReplayView::glanceBackSpeed, 0, 10 }, { "glance_rise_speed", &ReplayView::glanceRiseSpeed, -10, 10 },
        { "glance_pitch", &ReplayView::glancePitch, -100, 100 }, { "fov", &ReplayView::fov, 30, 160 },
        { "in_turn", &ReplayView::inTurn, 0, 1000 } };
    size_t at = 0;
    while ( at < text.size() )
    {
        size_t end = text.find( ';', at );
        if ( end == std::string::npos )
            end = text.size();
        std::string const entry = text.substr( at, end - at );
        at = end + 1;
        size_t const eq = entry.find( '=' );
        if ( eq == std::string::npos )
            continue;
        std::string const name = entry.substr( 0, eq );
        char * rest = 0;
        double const number = std::strtod( entry.c_str() + eq + 1, &rest );
        if ( rest == entry.c_str() + eq + 1 )
            continue;
        for ( Key const & k : keys )
            if ( name == k.name )
                v.*k.value = ReplayValue( REAL( number ), k.low, k.high, v.*k.value );
    }
    se_replayView = v;
    return se_replayView;
}
}

REAL eCamera::ReplayStockFov()
{
    return s_replayFov;
}


static tSettingItem<REAL> s_iBack("CAMERA_CUSTOM_BACK", s_customBack);
static tSettingItem<REAL> s_iRise("CAMERA_CUSTOM_RISE", s_customRise);
static tSettingItem<REAL> s_iBackSpeed("CAMERA_CUSTOM_BACK_FROMSPEED", s_customBackSpeed);
static tSettingItem<REAL> s_iRiseSpeed("CAMERA_CUSTOM_RISE_FROMSPEED", s_customRiseSpeed);
static tSettingItem<REAL> s_iPitch("CAMERA_CUSTOM_PITCH", s_customPitch);
static tSettingItem<REAL> s_iZoom("CAMERA_CUSTOM_ZOOM", s_customZoom);
static tSettingItem<REAL> s_iCustomTurnSpeed("CAMERA_CUSTOM_TURN_SPEED", s_customTurnSpeed);
static tSettingItem<REAL> s_iCustomTurnSpeed180("CAMERA_CUSTOM_TURN_SPEED_180", s_customTurnSpeed180);

static tSettingItem<REAL> s_iGBack("CAMERA_GLANCE_BACK", s_glanceBack);
static tSettingItem<REAL> s_iGRise("CAMERA_GLANCE_RISE", s_glanceRise);
static tSettingItem<REAL> s_iGBackSpeed("CAMERA_GLANCE_BACK_FROMSPEED", s_glanceBackSpeed);
static tSettingItem<REAL> s_iGRiseSpeed("CAMERA_GLANCE_RISE_FROMSPEED", s_glanceRiseSpeed);
static tSettingItem<REAL> s_iGPitch("CAMERA_GLANCE_PITCH", s_glancePitch);

static nSettingItem<REAL> s_iSBack("CAMERA_SERVER_CUSTOM_BACK", s_serverCustomBack);
static nSettingItem<REAL> s_iSRise("CAMERA_SERVER_CUSTOM_RISE", s_serverCustomRise);
static nSettingItem<REAL> s_iSBackSpeed("CAMERA_SERVER_CUSTOM_BACK_FROMSPEED", s_serverCustomBackSpeed);
static nSettingItem<REAL> s_iSRiseSpeed("CAMERA_SERVER_CUSTOM_RISE_FROMSPEED", s_serverCustomRiseSpeed);
static nSettingItem<REAL> s_iSPitch("CAMERA_SERVER_CUSTOM_PITCH", s_serverCustomPitch);
static nSettingItem<REAL> s_iSCustomTurnSpeed("CAMERA_SERVER_CUSTOM_TURN_SPEED", s_serverCustomTurnSpeed);
static nSettingItem<REAL> s_iSCustomTurnSpeed180("CAMERA_SERVER_CUSTOM_TURN_SPEED_180", s_serverCustomTurnSpeed180);

static nSettingItem<REAL> s_iSGBack("CAMERA_SERVER_GLANCE_BACK", s_serverGlanceBack);
static nSettingItem<REAL> s_iSGRise("CAMERA_SERVER_GLANCE_RISE", s_serverGlanceRise);
static nSettingItem<REAL> s_iSGBackSpeed("CAMERA_SERVER_GLANCE_BACK_FROMSPEED", s_serverGlanceBackSpeed);
static nSettingItem<REAL> s_iSGRiseSpeed("CAMERA_SERVER_GLANCE_RISE_FROMSPEED", s_serverGlanceRiseSpeed);
static nSettingItem<REAL> s_iSGPitch("CAMERA_SERVER_GLANCE_PITCH", s_serverGlancePitch);

static bool se_takeOverGlancing = true;
static tConfItem< bool > se_takeOverGlancingConf( "CAMERA_GLANCE_TAKEOVER", se_takeOverGlancing );

// turn speed of internal camera
static REAL s_inTurnSpeed=40;
static tSettingItem<REAL> s_iInTurnSpeed("CAMERA_IN_TURN_SPEED", s_inTurnSpeed);

bool eCamera::InterestingToWatch(eGameObject const *g){
    return g &&
           (g->Alive() ||
            (lastTime - g->deathTime<1));
}

// pointer holding the last player watched actively
static nObserverPtr< ePlayerNetID > se_watchedPlayer[ MAX_PLAYERS ];

// returns the player a camera last watched for modification
static nObserverPtr< ePlayerNetID > & se_GetWatchedPlayer( eCamera * cam )
{
    static nObserverPtr< ePlayerNetID > dummy;

    ePlayer const * localPlayer = cam->LocalPlayer();
    if ( !localPlayer )
        return dummy;

    return se_watchedPlayer[ localPlayer->ID() ];
}

// returns the last watched game object
static eGameObject * se_GetWatchedObject( eCamera * cam )
{
    ePlayerNetID const * player = se_GetWatchedPlayer( cam );
    if ( player )
        return player->Object();

    return NULL;
}

static void se_SetWatchedObject( eCamera * cam, eGameObject * obj )
{
    nObserverPtr< ePlayerNetID > & player = se_GetWatchedPlayer( cam );

    // switch the favorite player to watch if we switch away from him deliberately
    if ( !player || ( player->Object() && player->Object()->Alive() ) )
    {
        // determine the player that controls the object, a bit awkward...
        for ( int i = se_PlayerNetIDs.Len()-1; i>=0; --i )
        {
            ePlayerNetID * p = se_PlayerNetIDs(i);
            if ( p->Object() == obj )
                player = p;
        }
    }
}

void eCamera::MyInit(){
    if (localPlayer){
        mode=localPlayer->startCamera;
        if ( se_replayMode && se_replayOwn )
            fov = se_replayOwnFov;
        else if ( se_replayMode )
        {
            fov = ReplayViewNow().fov;
            se_replayFovVersion = se_replayViewVersion;
        }
        else
            fov = localPlayer->startFOV;
    }

    // find center: the object our player controls
    if (bool(netPlayer) && !center)
    {
        center = netPlayer->Object();
    }
    else if ( grid->gameObjectsInteresting.Len() > 0 )
    {
        // or an arbitrary game object
        center = grid->gameObjectsInteresting[0];
    }

    // switch away from forbidden camera mode
    if (forbid_camera[mode] && bool(netPlayer) && netPlayer->Object()==Center())
        SwitchView();

    PlaceBehindCenter();
    lastrendertime=se_GameTime();
    grid->cameras.Add(this,id);
    for(int i = hitCacheSize-1; i>=0; --i)
        hitCache_[i] = 1;

    lastSwitch=-100;
}

// where a new camera starts: at its center, set back as its mode wants (MyInit; a replay's follow camera after a
// jump, which keeps its offset from where its center was otherwise)
void eCamera::PlaceBehindCenter()
{
    centerPos=eCoord(100,100);
    centerSpeedSmooth=0;
    if ( Center() )
    {
        centerPos = Center()->PredictPosition();
        centerSpeedSmooth = Center()->Speed();
    }

    pos=CenterPos();
    dir=CenterDir();
    glanceDir_ = eCoord(1,0);
    centerPosSmooth=pos;
    centerDirLast=centerDirSmooth=dir;
    lastPos=pos;
    zNear=0.1f;
    //  foot=tNEW(eGameObject)(pos,dir,0);
    distance=0;
    //  se_ResetVisibles(id);
    smoothTurning=turning=0;
    centerPosLast=centerPosRawLast_=CenterPos();
    userCameraControl=0;
    centerIncam=1;
    smartcamSkewSmooth=0;
    smartcamIncamSmooth=1;
    smartcamFrontSmooth=0;

    switch (mode){
    case CAMERA_CUSTOM:
    case CAMERA_SERVER_CUSTOM:
    case CAMERA_IN:
        z=10;
        rise=0;
        break;
    case CAMERA_FOLLOW:
        pos=pos+dir.Turn(eCoord(s_startFollowX,s_startFollowY)) ;
        z=s_startFollowZ;
        break;
    case CAMERA_SMART:
        pos=pos+dir.Turn(eCoord(s_startSmartX,s_startSmartY)) ;
        z=s_startSmartZ;
        break;
    case CAMERA_FREE:
        pos=pos+dir.Turn(eCoord(s_startFreeX,s_startFreeY)) ;
        z=s_startFreeZ;
        break;
    case CAMERA_MER:
        pos=pos-dir*mercamxydist;
        z=CenterZ();
        rise=0;
        break;
    default:
        break;
    }

    if ( mode != CAMERA_IN && mode != CAMERA_CUSTOM && mode != CAMERA_SERVER_CUSTOM ){
        dir=CenterPos()-pos;
        REAL dist=REAL(sqrt(dir.NormSquared()));
        if (dist<.001) dist=1;
        dir=dir*(1/dist);
        rise=(CenterZ()-z)/dist;
    }

    // modify rotation and pitch
    if( mode == CAMERA_FREE )
    {
        if( s_startFreePitch != 0 )
        {
            rise = s_startFreePitch;
        }
        REAL rot = s_startFreeRotate*M_PI/180;
        dir = dir.Turn( cosf(rot), sinf(rot) );
    }

    glanceRequests_.clear();
    glanceReturning_ = false;
    glanceModeSeen_ = glanceMode;
    SoundOwnUpdate();

    glancingForward=glancingBack=glancingLeft=glancingRight=false;
    glancingLast = false;
    returnGlanceRequest = false;
    glanceDirAbs = glanceDirLast = dir;
    smartGlanceReturn = false;
    smartGlanceOffset = eCoord(1,0);
    takenOverDrive_ = false;
    glanceSmooth=glanceSmoothAbs=0;
}

const ePlayerNetID* eCamera::Player() const { return netPlayer; }
const ePlayer* eCamera::LocalPlayer() const { return localPlayer; }

eCamera::eCamera(eGrid *g, rViewport *view,ePlayerNetID *p,
                 ePlayer *lp,eCamMode m)
        :id(-1),grid(g),netPlayer(p),localPlayer(lp),
        // centerID(0),
        mode(m),pos(0,0),dir(1,0),top(0,0),
vp(view), glanceReturning_(false){
    for ( float & said : viewSettingsSaid_ )
        said = 1e30f;
    /*
      if (p->pID>=0)
      localPlayer=playerConfig[p->pID];
    */
    MyInit();
}




eCamera::~eCamera(){
    eSoundLocker locker;
    //  int ID=id;
    //  tDESTROY(foot);
    //  se_cameras.Remove(this,id);
    //  se_ResetVisibles(se_cameras.Len());
    //  if (ID!=se_cameras.Len()) se_ResetVisibles(ID);

    grid->cameras.Remove(this, id);

    tCHECK_DEST;
}


//static eGameObject *dummy=NULL;

eGameObject * eCamera::Center() const{
    return center;
}

void eCamera::SwitchView(){
    zNear = 0.01f;

    int count=CAMERA_COUNT * 2;

    userCameraControl = 0;

    //  eCamMode pre=mode;

    bool imp=true,global_imp=true,both_imp=true;
    for (int i=CAMERA_COUNT-1;i>=0;i--){
        if (!localPlayer || localPlayer->allowCam[i])
            imp=false;
        if (!forbid_camera[i] || !netPlayer || netPlayer->Object()!=Center())
            global_imp=false;
        if ((!forbid_camera[i] || !netPlayer || netPlayer->Object()!=Center())
                && (!localPlayer || localPlayer->allowCam[i]))
            both_imp=false;
    }

    if (imp) con << "impossible to meet your needs.\n";
    if (global_imp) con << "impossible to meet global needs.\n";
    if (both_imp) con << "impossible to meet both needs.\n";

    if (both_imp && !global_imp)
        imp=true;

    do{
        // rotate the mode
        int m = mode;
        m--;
        if ( m == CAMERA_SMART_IN )
            m = CAMERA_SERVER_CUSTOM;
        if ( m<0 )
            m = CAMERA_MER;
        mode = static_cast< eCamMode >( m );

        count--;
    }
    while ((!imp && count > CAMERA_COUNT && localPlayer && !localPlayer->allowCam[mode])
            || (count >0 && !global_imp && forbid_camera[mode] &&
                (bool( netPlayer ) && netPlayer->Object()==Center())));

    if ( mode == CAMERA_IN || mode == CAMERA_CUSTOM || mode == CAMERA_SERVER_CUSTOM )
        rise=0;

    // custom camera with turn speed 0: align it with the cycle once
    REAL const turnSpeedNow = ReplayStock() ? ReplayViewNow().turn : s_customTurnSpeed;
    if( ( mode == CAMERA_CUSTOM && turnSpeedNow <= 0 ) || ( mode == CAMERA_SERVER_CUSTOM && s_serverCustomTurnSpeed <= 0 ) )
    {
        dir = CenterDir();
    }

    if(mode==CAMERA_SMART){
        smartcamIncamSmooth=1;
        z=z+1;
        pos=pos+dir.Turn(-1,.1);
    }
}

eCameraViewSink * eCamera::viewSink = 0;

bool eCamera::ViewWanted() const
{
    return viewSink && !se_replayMode && localPlayer && viewSink->Wanted( localPlayer );
}

void eCamera::ViewKey( int key, bool down )
{
    unsigned const bit = 1u << key;
    if ( bool( viewKeysHeld_ & bit ) == down )
        return;
    viewKeysHeld_ = down ? viewKeysHeld_ | bit : viewKeysHeld_ & ~bit;
    // the keys are followed also while nothing is wanted, so that the next press is seen
    if ( ViewWanted() )
        viewSink->Key( localPlayer, key, down );
}

void eCamera::ViewFrame( eCoord const & eye, eCoord const & look )
{
    if ( int( mode ) != viewModeSaid_ )
    {
        viewModeSaid_ = int( mode );
        viewSink->Mode( localPlayer, viewModeSaid_ );
    }
    // the settings in gRecord::ViewSetting's order: all of them first, then each change
    for ( int i = 0; i < kOwnSettings; ++i )
    {
        float const value = OwnSetting( i );
        if ( value != viewSettingsSaid_[ i ] )
        {
            viewSettingsSaid_[ i ] = value;
            viewSink->Setting( localPlayer, i, value );
        }
    }
    REAL const flat = sqrt( look.NormSquared() );
    viewSink->Pose( localPlayer, eye.x, eye.y, z, atan2( look.y, look.x ), atan2( rise, flat > 0 ? flat : 1 ), fov );
}

bool eCamera::Act(uActionCamera *Act,REAL x){
    GlanceModeCheck();
    // the player's camera keys, as gRecord::ViewKey numbers them
    if ( viewSink && !se_replayMode && localPlayer )
    {
        uActionCamera * const keys[] = { &se_glanceForward, &se_glanceBack, &se_glanceRight, &se_glanceLeft, &se_switchView, &se_zoomIn, &se_zoomOut,
                                         &se_lookLeft, &se_lookRight, &se_lookUp, &se_lookDown, &se_moveLeft, &se_moveRight, &se_moveForward,
                                         &se_moveBack, &se_moveUp, &se_moveDown };
        for ( int i = 0; i < int( sizeof( keys ) / sizeof( keys[0] ) ); ++i )
            if ( *keys[ i ] == *Act )
            {
                ViewKey( i, x > 0 );
                break;
            }
    }
    eCoord objdir=CenterCamDir();

    int turn=0;
    bool takeOverGlance = false;
    if (eGameObject::se_turnLeft==*reinterpret_cast<uActionPlayer *>(Act)){
        if (se_takeOverGlancing)
            takeOverGlance = glancingLeft || glancingBack;
        turn=-1;
    }
    if (eGameObject::se_turnRight==*reinterpret_cast<uActionPlayer *>(Act)){
        if (se_takeOverGlancing)
            takeOverGlance = glancingRight || glancingBack;
        turn=1;
    }

    if ( takeOverGlance && /* mode != CAMERA_FOLLOW && */ mode != CAMERA_FREE )
    {
        // copy over position and direction, but reset glancing.
        // this will keep the camera as it was before the turn.
        glancingForward=glancingRight=glancingBack=glancingLeft=false;
        dir = dir.Turn( glanceDir_ );
        pos = Glance( pos, glanceDir_ );
        glanceSmooth = 0;
        takenOverDrive_ = true;
    }

    if (turn){
        eGameObject *cent=NULL;
        if (se_GameTime() <= 0 )
            turning+=.5;
        if (netPlayer) cent=netPlayer->Object();
        if (!InterestingToWatch(cent) && x>0)
        {
            SwitchCenter(turn);
            se_SetWatchedObject( this, center );
        }
    }

    REAL ll=0,lu=0,ml=0,mf=0,mu=0,zi=1;

    if (se_lookLeft==*Act && x>0)
        ll=x;
    else if (se_lookRight==*Act && x>0)
        ll=-x;
    else if (se_lookUp==*Act && x>0)
        lu=x;
    else if (se_lookDown==*Act && x>0)
        lu=-x;
    else if (se_zoomIn==*Act && x>0)
        zi*=1+zi*.1;
    else if (se_zoomOut==*Act && x>0)
        zi/=1+zi*.1;

    else if (se_moveLeft==*Act && x>0)
        ml=x;
    else if (se_moveRight==*Act && x>0)
        ml=-x;
    else if (se_moveForward==*Act && x>0)
        mf=x;
    else if (se_moveBack==*Act && x>0)
        mf=-x;
    else if (se_moveUp==*Act && x>0)
        mu=x;
    else if (se_moveDown==*Act && x>0)
        mu=-x;
    else if (se_switchView==*Act && x>0)
        SwitchView();
    else if (se_glanceForward==*Act || se_glanceBack==*Act || se_glanceRight==*Act || se_glanceLeft==*Act){
        // a replay's free camera is a scripted view (orbit, fly, a fixed spot) placed every frame: no cycle to
        // glance from, so the glance keys do nothing there (and leave no glance behind)
        if ( se_replayMode && mode == CAMERA_FREE )
        {
            StopGlance();
            return true;
        }
        // forward, back, right, left
        int const key = se_glanceForward==*Act ? 0 : se_glanceBack==*Act ? 1 : se_glanceRight==*Act ? 2 : 3;
        bool * const flags[4] = { &glancingForward, &glancingBack, &glancingRight, &glancingLeft };
        // a key that goes up ends its glance of both kinds
        if (x <= 0)
            *flags[key] = false;
        if (glanceMode >= 0)
            Glance04(key, x>0);
        else if (x > 0)
            *flags[key] = true;
        else
            for ( size_t i = 0; i < glanceRequests_.size(); ++i )
                if ( glanceRequests_[i].key == key )
                {
                    glanceRequests_.erase( glanceRequests_.begin() + i );
                    break;
                }
    }
    else
        return false;


    userCameraControl+=sqrt(ll*ll+lu*lu+(1-zi)*(1-zi)+ml*ml+mf*mf+mu*mu)/20;

    switch(mode){
    case CAMERA_IN:
    case CAMERA_SMART_IN:
        lu+=mu*2;
        ll+=ml;
        mu=ml=0;
        break;
    case CAMERA_CUSTOM:
    case CAMERA_SERVER_CUSTOM:
    case CAMERA_FREE:
        break;
    case CAMERA_FOLLOW:
    case CAMERA_SMART:
        mu-=lu;
        ml-=ll;
        lu=ll=0;
        break;
    case CAMERA_COUNT:
        break;
    }

    // normal actions with the given data
    dir=dir+dir.Turn(eCoord(0,ll*.2));
    rise+=lu/80;
    z+=mu*.25;
    pos=pos+dir*mf*.25+dir.Turn(eCoord(0,ml*.25));

    fov/=zi;
    if (fov>160 && zi < 1) fov=160;

    if (fov<30 && zi > 1) fov=30;


    switch(mode){
    case CAMERA_IN:
    case CAMERA_SMART_IN:
        {
            int x=3;
            while (eCoord::F(dir,objdir)<-.51 && x>0){
                dir=dir-objdir*(eCoord::F(dir,objdir)+.5);
                dir=dir*(1/sqrt(dir.NormSquared()));
                x--;
            }
        }
        break;
    case CAMERA_CUSTOM:
    case CAMERA_SERVER_CUSTOM:
    case CAMERA_FREE:
    case CAMERA_FOLLOW:
    case CAMERA_SMART:
        break;
    case CAMERA_COUNT:
        break;
    }

    Bound(0);

    return true;
}

extern REAL upper_height,lower_height;

static bool se_ClampCamera( eCamMode mode )
{
    return !(mode == CAMERA_SMART && se_GameTime() > -.5 ? se_visibilityLowerWallSmart : se_visibilityLowerWall);
}

//! Sensor class that moves the camera so the view is not blocked
class eCameraSensor: public eSensor
{
public:
    //! constructor
    eCameraSensor(eGameObject *o,eCoord & camera, const eCoord & target )
            :eSensor(o,o->Position(),camera-target), moved_(false),
            camPos_(camera), target_(target), zLimit_(2), ratio_(0), camera_(0), lowerWall_( true )
    {
#ifdef DEBUG_VISIBILITY_TARGETS
        eDebugLine::SetColor( 1,1,1 );
        eDebugLine::SetTimeout(.005);
        eDebugLine::Draw( target, 0, target, 2 );
#endif
        Move( target,0,0 );
        //clip_ = true;
    }

    //! helper struct to get the best (smallest) position correction
    struct Correction
    {
        eCoord correctTo;
        REAL   distance;

        //! try to improve the correction suggestion
        void Improve( eCoord correctTo, REAL distance )
        {
            if ( this->distance > distance )
            {
                this->distance = distance;
                this->correctTo = correctTo;
            }
        }
    };

    //! looks around the given wall (push the camera so that the ray
    //! from the camera to the object passes beside the wall )
    //! @param w          the wall
    //! @param direction  whether to look "left" or "right" around the wall (relative to wall)
    //! @param correction the correction suggestion to store the result in
    //! @param heightLimit maximal height a wall may have before it counts as an obstacle
    //! @param recursion   maximum number of corners to follow the wall around
    //! @param hardRecursion   maximum number of walls to follow
    void LookAround( eWall const * w, int direction, Correction & correction, REAL heightLimit, int recursion, int hardRecursion )
    {
        // abort if recursion is too deep aleready
        if ( recursion < 0 || hardRecursion < 0 )
            return;

        // tell the wall that it is blocking the sight (if requested)
        if ( lowerWall_ )
        {
            w->BlocksCamera( camera_, heightLimit );
        }

        // NULL pointer checks
        if ( !w || !w->Edge() || !w->Edge()->Other() )
            return;

        // project camera position a bit to the other side of the wall:
        // get the two endpoints
        eHalfEdge const * edge = (direction == 0 ? w->Edge() : w->Edge()->Other());
        eCoord const & p1 = *edge->Point();
        eCoord const & p2 = *edge->Other()->Point();

        // it is ony valid if the order of points on an imaginary line is
        // camPos_ -> p1 -> targtet_
        // (otherwise, te wall is not blocking sight at all)
        if ( !lowerWall_ && eCoord::F( camPos_ - p1, target_ - p1 ) > 0 )
            return;

        // determine normal of target - p1 line
        eCoord diff = target_ - p1;
        diff.Normalize();
        eCoord normal = diff.Turn(0,-1);

        // determine which side the other endpoint of the line lies on
        REAL sideOther=eCoord::F(normal,p2-p1);

        // find other walls that end in p1
        {
            bool wallContinues = false;
            eHalfEdge const * run = edge;
            do
            {
                run = run->Other();
                if (run)
                    run = run->Next();

                if (!run || !run->Other() || run == edge)
                    break;

                if ( run->GetWall() || run->Other()->GetWall() )
                {
                    // got one! determine its other entpoint
                    eCoord const & p3 = *run->Other()->Point();

                    // determine which side of the ray the other endpoint of the wall lies on
                    REAL side3=eCoord::F(normal,p3-p1);

                    // if it lies on the same side as p1, the edgepoint is an outline point
                    // and needs to be projected. If not, we need to recurse.
                    if ( side3 * sideOther < 0 )
                    {
                        wallContinues = true;

                        // only on corners the recursion level should be decreased
                        int recursion2 = recursion;
                        if ( fabs( (p2 - p1)*(p1 - p3) ) >= 10 * EPS * sqrt( (p1-p2).NormSquared() * (p1-p3).NormSquared() ) )
                            recursion2--;

                        // recurse
                        if ( run->GetWall() )
                            LookAround( run->GetWall(), 1, correction, heightLimit, recursion2, hardRecursion-1 );
                        else if ( run->Other()->GetWall() )
                            LookAround( run->Other()->GetWall(), 0, correction, heightLimit, recursion2, hardRecursion-1 );
                    }
                }
            }
            while ( true );

            // if recursion took place, don't project on this wall.
            if ( wallContinues )
                return;
        }

        // No other wall found: project camera around this wall.
        REAL side=eCoord::F(normal,camPos_-p1) * (1-ratio_);
        correction.Improve( camPos_ - normal * side, fabs( side ) );
    }

    //! called when the sensor passes another wall
    //! @param w     the wall that is passed
    //! @param time  usually the game time of the event, here time simply is the fraction of the
    //!              distance from the object to the camera covered so far
    //! @param alpha relative coordinate of the collision point on the wall
    virtual void PassEdge(const eWall *w,REAL time,REAL alpha,int)
    {
        // determine the height limit (max. height at which walls will not be considered blockers)
        REAL objectZ = 1.5;
        if ( camera_ )
            objectZ = camera_->CenterCamZ() * 2;
        REAL const sightLimit = .5 * zLimit_ * time + objectZ * ( 1 - time );
        REAL const heightLimit = .5 * sightLimit;

        // the low limit is for walls that get lowered. A camera that is moved instead must not mind the walls it looks
        // over: at the low limit every cycle trail counts, and the player's own trail throws the smart camera about
        REAL const obstacleLimit = lowerWall_ ? heightLimit * .5f : sightLimit;

        // exit early if the wall does not obstruct view
        if ( moved_ || !w || !owned->EdgeIsDangerous( w, time, alpha ) || w->Height() <= obstacleLimit )
            return;

        // project camera position a bit to the other side of the wall:
        // get the two endpoints
        eCoord const & p1 = w->EndPoint(0);
        eCoord const & p2 = w->EndPoint(1);

        // calculate wall normal
        eCoord diff=p2-p1;
        diff=diff*(1/w->Len());
        eCoord normal=diff.Turn(0,-1);

        // project
        REAL side=eCoord::F(normal,camPos_-p1);

        // initialize correction suggestion; be very reluctant to project (it's confusing)
        Correction correction;
        correction.distance = fabs( side ) * 10;
        correction.correctTo = camPos_ - normal*(side);

        // try to look around the edge to the right and left instead
        int recursion = lowerWall_? 0 : 2;
        LookAround( w, 0, correction, heightLimit, recursion, 1000 );
        LookAround( w, 1, correction, heightLimit, recursion, 1000 );

        // execute the correction
        if ( !lowerWall_ )
        {
            moved_ = correction.distance > .001f;
            camPos_ = correction.correctTo;
        }
    }
    bool moved_; //!< flag indicating that the camera position was moved

    inline eCameraSensor & SetZLimit( REAL const & zLimit );	   //!< Sets height limit of walls to consider blockers
    inline REAL const & GetZLimit( void ) const;	               //!< Gets height limit of walls to consider blockers
    inline eCameraSensor const & GetZLimit( REAL & zLimit ) const; //!< Gets height limit of walls to consider blockers
    inline eCameraSensor & SetRatio( REAL const & ratio );	       //!< Sets mixing ratio of clipped position and old position
    inline REAL const & GetRatio( void ) const;	                   //!< Gets mixing ratio of clipped position and old position
    inline eCameraSensor const & GetRatio( REAL & ratio ) const;   //!< Gets mixing ratio of clipped position and old position
    inline eCameraSensor & SetCamera( eCamera * camera );	             //!< Sets the camera
    inline eCamera * GetCamera( void ) const;	                         //!< Gets the camera
    inline eCameraSensor const & GetCamera( eCamera * & camera ) const;	 //!< Gets the camera
    inline eCameraSensor & SetLowerWall( bool const & lowerWall );	     //!< Sets flag to lower blocking walls instead of moving the camera
    inline bool const & GetLowerWall( void ) const;	                     //!< Gets flag to lower blocking walls instead of moving the camera
    inline eCameraSensor const & GetLowerWall( bool & lowerWall ) const; //!< Gets flag to lower blocking walls instead of moving the camera
private:
    eCoord & camPos_; //!< the position of the camera
    eCoord target_; //!< the position of the target
    REAL zLimit_;   //!< height limit of walls to consider blockers
    REAL ratio_;    //!< mixing ratio of clipped position and old position (0: perfect clipping, ->1: smooth clipping)
    eCamera * camera_; //!< the camera
    bool lowerWall_; //!< flag to lower blocking walls instead of moving the camera
};

// *******************************************************************************************
// *
// *   GetZLimit
// *
// *******************************************************************************************
//!
//!        @return     height limit of walls to consider blockers
//!
// *******************************************************************************************

REAL const & eCameraSensor::GetZLimit( void ) const
{
    return this->zLimit_;
}

// *******************************************************************************************
// *
// *   GetZLimit
// *
// *******************************************************************************************
//!
//!        @param  zLimit  height limit of walls to consider blockers to fill
//!      @return     A reference to this to allow chaining
//!
// *******************************************************************************************

eCameraSensor const & eCameraSensor::GetZLimit( REAL & zLimit ) const
{
    zLimit = this->zLimit_;
    return *this;
}

// *******************************************************************************************
// *
// *   SetZLimit
// *
// *******************************************************************************************
//!
//!        @param  zLimit  height limit of walls to consider blockers to set
//!       @return     A reference to this to allow chaining
//!
// *******************************************************************************************

eCameraSensor & eCameraSensor::SetZLimit( REAL const & zLimit )
{
    this->zLimit_ = zLimit;
    return *this;
}

// *******************************************************************************************
// *
// *   GetRatio
// *
// *******************************************************************************************
//!
//!        @return     mixing ratio of clipped position and old position
//!
// *******************************************************************************************

REAL const & eCameraSensor::GetRatio( void ) const
{
    return this->ratio_;
}

// *******************************************************************************************
// *
// *   GetRatio
// *
// *******************************************************************************************
//!
//!        @param  ratio   mixing ratio of clipped position and old position to fill
//!       @return     A reference to this to allow chaining
//!
// *******************************************************************************************

eCameraSensor const & eCameraSensor::GetRatio( REAL & ratio ) const
{
    ratio = this->ratio_;
    return *this;
}

// *******************************************************************************************
// *
// *   SetRatio
// *
// *******************************************************************************************
//!
//!        @param  ratio   mixing ratio of clipped position and old position to set
//!        @return     A reference to this to allow chaining
//!
// *******************************************************************************************

eCameraSensor & eCameraSensor::SetRatio( REAL const & ratio )
{
    this->ratio_ = ratio;
    return *this;
}

// *******************************************************************************************
// *
// *   GetCamera
// *
// *******************************************************************************************
//!
//!        @return     the camera
//!
// *******************************************************************************************

eCamera * eCameraSensor::GetCamera( void ) const
{
    return this->camera_;
}

// *******************************************************************************************
// *
// *   GetCamera
// *
// *******************************************************************************************
//!
//!        @param  camera  the camera to fill
//!      @return     A reference to this to allow chaining
//!
// *******************************************************************************************

eCameraSensor const & eCameraSensor::GetCamera( eCamera * & camera ) const
{
    camera = this->camera_;
    return *this;
}

// *******************************************************************************************
// *
// *   SetCamera
// *
// *******************************************************************************************
//!
//!        @param  camera  the camera to set
//!       @return     A reference to this to allow chaining
//!
// *******************************************************************************************

eCameraSensor & eCameraSensor::SetCamera( eCamera * camera )
{
    this->camera_ = camera;
    return *this;
}

// *******************************************************************************************
// *
// *   GetLowerWall
// *
// *******************************************************************************************
//!
//!        @return     flag to lower blocking walls instead of moving the camera
//!
// *******************************************************************************************

bool const & eCameraSensor::GetLowerWall( void ) const
{
    return this->lowerWall_;
}

// *******************************************************************************************
// *
// *   GetLowerWall
// *
// *******************************************************************************************
//!
//!        @param  lowerWall   flag to lower blocking walls instead of moving the camera to fill
//!       @return     A reference to this to allow chaining
//!
// *******************************************************************************************

eCameraSensor const & eCameraSensor::GetLowerWall( bool & lowerWall ) const
{
    lowerWall = this->lowerWall_;
    return *this;
}

// *******************************************************************************************
// *
// *   SetLowerWall
// *
// *******************************************************************************************
//!
//!        @param  lowerWall   flag to lower blocking walls instead of moving the camera to set
//!        @return     A reference to this to allow chaining
//!
// *******************************************************************************************

eCameraSensor & eCameraSensor::SetLowerWall( bool const & lowerWall )
{
    this->lowerWall_ = lowerWall;
    return *this;
}

// *******************************************************************************************
// *
// *   Glance
// *
// *******************************************************************************************
//!
//!        @param  in
//!        @param  glanceDir
//!        @return
//!
// *******************************************************************************************

eCoord eCamera::Glance( eCoord const & in, eCoord const & glanceDir ) const
{
    eCoord pos_diff=in-CenterPos();
    if (mode != CAMERA_FREE)
    {
        pos_diff = pos_diff.Turn(glanceDir);
    }
    return pos_diff + CenterPos();
}

// *******************************************************************************************
// *
// *   Bound
// *
// *******************************************************************************************
//!
//!        @param  dt  the timestep taken
//!
// *******************************************************************************************

void eCamera::Bound( REAL dt )
{
    eCoord glancePos = Glance( pos, glanceDir_ );
    Bound( dt, glancePos );
    pos = Glance( glancePos, glanceDir_.Conj() );
}

// *******************************************************************************************
// *
// *   Bound
// *
// *******************************************************************************************
//!
//! make sure CenterPos() + dirFromTarget is visible from pos
//!        @param  ratio   mixing ratio of old and best position: 0 means to take the best position, 1 to leave the old.
//!        @param  pos     the camera positon to clamp for visibility
//!        @param  dirFromTarget   the point CenterPos() + dirFromTarget is supposed to be visible
//!        @param  hitCache    if the caller persists this number, the real visibility target will not
//!                            "snap" when it suddenly gets more room
//!        @return         true if the camera position was moved
//!
// *******************************************************************************************

bool eCamera::Bound( REAL ratio, eCoord & pos, eCoord const & dirFromTarget, REAL & hitCache )
{
    // the target position that should be visible
    eCoord target = CenterPos();

    // move it as requested, but not into walls
    if ( dirFromTarget.NormSquared() > 0.0001f )
    {
        eSensor test( Center(), target, dirFromTarget );
        test.detect( hitCache );
        target = test.before_hit * (1-se_visibilityWallDistance) + target * se_visibilityWallDistance;
        hitCache = test.hit;
    }

    // prepare camera clamping sensor
    eCameraSensor toObject( Center(), pos, target );
    toObject.SetZLimit( z ).SetRatio( ratio ).SetCamera( this );

    // if not glancing, switch from wall lowering to camera clipping if the user desires
    if ( !glancingBack && fabs( glanceSmooth ) < .001 )
    {
        toObject.SetLowerWall( !se_ClampCamera(mode) );

        // clamp at outer boundary
        if ( !toObject.GetLowerWall() )
        {
            REAL offset = rimDistance + rimDistanceHeight * z;
            eWallRim::Bound(pos,offset);
        }
    }

    // execute clamping
    toObject.detect( 1 );

    return toObject.moved_;
}

// *******************************************************************************************
// *
// *   Bound
// *
// *******************************************************************************************
//!
//!        @param  dt   the timestep taken
//!        @param  pos  the camera position to clamp for visibility
//!
// *******************************************************************************************

void eCamera::Bound( REAL dt, eCoord & pos )
{
    // make sure the camera is above the floor and inside the rim eWalls
    if (z<.1)
        z=.1;

    // don't waste time on the internal cameras, they don't need clamping
    if(mode!=CAMERA_IN && mode !=CAMERA_SMART_IN )
    {
        // the following is only meaningful if there is an active camera object
        if ( Center() )
        {
            // gently bring points in front of the cycle into view
            REAL smoothBound = 1/(1+se_visibilitySpeed*dt);
            eCoord direction = centerDirSmooth;
            //eCoord direction = Center()->Direction();
            //eCoord direction = CenterCamDir() + centerDirSmooth;
            direction.Normalize();
            // z-man: I can't yet decide which of the three direction calculations is best.

            Bound( smoothBound, pos, direction * ( CenterSpeed() * se_visibilityExtension ), hitCache_[0] );

            //            Bound( smoothBound, pos, direction.Turn(se_visibilitySidewaysSkew, 1) * ( CenterSpeed() * se_visibilityExtension ), hitCache_[1] );
            //            Bound( smoothBound, pos, direction.Turn(se_visibilitySidewaysSkew,-1) * ( CenterSpeed() * se_visibilityExtension ), hitCache_[2] );

            // force the object itself to be in full view, try several times
            int timeout = 4;
            bool goon = true;
            while (goon && timeout > 0)
            {
                --timeout;
                goon = false;

                REAL cache = 1; // no real cache needed here
                if ( Bound( 0, pos, eCoord(0,0), cache ) )
                {
                    goon = true;
                    break;
                }
            }
        }
    }
    /*
      if ((sr_upperSky) && z>upper_height-3)
      z=upper_height-3.0001;

      if (
    	(se_BlackSky() || (sr_lowerSky && !sr_upperSky))&& 
    	z>lower_height-3)
    	z=lower_height-3.0001;
    */
}

bool eCamera::CenterIncamOnTurn(){
    if (localPlayer)
        return localPlayer->centerIncamOnTurn;
    else
        return false;
}
bool eCamera::WhobbleIncam(){
    if (localPlayer)
        return localPlayer->wobbleIncam;
    else
        return false;
}
bool eCamera::AutoSwitchIncam(){
    if (localPlayer)
        return localPlayer->autoSwitchIncam;
    else
        return false;
}

static inline void makefinite(REAL &x,REAL y=2){if (!std::isfinite(x)) x=y;}
static inline void makefinite(eCoord &x){makefinite(x.x);makefinite(x.y);}

// Smart camera settings

// distance scale for tests measured relative to cycle speed
static REAL se_cameraSmartDistanceScale = .2;
static tSettingItem< REAL > se_confCameraSmartDistanceScale( "CAMERA_SMART_DISTANCESCALE", se_cameraSmartDistanceScale );

// minimal distance scale of tests in meters
static REAL se_cameraSmartMinDistanceScale = 5.0;
static tSettingItem< REAL > se_confCameraSmartMinDistanceScale( "CAMERA_SMART_MIN_DISTANCESCALE", se_cameraSmartMinDistanceScale );

// minimal distance of the camera to the cycle in meters
static REAL se_cameraSmartMinDistance = 10.0;
static tSettingItem< REAL > se_confCameraSmartMinDistance( "CAMERA_SMART_MIN_DISTANCE", se_cameraSmartMinDistance );

// typical cycle speed
static REAL se_cameraSmartCycleSpeed = 20.0;
static tSettingItem< REAL > se_confCameraSmartCycleSpeed( "CAMERA_SMART_CYCLESPEED", se_cameraSmartCycleSpeed );

// typical height in speed units
static REAL se_cameraSmartHeight = 2.0;
static tSettingItem< REAL > se_confCameraSmartHeight( "CAMERA_SMART_HEIGHT", se_cameraSmartHeight );
// typical height in speed units
static REAL se_cameraSmartDistance = 4.0;
static tSettingItem< REAL > se_confCameraSmartDistance( "CAMERA_SMART_DISTANCE", se_cameraSmartDistance );
// extra factor for height
static REAL se_cameraSmartHeightExtra = .5f;
static tSettingItem< REAL > se_confCameraSmartHeightExtra( "CAMERA_SMART_HEIGHT_EXTRA", se_cameraSmartHeightExtra );

// influence of turning
static REAL se_cameraSmartHeightTurning = .5;
static tSettingItem< REAL > se_confCameraSmartHeightTurning( "CAMERA_SMART_HEIGHT_TURNING", se_cameraSmartHeightTurning );

// influence of grinding
static REAL se_cameraSmartHeightGrinding = 0;
static tSettingItem< REAL > se_confCameraSmartHeightGrinding( "CAMERA_SMART_HEIGHT_GRINDING", se_cameraSmartHeightGrinding );

// influence of wall in front
static REAL se_cameraSmartHeightObstacle = 1.0;
static tSettingItem< REAL > se_confCameraSmartHeightObstacle( "CAMERA_SMART_HEIGHT_OBSTACLE", se_cameraSmartHeightObstacle );

// factor moving the camera to the side if it is in front of the cycle
static REAL se_cameraSmartAvoidFront = 10.0;
static tSettingItem< REAL > se_confCameraSmartAvoidFront( "CAMERA_SMART_AVOID_FRONT", se_cameraSmartAvoidFront );

// factor moving the camera to the side if it is in front of the cycle
static REAL se_cameraSmartAvoidFront2 = 0.1;
static tSettingItem< REAL > se_confCameraSmartAvoidFront2( "CAMERA_SMART_AVOID_FRONT2", se_cameraSmartAvoidFront2 );

// amount of turning from grinding
static REAL se_cameraSmartTurn = 5.0;
static tSettingItem< REAL > se_confCameraSmartTurn( "CAMERA_SMART_TURN_GRINDING", se_cameraSmartTurn );

// speed of center pos smoothing
static REAL se_cameraSmartCenterPosSmooth = 6.0;
static tSettingItem< REAL > se_confCameraSmartCenterPosSmooth( "CAMERA_SMART_CENTER_POS_SMOOTH", se_cameraSmartCenterPosSmooth );

// speed of center dir smoothing
static REAL se_cameraSmartCenterDirSmooth = 3.0;
static tSettingItem< REAL > se_confCameraSmartCenterDirSmooth( "CAMERA_SMART_CENTER_DIR_SMOOTH", se_cameraSmartCenterDirSmooth );

// amount of lookahead relative to speed
static REAL se_cameraSmartCenterLookahead = .5;
static tSettingItem< REAL > se_confCameraSmartCenterLookahead( "CAMERA_SMART_CENTER_LOOKAHEAD", se_cameraSmartCenterLookahead );

// max amount of lookahead
static REAL se_cameraSmartCenterMaxLookahead = 5;
static tSettingItem< REAL > se_confCameraSmartCenterMaxLookahead( "CAMERA_SMART_CENTER_MAX_LOOKAHEAD", se_cameraSmartCenterMaxLookahead );


/*


static REAL se_cameraSmart =;
static tSettingItem< REAL > se_confCameraSmart( "CAMERA_SMART", se_cameraSmart );
*/

#ifndef DEDICATED
bool displaying=false;

void eCamera::Render(){
    if (!sr_glOut)
        return;
    displaying=true;

    se_cameraRise=rise;
    se_cameraZ=z;

    //REAL  ts=ArmageTronTimer-lastrendertime;
    lastrendertime=se_GameTime();

    makefinite(pos);
    makefinite(lastPos);
    makefinite(top);
    makefinite(dir);
    makefinite(rise,0);
    makefinite(z,2);
    makefinite(distance,0);
    makefinite(smartcamSkewSmooth);
    makefinite(smartcamFrontSmooth);
    makefinite(smartcamIncamSmooth);
    makefinite(centerDirSmooth);
    makefinite(centerPosSmooth);
    makefinite(centerPosLast);
    makefinite(centerPosRawLast_);
    makefinite(centerIncam);
    makefinite(userCameraControl);
    makefinite(glanceSmooth,0);
    makefinite(turning);
    makefinite(smoothTurning);
    makefinite(glanceSmooth);
    makefinite(fov);
    makefinite(distance);
    makefinite(lastrendertime);

    /*
    eCoord glancedir=dir.Turn(1,glanceSmooth).Turn(1,glanceSmooth);
    glancedir=glancedir*(1/sqrt(glancedir.NormSquared()));
    if (glancingBack)
        glancedir=glancedir*(-1);

    eCoord pos_diff=pos-CenterPos();
    if (mode != CAMERA_FREE){
        pos_diff = pos_diff.Turn(dir.Conj());
        pos_diff = pos_diff.Turn(glancedir);
    }
    pos_diff = pos_diff + CenterPos();
    */

    eCoord pos_diff = Glance( pos, glanceDir_ );
    eCoord glancedir = dir.Turn( glanceDir_ );

    if (!se_ClampCamera(mode))
        Bound(0, pos_diff);

    // Bound( dt );

    if (z>400) z=300;
    if (z<0) z=0;

    if (rise<-100) rise=-100;
    if (rise>100) rise=100;

    // what the player sees, for the record. A new life of the cycle (or a new round) says all again: each
    // round's view file stands alone
    if ( renderingMain_ )
    {
        REAL const flat = sqrt( glancedir.NormSquared() );
        drawn_[ 0 ] = pos_diff.x;
        drawn_[ 1 ] = pos_diff.y;
        drawn_[ 2 ] = z;
        drawn_[ 3 ] = atan2( glancedir.y, glancedir.x );
        drawn_[ 4 ] = atan2( rise, flat > 0 ? flat : 1 );
        drawn_[ 5 ] = fov;
        haveDrawn_ = true;
        bool const wanted = ViewWanted();
        if ( wanted && !viewWasWanted_ )
        {
            viewModeSaid_ = -1;
            for ( float & said : viewSettingsSaid_ )
                said = 1e30f;
        }
        viewWasWanted_ = wanted;
        if ( wanted )
            ViewFrame( pos_diff, glancedir );
    }

    // camera control logic
    /*
      if (center)
      Timestep(ts);
    */

    //  foot->Move(pos_diff,0,1);

    /*
      if (foot->currentFace)
      foot->currentFace->SetVisHeight(id,0);
      foot->Move(pos+dir*.01,0,1);
      if (foot->currentFace)
      foot->currentFace->SetVisHeight(id,0);
    */

    distance+=sqrt((lastPos-pos_diff).NormSquared())*1.5;
    lastPos=pos_diff;

#ifdef DEBUG
    //  eEdge::UpdateVisAll(id);
#endif

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();


    if(CenterCockpitFixedBefore()){
        // a replay's camera high over the floor: the near plane no closer than 8% of its height (as the replay's
        // scripted views). The replay's follow camera stands far back; behind a cycle along the rim it is at or
        // over the rim, and the near plane, which comes from the rim's distance, fell to 0.03: trails side by side
        // flickered through each other at a distance (far plane 1E+20, 24-bit depth) and trails came up as large
        // flat slabs for a few frames (a Fortress replay). Below 3 the walls nearby set the near plane
        // (eGrid::Render) and nothing changes
        REAL nearUsed = zNear > nearFloor ? zNear : nearFloor;
        if ( se_replayMode && z >= 3 )
        {
            REAL const nearHeight = z * .08f > 4 ? 4 : z * .08f;
            if ( nearUsed < nearHeight )
                nearUsed = nearHeight;
        }
        vp->Perspective(fov,nearUsed,1E+20,se_cameraEyeDistance/2.);

        /*
          gluLookAt(pos.x,
             pos.y,
             z,
             
             pos.x+dir.x,
             pos.y+dir.y,
             z+rise,
             
             top.x,top.y,
             1);
        */

        gluLookAt(0,
                  0,
                  0,

                  glancedir.x,
                  glancedir.y,
                  rise,

                  top.x,top.y,
                  1);

        glTranslatef(-pos_diff.x,-pos_diff.y,-z);
        glMatrixMode(GL_MODELVIEW);

        bool draw_center=((CenterPos()-pos).NormSquared()>1 ||
                          fabs(CenterZ() - z)>1);

        tJUST_CONTROLLED_PTR< eGameObject > c=Center();
        if (!draw_center && c) c->RemoveFromList();

        eCoord poscopy = pos;
        zNear = - eWallRim::Bound( poscopy, 0.0f );
        if (zNear < -.1 )
            zNear = .1;

        if (se_cameraEyeDistance) {
            glColorMask(se_cameraEye1Color & 1, se_cameraEye1Color & 2, se_cameraEye1Color & 4, GL_TRUE);
        }

        grid->Render( this, id, zNear );
        for ( int i = 0; i < 4 && se_afterWorld[i]; ++i )
            se_afterWorld[i]( this );

        zNear *= .3f;
        if ( zNear < 0.0001f )
        {
            zNear = 0.0001f;
        }

        if (se_cameraEyeDistance) {
            glClear(GL_DEPTH_BUFFER_BIT);
            glColorMask(se_cameraEye2Color & 1, se_cameraEye2Color & 2, se_cameraEye2Color & 4, GL_TRUE);
            glMatrixMode(GL_PROJECTION);
            glLoadIdentity();
            glMatrixMode(GL_MODELVIEW);
            glLoadIdentity();

            vp->Perspective(fov,zNear,1E+20,-se_cameraEyeDistance/2.);

            gluLookAt(0,
                      0,
                      0,

                      glancedir.x,
                      glancedir.y,
                      rise,

                      top.x,top.y,
                      1);

            glTranslatef(-pos_diff.x,-pos_diff.y,-z);
            glMatrixMode(GL_MODELVIEW);

            eCoord poscopy2 = pos;
            zNear = - eWallRim::Bound( poscopy2, 0.0f );
            if (zNear < -.1 )
                zNear = .1;

            grid->Render( this, id, zNear );

            zNear *= .3f;
            if ( zNear < 0.0001f )
            {
                zNear = 0.0001f;
            }
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        }

        if (c) c->RenderCockpitVirtual();
        if (!draw_center && c) c->AddToList();

        /*
          glDisable(GL_TEXTURE);
          glColor3f(1,1,1);
          glBegin(GL_LINES);
          glVertex3f(centerPosSmooth.x,centerPosSmooth.y,0);
          glVertex3f(centerPosSmooth.x,centerPosSmooth.y,10);
          glEnd();
        */

        CenterCockpitFixedAfter();
    }
    displaying=false;
}

#endif

static bool se_glanceSnap = false;
static tConfItem< bool > se_glanceSnapConf( "CAMERA_GLANCE_SNAP", se_glanceSnap );

static bool se_glanceSnapForward = true;
static tConfItem< bool > se_glanceSnapForwardConf( "CAMERA_GLANCE_FORWARD_SNAP", se_glanceSnapForward );

static bool se_holdGlancing = false;
static tConfItem< bool > se_holdGlancingConf( "CAMERA_GLANCE_HOLD", se_holdGlancing );


bool eCamera::Drawn( float out[ 6 ] ) const
{
    for ( int i = 0; i < 6; ++i )
        out[ i ] = drawn_[ i ];
    return haveDrawn_;
}

void eCamera::GetPose( Pose & p ) const
{
    p.pos = pos; p.lastPos = lastPos; p.dir = dir; p.top = top;
    p.centerDirSmooth = centerDirSmooth; p.centerDirLast = centerDirLast; p.centerPos = centerPos;
    p.centerPosSmooth = centerPosSmooth; p.centerPosLast = centerPosLast; p.centerPosRawLast = centerPosRawLast_;
    p.z = z; p.rise = rise; p.fov = fov; p.turning = turning; p.smoothTurning = smoothTurning; p.distance = distance;
    p.zNear = zNear; p.lastSwitch = lastSwitch;
    p.smartcamSkewSmooth = smartcamSkewSmooth; p.smartcamIncamSmooth = smartcamIncamSmooth;
    p.smartcamFrontSmooth = smartcamFrontSmooth; p.centerSpeedSmooth = centerSpeedSmooth;
    p.userCameraControl = userCameraControl; p.centerIncam = centerIncam;
}

void eCamera::SetPose( Pose const & p )
{
    pos = p.pos; lastPos = p.lastPos; dir = p.dir; top = p.top;
    centerDirSmooth = p.centerDirSmooth; centerDirLast = p.centerDirLast; centerPos = p.centerPos;
    centerPosSmooth = p.centerPosSmooth; centerPosLast = p.centerPosLast; centerPosRawLast_ = p.centerPosRawLast;
    z = p.z; rise = p.rise; fov = p.fov; turning = p.turning; smoothTurning = p.smoothTurning; distance = p.distance;
    zNear = p.zNear; lastSwitch = p.lastSwitch;
    smartcamSkewSmooth = p.smartcamSkewSmooth; smartcamIncamSmooth = p.smartcamIncamSmooth;
    smartcamFrontSmooth = p.smartcamFrontSmooth; centerSpeedSmooth = p.centerSpeedSmooth;
    userCameraControl = p.userCameraControl; centerIncam = p.centerIncam;
}

bool eCamera::WatchFree() const
{
    return !netPlayer || !InterestingToWatch( netPlayer->Object() );
}

bool eCamera::WatchStep( int d )
{
    if ( !WatchFree() )
        return false;
    SwitchCenter( d );
    se_SetWatchedObject( this, center );
    return center != NULL;
}

bool eCamera::WatchObject( eGameObject * object )
{
    if ( !WatchFree() || !InterestingToWatch( object ) )
        return false;
    zNear = 0.01f;
    center = object;
    lastSwitch = lastTime;
    se_SetWatchedObject( this, center );
    return true;
}

void eCamera::SwitchCenter(int d){
    zNear = 0.01f;

    int centerID = 0;
    if (center)
        centerID = center->interestingID;
    center = NULL;

    if (centerID>=grid->gameObjectsInteresting.Len())
        centerID=0;
    if (centerID<0)
        centerID=grid->gameObjectsInteresting.Len()-1;

    int timeout=(grid->gameObjectsInteresting.Len()+1)*5;
    int oldid=centerID;
    if (grid->gameObjectsInteresting.Len()>0){
        if (!InterestingToWatch(grid->gameObjectsInteresting(centerID)))
            grid->gameObjectsInteresting.Remove
            (grid->gameObjectsInteresting(centerID),
             grid->gameObjectsInteresting(centerID)->interestingID);
        do{
            timeout--;
            centerID+=d;

            if (centerID<0)
                centerID=grid->gameObjectsInteresting.Len()-1;
            if (centerID>=grid->gameObjectsInteresting.Len())
                centerID=0;

        }while(timeout >0 && grid->gameObjectsInteresting.Len()>0 &&
                oldid!=centerID &&
                !InterestingToWatch(grid->gameObjectsInteresting(centerID)));
    }
    else centerID=0;
    // con << "swtiched view from " << oldid << " to " << centerID << '\n';

    if ( centerID >= 0 && centerID < grid->gameObjectsInteresting.Len() )
    {
        center = grid->gameObjectsInteresting(centerID);
        lastSwitch=lastTime;
    }
}

void eCamera::Timestep(REAL ts){
    GlanceModeCheck();

    // a replay's view changed (REPLAY_CAMERA_VIEW): the viewer's camera takes its field of view once, the next time it
    // is a game camera (a scripted view is the free camera; its own field of view stays until it ends)
    ReplayView const & replayView = ReplayViewNow();
    if ( ReplayStock() && localPlayer && mode != CAMERA_FREE && se_replayFovVersion != se_replayViewVersion )
    {
        fov = replayView.fov;
        se_replayFovVersion = se_replayViewVersion;
    }
    // the player's own view: the player's field of view, once at each change of it
    if ( se_replayMode && se_replayOwn && localPlayer && mode != CAMERA_FREE && se_replayOwnFovVersion != replayOwnFovSeen_ )
    {
        fov = se_replayOwnFov;
        replayOwnFovSeen_ = se_replayOwnFovVersion;
    }

    // find net player
    if (!netPlayer && localPlayer)
    {
        netPlayer = localPlayer->netPlayer;
    }
    SoundOwnUpdate();

    // the best center is always our own vehicle. Focus on it if possible.
    if (netPlayer)
    {
        eGameObject * bestCenter = netPlayer->Object();
        if ( InterestingToWatch(bestCenter) )
        {
            if ( bestCenter != center )
            {
                center = bestCenter;
                // if ( mode != CAMERA_FREE )
                mode=localPlayer->startCamera;
            }
        }
    }

    // update blending factor for smooth glancing
    {
#define GLANCE_SPEED 20

        glanceSmoothAbs/=(1+GLANCE_SPEED*ts);

        REAL abs = fabs(glanceSmooth);
        glanceSmoothAbs = abs > glanceSmoothAbs ? abs : glanceSmoothAbs;

        // override: go all the way when glancing back
        if ( glancingBack || glancingForward )
        {
            glanceSmoothAbs = 1;
        }
    }

    // determine camera custom parameters based on speed, camera mode and camera settings
    REAL customBack = 0, customRise = 0, customPitch = 0, customTurnSpeed = s_customTurnSpeed, customTurnSpeed180 = s_customTurnSpeed180;
    REAL glanceBack = 0, glanceRise = 0, glancePitch = 0;
    {
        REAL speed = centerSpeedSmooth;
        if ( mode == CAMERA_SERVER_CUSTOM )
        {
            customBack = s_serverCustomBack + speed * s_serverCustomBackSpeed;
            customRise = s_serverCustomRise + speed * s_serverCustomRiseSpeed;
            customPitch = s_serverCustomPitch;

            if ( s_serverCustomTurnSpeed >= 0 )
            {
                customTurnSpeed = s_serverCustomTurnSpeed;
                customTurnSpeed180 = s_serverCustomTurnSpeed180;
            }
        }
        else if ( ReplayStock() )
        {
            // the replay's stock camera, or the view the viewer wants (REPLAY_CAMERA_VIEW)
            customBack = replayView.back + speed * replayView.backSpeed;
            customRise = replayView.rise + speed * replayView.riseSpeed;
            customPitch = replayView.pitch;
            customTurnSpeed = replayView.turn;
            customTurnSpeed180 = replayView.turn180;
        }
        else
        {
            customBack = s_customBack + speed * s_customBackSpeed;
            customRise = s_customRise + speed * s_customRiseSpeed;
            customPitch = s_customPitch;
        }

        // select glance settings
        if ( ReplayStock() )
        {
            // the follow, smart and inside cameras take these too (their blend is 1 below)
            glanceBack = replayView.glanceBack + speed * replayView.glanceBackSpeed;
            glanceRise = replayView.glanceRise + speed * replayView.glanceRiseSpeed;
            glancePitch = replayView.glancePitch;
        }
        else if ( ( mode == CAMERA_SERVER_CUSTOM && se_overrideCustomServerCustom ) ||
                se_overrideCustom )
        {
            glanceBack = s_serverGlanceBack + speed * s_serverGlanceBackSpeed;
            glanceRise = s_serverGlanceRise + speed * s_serverGlanceRiseSpeed;
            glancePitch = s_serverGlancePitch;
        }
        else
        {
            glanceBack = s_glanceBack + speed * s_glanceBackSpeed;
            glanceRise = s_glanceRise + speed * s_glanceRiseSpeed;
            glancePitch = s_glancePitch;
        }

        // blend the two according to the glance status
        REAL blend = glanceSmoothAbs;
        if ( mode != CAMERA_CUSTOM && mode != CAMERA_SERVER_CUSTOM )
            blend = 1;
        if ( se_forbidCustomGlance )
            blend = 0;
        customBack  = customBack  * ( 1-blend ) + glanceBack  * blend;
        customRise  = customRise  * ( 1-blend ) + glanceRise  * blend;
        customPitch = customPitch * ( 1-blend ) + glancePitch * blend;
    }

    // switch away from dead players
    if (lastSwitch>lastTime)
        lastSwitch=lastTime;
    if (!InterestingToWatch(center) && lastTime-lastSwitch>2){
        center = se_GetWatchedObject( this );
        if ( !center || !InterestingToWatch(center) )
            SwitchCenter(1);

        // Did not work as expected, more work needs to be done to reset the settings
        //        else
        //        {
        //            if (localPlayer)
        //            {
        //                mode=localPlayer->startCamera;
        //            }
        //        }
    }

    if (!Center())
        return;

    // 0.4: a turn of the cycle ends the return from a glance (the regular camera takes over)
    if ( glanceReturning_ && centerDirLast != CenterDir() )
        glanceReturning_ = false;

    // watch for turns of the center game object
    if ( fabs( centerDirLast * Center()->Direction() ) > .01 )
    {
        turning+=.5;
        centerDirLast = Center()->Direction();
    }

    for(int i = hitCacheSize-1; i>=0; --i)
    {
        hitCache_[i] += ts * se_hitCacheSpeed;
        if (hitCache_[i] > 1)
            hitCache_[i] = 1;
    }

    // flag telling someone at the end of the function whether Bound() was already called
    bool bound = false;

    eCoord objdir=CenterCamDir();

    if (glancingLeft)
        glanceSmooth+=GLANCE_SPEED*ts;

    if (glancingRight)
        glanceSmooth-=GLANCE_SPEED*ts;

    glanceSmooth/=(1+GLANCE_SPEED*ts);

    glanceDir_ = eCoord(1,glanceSmooth).Turn(1,glanceSmooth);
    glanceDir_.Normalize();
    if (glancingBack)
        glanceDir_=glanceDir_*(-1);

    // update center positions
    if ( Center() )
    {
        #define SMOOTH_SPEED 1
        centerSpeedSmooth = ( centerSpeedSmooth + Center()->Speed() * ts * SMOOTH_SPEED)/( 1 + ts * SMOOTH_SPEED );

        centerPos = Center()->PredictPosition();

        // move it a bit to the side (disabled for now, does not have the desired effect of making walls visible)
        //eCoord side = Center()->Direction().Turn(0,1);
        //REAL displace = eCoord::F( Center()->CamPos() - centerPos, side );
        //centerPos = centerPos + side * displace;
    }
    centerPosSmooth=(centerPosSmooth+ CenterPos()*(ts*se_cameraSmartCenterPosSmooth))
                    *(1/(1+ts*se_cameraSmartCenterPosSmooth));

    //centerPosSmooth=centerPosition();

    //REAL dist_from_center=sqrt((centerPos-pos).NormSquared()+
    //(CenterZ() - z)*(CenterZ() - z));

    if (!CenterAlive() && (mode==CAMERA_IN || mode==CAMERA_SMART_IN)){// || mode==CAMERA_CUSTOM || mode==CAMERA_SERVER_CUSTOM)){
        pos=pos-dir.Turn(eCoord(5,1));
        z+=2;
        mode = localPlayer ? localPlayer->startCamera : CAMERA_SMART;
    }

    const REAL dirSmooth = se_cameraSmartCenterDirSmooth;
    centerDirSmooth=(centerDirSmooth+(CenterDir()*dirSmooth*ts))*
                    (1/(1+dirSmooth*ts));

    //	eCoord centerpos=centerPosSmooth+centerDirSmooth * ( this->CenterSpeed() * .05f );
    REAL speedFactor = se_GameTime() * this->CenterSpeed() * se_cameraSmartCenterLookahead;
    if ( speedFactor < 0.0f )
    {
        speedFactor = 0.0f;
    }
    if ( speedFactor > se_cameraSmartCenterMaxLookahead )
    {
        speedFactor = se_cameraSmartCenterMaxLookahead;
    }
    eCoord centerpos=centerPosSmooth + centerDirSmooth * speedFactor;


#define SMART_INCAM_SPEED 1
#define SMART_FRONT_SPEED 4

    userCameraControl/=(1+ts*5);
#define maxcontrol 10
    if (userCameraControl>maxcontrol)
        userCameraControl=maxcontrol;

    smartcamFrontSmooth/=(1+SMART_FRONT_SPEED*ts);
    smartcamSkewSmooth/=(1+2*ts);
    smartcamIncamSmooth/=(1+SMART_INCAM_SPEED*ts);

    eCoord newpos=pos,newdir=dir;
    REAL newz=z,newrise=rise;

    eCoord usernewpos=pos;
    eCoord usernewdir=dir;
    REAL usernewz=z;
    REAL usernewrise=rise;

    REAL relax=se_cameraSmartDistance;//1 + 34/(CenterSpeed() + 1);
    //	REAL wish_h=2*vp->UpDownFOV(fov)/60 * SpeedMultiplier();
    REAL wish_h=se_cameraSmartHeight*vp->UpDownFOV(fov)/60 * ( this->CenterSpeed() * .02 + SpeedMultiplier() );
    REAL min_dist=se_cameraSmartMinDistance;

    turning/=(1+2*ts);
    smoothTurning+=3*turning*ts;
    smoothTurning/=1+ts;

#define maxs 5
    if (smoothTurning>maxs) smoothTurning=maxs;

    REAL side;
    REAL eturn;

    top=eCoord(0,0);

    // temporarily use free cam code if nothing interesting to watch exists
    eCamMode effectiveMode = mode;
    if (!InterestingToWatch(Center()))
    {
        effectiveMode=CAMERA_FREE;
    }

    switch (effectiveMode){
    case CAMERA_FREE:
        newpos=pos;
        newdir=dir;
        newz=z;
        newrise=rise;
        break;
    case CAMERA_SMART_IN:
    case CAMERA_CUSTOM:
    case CAMERA_SERVER_CUSTOM:
    case CAMERA_IN:
        if (WhobbleIncam()){
            top=CenterCamTop();
            newpos=CenterCamPos();
        }
        else
            newpos=CenterPos();

        if (CenterIncamOnTurn() || mode==CAMERA_SMART_IN || mode == CAMERA_CUSTOM || mode == CAMERA_SERVER_CUSTOM )
        {
            // fetch the relevant turning speed
            REAL const inTurnSpeed = ReplayStock() && replayView.inTurn >= 0 ? replayView.inTurn : s_inTurnSpeed;
            REAL turnSpeed = ( mode == CAMERA_IN || mode == CAMERA_SMART_IN ) ? inTurnSpeed : customTurnSpeed;

            if ( 
                ( se_glanceSnapForward && glancingForward ) ||
                ( se_glanceSnap && ( glancingBack || glancingLeft || glancingRight ) )
            )
            {
                turnSpeed += GLANCE_SPEED;
            }
            else if( returnGlanceRequest )
            {
                turnSpeed += GLANCE_SPEED;
                if( (( dir - ( Center()->Direction() ) ).NormSquared()) < 0.01 )
                {
                    returnGlanceRequest = false;
                }
            }
            
            // the turn's target: the driving direction, as 0.2.8 (crisp turns), or the cycle model's
            // turning heading (CAMERA_FOLLOW_MODEL_TURN, 0.2.9 and 0.4), which eases in after each turn
            eCoord cycleDir = se_followModelTurn ? CenterCycleDir() : CenterDir();

            // after a turn took over the glance the camera already looks the new way; the cycle's turning model
            // (CenterCycleDir) still points mostly the old way and would pull the view back. 0.2.8 followed the
            // driving direction here (its gCamera::CenterCycleDir did not override, a const mismatch)
            if ( takenOverDrive_ )
            {
                eCoord const drive = CenterDir();
                if ( eCoord::F( cycleDir, drive ) > .9999 * sqrt( cycleDir.NormSquared() * drive.NormSquared() ) )
                    takenOverDrive_ = false;
                else
                    cycleDir = drive;
            }

            if( se_holdGlancing )
            {
                if( !glancingLast )
                {
                    if( glancingBack || glancingLeft || glancingRight || glancingForward )
                    {
                        // for some reason using gCycle's Direction instead of the generic
                        // fixes occasional glance issues here
                        glanceDirAbs = Center()->Direction();
                        glanceDirAbs.Normalize();
                        glanceDirLast = glanceDirAbs.Turn( glanceDir_ );

                        glancingLast = true;
                        returnGlanceRequest = false;
                    }
                }
                else
                {
                    if( glancingBack || glancingLeft || glancingRight || glancingForward )
                    {
                        cycleDir = glanceDirAbs;
                        glanceDirLast = glanceDirAbs.Turn( glanceDir_ );
                    }
                    else
                    {
                        glancingLast = false;
                        REAL s = (( glanceDirAbs - cycleDir ).NormSquared());
                        // only use our own hack if the hold actually did anything
                        if( s > 0.01 )
                        {
                            dir = glanceDirLast;

                            // use our own glance return method instead of the standard one
                            glanceSmooth = 0;
                            glanceDirLast = cycleDir;

                            // dir already holds the glance, so drop the relative glance turn
                            // in this frame too; else we have one frame of the camera being
                            // the wrong direction
                            glanceDir_ = eCoord(1,0);

                            // start the fast return right away
                            returnGlanceRequest = true;
                            turnSpeed += GLANCE_SPEED;
                            if( (( dir - ( Center()->Direction() ) ).NormSquared()) < 0.01 )
                            {
                                returnGlanceRequest = false;
                            }
                        }
                    }
                }
            }
            
            newdir=dir+cycleDir*(turnSpeed*ts);

            // test if we're looking against the current driving direction
            REAL wrongDirection = -eCoord::F( cycleDir, newdir );
            if ( Center() &&  wrongDirection > 0 )
            {
                // if so, turn to the side using the last driving direction
                eCoord normedLastDir = Center()->LastDirection();
                REAL wrongWrongDirection = -eCoord::F(cycleDir, normedLastDir);
                if( wrongWrongDirection > 0)
                {
                    normedLastDir = normedLastDir + cycleDir * (wrongWrongDirection/cycleDir.NormSquared());
                    REAL n = normedLastDir.NormSquared();
                    if(n > 0)
                    {
                        normedLastDir *= 1/sqrt(n);
                    }
                }
                newdir = newdir + normedLastDir*(wrongDirection*ts*turnSpeed*customTurnSpeed180);
                
                if ( glancingForward )
                {
                    newdir = cycleDir;
                }
            }
        }
        else
            newdir=dir;

        if ( mode == CAMERA_IN || mode == CAMERA_SMART_IN )
        {
            const REAL forwardCheck = .1;

            // cast ray forward; don't be too close to a wall
            eSensor forward( Center(), newpos, newdir );
            forward.detect( forwardCheck );
            if ( forward.ehit )
            {
                REAL backwardCheck = ( forwardCheck - forward.hit ) * 2;
                eSensor backward( Center(), newpos, -newdir );
                backward.detect( backwardCheck );
                newpos = newpos - newdir * ( backward.hit * .5 );
            }
        }

        if (mode != CAMERA_CUSTOM && mode != CAMERA_SERVER_CUSTOM)
        {
            newz=CenterCamZ();
            newrise=rise;
            if (newrise>2) newrise=2;
            if (newrise<-2) newrise=-2;

            usernewpos=newpos;
            usernewz=newz;
        }


        if (mode==CAMERA_SMART_IN){
            REAL space[2];

            REAL dist = CenterSpeed() * .2f;
            if (dist < 5)
                dist = 5;

            for(int i=0;i<2;i++){
                eSensor s(Center(),CenterPos(),CenterDir().Turn(1,2*i-1));
                s.detect(dist);
                space[i]=s.hit;
            }
            smartcamIncamSmooth+=(space[0]+space[1])*ts*SMART_INCAM_SPEED/dist;

            if (smartcamIncamSmooth>.8){
                eSensor s(Center(),CenterPos(),CenterCycleDir());
                s.detect(5.5);

                if (s.hit>5){
                    mode=CAMERA_SMART;
                    usernewz=newz=z+.5;
                    usernewpos=newpos=pos+dir.Turn(-1,.1);
                }
            }
        }

        if (mode != CAMERA_CUSTOM && mode != CAMERA_SERVER_CUSTOM)
        {
            int x=3;
            while (eCoord::F(newdir,objdir)<-.5001 && x>0){
                newdir=newdir-objdir*(eCoord::F(newdir,objdir)+.5);
                newdir=newdir*(1/sqrt(newdir.NormSquared()));
                x--;
            }
        }
        else if ( mode == CAMERA_CUSTOM || mode == CAMERA_SERVER_CUSTOM )
        {
            REAL zoom = lastTime > 0 ? 1 : exp( ( ReplayStock() && replayView.zoom >= 0 ? replayView.zoom : s_customZoom ) * lastTime );

            newdir=newdir*(1/sqrt(newdir.NormSquared()));
            newpos     = newpos - newdir * customBack * zoom;
            usernewpos = usernewpos + centerpos - centerPosLast;
            newrise    = customPitch;
            newz       = CenterCamZ() + customRise * zoom;
        }

        break;
    case CAMERA_SMART:
        {
            REAL dist = CenterSpeed() * se_cameraSmartDistanceScale;
            if (dist < se_cameraSmartMinDistanceScale)
                dist = se_cameraSmartMinDistanceScale;

            REAL space[2];

            for(int i=0;i<2;i++){
                eSensor s(Center(),CenterPos(),CenterDir().Turn(1,2*i-1));
                s.detect(dist);
                space[i]=s.hit;
            }

            REAL slowFactor = this->CenterSpeed() / se_cameraSmartCycleSpeed;
            if ( slowFactor > 1.0f )
            {
                slowFactor = 1.0f;
            }

            eSensor front(Center(), CenterPos(), CenterDir());
            front.detect(dist * 4);
            REAL ff = (4 * dist - front.hit)/(3*dist);
            ff *= ff;
            smartcamFrontSmooth+=ff*SMART_FRONT_SPEED*ts;

            smartcamSkewSmooth+=(space[0]-space[1])*ts * slowFactor;
            smartcamIncamSmooth+=(space[0]+space[1])*ts*SMART_INCAM_SPEED/dist;

            REAL sk = fabs(smartcamSkewSmooth)/5;
            if (sk > 1)
                sk = 1;

            REAL rf = .15+.1*smoothTurning - sk * .15 - .05 * smartcamFrontSmooth;
            if (rf < .05)
                rf = .05;

            relax*=rf;
            relax/=slowFactor;
            // wish_h*=.5+1.5*smoothTurning + 2 * sk + smartcamFrontSmooth;
            wish_h*=se_cameraSmartHeightExtra + se_cameraSmartHeightTurning*smoothTurning + se_cameraSmartHeightGrinding * sk + smartcamFrontSmooth * se_cameraSmartHeightObstacle;
            min_dist/=3; // +smoothTurning;

            {
                if (!CenterAlive()) wish_h+=3;
                REAL front=eCoord::F(pos-centerpos,CenterDir());
                side=((pos-centerpos)*CenterDir()) * front;
                //eCoord::F(pos-centerpos,CenterDir);
                eturn=ts/relax * (1 + .5 * smartcamFrontSmooth);
                if (side>0) eturn*=-1;

                newz=z;

                // we do not want to look at the cycle front

                //eCoord skew;
                if (front>0){ // increase skew
                    if (front>2.5) front=2.5;
                    if (fabs(smartcamSkewSmooth)>1 || smartcamSkewSmooth*eturn>0)
                        smartcamSkewSmooth*=(1+ts);
                    if (fabs(smartcamSkewSmooth)<1)
                        smartcamSkewSmooth -= se_cameraSmartAvoidFront * eturn;
                    newz+=ts*front*.1;
                    //if ( Center() )
                    //    skew = -Center()->LastDirection()*(front*dist*.2);
                }

                if (se_GameTime()>0){
                    newpos=pos + CenterDir().Turn(eCoord(0,eturn*se_cameraSmartAvoidFront2));
                    newpos=newpos+CenterDir().Turn(0,-1)*smartcamSkewSmooth*ts*se_cameraSmartTurn;
                    //newpos=newpos+skew*ts*5;
                    newpos=newpos+centerpos*(ts/relax);
                    newpos=newpos*(1/(1+ts/relax));
                }
                else{
                    newpos=pos+ (pos-centerpos).Turn(-ts*.5,ts*.5);
                }

                // ease a released held glance back to the normal glance direction
                if ( smartGlanceReturn )
                {
                    if ( glancingBack || glancingLeft || glancingRight || glancingForward )
                    {
                        smartGlanceReturn = false;
                    }
                    else
                    {
                        REAL angle = atan2( smartGlanceOffset.y, smartGlanceOffset.x ) / ( 1 + GLANCE_SPEED * ts );
                        if ( fabs( angle ) < .01 )
                        {
                            smartGlanceReturn = false;
                        }
                        else
                        {
                            smartGlanceOffset = eCoord( cos( angle ), sin( angle ) );
                            glanceDir_ = glanceDir_.Turn( smartGlanceOffset );
                        }
                    }
                }

                if ( userCameraControl < .25  && se_ClampCamera(mode) )
                {
                    bound = true;

                    if( se_holdGlancing )
                    {
                        if( !glancingLast )
                        {
                            if( glancingBack || glancingLeft || glancingRight || glancingForward )
                            {
                                glanceDirAbs = Center()->Direction();
                                glanceDirAbs.Normalize();
                                smartGlanceOffset = eCoord(1,0);

                                glancingLast = true;
                            }
                        }
                        else
                        {
                            if( glancingBack || glancingLeft || glancingRight || glancingForward )
                            {
                                // super hacky, probably doesn't work in all cases
                                // glanceDir = glanceDirAbs + glanceDir - centerCycleDir
                                eCoord c = glanceDirAbs.Turn( glanceDir_ );
                                glanceDir_ = (CenterCycleDir().Conj()).Turn(c);

                                // the turn the hold adds to the glance, eased out on release
                                smartGlanceOffset = (CenterCycleDir().Conj()).Turn( glanceDirAbs );
                                smartGlanceOffset.Normalize();
                            }
                            else
                            {
                                glancingLast = false;

                                // the glance itself ends as without hold; keep the turn the
                                // hold added this frame and ease it out from the next
                                glanceDir_ = glanceDir_.Turn( smartGlanceOffset );
                                smartGlanceReturn = true;
                            }
                        }
                    }
                    
                    eCoord glancePos = Glance( newpos, glanceDir_ );
                    Bound( ts, glancePos );
                    newpos = Glance( glancePos, glanceDir_.Conj() );
                    // Bound( ts, newpos );
                }

                newz=newz+(CenterZ()+wish_h)*(ts/relax);
                newz=newz/(1+ts/relax);
                newdir=centerpos-newpos;
                REAL dist=sqrt(newdir.NormSquared());
                if (dist<.001) dist=.01;
                //					newdir=dir+(centerDirSmooth*16+newdir)*ts;
                newdir=dir+newdir*ts*5.0;
                newdir=newdir*(1/sqrt(newdir.NormSquared()));

                if (dist<min_dist){
                    //newpos=newpos-newdir*((min_dist-dist)*(min_dist-dist)*ts);
                    REAL dz=(min_dist*min_dist-dist*dist-.5*z*z);
                    if (dz>0)
                        newz+=dz*ts;
                }

                REAL d=eCoord::F(newdir,centerpos - newpos);
                if (d<.0001) d=.0001;
                newrise=(CenterZ()-newz)/d;

                usernewpos=pos + centerpos - centerPosLast;
                // usernewdir=newdir;
                // usernewrise=newrise;

                // use custom camera settings when glancing
                if ( localPlayer && !se_forbidCustomGlance && localPlayer->smartCustomGlance && ( glancingForward || glancingBack || glancingRight || glancingLeft || glanceSmoothAbs > .01 ))
                {
                    // calculate blending factor c. c=0 will take the smart cam position, c=1 the custom cam.
                    REAL b = 1 - glanceSmoothAbs;
                    REAL c = 1 - b/(b + ts * GLANCE_SPEED);

                    // the camera pitch is calculated anew every frame, blend it accordingly
                    usernewrise = newrise = newrise * ( 1-glanceSmoothAbs) + customPitch * glanceSmoothAbs;

                    // the other values are updated every frame, blend them softer
                    if ( glancingForward || glancingBack || glancingRight || glancingLeft )
                    {
                        usernewpos  =  newpos = pos * (1-c) + (CenterPos() - CenterCamDir() * customBack) * c;
                        usernewz    = newz    = z * (1-c) + (CenterCamZ() + customRise) * c;

                        newdir=centerpos-newpos;
                        REAL dist=sqrt(newdir.NormSquared());
                        if (dist<.001) dist=.01;
                        usernewdir=newdir=newdir*(1/sqrt(newdir.NormSquared()));
                    }
                }

                if (AutoSwitchIncam()){
                    if (smartcamIncamSmooth<.7 && CenterAlive()){
                        eSensor s(Center(),CenterPos(),CenterDir());
                        s.detect(5.5);
                        if (s.hit>5){
                            usernewrise=newrise=0;
                            mode=CAMERA_SMART_IN;
                            usernewdir=newdir=objdir;
                        }
                    }
                }
                else
                    if (smartcamIncamSmooth<.7)
                        newz+=ts*(.7-smartcamIncamSmooth);
            }
        }
        break;
    case CAMERA_FOLLOW:{
            newpos=usernewpos=pos + centerpos - centerPosLast;
            newz=z;
            newdir=centerpos-newpos;
            REAL dist=sqrt(newdir.NormSquared());
            newdir=newdir*(1/dist);
            newrise=(CenterZ()-newz)/dist;
        }
        break;
        /*
        case CAMERA_FOLLOW:{
           // meriton's camera hack starts here
        #define mercamxydist 10 
        #define mercamz 5 
           eCoord t = pos - centerpos;

           t=t*(mercamxydist/sqrt(t.NormSquared()));
           newpos=usernewpos=centerpos+t;
           newz=mercamz; //z;
           newdir=centerpos-newpos;
           REAL
           dist=sqrt(newdir.NormSquared());
           newdir=newdir*(1/dist);
           newrise=(CenterZ()-newz)/dist;       }
        break;
        */
    case CAMERA_MER: {
            // perform initial animation if lastTime<0
            REAL zoom = lastTime > 0 ? 1 : exp( ( ReplayStock() && replayView.zoom >= 0 ? replayView.zoom : s_customZoom ) * lastTime );
            REAL dist = mercamxydist*zoom;

            eCoord t = CenterPos()-pos;
            t.Normalize();

            // update camera state
            newpos  = usernewpos=CenterPos()-t*dist;
            newz    = CenterZ()*(1-zoom) +mercamz*zoom;
            newdir  = t;
            newrise = (CenterZ()-newz)/dist;
        }
        break;
    default:
        break;
    }

    // no glance key held: forget the held glance in every mode, so that a release the
    // hold code above did not see cannot carry an old glanceDirAbs into the next glance
    if ( !( glancingBack || glancingLeft || glancingRight || glancingForward ) )
    {
        glancingLast = false;
    }
    if ( effectiveMode != CAMERA_SMART )
    {
        smartGlanceReturn = false;
    }

    eCoord glanceTarget;
    bool const glancing04 = ActiveGlance( glanceTarget );
    if ( glancing04 && mode == CAMERA_SMART )
    {
        newdir     = dir;
        newpos     = CenterPos()+newdir*smartcamGlancingBack;
        newz       = smartcamGlancingHeight;
        newrise    = (CenterZ()-newz)/smartcamGlancingBack;
    }


    // REAL ratio=1-exp(-100*exp(-userCameraControl)*ts);

    /*
      REAL ratio=1 - exp(-4*userCameraControl);
      ratio*=ts;
      ratio*=100;
      ratio=exp(-ratio);
    */

    if ( glancing04 )
    {
        bool internal = mode==CAMERA_IN || mode==CAMERA_SMART_IN;

        // avoid division by zero later
        if( rise >= 0 )
        {
            rise = -1;
        }

        if (internal) {
            pos  = newpos;
            dir  = NextDirIfGlancing(dir,glanceTarget,ts);
            z    = newz;
            rise = newrise;
        } else {
            REAL c = 5*ts;
            // the point the camera turns around and the same point last frame: the smart camera's smoothed
            // point, the cycle itself for the others (as 0.4). The cycle with the smoothed point's last
            // position moved the focus by their difference every frame: on a turn the view slid off the cycle
            eCoord focusTarget     = (mode==CAMERA_SMART) ? centerpos     : CenterPos();
            eCoord focusTargetLast = (mode==CAMERA_SMART) ? centerPosLast : centerPosRawLast_;

            // reconstruct focal point
            REAL focusZ = (newpos-focusTarget).Norm()*newrise+newz;
            eCoord focus = dir*((focusZ-z)/rise) + pos;

            // move focal point towards focusTargetLast
            focus = focus * (1-c) + focusTargetLast * c;

            // rotate camera
            eCoord t = focus-pos;
            REAL tnorm = t.Norm();
            t.Normalize();
            t = NextDirIfGlancing(t,glanceTarget,ts);

            // if we have just finished returning from a glance...
            if (glanceReturning_ && glanceRequests_.empty() && eCoord::F(t,CenterDir()) >= ((mode == CAMERA_SMART) ? se_glanceReturnStopSmart : se_glanceReturnStop)) {
                glanceReturning_ = false;
            }

            // advance time
            focus = focus + focusTarget - focusTargetLast;

            // adjust distance to camera
            tnorm = tnorm * (1-c) + (newpos-focusTarget).Norm() * c;

            // update camera state
            pos  = focus - t * tnorm;
            dir  = t;
            z    = z * (1-c) + newz * c;
            rise = (focusZ-z) / tnorm;
        }
    }
    else
    {
    // calcualte ratios under which user and automatic camera positions should be blended
    REAL aratio = exp(-4*userCameraControl);
    REAL ratio = 1 - aratio;

    // blend
    pos=newpos*aratio + usernewpos*ratio;
    dir=newdir*aratio + usernewdir*ratio;
    z  =newz  *aratio + usernewz  *ratio;

    // newrise rise is calculated anew every frame, use a different blending
    if (userCameraControl > .01)
    {
        rise=newrise + (usernewrise-newrise)*exp(-ts/userCameraControl);
    }
    else
    {
        rise=newrise;
    }
    }

    // normalize direction
    dir=dir*(1/sqrt(dir.NormSquared()));

    centerPosLast=centerpos;
    centerPosRawLast_=CenterPos();

    // bound camera if that was not already done earlier
    if (!bound && se_ClampCamera(mode) )
        Bound( ts );
}



// acos with meaningful results for arguments a little outside [-1,1]
static inline REAL robust_acos(REAL arg) {
    if (arg>=1)
        return 0;
    else if (arg<=-1)
        return M_PI;
    else
        return acos(arg);
}

bool eCamera::ActiveGlance( eCoord & dir ) const
{
    if ( glanceMode < 0 )
        return false;
    if ( !glanceRequests_.empty() )
    {
        dir = glanceRequests_.back().dir;
        return true;
    }
    if ( glanceReturning_ )
    {
        dir = glanceReturnDir_;
        return true;
    }
    return false;
}

bool eCamera::GlanceKey( int key, bool down )
{
    uActionCamera * const actions[4] = { &se_glanceForward, &se_glanceBack, &se_glanceRight, &se_glanceLeft };
    if ( key < 0 || key > 3 )
        return false;
    return Act( actions[key], down ? 1 : 0 );
}

void eCamera::StopGlance()
{
    glanceRequests_.clear();
    glanceReturning_ = false;
    glancingForward = glancingBack = glancingLeft = glancingRight = false;
    glancingLast = false;
    returnGlanceRequest = false;
    smartGlanceReturn = false;
    smartGlanceOffset = eCoord(1,0);
    glanceSmooth = glanceSmoothAbs = 0;
    glanceDir_ = eCoord(1,0);
}

void eCamera::GlanceModeCheck()
{
    if ( glanceModeSeen_ == glanceMode )
        return;
    glanceModeSeen_ = glanceMode;
    glanceRequests_.clear();
    glanceReturning_ = false;
    glancingForward = glancingBack = glancingLeft = glancingRight = false;
}

void eCamera::Glance04( int key, bool pressed )
{
    for ( size_t i = 0; i < glanceRequests_.size(); ++i )
        if ( glanceRequests_[i].key == key )
        {
            glanceRequests_.erase( glanceRequests_.begin() + i );
            break;
        }

    // forward, back, right, left
    static eCoord const relDirs[4] = { eCoord(1,0), eCoord(-1,0), eCoord(0,-1), eCoord(0,1) };
    if ( pressed )
    {
        glanceReturning_ = false; // cancel any returning from glance
        eCoord baseDir = grid->GetDirection( grid->DirectionWinding( se_glanceStacking ? dir : CenterDir() ) );
        GlanceRequest request;
        request.key = key;
        request.dir = baseDir.Turn( relDirs[key] );
        glanceRequests_.push_back( request );
    }
    else if ( se_glanceReturn && glanceRequests_.empty() && key != 0 )
    {
        // align the camera with the cycle again by a forward glance
        glanceReturning_ = true;
        glanceReturnDir_ = grid->GetDirection( grid->DirectionWinding( CenterDir() ) );
    }
}

eCoord eCamera::NextDirIfGlancing( eCoord const & dir, eCoord const & targetDir, REAL ts ) const
{
    if( eCoord::F(dir, targetDir) < se_glanceSnap04 )
    {
        return targetDir;
    }

    switch (glanceMode) {
    case 0: {
            // glance keys rotate the camera with constant angular velocity
            REAL d = dir*targetDir;
            REAL arc = glanceAngularVelocity*ts;
            if (fabs(d)<arc && eCoord::F(dir,targetDir)>0) {
                return targetDir;
            } else {
                eCoord newdir = dir.Turn(1,(d>0) ? -arc : arc);
                newdir.Normalize();
                return newdir;
            }
    } case 1: {
            // glance keys rotate camera with angular velocity proportional to alpha
            REAL arc = robust_acos(eCoord::F(dir,targetDir)) * ts * glanceAngularVelocity / (M_PI_2);
            if (dir*targetDir>0)
                arc=-arc;
            return dir.Turn(cos(arc),sin(arc));
    } case 2: {
            // glance keys rotate camera with angular velocity =
            // glanceAngularVelocity * ((alpha<PI/2) ? sin(alpha) : glanceAngularVelocityBonus)
            REAL arc = glanceAngularVelocity*ts;
            eCoord newdir;
            if (eCoord::F(dir,targetDir)>0) {
                newdir = dir+targetDir*arc;
            } else if (dir*targetDir>0) {
                newdir = dir.Turn(1,-arc*glanceAngularVelocityBonus);
            } else {
                newdir = dir.Turn(1,arc*glanceAngularVelocityBonus);
            }
            newdir.Normalize();
            return newdir;
    } default:
        return targetDir;
    }
}

void eCamera::s_Timestep(eGrid *grid, REAL time){
    if (fabs(time-lastTime)>1) lastTime=time-.1;
    if (time>lastTime){
        eDebugLine::Update(time-lastTime);

        for(int i=grid->cameras.Len()-1;i>=0;i--){
            //con << time-lastTime<< '\n';
            eCamera *c = grid->cameras(i);
            c->Timestep(time-lastTime);
            su_FetchAndStoreSDLInput();
        }
        lastTime=time;
    }
}


#ifndef DEDICATED

// the volume of the player's own engine and of the other sounds of the player's own cycle, as 0.4's SOUND_SELF_FACTOR (1:
// as loud as before; 0.4's default is 0.25, with a mix that makes all engines together as loud as one)
static REAL se_soundSelfFactor = 1;
static tConfItem< REAL > se_soundSelfFactorConf( "SOUND_SELF_FACTOR", se_soundSelfFactor );

REAL se_SoundSelfFactor()
{
    return se_soundSelfFactor > 0 ? se_soundSelfFactor : 0;
}

#endif

void eCamera::SoundOwnUpdate()
{
#ifndef DEDICATED
    ePlayerNetID const * const player = netPlayer;
    soundOwnObject_ = player ? static_cast< eGameObject const * >( player->Object() ) : nullptr;
    soundHasPlayer_ = player != nullptr;
#endif
}

#ifndef DEDICATED

void eCamera::SoundMix(Uint8 *dest,unsigned int len){
    tASSERT_THIS();

    if (id>=0){
        eGameObject *c=Center();
        for(int i=grid->gameObjects.Len()-1;i>=0;i--){
            eGameObject *go=grid->gameObjects(i);
            SoundMixGameObject(dest,len,go);
        }
        if (c && c->id<0)
            SoundMixGameObject(dest,len,c);
    }
}


void eCamera::SoundMixGameObject(Uint8 *dest,unsigned int len,eGameObject *go){
    if(!go)
        return;
    
    eCoord vec((go->pos-pos).Turn(dir.Conj()));
    REAL dist_squared=vec.NormSquared()+(z-go->z)*(z-go->z);

    //dist_squared*=.1;
    if (dist_squared<1)
        dist_squared=1;

    REAL dist=sqrt(dist_squared);

#define MAXVOL .4

    REAL l=(dist*.5+vec.y)/dist_squared;
    REAL r=(dist*.5-vec.y)/dist_squared;

    if (l<0) l=0;
    if (r<0) r=0;
    if (l>MAXVOL) l=MAXVOL;
    if (r>MAXVOL) r=MAXVOL;

    if (go==Center()){
        if (mode==CAMERA_IN || mode==CAMERA_SMART_IN)
            l=r=.2;
        else if (mode!=CAMERA_FREE){
            l*=.9;
            r*=.9;
        }
        // SOUND_SELF_FACTOR: the player's own cycle (a camera of no player: the object it follows)
        if ( !soundHasPlayer_ || soundOwnObject_ == go )
        {
            REAL const factor = se_SoundSelfFactor();
            l *= factor;
            r *= factor;
        }
    }

    go->SoundMix(dest,len,id,r,l);
}


#endif

eCoord eCamera::CenterPos() const{
    return centerPos;
}

eCoord eCamera::CenterCycleDir() const{
    return CenterDir();
}

eCoord eCamera::CenterDir() const{
    eGameObject *go=Center();
    if (go)
        return go->Direction() ;
    else
        return eCoord(1,0);
}

eCoord eCamera::CenterCamDir() const{
    eGameObject *go=Center();
    if (go)
        return go->CamDir() ;
    else
        return eCoord(1,0);
}

eCoord eCamera::CenterCamTop() const{
    eGameObject *go=Center();
    if (go)
        return go->CamTop();
    else
        return eCoord(0,0);
}

eCoord eCamera::CenterCamPos() const{
    eGameObject *go=Center();
    if (go)
        return go->CamPos();
    else
        return eCoord(100,100);
}

REAL  eCamera::CenterCamZ() const{
    eGameObject *go=Center();
    if (go)
        return go-> CamZ();
    else
        return 1.5;
}

REAL  eCamera::CenterZ() const{
    eGameObject *go=Center();
    if (go)
        return go->z ;
    else
        return 1.5;
}

REAL  eCamera::CenterSpeed() const{
    eGameObject *go=Center();
    if (go)
        return go->Speed();
    else
        return 20;
}


bool eCamera::CenterAlive() const{
    eGameObject *go=Center();
    if (go)
        return go->Alive() ;
    else
        return false;
}


bool eCamera::CenterCockpitFixedBefore() const{
    eGameObject *go=Center();
    if (go)
        return go->RenderCockpitFixedBefore();
    else
        return true;
}

void eCamera::CenterCockpitFixedAfter() const{
    eGameObject *go=Center();
    if (go)
        go->RenderCockpitFixedAfter() ;
    else
        return;
}

// *** a player's own camera settings, in gRecord::ViewSetting's order

namespace
{
struct OwnSettingItem
{
    char const * name;      //!< the setting's name; 0: the player's own (not a global setting)
    REAL * real;
    bool * flag;
    int * integer;
};

OwnSettingItem const * OwnSettingItems()
{
    static OwnSettingItem const items[ eCamera::kOwnSettings ] = {
        { 0, 0, 0, 0 },     // the player's field of view (ePlayer::startFOV)
        { "CAMERA_CUSTOM_BACK", &s_customBack, 0, 0 },
        { "CAMERA_CUSTOM_RISE", &s_customRise, 0, 0 },
        { "CAMERA_CUSTOM_PITCH", &s_customPitch, 0, 0 },
        { "CAMERA_GLANCE_MODE", 0, 0, &glanceMode },
        { "CAMERA_CUSTOM_BACK_FROMSPEED", &s_customBackSpeed, 0, 0 },
        { "CAMERA_CUSTOM_RISE_FROMSPEED", &s_customRiseSpeed, 0, 0 },
        { "CAMERA_CUSTOM_ZOOM", &s_customZoom, 0, 0 },
        { "CAMERA_CUSTOM_TURN_SPEED", &s_customTurnSpeed, 0, 0 },
        { "CAMERA_CUSTOM_TURN_SPEED_180", &s_customTurnSpeed180, 0, 0 },
        { "CAMERA_GLANCE_BACK", &s_glanceBack, 0, 0 },
        { "CAMERA_GLANCE_RISE", &s_glanceRise, 0, 0 },
        { "CAMERA_GLANCE_BACK_FROMSPEED", &s_glanceBackSpeed, 0, 0 },
        { "CAMERA_GLANCE_RISE_FROMSPEED", &s_glanceRiseSpeed, 0, 0 },
        { "CAMERA_GLANCE_PITCH", &s_glancePitch, 0, 0 },
        { "CAMERA_IN_TURN_SPEED", &s_inTurnSpeed, 0, 0 },
        { "CAMERA_GLANCE_ANGULAR_VELOCITY", &glanceAngularVelocity, 0, 0 },
        { "CAMERA_GLANCE_ANGULAR_VELOCITY_BONUS", &glanceAngularVelocityBonus, 0, 0 },
        { "CAMERA_GLANCE_RETURN", 0, &se_glanceReturn, 0 },
        { "CAMERA_GLANCE_RETURN_STOP", &se_glanceReturnStop, 0, 0 },
        { "CAMERA_GLANCE_RETURN_STOP_SMART", &se_glanceReturnStopSmart, 0, 0 },
        { "CAMERA_GLANCE_STACKING", 0, &se_glanceStacking, 0 },
        { "CAMERA_GLANCE_TAKEOVER", 0, &se_takeOverGlancing, 0 },
        { "CAMERA_GLANCE_SNAP", 0, &se_glanceSnap, 0 },
        { "CAMERA_GLANCE_FORWARD_SNAP", 0, &se_glanceSnapForward, 0 },
        { "CAMERA_GLANCE_HOLD", 0, &se_holdGlancing, 0 },
        { "CAMERA_FOLLOW_MODEL_TURN", 0, &se_followModelTurn, 0 },
        { 0, 0, 0, 0 },     // the player's start camera (ePlayer::startCamera)
        { "CAMERA_SMART_GLANCING_BACK", &smartcamGlancingBack, 0, 0 },
        { "CAMERA_SMART_GLANCING_HEIGHT", &smartcamGlancingHeight, 0, 0 },
#ifndef DEDICATED
        { "PREDICT_OBJECTS", 0, &sr_predictObjects, 0 },
        { "LAG_O_METER", 0, &sr_laggometer, 0 },
#else
        { 0, 0, 0, 0 },
        { 0, 0, 0, 0 },
#endif
    };
    return items;
}

// the viewer's own values while a player's view holds the settings
float se_replayOwnSaved[ eCamera::kOwnSettings ];

float ItemValue( OwnSettingItem const & item )
{
    return item.real ? float( *item.real ) : item.flag ? ( *item.flag ? 1.f : 0.f ) : item.integer ? float( *item.integer ) : 0.f;
}

void SetItem( OwnSettingItem const & item, float value )
{
    if ( !std::isfinite( value ) )
        return;
    if ( item.real )
        *item.real = REAL( value );
    else if ( item.flag )
        *item.flag = value != 0;
    else if ( item.integer )
        *item.integer = int( std::floor( value + .5f ) );
}

// what PREDICT_OBJECTS and LAG_O_METER say is how the player drew the game: a replay never takes them
bool ReplayTakes( int i )
{
    return i < 30;
}
}

float eCamera::OwnSetting( int setting ) const
{
    if ( setting < 0 || setting >= kOwnSettings )
        return 0;
    if ( setting == 0 )
        return localPlayer ? float( localPlayer->startFOV ) : 0.f;
    if ( setting == 27 )
        return localPlayer ? float( localPlayer->startCamera ) : 0.f;
    return ItemValue( OwnSettingItems()[ setting ] );
}

void eCamera::ReplayOwnSettings( float const * values, bool const * have )
{
    OwnSettingItem const * items = OwnSettingItems();
    if ( !se_replayOwn )
    {
        // a save or a quit meanwhile keeps the viewer's own values in user.cfg
        for ( int i = 0; i < kOwnSettings; ++i )
        {
            se_replayOwnSaved[ i ] = ItemValue( items[ i ] );
            if ( items[ i ].name && ReplayTakes( i ) )
                tConfItemBase::Hold( tString( items[ i ].name ), tConfItemBase::Hold_Replay );
        }
        se_replayOwn = true;
    }
    for ( int i = 0; i < kOwnSettings; ++i )
        if ( ReplayTakes( i ) && items[ i ].name )
            SetItem( items[ i ], have[ i ] ? values[ i ] : se_replayOwnSaved[ i ] );
    REAL const fov = have[ 0 ] && std::isfinite( values[ 0 ] ) ? REAL( values[ 0 ] ) : s_replayFov;
    REAL const clamped = fov < 30 ? 30 : fov > 160 ? 160 : fov;
    if ( clamped != se_replayOwnFov )
    {
        se_replayOwnFov = clamped;
        se_replayOwnFovVersion++;
    }
}

void eCamera::ReplayOwnOff()
{
    if ( !se_replayOwn )
        return;
    OwnSettingItem const * items = OwnSettingItems();
    for ( int i = 0; i < kOwnSettings; ++i )
        if ( items[ i ].name && ReplayTakes( i ) )
        {
            // the held text back live only if no hold came after the replay's (a settings profile turned on meanwhile
            // keeps its value, and gets the viewer's own for its own end)
            if ( !tConfItemBase::Restore( tString( items[ i ].name ), tConfItemBase::Hold_Replay ) )
                SetItem( items[ i ], se_replayOwnSaved[ i ] );
        }
    se_replayOwn = false;
    // the replay's stock field of view again, at the next step
    se_replayFovVersion = -1;
}

bool eCamera::ReplayOwnOn()
{
    return se_replayOwn;
}

// gRecord::ViewKey's order (as eCamera::Act tells them)
uActionCamera * eCamera::ViewKeyAction( int key )
{
    uActionCamera * const keys[] = { &eCamera::se_glanceForward, &eCamera::se_glanceBack, &eCamera::se_glanceRight, &eCamera::se_glanceLeft,
                                     &eCamera::se_switchView, &eCamera::se_zoomIn, &eCamera::se_zoomOut, &eCamera::se_lookLeft,
                                     &eCamera::se_lookRight, &eCamera::se_lookUp, &eCamera::se_lookDown, &eCamera::se_moveLeft,
                                     &eCamera::se_moveRight, &eCamera::se_moveForward, &eCamera::se_moveBack, &eCamera::se_moveUp,
                                     &eCamera::se_moveDown };
    return key >= 0 && key < int( sizeof( keys ) / sizeof( keys[0] ) ) ? keys[ key ] : 0;
}

namespace
{
bool AnalogKey( int key )
{
    return key >= 5;
}

// the input system's step for a held analog key: the frame's time times its key sensitivity (uInput.cpp)
REAL const kKeySensitivity = 40;
}

bool eCamera::ReplayKey( int key, bool down )
{
    uActionCamera * const action = ViewKeyAction( key );
    if ( !action )
        return false;
    unsigned const bit = 1u << key;
    if ( bool( replayKeysHeld_ & bit ) == down )
        return true;
    replayKeysHeld_ = down ? replayKeysHeld_ | bit : replayKeysHeld_ & ~bit;
    // the view mode comes from the recorded modes
    if ( key == 4 )
        return true;
    // an analog key acts each step while held (ReplayHeldKeys) and once with -1 when it goes up, as uInput does
    if ( AnalogKey( key ) )
    {
        if ( !down )
            Act( action, -1 );
        return true;
    }
    Act( action, down ? 1 : 0 );
    return true;
}

void eCamera::ReplayHeldKeys( REAL ts )
{
    if ( !replayKeysHeld_ || ts <= 0 )
        return;
    for ( int key = 5; key < 17; ++key )
        if ( replayKeysHeld_ & ( 1u << key ) )
            Act( ViewKeyAction( key ), ts * kKeySensitivity );
}

void eCamera::ReplayKeysUp()
{
    for ( int key = 0; key < 17; ++key )
        if ( replayKeysHeld_ & ( 1u << key ) )
            ReplayKey( key, false );
    replayKeysHeld_ = 0;
    StopGlance();
}
