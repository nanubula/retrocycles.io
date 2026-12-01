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

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
  
***************************************************************************

*/

#ifndef ArmageTron_CAMERA_H
#define ArmageTron_CAMERA_H

typedef enum {CAMERA_IN=0, CAMERA_CUSTOM=1, CAMERA_FREE=2, CAMERA_FOLLOW=3,
              CAMERA_SMART=4,  CAMERA_SERVER_CUSTOM=5, CAMERA_SMART_IN=6, CAMERA_MER=7, CAMERA_COUNT=8 } eCamMode;

#include "eCoord.h"
//#include "uInput.h"
#include "rViewport.h"
#include "tList.h"
#include "nObserver.h"
#include <atomic>
#include <vector>

class ePlayer;
class ePlayerNetID;
class eGameObject;
class eNetGameObject;
class eCamera;
class eGrid;
class uActionCamera;
class uActionTooltip;

//! What a player's own camera does: its keys, its view mode, its settings and its pose, for the room's record
//! and the client's own recording. gViewCapture.cpp is the one sink. The numbers are those of gRecord::ViewKey and
//! gRecord::ViewSetting. A replay's camera says nothing.
class eCameraViewSink
{
public:
    virtual ~eCameraViewSink() {}
    //! whether the sink wants anything of this player's camera now (false: the camera skips the work)
    virtual bool Wanted( ePlayer const * player ) = 0;
    virtual void Key( ePlayer const * player, int key, bool down ) = 0;
    virtual void Mode( ePlayer const * player, int mode ) = 0;
    virtual void Setting( ePlayer const * player, int setting, float value ) = 0;
    //! the eye, where it looks (yaw from the x axis, pitch up; radians) and the field of view (degrees), as drawn
    virtual void Pose( ePlayer const * player, float x, float y, float z, float yaw, float pitch, float fov ) = 0;
};

//extern REAL se_cameraRise; // how far down does the current camera look?
//extern REAL se_cameraZ;

// extern List<eCamera> se_cameras;

class eCamera{
protected:
    static uActionCamera se_lookUp,se_lookDown,se_lookLeft,se_lookRight,
    se_moveLeft,se_moveRight,se_moveUp,se_moveDown,se_moveForward,se_moveBack,
    se_zoomIn,se_zoomOut,
    se_glanceLeft,se_glanceRight,se_glanceBack,se_glanceForward,
    se_switchView;
    static uActionTooltip se_glanceLeftTooltip, se_glanceRightTooltip, se_glanceBackTooltip, se_glanceForwardTooltip, se_switchViewTooltip;

    int id;
    //  tCHECKED_PTR(eGameObject) foot;
    tCHECKED_PTR(eGrid)           grid;
    //eGameObject *center;
    nObserverPtr< ePlayerNetID>	netPlayer;
    tCHECKED_PTR(ePlayer)         localPlayer;
    // mutable nObserverPtr<eNetGameObject> center; // the game object we watch
    tJUST_CONTROLLED_PTR<eGameObject> center; // the game object we watch

    // mutable int  centerID; // the game id of the object we are watching
    //int        lastCenterID; // the game id of the object we are watching
    REAL         lastSwitch; // the last center switch
    REAL         zNear	;	 // near clipping plane
    eCamMode     mode   ;    // current view mode

    eCoord pos;       // Position
    eCoord lastPos;  // last rendered position
    eCoord dir;       // direction
    eCoord top;       // vector (top,1) is top of camera (limits views)
    REAL  z,rise;    // height above the floor and whether we look up or down
    REAL  fov;       // field of vision;

    REAL turning;   // number of turns in the last seconds
    REAL smoothTurning; //that value smoothed


    REAL distance;    // distance travelled so far
    REAL lastrendertime; // the time this was last rendered

    REAL smartcamSkewSmooth, smartcamIncamSmooth, smartcamFrontSmooth, centerSpeedSmooth;
    eCoord centerDirSmooth;
    eCoord centerDirLast;
    eCoord centerPos;
    eCoord centerPosSmooth;

    tCHECKED_PTR(rViewport) vp;

    eCoord centerPosLast;      //!< last frame's centerpos (the smoothed point the cameras look ahead to)
    eCoord centerPosRawLast_;  //!< last frame's CenterPos() (the cycle itself): 0.4's glance moves with it
    REAL  userCameraControl;
    REAL  centerIncam;

    bool glancingLeft,glancingRight,glancingBack,glancingForward;
    REAL glanceSmooth, glanceSmoothAbs;
    eCoord glanceDir_;
    
    bool glancingLast;
    eCoord glanceDirAbs, glanceDirLast;
    bool returnGlanceRequest;
    bool smartGlanceReturn;   // smart camera: easing a held glance back after release
    eCoord smartGlanceOffset; // smart camera: the turn a held glance adds, eased out after release
    bool takenOverDrive_;     // a turn took over the glance: follow the driving direction until the cycle's turning model catches up

    // the glance of 0.4 (CAMERA_GLANCE_MODE 0 and up): it turns the camera itself towards the glance direction
    struct GlanceRequest { int key; eCoord dir; };
    std::vector< GlanceRequest > glanceRequests_; //!< the glance keys held, the last pressed last
    bool glanceReturning_;                         //!< glancing forward after the last glance key went up (CAMERA_GLANCE_RETURN)
    eCoord glanceReturnDir_;
    int glanceModeSeen_;                           //!< CAMERA_GLANCE_MODE when the glance state was last set
    void GlanceModeCheck();                        //!< a new CAMERA_GLANCE_MODE: no glance of either kind is held any more
    bool ActiveGlance( eCoord & dir ) const;       //!< the direction the camera glances in, false if none
    void Glance04( int key, bool pressed );        //!< a glance key (0 forward, 1 back, 2 right, 3 left) went down or up
    eCoord NextDirIfGlancing( eCoord const & dir, eCoord const & targetDir, REAL ts ) const;

    // what viewSink was last told of this camera
    unsigned viewKeysHeld_ = 0;                    //!< the camera keys held, one bit per gRecord::ViewKey
    int viewModeSaid_ = -1;
    float viewSettingsSaid_[ 32 ];                 //!< 1e30: not told yet (all again at each new life of the cycle)
    bool viewWasWanted_ = false;                   //!< ViewWanted() at the last main picture
    unsigned replayKeysHeld_ = 0;                  //!< a replay's player's view: the recorded camera keys held
    int replayOwnFovSeen_ = -1;                    //!< the own view's field of view this camera took
    static uActionCamera * ViewKeyAction( int key );   //!< a camera key by its gRecord::ViewKey
    bool ViewWanted() const;                       //!< viewSink wants this camera's view
    void ViewKey( int key, bool down );            //!< a camera key, told only when it changes and is wanted
    void ViewFrame( eCoord const & eye, eCoord const & look );  //!< the mode, settings and pose as drawn
    float drawn_[ 6 ] = { 0, 0, 0, 0, 0, 0 };      //!< the main picture's eye (x, y, z), yaw, pitch and fov as drawn
    bool haveDrawn_ = false;

    bool renderingMain_;	// flag indicating whether the current rendering process is the main process or just a mirror effect

    static bool InterestingToWatch(eGameObject const * g);

    eCoord Glance( eCoord const & in, eCoord const & glanceDir ) const;

    void Bound( REAL dt ); //!< make sure the camera is inside the arena and has clear line of sight
    void Bound( REAL dt, eCoord & pos ); //!< make sure pos is inside the arena and has clear line of sight

    void MyInit();
public:
    bool CenterIncamOnTurn();
    bool WhobbleIncam();
    bool AutoSwitchIncam();

    bool RenderingMain() const { return renderingMain_;  }
    //! the last main picture's camera as drawn, with its glance: eye x, y, z, yaw and pitch (radians, as a pose of the
    //! player's own view has them) and fov. False: nothing drawn yet
    bool Drawn( float out[ 6 ] ) const;
    void SetRenderingMain( bool f ){ renderingMain_ = f; }

    const ePlayerNetID* Player() const;
    const ePlayer* LocalPlayer() const;

    eCamera(eGrid *grid, rViewport *vp,ePlayerNetID *owner,ePlayer *lp,eCamMode m=CAMERA_IN);
    virtual ~eCamera();

    eGameObject * Center() const;

    eCoord CenterPos() const;
    eCoord CenterDir() const;
    virtual eCoord CenterCycleDir() const;

    virtual REAL SpeedMultiplier() const { return 1; }

    eCoord CenterCamDir() const;
    eCoord CenterCamTop() const;
    eCoord CenterCamPos() const;
    REAL  CenterCamZ() const;

    REAL  CenterZ() const;
    REAL  CenterSpeed() const;

    const eCoord& CameraDir() const {return dir;}
    eCamMode GetCamMode() const {return mode;}
    const eCoord& CameraPos() const {return pos;}
    eCoord        CameraGlancePos() const {return Glance(pos, glanceDir_);}
    REAL          CameraZ  () const {return z;}

    bool CenterAlive() const;

    bool CenterCockpitFixedBefore() const;
    void CenterCockpitFixedAfter() const;

    void SwitchView();
    void SwitchCenter(int d);
    //! a spectator's choice, as the turn keys make it: the next or previous cycle. False while the camera's player rides.
    bool WatchStep( int d );
    //! a spectator's choice: this object, if it can be watched. False while the camera's player rides.
    bool WatchObject( eGameObject * object );
    //! whether the camera's player has no cycle of its own to follow
    bool WatchFree() const;
    int ModeNumber() const {return int( mode );}   //!< the view mode (eCamMode)
    //! where the camera stands and looks, and its smoothing: a camera made again (a replay's seek) goes on from there
    struct Pose
    {
        eCoord pos, lastPos, dir, top, centerDirSmooth, centerDirLast, centerPos, centerPosSmooth, centerPosLast, centerPosRawLast;
        REAL z = 0, rise = 0, fov = 0, turning = 0, smoothTurning = 0, distance = 0, zNear = 0, lastSwitch = 0;
        REAL smartcamSkewSmooth = 0, smartcamIncamSmooth = 0, smartcamFrontSmooth = 0, centerSpeedSmooth = 0;
        REAL userCameraControl = 0, centerIncam = 0;
    };
    void GetPose( Pose & p ) const;
    void SetPose( Pose const & p );
    //! the near clipping plane is never nearer than this (0: as the camera finds it). A replay's scripted view
    //! far above the floor sets it, so the depth buffer keeps surfaces close together apart at a distance.
    static REAL nearFloor;
    //! a replay's stock field of view (a scripted view without its own keeps it, whatever REPLAY_CAMERA_VIEW says)
    static REAL ReplayStockFov();

    // *** a player's own view in a replay: the game's own camera with the player's
    // settings and the player's camera keys at their recorded times, as in the player's game
    enum { kOwnSettings = 32 };                    //!< gRecord::ViewSetting_Count; the settings in its order
    //! this camera's player's setting now (gRecord::ViewSetting), as a view event says it
    float OwnSetting( int setting ) const;
    //! the player's settings for the replay's cameras (have: the ones known); the viewer's own values are kept and
    //! come back at ReplayOwnOff. The replay's stock camera (REPLAY_CAMERA_VIEW) is out meanwhile
    static void ReplayOwnSettings( float const * values, bool const * have );
    static void ReplayOwnOff();
    static bool ReplayOwnOn();
    //! a recorded camera key (gRecord::ViewKey) down or up; SWITCH_VIEW does nothing (the recorded modes say it). False:
    //! no such key
    bool ReplayKey( int key, bool down );
    //! once a game step: the held analog keys (zoom, look, move) act, as the input system makes them each frame
    void ReplayHeldKeys( REAL ts );
    //! all recorded keys up, no glance left
    void ReplayKeysUp();
    //! drawn over the world as soon as the grid is drawn, with its matrices and depth (the replay's explosions and
    //! name labels: drawn earlier, the walls and cycles drawn after them would paint over them); in the order added
    typedef void ( *AfterWorld )( eCamera const * cam );
    static void AddAfterWorld( AfterWorld step );
    //! where a player's own camera reports what it does; 0: nowhere
    static eCameraViewSink * viewSink;
    //! the part of the screen it draws into (a replay's split view draws it twice, into each half)
    rViewport * Viewport() const { return vp; }
    void SetViewport( rViewport * v ) { vp = v; }
    //! the camera at its center, set back as its mode wants, as a new camera starts
    void PlaceBehindCenter();
    bool Act(uActionCamera *act,REAL x);
    //! a glance key (0 forward, 1 back, 2 right, 3 left) went down or up, as the player's glance bindings do it
    //! through Act (a replay's viewer: the page holds the keys, gReplay::Glance)
    bool GlanceKey( int key, bool down );
    //! no glance of either kind is held any more, and the view looks ahead at once (a replay's scripted view starts)
    void StopGlance();

#ifndef DEDICATED
    void Render();
    void SoundMix(unsigned char *dest,unsigned int len);
private:
    void SoundMixGameObject(unsigned char *dest,unsigned int len,eGameObject *go);
public:
#endif

    virtual void Timestep(REAL ts);

    REAL Dist(){return distance;}

    /*
    static int    Number(){return se_cameras.Len();}
    static const eCoord& PosNum(int i){
      if (i<se_cameras.Len())
        return se_cameras(i)->lastPos;
      else
        return se_zeroCoord;
    }
    static const eCoord& DirNum(int i){
      if (i<se_cameras.Len())
        return se_cameras(i)->dir;
      else
        return se_zeroCoord;
    }

    static REAL HeightNum(int i){
      if (i<se_cameras.Len())
        return se_cameras(i)->z;
      else
        return 0;
    }
    */

    static void s_Timestep(eGrid *grid, REAL time);

private:
    //! make sure CenterPos() + dirFromTarget() is visible from pos
    bool Bound( REAL ratio, eCoord & pos, eCoord const & dirFromTarget, REAL & hitCache );

    enum HitCacheSize{ hitCacheSize = 3 };
    REAL hitCache_[hitCacheSize];

    // the player's own cycle for the sound mixer (SOUND_SELF_FACTOR), set on the main thread: the mixer only compares
    // pointers with it and never reads the player
    std::atomic< bool > soundHasPlayer_;
    std::atomic< eGameObject const * > soundOwnObject_;
    void SoundOwnUpdate();
};

#ifndef DEDICATED
//! SOUND_SELF_FACTOR, never below 0: what SoundMixGameObject multiplies the volume of the player's own cycle with
REAL se_SoundSelfFactor();
#endif

/*
inline int    NumberOfCameras(){return eCamera::Number();}
inline const eCoord& CameraPos(int i){return eCamera::PosNum(i);}
inline const eCoord& CameraDir(int i){return eCamera::DirNum(i);}
inline REAL CameraHeight(int i){return eCamera::HeightNum(i);}
*/


#endif
