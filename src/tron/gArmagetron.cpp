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

#include "gStuff.h"
#include "tSysTime.h"
#include "tDirectories.h"
#include "tLocale.h"
#include "rViewport.h"
#include "rConsole.h"
#include "gGame.h"
#include "gBrowser.h"
#include "gHudMenu.h"
#if defined( AA_PAGE_HOST ) && defined( __linux__ ) && !defined( __EMSCRIPTEN__ )
#include "gPageHostLinux.h"
#endif
#include "gLogo.h"
#include "eSound.h"
#include "rScreen.h"
#include "rSysdep.h"
#include "uInputQueue.h"
//#include "eTess.h"
#include "rTexture.h"
#include "tConfiguration.h"
#include "tRandom.h"
#include "tRecorder.h"
#include "tCommandLine.h"
#include "tToDo.h"
#include "eAdvWall.h"
#include "eGameObject.h"
#include "eTimer.h"
#include "uMenu.h"
#include "ePlayer.h"
#include "gLanguageMenu.h"
#include "gAICharacter.h"
#include "gCycle.h"
#ifdef AA_SDL3
#include "gCrashReport.h"
#include "gDesktopUpdate.h"
#include "gDesktopTaskbar.h"
#include "gIntegrityClient.h"
#include "gSettingsImport.h"
#endif
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
#include "gClipViewer.h"
#endif
//#include <unistd>
#include <stdio.h>
#include <stdlib.h>
#include <fstream>

#include "nServerInfo.h"
#include "nSocket.h"
#include "gPlatformEvents.h"
#include "gReplay.h"
#include "gVideoExport.h"
#include "thirdparty/nlohmann/json.hpp"

#include <cmath>
#include <iterator>
#include <vector>

#ifndef DEDICATED
#include "rRender.h"
#include "rSDL.h"
#endif

// data structure for command line parsing
class gMainCommandLineAnalyzer: public tCommandLineAnalyzer
{
public:
    bool     fullscreen_;
    bool     windowed_;
    bool     use_directx_;
    bool     dont_use_directx_;

    gMainCommandLineAnalyzer()
    {
        windowed_ = false;
        fullscreen_ = false;
        use_directx_ = false;
        dont_use_directx_ = false;
    }


private:
    bool DoAnalyze( tCommandLineParser & parser, int pass ) override
    {
        if(pass > 0)
            return false;

        if ( parser.GetSwitch( "-fullscreen", "-f" ) )
        {
            fullscreen_=true;
        }
        else if ( parser.GetSwitch( "-window", "-w" ) ||  parser.GetSwitch( "-windowed") )
        {
            windowed_=true;
        }
#ifdef WIN32
        else if ( parser.GetSwitch( "+directx") )
        {
            use_directx_=true;
        }
        else if ( parser.GetSwitch( "-directx") )
        {
            dont_use_directx_=true;
        }
#endif
        else
        {
            return false;
        }

        return true;
    }

    void DoHelp( std::ostream & s ) override
    {                                      //
#ifndef DEDICATED
        s << "-f, --fullscreen             : start in fullscreen mode\n";
        s << "-w, --window, --windowed     : start in windowed mode\n\n";
#ifdef WIN32
        s << "+directx, -directx           : enable/disable usage of DirectX for screen\n"
        << "                               initialisation under MS Windows\n\n";
        s << "\n\nYes, I know this looks ugly. Sorry about that.\n";
#endif
#endif
    }
};

static gMainCommandLineAnalyzer commandLineAnalyzer;

// a replay instead of the menus (gReplay.h): --replay <file>, repeatable, the rounds in that order. The client
// exits after the last round with --replay-exit. --replay-speed and --replay-seek-test are for the test runs.
static std::vector< tString > sg_replayFiles;
#ifndef DEDICATED
static size_t sg_replayNext = 0;
static bool sg_replayExit = false;
static bool sg_replaySeekTest = false;
static double sg_replayStartSpeed = 1;
static std::vector< double > sg_replayShots;   // round times of the first round to take a screenshot at

// A video or a still of the first round's window instead of watching it (gVideoExport.h), written to a file from
// the command line. --replay-video <file.mp4> with --replay-video-from and
// --replay-video-seconds or --replay-video-to (round seconds), --replay-video-size WxH, --replay-video-fps, the camera
// by --replay-video-follow <record id>, --replay-video-follow-name <name> (the round's player of that name),
// --replay-video-camera <name> or --replay-video-view <spec JSON> (gReplay::View). --replay-still <file.jpg> instead:
// one picture of the window at --replay-still-at (round seconds, or auto: gReplay::StillAt), drawn from
// --replay-still-lead seconds before it (the camera settles). The client quits as soon as the file is written.
static tString sg_videoPath, sg_stillPath;
static double sg_videoFrom = 0, sg_videoSeconds = 8, sg_videoTo = -1, sg_stillAt = -1, sg_stillLead = 2;
static bool sg_stillAuto = true;
static int sg_videoWidth = 640, sg_videoHeight = 360, sg_videoFps = 30, sg_videoFollow = -1;
static tString sg_videoCamera, sg_videoView, sg_videoFollowName;

class gReplayCommandLineAnalyzer: public tCommandLineAnalyzer
{
private:
    bool DoAnalyze( tCommandLineParser & parser, int pass ) override
    {
        if ( pass > 0 )
            return false;
        tString value;
        if ( parser.GetOption( value, "--replay" ) )
            sg_replayFiles.push_back( value );
        else if ( parser.GetOption( value, "--replay-speed" ) )
            sg_replayStartSpeed = atof( value );
        else if ( parser.GetSwitch( "--replay-exit" ) )
            sg_replayExit = true;
        else if ( parser.GetSwitch( "--replay-seek-test" ) )
            sg_replaySeekTest = true;
        else if ( parser.GetOption( value, "--replay-shot" ) )
            sg_replayShots.push_back( atof( value ) );
        else if ( parser.GetOption( value, "--replay-video" ) )
        {
            sg_videoPath = value;
            sg_replayExit = true;
        }
        else if ( parser.GetOption( value, "--replay-still" ) )
        {
            sg_videoPath = value;
            sg_stillPath = value;
            sg_replayExit = true;
        }
        else if ( parser.GetOption( value, "--replay-still-at" ) )
        {
            sg_stillAuto = std::string( value ) == "auto";
            sg_stillAt = sg_stillAuto ? -1 : atof( value );
        }
        else if ( parser.GetOption( value, "--replay-still-lead" ) )
            sg_stillLead = atof( value );
        else if ( parser.GetOption( value, "--replay-video-from" ) )
            sg_videoFrom = atof( value );
        else if ( parser.GetOption( value, "--replay-video-seconds" ) )
            sg_videoSeconds = atof( value );
        else if ( parser.GetOption( value, "--replay-video-to" ) )
            sg_videoTo = atof( value );
        else if ( parser.GetOption( value, "--replay-video-follow-name" ) )
            sg_videoFollowName = value;
        else if ( parser.GetOption( value, "--replay-video-size" ) )
            sscanf( value, "%dx%d", &sg_videoWidth, &sg_videoHeight );
        else if ( parser.GetOption( value, "--replay-video-fps" ) )
            sg_videoFps = atoi( value );
        else if ( parser.GetOption( value, "--replay-video-follow" ) )
            sg_videoFollow = atoi( value );
        else if ( parser.GetOption( value, "--replay-video-camera" ) )
            sg_videoCamera = value;
        else if ( parser.GetOption( value, "--replay-video-view" ) )
            sg_videoView = value;
        else
            return false;
        return true;
    }

    void DoHelp( std::ostream & s ) override
    {
        s << "--replay <file>              : play this game record (.rcgr) instead of showing the menus;\n"
          << "                               repeat it for the next rounds\n"
          << "--replay-exit                : quit after the last round of the replay\n\n";
    }
};

static gReplayCommandLineAnalyzer sg_replayAnalyzer;

//! reads the next file of the command line into the player; false if there is none or it cannot be played
static bool sg_ReplayLoadNext()
{
    while ( sg_replayNext < sg_replayFiles.size() )
    {
        tString const & path = sg_replayFiles[ sg_replayNext++ ];
        std::ifstream in( static_cast< char const * >( path ), std::ios::binary );
        std::string bytes( ( std::istreambuf_iterator< char >( in ) ), std::istreambuf_iterator< char >() );
        std::string error;
        if ( !in && bytes.empty() )
        {
            con << "REPLAY: cannot read " << path << "\n";
            continue;
        }
        if ( gReplay::Load( reinterpret_cast< uint8_t const * >( bytes.data() ), bytes.size(), error ) )
        {
            con << "REPLAY: " << path << "\n";
            uint8_t const * data = reinterpret_cast< uint8_t const * >( bytes.data() );
            // the video job's caller picks its camera from the round's players
            if ( sg_videoPath.Len() > 1 && sg_stillPath.Len() <= 1 )
                std::printf( "REPLAY: info %s\n", gReplay::InfoJson( data, bytes.size() ).c_str() );
            if ( sg_videoPath.Len() > 1 && sg_replayNext == 1 )
            {
                if ( sg_videoTo >= 0 )
                    sg_videoSeconds = sg_videoTo - sg_videoFrom;
                if ( sg_videoFollowName.Len() > 1 && sg_videoFollow < 0 )
                {
                    sg_videoFollow = gReplay::PlayerNamed( data, bytes.size(), std::string( sg_videoFollowName ) );
                    if ( sg_videoFollow < 0 )
                        std::printf( "REPLAY: video: no player named %s\n", static_cast< char const * >( sg_videoFollowName ) );
                }
            }
            // the still's moment: the window's last crash on camera, else its end
            if ( sg_stillPath.Len() > 1 && sg_replayNext == 1 )
            {
                double eye[3], target[3];
                bool pose = false;
                if ( sg_videoView.Len() > 1 )
                {
                    nlohmann::json const view = nlohmann::json::parse( std::string( sg_videoView ), nullptr, false );
                    auto place = []( nlohmann::json const & v, double * out )
                    {
                        if ( !v.is_array() || v.size() != 3 )
                            return false;
                        for ( int i = 0; i < 3; ++i )
                        {
                            if ( !v[i].is_number() )
                                return false;
                            out[i] = v[i].get< double >();
                        }
                        return true;
                    };
                    pose = view.is_object() && view.contains( "eye" ) && view.contains( "target" ) && place( view["eye"], eye ) && place( view["target"], target );
                }
                if ( sg_stillAuto )
                    sg_stillAt = gReplay::StillAt( data, bytes.size(), sg_videoFrom, sg_videoFrom + sg_videoSeconds, sg_videoFollow, pose ? eye : nullptr, pose ? target : nullptr );
                if ( sg_stillAt < 0 )
                    sg_stillAt = sg_videoFrom + sg_videoSeconds;
                std::printf( "REPLAY: still at %.2f, following %d\n", sg_stillAt, sg_videoFollow );
            }
            std::fflush( stdout );
            return true;
        }
    }
    return false;
}

// once a frame while the replay plays: the next round of the command line, the exit, the test steps
static void sg_ReplayPerFrame()
{
    // the command line's replay only
    if ( !gReplay::On() || sg_replayFiles.empty() )
        return;

    static double frameStart = 0, frameSum = 0;
    static int frames = 0;
    double const now = tRealSysTimeFloat();
    if ( frameStart > 0 && !gReplay::AtEnd() )
    {
        frameSum += now - frameStart;
        ++frames;
        if ( frames == 300 )
        {
            std::printf( "REPLAY: frame %.3f ms (300 frames)\n", frameSum / frames * 1000 );
            std::fflush( stdout );
            frames = 0;
            frameSum = 0;
        }
    }
    frameStart = now;

    // the screenshots of a test run, once each, in the first round
    static size_t shot = 0;
    static double shotFrom = -1;
    if ( shot < sg_replayShots.size() && gReplay::Time() >= sg_replayShots[ shot ] && !gReplay::AtEnd() )
    {
        // a frame later, so the frame shown is the one at that time
        if ( shotFrom < 0 )
            shotFrom = now;
        else
        {
            sr_screenshotIsPlanned = true;
            std::printf( "REPLAY: screenshot at %.3f s\n", gReplay::Time() );
            ++shot;
            shotFrom = -1;
        }
    }

    if ( sg_replaySeekTest )
    {
        // the round swept in a mixed order, 21 places from start to end, then a drag: 60 small steps back and on,
        // one a frame. Each seek's time comes in the log.
        static int step = 0;
        static double next = 0;
        if ( gReplay::Length() > 0 && now > next && step < 21 + 60 )
        {
            if ( step < 21 )
            {
                next = now + .3;
                gReplay::Seek( gReplay::Length() * ( ( step * 8 ) % 21 ) / 20.0 );
            }
            else
            {
                // a drag over the timeline: back and on by about 1.3 % of the round at a time
                int const k = step - 21;
                double const at = gReplay::Length() * ( .5 + .4 * std::sin( k * .2 ) );
                gReplay::Seek( at );
            }
            ++step;
        }
    }

    if ( !gReplay::HasNext() && sg_replayNext < sg_replayFiles.size() )
        sg_ReplayLoadNext();
    else if ( gReplay::AtEnd() && !gReplay::HasNext() && sg_replayExit && !sg_replaySeekTest && sg_videoPath.Len() <= 1 )
        gReplay::Close();
}

#if defined( AA_GLES2 ) && defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
// the command line's video or still: started a few frames into the first round, the client exits when it is done
static void sg_ReplayVideoPerFrame()
{
    if ( sg_videoPath.Len() <= 1 || !gReplay::On() )
        return;
    static int state = 0, wait = 0;
    static double started = tSysTimeFloat();
    // a round that never comes up (its map could not be loaded: the game shows that instead) is a failed job
    if ( state == 0 && !gReplay::RoundLive() && tSysTimeFloat() - started > 30 )
    {
        std::printf( "REPLAY: video failed: the round did not come up (its map?)\n" );
        std::fflush( stdout );
        std::_Exit( 1 );
    }
    if ( state == 0 && gReplay::Length() > 0 && gReplay::RoundLive() && ++wait > 3 )
    {
        state = 1;
        if ( sg_videoFollow >= 0 && !gReplay::Follow( sg_videoFollow ) )
            std::printf( "REPLAY: video: no cycle %d to follow\n", sg_videoFollow );
        if ( sg_videoCamera.Len() > 1 && !gReplay::Camera( std::string( sg_videoCamera ) ) )
            std::printf( "REPLAY: video: no camera %s\n", static_cast< char const * >( sg_videoCamera ) );
        if ( sg_videoView.Len() > 1 && !gReplay::View( std::string( sg_videoView ) ) )
            std::printf( "REPLAY: video: bad view %s\n", static_cast< char const * >( sg_videoView ) );
        gVideoJob job;
        job.width = sg_videoWidth;
        job.height = sg_videoHeight;
        job.fps = sg_videoFps;
        job.bitrate = 1500000;
        job.from = sg_videoFrom;
        job.seconds = std::min( sg_videoSeconds, gReplay::Length() - sg_videoFrom );
        job.path = std::string( sg_videoPath );
        if ( sg_stillPath.Len() > 1 )
        {
            // the last of the frames from the lead on shows the still's moment
            double const at = std::max( 0., std::min( sg_stillAt, gReplay::Length() ) );
            job.still = true;
            job.from = std::max( 0., at - std::max( 0., sg_stillLead ) );
            job.seconds = at - job.from + 1.0 / std::max( 1, sg_videoFps );
        }
        std::string error;
        if ( !gVideoExport::Start( job, error ) )
        {
            std::printf( "REPLAY: video not started: %s\n", error.c_str() );
            std::fflush( stdout );
            std::_Exit( 1 );
        }
        std::fflush( stdout );
        return;
    }
    if ( state == 1 )
    {
        gVideoExport::Frame();
        if ( !gVideoExport::Running() )
        {
            // the file is done: out at once (the game's teardown hung once in ~30 runs, main thread on a futex);
            // the exit code says whether the file is there
            std::ifstream file( static_cast< char const * >( sg_videoPath ), std::ios::binary | std::ios::ate );
            bool const made = file && file.tellg() > 0;
            std::printf( "REPLAY: video %s\n", made ? "done" : "failed" );
            std::fflush( stdout );
            std::_Exit( made ? 0 : 1 );
        }
    }
}
static rPerFrameTask sg_replayVideoTask( &sg_ReplayVideoPerFrame );
#endif

static rPerFrameTask sg_replayTask( &sg_ReplayPerFrame );

static void sg_Replay()
{
    if ( !sg_ReplayLoadNext() )
        return;
    gReplay::Speed( sg_replayStartSpeed );
    sg_ReplayGame();
}
#endif

#ifdef AA_SDL3
//! a room's address to join directly; the same path gBrowser.cpp takes
class gRejoinServerInfo : public nServerInfoBase
{
public:
    gRejoinServerInfo( tString const & host, int port )
    {
        SetConnectionName( host );
        SetPort( port );
    }
};
#endif

extern bool sr_useDirectX; // rScreen.cpp
#ifdef WIN32
static tConfItem<bool> udx("USE_DIRECTX","makes use of the DirectX input "
                           "fuctions; causes some graphic cards to fail to work (VooDoo 3,...)",
                           sr_useDirectX);
#endif

extern void exit_game_objects(eGrid *grid);

enum gConnection
{
    gLeave,
    gDialup,
    gISDN,
    gDSL
    // gT1
};

// initial setup menu
void sg_StartupPlayerMenu()
{
    uMenu firstSetup("$first_setup", false);
    firstSetup.SetBot(-.2);
    
    uMenuItemExit e2(&firstSetup, "$menuitem_accept", "$menuitem_accept_help");
    
    ePlayer * player = ePlayer::PlayerConfig(0);
    tASSERT( player );

    gConnection connection = gDSL;

    uMenuItemSelection<gConnection> net(&firstSetup, "$first_setup_net", "$first_setup_net_help", connection );
    if ( !st_FirstUse )
    {
        net.NewChoice( "$first_setup_leave", "$first_setup_leave_help", gLeave );
        connection = gLeave;
    }
    net.NewChoice( "$first_setup_net_dialup", "$first_setup_net_dialup_help", gDialup );
    net.NewChoice( "$first_setup_net_isdn", "$first_setup_net_isdn_help", gISDN );
    net.NewChoice( "$first_setup_net_dsl", "$first_setup_net_dsl_help", gDSL );

    tString keyboardTemplate("keys_cursor.cfg");
    uMenuItemSelection<tString> k(&firstSetup, "$first_setup_keys", "$first_setup_keys_help", keyboardTemplate );
    if ( !st_FirstUse )
    {
        k.NewChoice( "$first_setup_leave", "$first_setup_leave_help", tString("") );
        keyboardTemplate="";
    }
    k.NewChoice( "$first_setup_keys_cursor", "$first_setup_keys_cursor_help", tString("keys_cursor.cfg") );
    k.NewChoice( "$first_setup_keys_wasd", "$first_setup_keys_wasd_help", tString("keys_wasd.cfg") );
    k.NewChoice( "$first_setup_keys_zqsd", "$first_setup_keys_zqsd_help", tString("keys_zqsd.cfg") );
    k.NewChoice( "$first_setup_keys_cursor_single", "$first_setup_keys_cursor_single_help", tString("keys_cursor_single.cfg") );
    // k.NewChoice( "$first_setup_keys_both", "$first_setup_keys_both_help", tString("keys_twohand.cfg") );
    k.NewChoice( "$first_setup_keys_x", "$first_setup_keys_x_help", tString("keys_x.cfg") );

    tColor leave(0,0,0,0);
    tColor color(1,0,0);
    uMenuItemSelection<tColor> c(&firstSetup,
                                 "$first_setup_color",
                                 "$first_setup_color_help",
                                 color);   

    if ( !st_FirstUse )
    {
        color = leave;
        c.NewChoice( "$first_setup_leave", "$first_setup_leave_help", leave );
    }

    c.NewChoice( "$first_setup_color_red", "", tColor(1,0,0) );
    c.NewChoice( "$first_setup_color_blue", "", tColor(0,0,1) );
    c.NewChoice( "$first_setup_color_green", "", tColor(0,1,0) );
    c.NewChoice( "$first_setup_color_yellow", "", tColor(1,1,0) );
    c.NewChoice( "$first_setup_color_orange", "", tColor(1,.5,0) );
    c.NewChoice( "$first_setup_color_purple", "", tColor(.5,0,1) );
    c.NewChoice( "$first_setup_color_magenta", "", tColor(1,0,1) );
    c.NewChoice( "$first_setup_color_cyan", "", tColor(0,1,1) );
    c.NewChoice( "$first_setup_color_white", "", tColor(1,1,1) );
    c.NewChoice( "$first_setup_color_dark", "", tColor(0,0,0) );
    
    if ( st_FirstUse )
    {
        for(int i=tRandomizer::GetInstance().Get(4); i>=0; --i)
        {
            c.LeftRight(1);
        }
    }

    uMenuItemString n(&firstSetup,
                      "$player_name_text",
                      "$player_name_help",
                      player->name, 16);
    
    uMenuItemExit e(&firstSetup, "$menuitem_accept", "$menuitem_accept_help");
    
    firstSetup.Enter();

    // apply network rates
    switch(connection)
    {
    case gDialup:
        sn_maxRateIn  = 6;
        sn_maxRateOut = 4;
        break;
    case gISDN:
        sn_maxRateIn  = 8;
        sn_maxRateOut = 8;
        break;
    case gDSL:
        sn_maxRateIn  = 64;
        sn_maxRateOut = 16;
        break;
    case gLeave:
        break;
    }

    // store color
    if( ! (color == leave) )
    {
        player->rgb[0] = int(color.r_*15);
        player->rgb[1] = int(color.g_*15);
        player->rgb[2] = int(color.b_*15);
    }

    // load keyboard layout
    if( keyboardTemplate.Len() > 1 )
    {
        std::ifstream s;
        if( tConfItemBase::OpenFile( s, keyboardTemplate, tConfItemBase::Config ) )
        {
            tCurrentAccessLevel level( tAccessLevel_Owner, true );
            tConfItemBase::ReadFile( s );
        }
    }
}

#ifndef DEDICATED
static void welcome(){
    bool textOutBack = sr_textOut;
    sr_textOut = false;

#ifdef DEBUG_XXXX
    {
        for (int i = 20; i>=0; i--)
        {
            sr_ClearGL();
            {
                rTextField c(-.8,.6, .1, .1);
                tString s;
                s << ColorString(1,1,1);
                s << "Test";
                s << ColorString(1,0,0);
                s << "bla bla blubb blaa blaa blubbb blaaa blaaa blubbbb blaaaa blaaaa blubbbbb blaaaaa blaaaaa blubbbbbb blaaaaaa\n";
                c << s;
            }
            sr_SwapGL();
        }
    }
#endif

    REAL timeout = tSysTimeFloat() + .2;
    SDL_Event tEvent;

    if (st_FirstUse)
    {
        sr_LoadDefaultConfig();
        textOutBack = sr_textOut;
        sr_textOut = false;
        gLogo::SetBig(false);
        gLogo::SetSpinning(true);
    }
    else
    {
        bool showSplash = true;
#ifdef DEBUG
        showSplash = false;
#endif

        // disable splash screen when recording (it's annoying)
        static const char * splashSection = "SPLASH";
        if ( tRecorder::IsRunning() )
        {
            showSplash = false;

            // but keep it for old recordings where the splash screen was always active
            if ( !tRecorder::Playback( splashSection, showSplash ) )
                showSplash = tRecorder::IsPlayingBack();
        }
        tRecorder::Record( splashSection, showSplash );

        if ( showSplash )
        {
            timeout = tSysTimeFloat() + 6;

            uInputProcessGuard inputProcessGuard;
            while ((!su_GetSDLInput(tEvent) || tEvent.type!=SDL_KEYDOWN) &&
                    tSysTimeFloat() < timeout)
            {
                if ( sr_glOut )
                {
                    sr_ResetRenderState(true);
                    rViewport::s_viewportFullscreen.Select();

                    rSysDep::ClearGL();

                    uMenu::GenericBackground();

                    rSysDep::SwapGL();
                }

                tAdvanceFrame();
            }
        }

        // catch some keyboard input
        {
            uInputProcessGuard inputProcessGuard;
            while (su_GetSDLInput(tEvent)) ;
        }

        sr_textOut = textOutBack;
        return;
    }

    if ( sr_glOut )
    {
        rSysDep::ClearGL();
        rFont::s_defaultFont.Select();
        rFont::s_defaultFontSmall.Select();
        gLogo::Display();
        rSysDep::ClearGL();
    }
    rSysDep::SwapGL();

#ifdef AA_SDL3
    // the Classic package has no first-run screens, only the offer to import old settings
    if ( st_ClassicFirstStart )
    {
        st_FirstUse = false;
        sr_textOut = textOutBack;
        gSettingsImportOffer();
        return;
    }
#endif

    sr_textOut = textOutBack;
    sg_StartupLanguageMenu();

    sr_textOut = textOutBack;
    sg_StartupPlayerMenu();

    st_FirstUse=false;

    sr_textOut = textOutBack;
    uMenu::Message( tOutput("$welcome_message_heading"), tOutput("$welcome_message"), 300 );

    // start a first single player game
    auto speedFactor = sg_currentSettings->speedFactor;
    auto autoNum = sg_currentSettings->autoNum;
    auto sizeFactor = sg_currentSettings->sizeFactor;
    auto wallsLength = sg_currentSettings->wallsLength;
    auto rubber = sg_rubberCycle;
    auto delayCycle = sg_delayCycle;
    sg_currentSettings->speedFactor = -2;
    sg_currentSettings->autoNum = 0;
    sg_currentSettings->sizeFactor -= 2;
    sg_currentSettings->wallsLength = 400;
    sg_rubberCycle = 5;
    sg_delayCycle = 0.05;
    sr_textOut = textOutBack;
    sg_SinglePlayerGame();
    sg_currentSettings->autoNum = autoNum;
    sg_currentSettings->speedFactor = speedFactor;
    sg_currentSettings->sizeFactor= sizeFactor;
    sg_currentSettings->wallsLength = wallsLength;
    sg_rubberCycle = rubber;
    sg_delayCycle = delayCycle;

    sr_textOut = textOutBack;
    uMenu::Message( tOutput("$welcome_message_2_heading"), tOutput("$welcome_message_2"), 300 );

    sr_textOut = textOutBack;
}
#endif

void cleanup(eGrid *grid){
    static bool reentry=true;
    if (reentry){
        reentry=false;
        su_contInput=false;

        exit_game_objects(grid);
        /*
          for(int i=MAX_PLAYERS-1;i>=0;i--){
          if (playerConfig[i])
          destroy(playerConfig[i]->cam);
          }
          
          
          gNetPlayerWall::Clear();

          eFace::Clear();
          eEdge::Clear();
          ePoint::Clear();
          
          eFace::Clear();
          eEdge::Clear();
          ePoint::Clear();
          
          eGameObject::DeleteAll();


        */

#ifdef POWERPAK_DEB
        if (pp_out){
            PD_Quit();
            PP_Quit();
        }
#endif
        nNetObject::ClearAll();

        if (sr_glOut){
            rITexture::UnloadAll();
        }

        se_SoundExit();
        sr_glOut=false;
        sr_ExitDisplay();

#ifndef DEDICATED
        sr_RendererCleanup();
#endif

    }
}

#ifndef DEDICATED
static bool sg_active = true;
static void sg_DelayedActivation()
{
    Activate( sg_active );
}

#if SDL_VERSION_ATLEAST(2,0,0)
static int filter(void *, SDL_Event *tEvent){
    // SDL 1.2 conventions from here on: key repeats and text input dropped,
    // keysyms renumbered, window events turned into the old activation events
    if ( !sr_TranslateEvent( *tEvent ) )
        return 0;
#else
int filter(const SDL_Event *tEvent){
#endif
    // recursion avoidance
    static bool recursion = false;
    if ( !recursion )
    {
        class RecursionGuard
        {
        public:
            RecursionGuard( bool& recursion )
                    :recursion_( recursion )
            {
                recursion = true;
            }

            ~RecursionGuard()
            {
                recursion_ = false;
            }

        private:
            bool& recursion_;
        };

        RecursionGuard guard( recursion );

#ifndef __EMSCRIPTEN__
        // boss key or OS X quit command. Not in the browser: a page has no program to quit, and the quit flag stayed
        // up in it, so every later join ended in its first frame ("quit") until the page was loaded again. There
        // Shift+Esc is Esc
        if ((tEvent->type==SDL_KEYDOWN && tEvent->key.keysym.sym==27 &&
                tEvent->key.keysym.mod & KMOD_SHIFT) ||
                (tEvent->type==SDL_KEYDOWN && tEvent->key.keysym.sym==113 &&
                 tEvent->key.keysym.mod & KMOD_META) ||
                (tEvent->type==SDL_QUIT)){
            // sn_SetNetState(nSTANDALONE);
            // sn_Receive();

            // register end of recording
            tRecorder::Record("END");

            st_SaveConfig();
            uMenu::quickexit=uMenu::QuickExit_Total;
            return false;
        }
#endif

        // the motion of MOUSE_GRAB's warp to the middle (below). Where the window's points are not its pixels (macOS,
        // rSDL3.cpp sr_PixelScale) the middle in points comes back one pixel off for an odd number of points
        if (tEvent->type==SDL_MOUSEMOTION)
            if (abs(tEvent->motion.x-sr_screenWidth/2)<=1 && abs(tEvent->motion.y-sr_screenHeight/2)<=1)
                return 0;
        if (su_mouseGrab &&
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
                // the Esc menu drawn by the game takes the pointer meanwhile
                !gHudMenuShown() &&
#endif
                tEvent->type!=SDL_MOUSEBUTTONDOWN &&
                tEvent->type!=SDL_MOUSEBUTTONUP &&
                ((tEvent->motion.x>=sr_screenWidth-10  || tEvent->motion.x<=10) ||
                 (tEvent->motion.y>=sr_screenHeight-10 || tEvent->motion.y<=10)))
        {
#if SDL_VERSION_ATLEAST(2,0,0)
            if ( sr_window )
            {
                // the warp takes the window's points. On a Retina Mac the game's size is in pixels, twice the points:
                // its middle was the bottom right corner, at the edge again, and the pointer stayed there
                int w = 0, h = 0;
                SDL_GetWindowSize( sr_window, &w, &h );
                SDL_WarpMouseInWindow( sr_window, w/2, h/2 );
            }
#else
            SDL_WarpMouse(sr_screenWidth/2,sr_screenHeight/2);
#endif
        }

        // fetch alt-tab

#if SDL_VERSION_ATLEAST(2,0,0)
        if (tEvent->type==SDL_WINDOWEVENT)
        {
#ifdef MACOSX
            if (currentScreensetting.fullscreen ^ lastSuccess.fullscreen) return false;
#endif
#ifndef __EMSCRIPTEN__
            // the system may slow a minimized window's loop: no ping samples, and a fresh clock sync on the return
            // (eTimer.h se_ClientHidden, as a hidden browser tab, which the page says in the browser). From the window's
            // flags at each of its events, not from one event each way: a return some window managers (or a webview
            // with the focus) did not tell left the client hidden. The desktop client also reads them once a frame
            // (gBrowserDesktop.cpp)
            if ( sr_window
#if defined( AA_PAGE_HOST )
                 && !gClipViewer::Viewer()
#endif
               )
                se_ClientHidden( ( SDL_GetWindowFlags( sr_window ) & ( SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN ) ) != 0 );
#endif
            switch ( tEvent->window.event )
            {
            case SDL_WINDOWEVENT_FOCUS_GAINED:
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
                // the window came to the front with the system's focus on itself: the page takes it back if the keys are its
                gDesktopWindowFocused();
#endif
                sg_active = true;
                st_ToDo(sg_DelayedActivation);
                break;
            case SDL_WINDOWEVENT_FOCUS_LOST:
                se_ControlKeysUp();
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
                // the page over the game took the focus, or the clip viewer over it: the window is as active as before
                // (it keeps drawing, and a fullscreen window stays)
                if ( gDesktopPageHasInput() || gClipViewer::Shown() )
                    break;
#endif
                sg_active = false;
                st_ToDo(sg_DelayedActivation);
                break;
            case SDL_WINDOWEVENT_SIZE_CHANGED:
                sr_WindowResized();
                break;
            case SDL_WINDOWEVENT_MOVED:
                sr_WindowMoved();
                break;
            case SDL_WINDOWEVENT_RESTORED:
                // reload GL stuff if application gets reactivated
                st_ToDo(rCallbackBeforeScreenModeChange::Exec);
                st_ToDo(rCallbackAfterScreenModeChange::Exec);
                break;
            default:
                break;
            }
            return false;
        }
#else
        if (tEvent->type==SDL_ACTIVEEVENT)
        {
            // Jonathans fullscreen bugfix.
#ifdef MACOSX
            if (currentScreensetting.fullscreen ^ lastSuccess.fullscreen) return false;
#endif
            int flags = SDL_APPINPUTFOCUS;
            if ( tEvent->active.state & flags )
            {
                // con << tSysTimeFloat() << " " << "active: " << (tEvent->active.gain ? "on" : "off") << "\n";
                sg_active = tEvent->active.gain;
                st_ToDo(sg_DelayedActivation);
            }

            // reload GL stuff if application gets reactivated
            if ( tEvent->active.gain && tEvent->active.state & SDL_APPACTIVE )
            {
                // just treat it like a screen mode change, gets the job done
                st_ToDo(rCallbackBeforeScreenModeChange::Exec);
                st_ToDo(rCallbackAfterScreenModeChange::Exec);
            }
            return false;
        }
#endif

        if (su_prefetchInput){
            return su_StoreSDLEvent(*tEvent);
        }

    }

    return 1;
}
#endif

//from game.C
void Update_netPlayer();

void sg_SetIcon()
{
#ifndef DEDICATED
    rSurface tex( "textures/icon.png" );
    //    SDL_Surface *tex=IMG_Load( tDirectories::Data().GetReadPath( "textures/icon.png" ) );

    if (tex.GetSurface())
    {
#if SDL_VERSION_ATLEAST(2,0,0)
        if ( sr_window )
            SDL_SetWindowIcon(sr_window, tex.GetSurface());
#else
        SDL_WM_SetIcon(tex.GetSurface(),NULL);
#endif
    }
#endif
}

class gAutoStringArray
{
public:
    ~gAutoStringArray()
    {
#ifdef HAVE_CLEARENV
        // Optional. Systems that don't have this function better make copies of putenv() arguments.
        clearenv();
#endif

        for ( std::vector< char * >::iterator i = strings.begin(); i != strings.end(); ++i )
        {
            free( *i );
        }
    }

    char * Store( char const * s )
    {
        char * ret = strdup( s );
        strings.push_back( ret );
        return ret;
    }
private:
    std::vector< char * > strings; // the stored raw C strings
};

// wrapper for putenv, taking care of the peculiarity that the argument
// is kept in use for the rest of the program's lifetime
void sg_PutEnv( char const * s )
{
    static gAutoStringArray store;
    putenv( store.Store( s ) );
}

namespace
{
tString sn_configurationSavedInVersion{"0.2.8"};
tConfItem<tString> sn_configurationSavedInVersionConf("SAVED_IN_VERSION",sn_configurationSavedInVersion);

#ifndef DEDICATED
struct SDLCleanup
{
    // no init, that requires parameters and gives a return 
    ~SDLCleanup(){SDL_Quit();}
};
struct SDLSoundCleanup
{
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
    // the clip viewer opens no sound device: the replay is silent, the game's own sound goes on (gClipViewer.h)
    SDLSoundCleanup(){if ( !gClipViewer::Viewer() ) se_SoundInit();}
    ~SDLSoundCleanup(){if ( !gClipViewer::Viewer() ) se_SoundExit();}
#else
    SDLSoundCleanup(){se_SoundInit();}
    ~SDLSoundCleanup(){se_SoundExit();}
#endif
};
#endif
}

int main(int argc,char **argv){
#ifdef AA_SDL3
    // the launcher's check at the start (desktop/release/README.md): no configuration, no game
    if ( argc == 2 && strcmp( argv[1], "--desktop-update-check" ) == 0 )
        return gDesktopUpdateCheckAtStart();
#endif
#ifdef AA_SDL3
    // a taskbar pin of the game's own window, made before it had a taskbar ID: on through the launcher (gDesktopTaskbar.h)
    if ( gDesktopTaskbarEarly( argc, argv ) )
        return 0;
#endif
    //std::cout << "enter\n";
    //  net_test();

    // inject functions into lower levels
    se_RegisterMoviePackFunc(&sg_MoviePack);
    sg_RegisterStartupPlayerMenu(&sg_StartupPlayerMenu);

    bool dedicatedServer = false;

    //  std::cout << "Running " << argv[0] << "...\n";

    // tERR_MESSAGE( "Start!" );

    try
    {
        tCommandLineData commandLine;
        commandLine.programVersion_  = &sn_programVersion;

        // analyse command line
        // tERR_MESSAGE( "Analyzing command line." );
        if ( ! commandLine.Analyse(argc, argv) )
            return 0;
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
        // the clip viewer, a second copy of a running game: it never writes the player's settings
        if ( gClipViewer::Viewer() )
            st_configReadOnly = true;
#endif
#ifdef AA_SDL3
        // as soon as the user folder is known: crashes/ in it
        gCrashReportInstall();
#endif


        {
            // embed version in recording
            const char * versionSection = "VERSION";
            tString version( sn_programVersion );
            tRecorder::Playback( versionSection, version );
            tRecorder::Record( versionSection, version );
#ifndef DEDICATED
            if(version != sn_programVersion)
            {
#ifdef DEBUG
                tERR_WARN( "Recording from a different version, consider at high risk of desync." );
#endif
                tRecorder::ActivateProbablyDesyncedPlayback();
            }
#endif
        }

        {
            // read/write server/client mode from/to recording
            const char * dedicatedSection = "DEDICATED";
            if ( !tRecorder::PlaybackStrict( dedicatedSection, dedicatedServer ) )
            {
#ifdef DEDICATED
                dedicatedServer = true;
#endif
            }
            tRecorder::Record( dedicatedSection, dedicatedServer );
        }

        // tERR_MESSAGE( "Initializing player data." );
        ePlayer::Init();

        // tERR_MESSAGE( "Loading configuration." );
        tLocale::Load("languages.txt");

#ifdef __EMSCRIPTEN__
        // seed the persistent var/ directory on the first run (gBrowser.cpp)
        gBrowserPersistRestore();
#endif
#ifdef AA_SDL3
        gSettingsImportBeforeLoad();
#endif
        st_LoadConfig();
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
        gDesktopTextOutStart();
#endif

        // migrate user configuration from previous versions
        if(sn_configurationSavedInVersion != sn_programVersion)
        {
            if(st_FirstUse)
            {
                sn_configurationSavedInVersion = "0.0";
            }

            tConfigMigration::Migrate(sn_configurationSavedInVersion);
        }
        if(tConfigMigration::SavedBefore(sn_configurationSavedInVersion, sn_programVersion))
            sn_configurationSavedInVersion = sn_programVersion;

#ifdef AA_SDL3
        // after the migration: it compares versions, and a release's number is not part of those. The clip viewer plays
        // no network game and asks nothing: the game that started it does all three
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
        if ( !gClipViewer::Viewer() )
#endif
        {
            gDesktopUpdateStart();
            gIntegrityClientStart();
            gCrashReportStart();
        }
#endif

        // record and play back the recording debug level
        tRecorderSyncBase::GetDebugLevelPlayback();

        if ( commandLineAnalyzer.fullscreen_ )
            currentScreensetting.fullscreen   = true;
        if ( commandLineAnalyzer.windowed_ )
            currentScreensetting.fullscreen   = false;
        if ( commandLineAnalyzer.use_directx_ )
            sr_useDirectX                       = true;
        if ( commandLineAnalyzer.dont_use_directx_ )
            sr_useDirectX                       = false;
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ ) && SDL_VERSION_ATLEAST(3,0,0)
        if ( gClipViewer::Viewer() )
        {
            // a hidden window with no frame and no taskbar button, placed over the game's when it shows; 60 frames a
            // second at most. In memory only: nothing is saved
            currentScreensetting.fullscreen = false;
            sr_windowExtraFlags = SDL_WINDOW_HIDDEN | SDL_WINDOW_BORDERLESS | SDL_WINDOW_UTILITY;
            sr_maxFPS = 60;
        }
#endif

        gAICharacter::LoadAll(tString( "aiplayers.cfg" ) );

        sg_LanguageInit();
        atexit(tLocale::Clear);

        static eLadderLogWriter sg_encodingWriter( "ENCODING", true );
        sg_encodingWriter << st_internalEncoding;
        sg_encodingWriter.write();

        if ( commandLine.Execute() )
        {
            gCycle::PrivateSettings();

            {
                std::ifstream t;

                if ( !tDirectories::Config().Open( t, "settings.cfg" ) )
                {
                    //		#ifdef WIN32
                    //                    tERR_ERROR( "Data files not found. You have to run Armagetron from its own directory." );
                    //		#else
                    tERR_ERROR( "Configuration files not found. Check your installation." );
                    //		#endif
                }
            }

            {
                std::ofstream s;
                if (! tDirectories::Var().Open( s, "scorelog.txt", std::ios::app ) )
                {
                    char const * error = "var directory not writable or does not exist. It should reside inside your user data directory and should have been created automatically on first start, but something must have gone wrong."
#ifdef WIN32
                                         " You can access your user data directory over one of the start menu entries we installed."
#else
                                         " Your user data directory is subdirectory named .armagetronad in your home directory."
#endif
                                         ;

                    tERR_ERROR( error );
                }
            }

            {
                std::ifstream t;

                if ( tDirectories::Data().Open( t, "moviepack/settings.cfg" ) )
                {
                    sg_moviepackInstalled=true;
                }
            }

#ifndef DEDICATED
            sr_glOut=1;
#endif

            //std::cout << "checked mp\n";

            // while DGA mouse is buggy in XFree 4.0:
#ifdef linux
            // Sam 5/23 - Don't ever use DGA, we don't need it for this game.
            if ( ! getenv("SDL_VIDEO_X11_DGAMOUSE") ) {
                sg_PutEnv( "SDL_VIDEO_X11_DGAMOUSE=0" );
            }
#endif

#if defined( WIN32 ) && !SDL_VERSION_ATLEAST(2,0,0)
            // disable DirectX by default; it causes problems with some boards.
            // (SDL 1.2 only: SDL2 has no "windib" driver and fails to start with it)
            if (!getenv( "SDL_VIDEODRIVER") ) {
                if (sr_useDirectX) {
                    // NO. Causes crashes with SDL1.2 on Windows on window deactivation/alt-tabbing away
                    // sg_PutEnv( "SDL_VIDEODRIVER=directx" );
                }
                else
                {
                    sg_PutEnv( "SDL_VIDEODRIVER=windib" );
                }
            }
#endif

#ifdef MACOSX
            {
                // defaults for playing well with retina displays
                if (!getenv("SDL12COMPAT_HIGHDPI"))
                    sg_PutEnv("SDL12COMPAT_HIGHDPI=1");
                if (!getenv("SDL12COMPAT_OPENGL_SCALING"))
                    sg_PutEnv("SDL12COMPAT_OPENGL_SCALING=1");
            }
#endif

            // atexit(ANET_Shutdown);

#ifndef WIN32
#ifdef DEBUG
#define NOSOUND
#endif
#endif

#ifdef __EMSCRIPTEN__
// sound is mixed through Web Audio by the SDL shim (web/wasm/sdl_shim.cpp)
#undef NOSOUND
#endif

#ifndef DEDICATED
            if (
#ifndef NOSOUND
#ifndef DEFAULT_SDL_AUDIODRIVER
                SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) < 0 &&
#endif
#endif
                SDL_Init(SDL_INIT_VIDEO) < 0 )            {
                tERR_ERROR("Couldn't initialize SDL: " << SDL_GetError());
            }
            SDLCleanup sdlCleanup; // call SDL_Quit later

            sr_glRendererInit();

#if SDL_VERSION_ATLEAST(2,0,0)
            SDL_SetEventFilter(&filter, NULL);
#else
            SDL_SetEventFilter(&filter);
#endif

            //std::cout << "set filter\n";

            sg_SetIcon();

#ifdef __EMSCRIPTEN__
            // no modal message box; the page shows messages (gBrowserApi.cpp
            // replaces this with its event emitting callback in gBrowserStart)
            tConsole::RegisterMessageCallback(&gBrowserMessage);
#else
            tConsole::RegisterMessageCallback(&uMenu::Message);
#endif
            tConsole::RegisterIdleCallback(&uMenu::IdleInput);

#ifndef NOSOUND
#ifdef __EMSCRIPTEN__
            // no cleanup object: emscripten_set_main_loop unwinds this scope
            // (gBrowserStart below never returns) and the destructor would
            // close the audio device the game keeps using
            se_SoundInit();
#else
            SDLSoundCleanup soundInitAndCleanup; // se_SoundInit() now, se_SoundExit() later
#endif
#ifndef DEBUG
#if false // this was added a long time ago to work around problems. Now it occasionally causes startup freezes because
          // SDL does not like it when you init sound, then shut it down right away, some kind of race condition.
          // We leave it around in case we get the same idea again.
          
            // double sound initialisation for dodgy cards
            se_SoundExit();
            se_SoundInit();
#endif
#endif
#endif

#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
            // a page needs a borderless window from the start; without one, CLASSIC's exclusive mode
            sr_ScreenFullscreenKind( !gDesktopPageAvailable() );
#endif
            if (sr_InitDisplay()){
#ifdef AA_SDL3
                gDesktopUpdateDisplayReady();
#endif

                try
                {
                    //std::cout << "init disp\n";

                    //std::cout << "init sound\n";

#ifndef __EMSCRIPTEN__
                    // the browser build never enters the menus (gBrowserStart below); the desktop
                    // client's welcome, with a page, is the page's (gDesktopRun)
                    if ( sg_replayFiles.empty() )
#ifdef AA_PAGE_HOST
                        if ( !gDesktopPageAvailable() && !gClipViewer::Viewer() )
#endif
                        welcome();
#endif

                    //std::cout << "atexit\n";

                    sr_con.autoDisplayAtSwap=false;

                    se_SoundPause(false);

                    //std::cout << "sound started\n";

                    gLogo::SetBig(false);
                    gLogo::SetSpinning(true);

                    sn_bigBrotherString = renderer_identification + "VER=" + sn_programVersion + "\n\n";

#ifdef __EMSCRIPTEN__
                    // the animation frame loop, idle until the page calls
                    // connect() (or right away with a #ws:// fragment); never returns
                    gBrowserStart();
#endif
#if defined( AA_GLES2 ) && !defined( __EMSCRIPTEN__ )
                    // the native --enable-gles client: the browser's look every frame (gNative.cpp)
                    gNativeStart();
#endif
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
                    // the clip viewer: its page and nothing else (no menus); with no page it tells the game and quits
                    if ( gClipViewer::Viewer() )
                    {
                        if ( !gDesktopRun() )
                            gClipViewer::ViewerFailed();
                    }
#endif
#ifndef DEDICATED
                    if ( !sg_replayFiles.empty() )
                    {
                        sg_Replay();
                        if ( !sg_replayExit )
                            MainMenu();
                    }
                    else
#endif
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
                    // the page over the game; no page, the classic menus
                    if ( gDesktopRun() )
                        ;
                    else
#endif
                    {
#ifdef AA_SDL3
                        {
                            // "update and restart" from a room: the new release goes back to it once; a failure shows its usual text
                            std::string host;
                            int port = 0;
                            if ( gDesktopUpdateTakeClassicRejoin( host, port ) )
                            {
                                gRejoinServerInfo server( tString( host.c_str() ), port );
                                ConnectToServer( &server );
                            }
                        }
#endif
                        MainMenu();
#if defined( AA_PAGE_HOST ) && defined( __linux__ ) && !defined( __EMSCRIPTEN__ )
                        // the install screen found WebKitGTK: the page after all, and the classic menus again if it fails
                        while ( gPageHostLinuxRetryWanted() && !gDesktopRun() )
                            MainMenu();
#endif
                    }

                    // remove all players
                    for ( int i = se_PlayerNetIDs.Len()-1; i>=0; --i )
                        se_PlayerNetIDs(i)->RemoveFromGame();

                    nNetObject::ClearAll();

                    rITexture::UnloadAll();
                }
                catch (tException const & e)
                {
                    gLogo::SetDisplayed(true);
                    uMenu::SetIdle(NULL);
                    sr_con.autoDisplayAtSwap=false;

                    // inform user of generic errors
                    tConsole::Message( e.GetName(), e.GetDescription(), 20 );
                }

                sr_ExitDisplay();
                sr_RendererCleanup();

                //std::cout << "exit\n";

                st_SaveConfig();

                //std::cout << "saved\n";

                //    cleanup(grid);
                SDL_QuitSubSystem(SDL_INIT_VIDEO);
            }
#else
            sr_glOut=0;

            //  nServerInfo::TellMasterAboutMe();

            while (!uMenu::quickexit)
                sg_HostGame();
#endif
            gPlatformEvents::Shutdown();
            nNetObject::ClearAll();
            nServerInfo::DeleteAll();
        }

        ePlayer::Exit();


        //	tLocale::Clear();
    }
    catch ( tCleanQuit const & e )
    {
        return 0;
    }
    catch ( tException const & e )
    {
        try
        {
            st_PresentError( e.GetName(), e.GetDescription() );
        }
        catch (...)
        {
        }

        return 1;
    }
#ifdef _MSC_VER
#pragma warning ( disable : 4286 )
    // GRR. Visual C++ dones not handle generic exceptions with the above general statement.
    // A specialized version is needed. The best part: it warns about the code below being redundant.
    catch ( tGenericException const & e )
    {
        try
        {
            st_PresentError( e.GetName(), e.GetDescription() );
        }
        catch (...)
        {
        }

        return 1;
    }
#endif
#ifdef AA_SDL3
    catch ( std::exception const & e )
    {
        gCrashReportCaught( e.what() );
        return 1;
    }
#endif
    catch (...)
    {
#ifdef AA_SDL3
        gCrashReportCaught( nullptr );
#endif
        return 1;
    }

    return 0;
}

#ifdef DEDICATED
// settings missing in the dedicated server
static void st_Dummy(std::istream &s){
    tString rest;
    rest.ReadLine(s);
}
static tConfItemFunc st_Dummy10("MASTER_QUERY_INTERVAL", &st_Dummy);
static tConfItemFunc st_Dummy11("MASTER_SAVE_INTERVAL", &st_Dummy);
static tConfItemFunc st_Dummy12("MASTER_IDLE", &st_Dummy);
static tConfItemFunc st_Dummy13("MASTER_PORT", &st_Dummy);
#endif



