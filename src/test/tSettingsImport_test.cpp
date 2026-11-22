#include "doctest.h"
#include "tSettingsImport.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

#ifndef WIN32
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

using namespace tSettingsImport;

namespace
{

Kind Lookup_( std::string const & name )
{
    if ( name == "SHOW_FPS" || name == "PLAYER_1" || name == "INSTANT_CHAT_STRING_1_1" || name == "WHITE_SPARKS" )
        return Kind_Saved;
    if ( name == "CAMERA_GLANCE_RETURN" )
        return Kind_Unsaved;
    if ( name == "INCLUDE" )
        return Kind_Command;
    return Kind_Unknown;
}

Result Run( std::string const & text, bool utf8 = false )
{
    std::istringstream in( text );
    Result result;
    ReadLines( in, utf8, Lookup_, result );
    return result;
}

bool Has( std::vector< std::string > const & list, std::string const & entry )
{
    return std::find( list.begin(), list.end(), entry ) != list.end();
}

}

TEST_SUITE("tSettingsImport")
{
    TEST_CASE("secrets never reach the lines or the report")
    {
        Result const result = Run(
            "ADMIN_PASS hunter2value\n"
            "PASSWORD 1 00112233445566778899aabbccddeeff bmd5|| vexa\n"
            "PASSWORD_STORAGE 1\n"
            "INSTANT_CHAT_STRING_1_1 /login vexa hunter2value\n"
            "SHOW_FPS 1\n" );
        CHECK( result.saved.size() == 1 );
        CHECK( result.saved[0] == "SHOW_FPS 1" );
        CHECK( Has( result.secrets, "ADMIN_PASS" ) );
        CHECK( Has( result.secrets, "PASSWORD" ) );
        CHECK( Has( result.secrets, "INSTANT_CHAT_STRING_1_1" ) );

        Install install;
        install.root = "/old";
        install.file = "/old/var/user.cfg";
        install.version = "0.2.8";
        std::string const report = Report( install, result );
        CHECK( report.find( "hunter2value" ) == std::string::npos );
        CHECK( report.find( "00112233" ) == std::string::npos );
        CHECK( report.find( "ADMIN_PASS" ) != std::string::npos );
    }

    TEST_CASE("screen and machine state stay out")
    {
        Result const result = Run(
            "FAILED_ATTEMPTS 3\nLAST_FULLSCREEN 1\nARMAGETRON_LAST_SCREENMODE 0\nARMAGETRON_SCREENMODE_W 640\n"
            "ARMAGETRON_VSYNC_LAST 2\nFIRST_USE 0\nUSE_SDL 1\nUSE_DIRECTX 0\nLAST_USE_SDL 1\nGL_VENDOR x\nFULLSCREEN 1\n"
            "CONSOLE_COLUMNS 0\nTEXT_OUT 0\nMAX_FPS 60\nSAVED_IN_VERSION 0.2.8\n" );
        CHECK( result.saved.empty() );
        CHECK( Has( result.machine, "FAILED_ATTEMPTS" ) );
        CHECK( Has( result.machine, "CONSOLE_COLUMNS" ) );
        CHECK( Has( result.machine, "LAST_USE_SDL" ) );
    }

    TEST_CASE("names sort by what they are here")
    {
        Result const result = Run( "show_fps 1\nCAMERA_GLANCE_RETURN 2 # kept\nINCLUDE cam.cfg\nNO_SUCH_THING 1\n  # comment\n\n\n" );
        CHECK( Has( result.saved, "SHOW_FPS 1" ) );
        CHECK( result.unsaved.size() == 1 );
        CHECK( Has( result.commands, "INCLUDE" ) );
        CHECK( Has( result.unknown, "NO_SUCH_THING" ) );
    }

    TEST_CASE("the game's lookup: function items are commands, settings keep their kind")
    {
        // ConfigKind looks at this program's items: INCLUDE and SINCLUDE (tools), SAY (engine), RINCLUDE (resources)
        CHECK( ConfigKind( "INCLUDE" ) == Kind_Command );
        CHECK( ConfigKind( "SINCLUDE" ) == Kind_Command );
        CHECK( ConfigKind( "SAY" ) == Kind_Command );
        CHECK( ConfigKind( "RINCLUDE" ) == Kind_Command );
        CHECK( ConfigKind( "CAMERA_GLANCE_RETURN" ) == Kind_Unsaved );
        CHECK( ConfigKind( "FILTER_COLOR_STRINGS" ) == Kind_Saved );
        CHECK( ConfigKind( "NO_SUCH_THING" ) == Kind_Unknown );

        std::istringstream in( "INCLUDE cam.cfg\nRINCLUDE http://example.invalid/x.cfg\nSINCLUDE a.cfg\nSAY hello\n"
                               "CAMERA_GLANCE_RETURN 0\nFILTER_COLOR_STRINGS 1\n" );
        Result result;
        ReadLines( in, false, ConfigKind, result );
        CHECK( result.saved.size() == 1 );
        CHECK( Has( result.saved, "FILTER_COLOR_STRINGS 1" ) );
        CHECK( result.unsaved.size() == 1 );
        CHECK( Has( result.unsaved, "CAMERA_GLANCE_RETURN 0" ) );
        CHECK( Has( result.commands, "INCLUDE" ) );
        CHECK( Has( result.commands, "RINCLUDE" ) );
        CHECK( Has( result.commands, "SINCLUDE" ) );
        CHECK( Has( result.commands, "SAY" ) );
    }

    TEST_CASE("key maps of both forms")
    {
        Result const result = Run(
            "KEYBOARD 276 PLAYER_BIND CYCLE_TURN_LEFT 1\n"
            "KEYBOARD SCANCODE_Z PLAYER_BIND CYCLE_TURN_LEFT 1\n"
            "KEYBOARD SCANCODE_LEFT PLAYER_BIND GLANCE_LEFT 1\n"
            "KEYBOARD SCANCODE_, PLAYER_BIND CYCLE_TURN_LEFT 2\n"
            "KEYBOARD SCANCODE_F10 PLAYER_BIND INSTANT_CHAT_9 1\n"
            "KEYBOARD SCANCODE_NOPE PLAYER_BIND CYCLE_BRAKE 1\n"
            "KEYBOARD 9999 PLAYER_BIND CYCLE_BRAKE 1\n"
            "KEYBOARD -1\n" );
        CHECK( result.keys == 5 );
        CHECK( Has( result.saved, "KEYBOARD 276 PLAYER_BIND CYCLE_TURN_LEFT 1" ) );
        CHECK( Has( result.saved, "KEYBOARD 122 PLAYER_BIND CYCLE_TURN_LEFT 1" ) );
        CHECK( Has( result.saved, "KEYBOARD 276 PLAYER_BIND GLANCE_LEFT 1" ) );
        CHECK( Has( result.saved, "KEYBOARD 44 PLAYER_BIND CYCLE_TURN_LEFT 2" ) );
        CHECK( Has( result.saved, "KEYBOARD 291 PLAYER_BIND INSTANT_CHAT_9 1" ) );
        CHECK( Has( result.badKeys, "SCANCODE_NOPE" ) );
        CHECK( Has( result.badKeys, "9999" ) );
    }

    TEST_CASE("the camera's turn follows the old version")
    {
        CHECK_FALSE( EasedCameraTurn( "0.2.8" ) );
        CHECK_FALSE( EasedCameraTurn( "0.2.8.3.5" ) );
        CHECK_FALSE( EasedCameraTurn( "0.2.9.1.1" ) );
        CHECK_FALSE( EasedCameraTurn( "0.2.7.1" ) );
        CHECK_FALSE( EasedCameraTurn( "" ) );
        CHECK( EasedCameraTurn( "0.2.9.2.0" ) );
        CHECK( EasedCameraTurn( "0.2.9.3.1" ) );
        CHECK( EasedCameraTurn( "0.2.9-sty+ct+ap+io.1" ) );
        CHECK( EasedCameraTurn( "0.4" ) );
        CHECK( EasedCameraTurn( "0.4.0_alpha20230111" ) );
        CHECK( EasedCameraTurn( "0.3.1" ) );
    }

    TEST_CASE("0.4 camera numbers become this game's")
    {
        std::string name = "START_CAM_1", value = "5";
        CHECK( Map04Line( name, value ) );
        CHECK( value == "7" );
        value = "6";
        CHECK( Map04Line( name, value ) );
        CHECK( value == "5" );
        value = "3";
        CHECK( Map04Line( name, value ) );
        CHECK( value == "3" );
        name = "ALLOW_CAM_2_7";
        value = "0";
        CHECK( Map04Line( name, value ) );
        CHECK( name == "ALLOW_CAM_2_6" );
        name = "ALLOW_CAM_1_5";
        CHECK( Map04Line( name, value ) );
        CHECK( name == "ALLOW_CAM_1_7" );
        name = "CAMERA_GLANCE_SNAP";
        CHECK_FALSE( Map04Line( name, value ) );
        name = "CAMERA_GLANCE_MODE";
        value = "2";
        CHECK( Map04Line( name, value ) );
        CHECK( value == "2" );
    }

    TEST_CASE("the utf8 form becomes Latin-1, other lines are not named")
    {
        Result const result = Run( "PLAYER_1 Caf\xC3\xA9 \xE2\x82\xAC\r\nthis is no setting at all\r\n", true );
        REQUIRE( result.saved.size() == 1 );
        CHECK( result.saved[0] == "PLAYER_1 Caf\xE9 ?" );
        CHECK( result.otherLines == 1 );
    }

#ifndef WIN32
    TEST_CASE("the newest form of a folder wins and nothing is written there")
    {
        char dir[] = "/tmp/rc-import-testXXXXXX";
        REQUIRE( mkdtemp( dir ) != nullptr );
        std::string const root( dir );
        REQUIRE( mkdir( ( root + "/var" ).c_str(), 0700 ) == 0 );
        REQUIRE( mkdir( ( root + "/config" ).c_str(), 0700 ) == 0 );
        std::string const oldFile = root + "/config/user_3_1_utf8.cfg", newFile = root + "/var/user.cfg", autoexec = root + "/config/autoexec.cfg";
        std::ofstream( oldFile.c_str() ) << "PLAYER_1 Older\n";
        std::ofstream( newFile.c_str() ) << "PLAYER_1 0xff0000Newer\nSHOW_FPS 1\n";
        std::ofstream( autoexec.c_str() ) << "CAMERA_GLANCE_RETURN 2\n";
        // the 0.4 file is three years older
        {
            struct timespec times[2];
            times[0].tv_sec = times[1].tv_sec = 1600000000;
            times[0].tv_nsec = times[1].tv_nsec = 0;
            REQUIRE( utimensat( AT_FDCWD, oldFile.c_str(), times, 0 ) == 0 );
        }
        REQUIRE( chmod( ( root + "/var" ).c_str(), 0500 ) == 0 );
        REQUIRE( chmod( ( root + "/config" ).c_str(), 0500 ) == 0 );

        Install install;
        REQUIRE( Inspect( root, install ) );
        CHECK( install.file == newFile );
        CHECK_FALSE( install.utf8 );
        CHECK( install.version == "0.2.8" );
        CHECK( install.player == "Newer" );
        CHECK( install.autoexecs.size() == 1 );

        Result const result = Read( install, Lookup_ );
        CHECK( Has( result.saved, "SHOW_FPS 1" ) );
        CHECK( result.unsaved.size() == 1 );

        chmod( ( root + "/var" ).c_str(), 0700 );
        chmod( ( root + "/config" ).c_str(), 0700 );
        std::remove( oldFile.c_str() );
        std::remove( newFile.c_str() );
        std::remove( autoexec.c_str() );
        rmdir( ( root + "/var" ).c_str() );
        rmdir( ( root + "/config" ).c_str() );
        rmdir( root.c_str() );

        Install none;
        CHECK_FALSE( Inspect( root, none ) );
    }
#endif
}
