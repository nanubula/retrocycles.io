#include "doctest.h"

#include "gParser.h"
#include "tConfiguration.h"

#include <string>

// Which <Setting> lines a map may carry (gMapSettingAllowed, gParser.cpp)

namespace
{
bool Known( char const * name )
{
    tConfItemBase::tConfItemMap const & items = tConfItemBase::GetConfItemMap();
    return items.find( tString( name ) ) != items.end();
}

// a saved value of the client that is no game rule
int st_mapTestLook = 0;
tConfItem< int > st_mapTestLookConf( "MAPTEST_LOOK", st_mapTestLook );
}

TEST_SUITE("gMapSetting")
{
    TEST_CASE("settings that real maps carry are allowed")
    {
        // the <Setting> names in resource/proto and the maps of the room templates
        char const * const used[] =
        {
            "TEAMS_MIN", "TEAMS_MAX", "SP_TEAMS_MIN", "SP_TEAMS_MAX", "NUM_AIS", "SP_NUM_AIS",
            "SP_MIN_PLAYERS", "MAP_FILE_OVERRIDE", "WIN_ZONE_EXPANSION", "FORTRESS_MAX_PER_TEAM",
            "SPAWN_POINT_GROUP_SIZE",
        };
        int known = 0;
        for ( char const * name : used )
        {
            CAPTURE( std::string( name ) );
            // a name this program does not have does nothing either way (MAP_FILE_OVERRIDE is the server's)
            if ( !Known( name ) )
                continue;
            ++known;
            CHECK( gMapSettingAllowed( tString( name ) ) );
        }
        CHECK( known >= 10 );
    }

    TEST_CASE("network game settings are allowed, in any case")
    {
        CHECK( gMapSettingAllowed( tString( "CYCLE_SPEED" ) ) );
        CHECK( gMapSettingAllowed( tString( "CYCLE_RUBBER" ) ) );
        CHECK( gMapSettingAllowed( tString( "cycle_speed" ) ) );
        CHECK( gMapSettingAllowed( tString( "teams_min" ) ) );
    }

    TEST_CASE("commands, includes, addresses and access settings are refused")
    {
        char const * const refused[] =
        {
            "INCLUDE", "RINCLUDE", "SINCLUDE", "DELAY_COMMAND", "USER_LEVEL", "SPAWN_SCRIPT",
            "MAP_FILE", "MAP_URI", "RESOURCE_REPOSITORY_SERVER", "RESOURCE_REPOSITORY_CLIENT",
            "ACCESS_LEVEL_PLAY", "ACCESS_LEVEL_CHAT", "PLATFORM_API_URL", "PLATFORM_SERVER_KEY",
            "CONSOLE_DECORATE_ID", "ADMIN_PASS", "AUTHORITY_WHITELIST", "AUTHORITY_ALLOW_PRIVATE", "AUTHORITY_HTTPS",
            "CUSTOM_AUTHORITY_CONNECTION", "TRUST_LAN", "GLOBAL_ID", "SERVER_NAME", "SERVER_PORT",
            "TALK_TO_MASTER", "SET_CYCLE_SPEED", "KICK", "BAN", "QUIT", "EXIT", "SAY", "CONSOLE_MESSAGE",
            "NO_SUCH_SETTING_FOR_SURE", "", "CYCLE_SPEED INCLUDE", " CYCLE_SPEED",
        };
        for ( char const * name : refused )
        {
            CAPTURE( std::string( name ) );
            CHECK_FALSE( gMapSettingAllowed( tString( name ) ) );
        }
    }

#ifndef DEDICATED
    TEST_CASE("the client's own settings are refused")
    {
        char const * const refused[] =
        {
            "DESKTOP_UPDATE_CHANNEL", "DESKTOP_PAGE_FOLDER", "REPLAY_CHECK_FILE", "REPLAY_SOUND", "RECORD_LOCAL",
            "RECORD_LOCAL_DIR", "COCKPIT_FILE", "COCKPIT_DEBUG_DATA", "TEST_HELD_HUD", "CRASH_REPORTS",
            "FIRST_USE", "CONSOLE_LOG", "FONT_FILE", "PLAYER_1", "KEYBOARD", "RESOURCE_PRIVATE_NETWORKS",
            "RESOURCE_REPOSITORY_COPIES",
            "MAPTEST_LOOK",
        };
        for ( char const * name : refused )
        {
            CAPTURE( std::string( name ) );
            CHECK_FALSE( gMapSettingAllowed( tString( name ) ) );
        }
    }
#endif
}
