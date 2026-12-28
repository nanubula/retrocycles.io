#include "doctest.h"
#include "tSettingsImport.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include "tConfiguration.h"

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

// knows the settings Defaults04 writes, one of them as a setting user.cfg does not keep
Kind Lookup04_( std::string const & name )
{
    if ( name == "CAMERA_GLANCE_MODE" )
        return Kind_Unsaved;
    for ( auto const & setting : Defaults04() )
        if ( name == setting.first )
            return Kind_Saved;
    return Lookup_( name );
}

Kind AllSaved_( std::string const & )
{
    return Kind_Saved;
}

int Count( std::vector< std::string > const & lines, std::string const & name )
{
    int n = 0;
    for ( std::string const & line : lines )
        if ( line.compare( 0, name.size() + 1, name + " " ) == 0 )
            ++n;
    return n;
}

Result Run( std::string const & text, bool utf8 = false, Lookup const & lookup = Lookup_ )
{
    std::istringstream in( text );
    Result result;
    ReadLines( in, utf8, lookup, result );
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

    TEST_CASE("fewer SOUND_SOURCES than this game's own stay out, in old files and 0.4's")
    {
        Install install;
        install.root = "/old";
        install.file = "/old/var/user.cfg";
        install.version = "0.2.8";
        for ( bool const utf8 : { false, true } )
            for ( char const * line : { "SOUND_SOURCES 2\n", "SOUND_SOURCES 10\n", "SOUND_SOURCES 31\n", "SOUND_SOURCES x\n" } )
            {
                CAPTURE( utf8 );
                CAPTURE( line );
                Result const few = Run( line, utf8, AllSaved_ );
                CHECK( Count( few.saved, "SOUND_SOURCES" ) == 0 );
                CHECK( few.fewSoundSources );
                CHECK( Report( install, few ).find( "Skipped, SOUND_SOURCES below 32: kept 32. With fewer, sounds cut each other off.\n" ) != std::string::npos );
            }
        for ( char const * value : { "32", "40" } )
        {
            Result const many = Run( std::string( "SOUND_SOURCES " ) + value + "\n", false, AllSaved_ );
            CHECK( Has( many.saved, std::string( "SOUND_SOURCES " ) + value ) );
            CHECK_FALSE( many.fewSoundSources );
            CHECK( Report( install, many ).find( "SOUND_SOURCES" ) == std::string::npos );
        }
        // the rest of the sound lines come along
        Result const rest = Run( "SOUND_QUALITY 3\nSOUND_CHANNELS 2\nSOUND_SOURCES 2\n", false, AllSaved_ );
        CHECK( Has( rest.saved, "SOUND_QUALITY 3" ) );
        CHECK( Has( rest.saved, "SOUND_CHANNELS 2" ) );
        CHECK( soundSourcesLeast == 32 );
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
        CHECK( ConfigKind( "CAMERA_CUSTOM_BACK" ) == Kind_Unsaved );
        CHECK( ConfigKind( "CAMERA_GLANCE_ANGULAR_VELOCITY" ) == Kind_Saved );
        CHECK( ConfigKind( "CAMERA_GLANCE_RETURN" ) == Kind_Saved );
        CHECK( ConfigKind( "FILTER_COLOR_STRINGS" ) == Kind_Saved );
        CHECK( ConfigKind( "NO_SUCH_THING" ) == Kind_Unknown );

        std::istringstream in( "INCLUDE cam.cfg\nRINCLUDE http://example.invalid/x.cfg\nSINCLUDE a.cfg\nSAY hello\n"
                               "CAMERA_CUSTOM_BACK 3\nFILTER_COLOR_STRINGS 1\n" );
        Result result;
        ReadLines( in, false, ConfigKind, result );
        CHECK( result.saved.size() == 1 );
        CHECK( Has( result.saved, "FILTER_COLOR_STRINGS 1" ) );
        CHECK( result.unsaved.size() == 1 );
        CHECK( Has( result.unsaved, "CAMERA_CUSTOM_BACK 3" ) );
        CHECK( Has( result.commands, "INCLUDE" ) );
        CHECK( Has( result.commands, "RINCLUDE" ) );
        CHECK( Has( result.commands, "SINCLUDE" ) );
        CHECK( Has( result.commands, "SAY" ) );
    }

    TEST_CASE("a 0.4 file without a line gets 0.4's default; with one, its own value")
    {
        Result result = Run( "SHOW_FPS 1\n", true );
        Fill04Defaults( Lookup04_, result );
        CHECK( Has( result.unsaved, "CAMERA_GLANCE_MODE 2" ) );
        CHECK( Has( result.saved, "CAMERA_GLANCE_TAKEOVER 0" ) );
        for ( auto const & setting : Defaults04() )
            CHECK( Count( result.saved, setting.first ) + Count( result.unsaved, setting.first ) == 1 );

        Result own = Run( "CAMERA_GLANCE_MODE 0\nSHOW_FPS 1\n", true, Lookup04_ );
        Fill04Defaults( Lookup04_, own );
        CHECK( Has( own.unsaved, "CAMERA_GLANCE_MODE 0" ) );
        CHECK( Count( own.unsaved, "CAMERA_GLANCE_MODE" ) == 1 );
        CHECK( Has( own.saved, "CAMERA_GLANCE_TAKEOVER 0" ) );

        // a name the game does not know gets no line
        Result unknown = Run( "SHOW_FPS 1\n", true );
        Fill04Defaults( Lookup_, unknown );
        CHECK( unknown.saved.size() == 1 );
        CHECK( unknown.unsaved.empty() );
    }

    TEST_CASE("0.4's names, colors and highlighting: the file's value, else 0.4's default")
    {
        Result result = Run( "FADEOUT_NAME_OPACITY 0.5\nENABLE_NAME_HILIGHTING 0\n", true, Lookup04_ );
        Fill04Defaults( Lookup04_, result );
        CHECK( Has( result.saved, "FADEOUT_NAME_OPACITY 0.5" ) );
        CHECK( Has( result.saved, "ENABLE_NAME_HILIGHTING 0" ) );
        CHECK( Has( result.saved, "DISPLAY_COLORED_NAMES_OVER_CYCLES 1" ) );
        for ( char const * name : { "FADEOUT_NAME_OPACITY", "ENABLE_NAME_HILIGHTING", "DISPLAY_COLORED_NAMES_OVER_CYCLES" } )
            CHECK( Count( result.saved, name ) == 1 );

        Result none = Run( "SHOW_FPS 1\n", true, Lookup04_ );
        Fill04Defaults( Lookup04_, none );
        CHECK( Has( none.saved, "FADEOUT_NAME_OPACITY 0.75" ) );
        CHECK( Has( none.saved, "ENABLE_NAME_HILIGHTING 1" ) );
        CHECK( Has( none.saved, "DISPLAY_COLORED_NAMES_OVER_CYCLES 1" ) );
    }

#ifndef DEDICATED
    // display settings: the server build does not have them
    TEST_CASE("0.4's settings start with this game's look, and an import copies them by name")
    {
        // this game's defaults (0.4's differ for the first three; the others are the same)
        std::pair< char const *, char const * > const ours[] = {
            { "DISPLAY_COLORED_NAMES_OVER_CYCLES", "0" }, { "FADEOUT_NAME_OPACITY", "1" }, { "ENABLE_NAME_HILIGHTING", "0" },
            { "CHAT_LAYER", "0.5" }, { "UPPER_SKY_HEIGHT", "100" }, { "LOWER_SKY_HEIGHT", "50" }, { "UPPER_SKY_SCALE", "1" },
            { "UPPER_SKY_RED", "0.5" }, { "UPPER_SKY_GREEN", "0.5" }, { "UPPER_SKY_BLUE", "1" },
        };
        tConfItemBase::tConfItemMap const & items = tConfItemBase::GetConfItemMap();
        for ( auto const & setting : ours )
        {
            CAPTURE( setting.first );
            auto const found = items.find( tString( setting.first ) );
            REQUIRE( found != items.end() );
            std::ostringstream value;
            found->second->WriteVal( value );
            CHECK( std::stod( value.str() ) == doctest::Approx( std::stod( setting.second ) ) );
            CHECK( ConfigKind( setting.first ) == Kind_Saved );
        }

        std::istringstream in( "CHAT_LAYER 0.8\nUPPER_SKY_HEIGHT 120\nLOWER_SKY_HEIGHT 40\nUPPER_SKY_SCALE 0.25\nUPPER_SKY_RED 1\n" );
        Result result;
        ReadLines( in, true, ConfigKind, result );
        for ( char const * line : { "CHAT_LAYER 0.8", "UPPER_SKY_HEIGHT 120", "LOWER_SKY_HEIGHT 40", "UPPER_SKY_SCALE 0.25", "UPPER_SKY_RED 1" } )
            CHECK( Has( result.saved, line ) );
    }
#endif

    TEST_CASE("0.4's text: the file's FONT_TYPE, else 0.4's TrueType texture font")
    {
        Result result = Run( "FONT_TYPE 0\nLINE_HEIGHT 1.2\n", true, ConfigKind );
        Fill04Defaults( ConfigKind, result );
        CHECK( Has( result.saved, "FONT_TYPE 0" ) );
        CHECK( Has( result.saved, "LINE_HEIGHT 1.2" ) );
        CHECK( Count( result.saved, "FONT_TYPE" ) == 1 );

        Result none = Run( "SHOW_FPS 1\n", true, ConfigKind );
        Fill04Defaults( ConfigKind, none );
        CHECK( Has( none.saved, "FONT_TYPE 3" ) );

        // 0.2.8 and 0.2.9 files get no 0.4 defaults
        Result old = Run( "SHOW_FPS 1\n", false, ConfigKind );
        CHECK( Count( old.saved, "FONT_TYPE" ) == 0 );
    }

    TEST_CASE("0.4's own font file comes along only if the file is there")
    {
        std::string const text = "USE_CUSTOM_FONT 1\nFONT_FILE_CUSTOM C:/Fonts/my font.ttf\nFONT_FILE Armagetronad.ttf\n";
        std::string asked;
        Result there = Run( text, true, ConfigKind );
        KeepCustomFontIfThere( there, [&]( std::string const & path ) { asked = path; return true; } );
        CHECK( asked == "C:/Fonts/my font.ttf" );
        CHECK( Has( there.saved, "USE_CUSTOM_FONT 1" ) );
        CHECK( Has( there.saved, "FONT_FILE_CUSTOM C:/Fonts/my font.ttf" ) );

        Result gone = Run( text, true, ConfigKind );
        KeepCustomFontIfThere( gone, []( std::string const & ) { return false; } );
        CHECK( Count( gone.saved, "USE_CUSTOM_FONT" ) == 0 );
        CHECK( Count( gone.saved, "FONT_FILE_CUSTOM" ) == 0 );
        CHECK( Has( gone.saved, "FONT_FILE Armagetronad.ttf" ) );

        // no file named: USE_CUSTOM_FONT goes too
        Result empty = Run( "USE_CUSTOM_FONT 1\nFONT_FILE_CUSTOM \n", true, ConfigKind );
        KeepCustomFontIfThere( empty, []( std::string const & ) { return true; } );
        CHECK( Count( empty.saved, "USE_CUSTOM_FONT" ) == 0 );
    }

    TEST_CASE("the font settings have 0.4's names, user.cfg keeps them, and this game starts with the bitmap font")
    {
        std::pair< char const *, char const * > const ours[] = {
            { "FONT_TYPE", "0" }, { "LINE_HEIGHT", "1" }, { "FONT_FILE", "Armagetronad.ttf" }, { "FONT_FILE_CUSTOM", "" },
            { "USE_CUSTOM_FONT", "0" },
        };
        tConfItemBase::tConfItemMap const & items = tConfItemBase::GetConfItemMap();
        for ( auto const & setting : ours )
        {
            CAPTURE( setting.first );
            auto const found = items.find( tString( setting.first ) );
            REQUIRE( found != items.end() );
            std::ostringstream value;
            found->second->WriteVal( value );
            std::string written = value.str();
            while ( !written.empty() && ( written.back() == ' ' || written.back() == '\n' ) )
                written.pop_back();
            CHECK( written == setting.second );
            CHECK( ConfigKind( setting.first ) == Kind_Saved );
        }
    }

#ifndef DEDICATED
    // screen and sound settings: the server build does not have them
    TEST_CASE("0.4's fullscreen display, refresh rate and own engine volume: copied as they are, the LAST_ pair stays out")
    {
        // this game's defaults: 0.4's for the display and the rate; 1 for the own engine (0.4: 0.25, in a mix that
        // keeps all engines together as loud as one, so the import writes no default)
        std::pair< char const *, char const * > const ours[] = {
            { "ARMAGETRON_DISPLAY_INDEX", "0" }, { "ARMAGETRON_REFRESH_RATE", "0" }, { "SOUND_SELF_FACTOR", "1" },
        };
        tConfItemBase::tConfItemMap const & items = tConfItemBase::GetConfItemMap();
        for ( auto const & setting : ours )
        {
            CAPTURE( setting.first );
            auto const found = items.find( tString( setting.first ) );
            REQUIRE( found != items.end() );
            std::ostringstream value;
            found->second->WriteVal( value );
            CHECK( std::stod( value.str() ) == doctest::Approx( std::stod( setting.second ) ) );
            CHECK( ConfigKind( setting.first ) == Kind_Saved );
            CHECK( !IsMachineState( setting.first ) );
        }
        CHECK( IsMachineState( "ARMAGETRON_LAST_DISPLAY_INDEX" ) );
        CHECK( IsMachineState( "ARMAGETRON_LAST_REFRESH_RATE" ) );
        CHECK( IsMachineState( "ARMAGETRON_CHOSEN_DISPLAY_INDEX" ) );

        std::istringstream in( "ARMAGETRON_DISPLAY_INDEX 1\nARMAGETRON_LAST_DISPLAY_INDEX 1\nARMAGETRON_REFRESH_RATE 144\n"
                               "ARMAGETRON_LAST_REFRESH_RATE 144\nSOUND_SELF_FACTOR 0.5\n" );
        Result result;
        ReadLines( in, true, ConfigKind, result );
        Fill04Defaults( ConfigKind, result );
        for ( char const * line : { "ARMAGETRON_DISPLAY_INDEX 1", "ARMAGETRON_REFRESH_RATE 144", "SOUND_SELF_FACTOR 0.5" } )
            CHECK( Has( result.saved, line ) );
        CHECK( Count( result.saved, "SOUND_SELF_FACTOR" ) == 1 );

        // 0.4 saves its default 0.25 too: that one stays out, this game's own default stays
        for ( char const * line : { "SOUND_SELF_FACTOR 0.25\n", "SOUND_SELF_FACTOR 0.250000\n", "SOUND_SELF_FACTOR .25\n" } )
        {
            CAPTURE( line );
            std::istringstream stock( line );
            Result skipped;
            ReadLines( stock, true, ConfigKind, skipped );
            CHECK( Count( skipped.saved, "SOUND_SELF_FACTOR" ) == 0 );
            CHECK( skipped.unknown.empty() );
            // the report says so
            CHECK( skipped.selfVolumeDefault );
            Install install;
            install.root = "/old";
            install.file = "/old/var/user_3_1_utf8.cfg";
            install.version = "0.4";
            CHECK( Report( install, skipped ).find( "SOUND_SELF_FACTOR 0.25 (0.4's default): kept this game's own engine volume" ) != std::string::npos );
        }
        CHECK_FALSE( result.selfVolumeDefault );
        CHECK_FALSE( result.fewSoundSources );
        // an old file's line is not 0.4's
        std::istringstream old( "SOUND_SELF_FACTOR 0.25\n" );
        Result fromOld;
        ReadLines( old, false, ConfigKind, fromOld );
        CHECK( Has( fromOld.saved, "SOUND_SELF_FACTOR 0.25" ) );
        CHECK( Has( result.machine, "ARMAGETRON_LAST_DISPLAY_INDEX" ) );
        CHECK( Has( result.machine, "ARMAGETRON_LAST_REFRESH_RATE" ) );

        // a 0.4 file without the lines gets none: the game's own defaults stay
        std::istringstream bare( "SHOW_FPS 1\n" );
        Result none;
        ReadLines( bare, true, ConfigKind, none );
        Fill04Defaults( ConfigKind, none );
        for ( char const * name : { "ARMAGETRON_DISPLAY_INDEX", "ARMAGETRON_REFRESH_RATE", "SOUND_SELF_FACTOR" } )
            CHECK( Count( none.saved, name ) + Count( none.unsaved, name ) == 0 );
    }
#endif

    TEST_CASE("the version of a UTF-8 file: 0.4 gets 0.4's defaults, 0.3 those it has, others none")
    {
        CHECK( IsVersion04( "0.4" ) );
        CHECK( IsVersion04( "0.4.0" ) );
        CHECK( IsVersion04( "0.4.0_alpha_z1234" ) );
        CHECK_FALSE( IsVersion04( "0.3.1" ) );
        CHECK_FALSE( IsVersion04( "0.2.8" ) );
        CHECK( IsVersion03( "0.3.1_pre" ) );
        CHECK( IsVersion03( "0.3" ) );
        CHECK_FALSE( IsVersion03( "0.4.0" ) );

        // 0.3 has the same glance, names and text defaults; names fade by opacity only since 0.4
        Result from03 = Run( "SHOW_FPS 1\n", true, Lookup04_ );
        Fill04Defaults( Lookup04_, from03, true );
        CHECK( Count( from03.saved, "FADEOUT_NAME_OPACITY" ) == 0 );
        CHECK( Has( from03.unsaved, "CAMERA_GLANCE_MODE 2" ) );
        CHECK( Has( from03.saved, "FONT_TYPE 3" ) );
        CHECK( Has( from03.saved, "DISPLAY_COLORED_NAMES_OVER_CYCLES 1" ) );
    }

    TEST_CASE("the report says which HUD the standard one replaces")
    {
        // the name COCKPIT_FILE takes: the file's own for those this game has, else the standard file
        auto const taken = []( std::string const & name )
            {
                return name == "Anonymous/standard-0.0.1.aacockpit.xml" || name == "vov/mine.aacockpit.xml" ? name
                       : std::string( "Anonymous/standard-0.0.1.aacockpit.xml" );
            };
        Result replaced = Run( "COCKPIT_FILE wrtlprnft/wrtlprnft-0.0.1.aacockpit.xml\n", true, AllSaved_ );
        CHECK( ReplacedHudNote( replaced, taken ) == "The HUD file wrtlprnft/wrtlprnft-0.0.1.aacockpit.xml is not in this game. The standard HUD replaces it.\n" );
        // the last line counts
        Result twice = Run( "COCKPIT_FILE Z-Man/x.aacockpit.xml\nCOCKPIT_FILE vov/mine.aacockpit.xml\n", true, AllSaved_ );
        CHECK( ReplacedHudNote( twice, taken ).empty() );
        // the standard file, the classic HUD (no file) or no line at all: nothing to say
        CHECK( ReplacedHudNote( Run( "COCKPIT_FILE Anonymous/standard-0.0.1.aacockpit.xml\n", true, AllSaved_ ), taken ).empty() );
        CHECK( ReplacedHudNote( Run( "COCKPIT_FILE \n", true, AllSaved_ ), taken ).empty() );
        CHECK( ReplacedHudNote( Run( "SHOW_FPS 1\n", true, AllSaved_ ), taken ).empty() );
        // the same name in another case is the file
        CHECK( ReplacedHudNote( Run( "COCKPIT_FILE VOV/Mine.aacockpit.xml\n", true, AllSaved_ ), [&]( std::string const & )
            { return std::string( "vov/mine.aacockpit.xml" ); } ).empty() );
    }

    TEST_CASE("Latin-1 to UTF-8 and back")
    {
        std::string const latin1 = "f\xF6nt \xE9t\xE9 \xFF.ttf";
        std::string const utf8 = Utf8FromLatin1( latin1 );
        CHECK( utf8 == "f\xC3\xB6nt \xC3\xA9t\xC3\xA9 \xC3\xBF.ttf" );
        CHECK( Latin1FromUtf8( utf8 ) == latin1 );
        CHECK( Utf8FromLatin1( "plain.ttf" ) == "plain.ttf" );
    }

    TEST_CASE("UTF-8: overlong forms and broken sequences become '?', the next character stays")
    {
        // C0 8A and C1 8D would be a new line and a carriage return again
        CHECK( Latin1FromUtf8( "a\xC0\x8A" "b" ) == "a?b" );
        CHECK( Latin1FromUtf8( "a\xC1\x8D" "b" ) == "a?b" );
        // a lead byte without its continuation takes nothing after it
        CHECK( Latin1FromUtf8( "\xC3" "A" ) == "?A" );
        CHECK( Latin1FromUtf8( "\xE2\x82" "x" ) == "?x" );
        CHECK( Latin1FromUtf8( "\x80" "x" ) == "?x" );
        CHECK( Latin1FromUtf8( "\xE2\x82\xAC" "x" ) == "?x" );
        CHECK( Latin1FromUtf8( "\xC2\xA0" ) == "\xA0" );
    }

    TEST_CASE("lines end at CR as in the game; control characters make no setting")
    {
        Result const cr = Run( "SHOW_FPS 1\rINCLUDE x.cfg\r\nPLAYER_1 me\r" );
        CHECK( Has( cr.saved, "SHOW_FPS 1" ) );
        CHECK( Has( cr.saved, "PLAYER_1 me" ) );
        CHECK( Has( cr.commands, "INCLUDE" ) );
        CHECK( cr.saved.size() == 2 );

        Result const control = Run( std::string( "SHOW_FPS 1\x1b" "x\nCAMERA_GLANCE_RETURN 1\x0b\nPLAYER_1 a\0b\nWHITE_SPARKS\t1\n", 65 ) );
        CHECK( control.saved == std::vector< std::string >{ "WHITE_SPARKS 1" } );
        CHECK( control.unsaved.empty() );
        CHECK( control.otherLines == 3 );

        // the UTF-8 form of a CR or a new line is no way around it
        Result const overlong = Run( "SHOW_FPS 1\xC0\x8DINCLUDE x.cfg\n", true, AllSaved_ );
        CHECK( overlong.saved == std::vector< std::string >{ "SHOW_FPS 1?INCLUDE x.cfg" } );
        CHECK( HasControlBytes( "a\rb" ) );
        CHECK_FALSE( HasControlBytes( "a\tb \xA0" ) );
    }

    TEST_CASE("the 0.4 defaults are settings of this game that user.cfg keeps")
    {
        for ( auto const & setting : Defaults04() )
        {
            CAPTURE( setting.first );
#ifdef DEDICATED
            // the server build has no names over the cycles: those defaults are unknown there
            Kind const kind = ConfigKind( setting.first );
            CHECK( ( kind == Kind_Saved || kind == Kind_Unknown ) );
#else
            CHECK( ConfigKind( setting.first ) == Kind_Saved );
#endif
        }

        // the import writes a default only for a setting this build has
        Result result;
        Fill04Defaults( ConfigKind, result );
        CHECK( result.unsaved.empty() );
        for ( std::string const & line : result.saved )
        {
            CAPTURE( line );
            CHECK( ConfigKind( line.substr( 0, line.find( ' ' ) ) ) == Kind_Saved );
        }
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

    TEST_CASE("the HUD files that come with 0.4 are not the player's own")
    {
        // upstream resource/proto/AATeam and the build's resource/included
        for ( char const * stock : { "Anonymous/standard-0.0.1.aacockpit.xml", "AATeam/classic.aacockpit.xml",
                                     "AATeam/lucifer-0.0.1.aacockpit.xml", "AATeam/wrtlprnft-0.0.1.aacockpit.xml",
                                     "AATeam/tutorials/empty.aacockpit.xml", "AATeam/tutorials/spartanic.aacockpit.xml",
                                     "wrtlprnft/classic-0.0.1.aacockpit.xml", "wrtlprnft/testfile-0.0.3.aacockpit.xml",
                                     "wrtlprnft/wrtlprnft-0.0.1.aacockpit.xml", "Lucifer/sick/Playroom-0.0.3.aacockpit.xml",
                                     "Lucifer/sick/playroom-0.0.3.aacockpit.xml", "Z-Man/personal-0.0.1.aacockpit.xml",
                                     "Z-Man/tutorial/empty-0.0.1.aacockpit.xml", "Z-Man/tutorial/spartanic-0.0.1.aacockpit.xml" } )
        {
            CAPTURE( stock );
            CHECK( IsCockpitName( stock ) );
            CHECK( IsStockCockpit( stock ) );
        }
        for ( char const * own : { "vov/mine-0.0.1.aacockpit.xml", "Lucifer/mine.aacockpit.xml", "Anonymous/other-1.aacockpit.xml", "mine.aacockpit.xml" } )
        {
            CAPTURE( own );
            CHECK( IsCockpitName( own ) );
            CHECK_FALSE( IsStockCockpit( own ) );
        }
        for ( char const * bad : { "", ".aacockpit.xml", "../x.aacockpit.xml", "a/../x.aacockpit.xml", "/etc/x.aacockpit.xml",
                                   "a//x.aacockpit.xml", "a\\x.aacockpit.xml", "C:x.aacockpit.xml", "a b.aacockpit.xml", "x.xml",
                                   ".hidden/x.aacockpit.xml", "x.aacockpit.xml/" } )
        {
            CAPTURE( bad );
            CHECK_FALSE( IsCockpitName( bad ) );
        }
    }

    TEST_CASE("the names of the cockpit folder: blanks, brackets and a plain .xml too")
    {
        for ( char const * own : { "vov/mine-0.0.1.aacockpit.xml", "mine.aacockpit.xml", "my hud.aacockpit.xml", "hud (1).aacockpit.xml",
                                   "my folder/hud (2).xml", "mine.xml", "Mine.XML" } )
        {
            CAPTURE( own );
            CHECK( IsUserCockpitName( own ) );
        }
        for ( char const * bad : { "", ".xml", ".aacockpit.xml", "../x.xml", "a/../x.xml", "/etc/x.xml", "a//x.xml", "a\\x.xml",
                                   "C:x.xml", " x.xml", "x .xml/", "a /x.xml", "x.txt", "x.xml.txt", ".hidden.xml", "a\tb.xml",
                                   "a\nb.xml", "a\"b.xml", "a'b.xml", "a;b.xml", "caf\xE9.xml" } )
        {
            CAPTURE( bad );
            CHECK_FALSE( IsUserCockpitName( bad ) );
        }
        // the import's names stay as they were
        CHECK_FALSE( IsCockpitName( "mine.xml" ) );
        CHECK_FALSE( IsCockpitName( "hud (1).aacockpit.xml" ) );
    }

    TEST_CASE("a full path to a HUD file, and the name its copy gets")
    {
        for ( char const * path : { "C:\\Users\\x\\Documents\\mine.aacockpit.xml", "c:/Users/x/mine.xml", "/home/x/mine.xml",
                                    "\\\\box\\share\\mine.xml" } )
        {
            CAPTURE( path );
            CHECK( IsCockpitPath( path ) );
        }
        for ( char const * name : { "", "mine.xml", "vov/mine.aacockpit.xml", "C:mine.xml", "1:/x.xml", "my hud.xml" } )
        {
            CAPTURE( name );
            CHECK_FALSE( IsCockpitPath( name ) );
        }

        CHECK( CockpitCopyName( "C:\\Users\\x\\Downloads\\hud (1).aacockpit.xml" ) == "hud (1).aacockpit.xml" );
        CHECK( CockpitCopyName( "C:\\Users\\x\\Downloads\\Mine.XML" ) == "Mine.aacockpit.xml" );
        CHECK( CockpitCopyName( "/home/x/my hud" ) == "my hud.aacockpit.xml" );
        CHECK( CockpitCopyName( "/home/x/caf\xE9;'x'.xml" ) == "caf___x_.aacockpit.xml" );
        CHECK( CockpitCopyName( "/home/x/..hidden.xml" ) == "hidden.aacockpit.xml" );
        CHECK( CockpitCopyName( "/home/x/ .xml" ) == "hud.aacockpit.xml" );
        CHECK( CockpitCopyName( "/home/x/.aacockpit.xml" ) == "hud.aacockpit.xml" );
        std::string const longName = CockpitCopyName( "/home/x/" + std::string( 300, 'a' ) + ".xml" );
        CHECK( longName.size() <= 140 );
        for ( std::string const & path : { std::string( "C:\\a\\x y (2).xml" ), std::string( "/a/b c" ), std::string( "/a/\x01.xml" ),
                                           longName, std::string( "/a/ . .xml" ) } )
        {
            CAPTURE( path );
            CHECK( IsUserCockpitName( CockpitCopyName( path ) ) );
        }
    }

#ifndef WIN32
    TEST_CASE("a HUD file copied into the cockpit folder: another name for other content, the same file for the same")
    {
        char dir[] = "/tmp/rc-cockpit-copyXXXXXX";
        REQUIRE( mkdtemp( dir ) != nullptr );
        std::string const root( dir ), folder = root + "/cockpits";
        REQUIRE( mkdir( ( root + "/a" ).c_str(), 0700 ) == 0 );
        REQUIRE( mkdir( ( root + "/b" ).c_str(), 0700 ) == 0 );
        std::ofstream( ( root + "/a/hud (1).xml" ).c_str() ) << "<Resource type=\"aacockpit\"/>\n";
        std::ofstream( ( root + "/b/hud (1).xml" ).c_str() ) << "<Resource type=\"aacockpit\" name=\"b\"/>\n";
        std::ofstream( ( root + "/b/HUD (1).aacockpit.xml" ).c_str() ) << "<Resource type=\"aacockpit\" name=\"c\"/>\n";
        std::ofstream( ( root + "/empty.xml" ).c_str() );
        std::ofstream( ( root + "/big.xml" ).c_str() ) << std::string( cockpitBytesMax + 1, ' ' );
        std::ofstream( ( root + "/max.xml" ).c_str() ) << std::string( cockpitBytesMax, ' ' );
        REQUIRE( symlink( ( root + "/a/hud (1).xml" ).c_str(), ( root + "/linked.xml" ).c_str() ) == 0 );

        std::string name;
        REQUIRE( CopyCockpitIn( root + "/a/hud (1).xml", folder, name ) );
        CHECK( name == "hud (1).aacockpit.xml" );
        CHECK( std::ifstream( ( folder + "/hud (1).aacockpit.xml" ).c_str() ).good() );
        // the same content again: the file there
        name.clear();
        REQUIRE( CopyCockpitIn( root + "/a/hud (1).xml", folder, name ) );
        CHECK( name == "hud (1).aacockpit.xml" );
        // other content of that name, also in another case: the next free name
        REQUIRE( CopyCockpitIn( root + "/b/hud (1).xml", folder, name ) );
        CHECK( name == "hud (1)-2.aacockpit.xml" );
        REQUIRE( CopyCockpitIn( root + "/b/HUD (1).aacockpit.xml", folder, name ) );
        CHECK( name == "HUD (1)-3.aacockpit.xml" );
        REQUIRE( CopyCockpitIn( root + "/b/hud (1).xml", folder, name ) );
        CHECK( name == "hud (1)-2.aacockpit.xml" );
        REQUIRE( CopyCockpitIn( root + "/max.xml", folder, name ) );
        CHECK( name == "max.aacockpit.xml" );

        // a folder, a link, no file, an empty file, a file too large, no folder to copy to: nothing
        name.clear();
        for ( std::string const & bad : { root + "/a", root + "/linked.xml", root + "/none.xml", root + "/empty.xml", root + "/big.xml" } )
        {
            CAPTURE( bad );
            CHECK_FALSE( CopyCockpitIn( bad, folder, name ) );
        }
        CHECK_FALSE( CopyCockpitIn( root + "/a/hud (1).xml", std::string(), name ) );
        CHECK( name.empty() );
        CHECK( FindUserCockpits( folder ).size() == 4 );

        // a link in the folder is never written through
        REQUIRE( symlink( ( root + "/b/out.xml" ).c_str(), ( folder + "/new.aacockpit.xml" ).c_str() ) == 0 );
        std::ofstream( ( root + "/new.xml" ).c_str() ) << "<Resource type=\"aacockpit\"/>\n";
        REQUIRE( CopyCockpitIn( root + "/new.xml", folder, name ) );
        CHECK( name == "new-2.aacockpit.xml" );
        CHECK_FALSE( std::ifstream( ( root + "/b/out.xml" ).c_str() ).good() );

        std::string const command = "rm -rf '" + root + "'";
        CHECK( std::system( command.c_str() ) == 0 );
    }
#endif

#ifndef WIN32
    TEST_CASE("the player's own HUD files in resource/ and resource/automatic/, read only")
    {
        char dir[] = "/tmp/rc-cockpit-testXXXXXX";
        REQUIRE( mkdtemp( dir ) != nullptr );
        std::string const root( dir );
        std::vector< std::string > folders = { "/var", "/resource", "/resource/vov", "/resource/automatic", "/resource/automatic/vov",
                                               "/resource/automatic/Someone", "/resource/automatic/AATeam", "/resource/included",
                                               "/resource/included/Me", "/resource/Z-Man", "/resource/Z-Man/tutorial" };
        for ( std::string const & folder : folders )
            REQUIRE( mkdir( ( root + folder ).c_str(), 0700 ) == 0 );
        std::ofstream( ( root + "/var/user.cfg" ).c_str() ) << "PLAYER_1 Me\n";
        std::vector< std::string > files = { "/resource/vov/mine-0.0.1.aacockpit.xml", "/resource/automatic/vov/MINE-0.0.1.aacockpit.xml",
                                             "/resource/automatic/Someone/theirs-0.1.aacockpit.xml",
                                             "/resource/automatic/AATeam/classic.aacockpit.xml", "/resource/included/Me/x.aacockpit.xml",
                                             "/resource/Z-Man/tutorial/spartanic-0.0.1.aacockpit.xml", "/resource/vov/notes.txt",
                                             "/resource/vov/empty.aacockpit.xml", "/resource/vov/big.aacockpit.xml" };
        for ( std::string const & file : files )
        {
            std::ofstream out( ( root + file ).c_str() );
            if ( file.find( "empty" ) != std::string::npos )
                continue;
            out << "<Resource type=\"aacockpit\"/>\n";
            if ( file.find( "big" ) != std::string::npos )
                out << std::string( cockpitBytesMax, ' ' );
        }
        for ( std::string const & folder : folders )
            REQUIRE( chmod( ( root + folder ).c_str(), 0500 ) == 0 );

        Install install;
        REQUIRE( Inspect( root, install ) );
        // the downloaded copy first (as 0.4 reads it), names in any case once; none of 0.4's, none in included/, none empty or too large
        REQUIRE( install.cockpits.size() == 2 );
        CHECK( install.cockpits[0].name == "Someone/theirs-0.1.aacockpit.xml" );
        CHECK( install.cockpits[0].from == root + "/resource/automatic/Someone/theirs-0.1.aacockpit.xml" );
        CHECK( install.cockpits[1].name == "vov/MINE-0.0.1.aacockpit.xml" );
        CHECK( install.cockpits[1].from == root + "/resource/automatic/vov/MINE-0.0.1.aacockpit.xml" );

        for ( std::string const & folder : folders )
            chmod( ( root + folder ).c_str(), 0700 );
        for ( std::string const & file : files )
            std::remove( ( root + file ).c_str() );
        std::remove( ( root + "/var/user.cfg" ).c_str() );
        for ( auto folder = folders.rbegin(); folder != folders.rend(); ++folder )
            rmdir( ( root + *folder ).c_str() );
        rmdir( root.c_str() );
    }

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

        Result const result = Read( install, Lookup04_ );
        CHECK( Has( result.saved, "SHOW_FPS 1" ) );
        CHECK( result.unsaved.size() == 1 );
        // 0.2.8 and 0.2.9 files get no 0.4 defaults
        for ( auto const & setting : Defaults04() )
            CHECK( Count( result.saved, setting.first ) + Count( result.unsaved, setting.first ) == 0 );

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

    TEST_CASE("a 0.4 folder: the file's own lines, the autoexec.cfg's, then 0.4's defaults for the others")
    {
        char dir[] = "/tmp/rc-import-testXXXXXX";
        REQUIRE( mkdtemp( dir ) != nullptr );
        std::string const root( dir );
        REQUIRE( mkdir( ( root + "/config" ).c_str(), 0700 ) == 0 );
        std::string const file = root + "/config/user_3_1_utf8.cfg", autoexec = root + "/config/autoexec.cfg";
        std::ofstream( file.c_str() ) << "SHOW_FPS 1\n";
        std::ofstream( autoexec.c_str() ) << "CAMERA_GLANCE_MODE 1\n";

        Install install;
        REQUIRE( Inspect( root, install ) );
        CHECK( install.utf8 );
        Result const result = Read( install, Lookup04_ );
        CHECK( Has( result.saved, "SHOW_FPS 1" ) );
        CHECK( Has( result.unsaved, "CAMERA_GLANCE_MODE 1" ) );
        CHECK( Count( result.unsaved, "CAMERA_GLANCE_MODE" ) == 1 );
        CHECK( Has( result.saved, "CAMERA_GLANCE_TAKEOVER 0" ) );

        std::remove( file.c_str() );
        std::remove( autoexec.c_str() );
        rmdir( ( root + "/config" ).c_str() );
        rmdir( root.c_str() );
    }

    TEST_CASE("a 0.3 folder: 0.3's defaults only; a UTF-8 file of another version: none")
    {
        char dir[] = "/tmp/rc-import-testXXXXXX";
        REQUIRE( mkdtemp( dir ) != nullptr );
        std::string const root( dir );
        REQUIRE( mkdir( ( root + "/config" ).c_str(), 0700 ) == 0 );
        std::string const file = root + "/config/user_3_1_utf8.cfg";
        std::ofstream( file.c_str() ) << "SHOW_FPS 1\nSAVED_IN_VERSION 0.3.1_pre\n";

        Install install;
        REQUIRE( Inspect( root, install ) );
        CHECK( install.version == "0.3.1_pre" );
        Result const result = Read( install, Lookup04_ );
        CHECK( Has( result.unsaved, "CAMERA_GLANCE_MODE 2" ) );
        CHECK( Count( result.saved, "FADEOUT_NAME_OPACITY" ) == 0 );

        std::ofstream( file.c_str() ) << "SHOW_FPS 1\nSAVED_IN_VERSION 0.5.0\n";
        Install later;
        REQUIRE( Inspect( root, later ) );
        Result const none = Read( later, Lookup04_ );
        for ( auto const & setting : Defaults04() )
            CHECK( Count( none.saved, setting.first ) + Count( none.unsaved, setting.first ) == 0 );

        std::remove( file.c_str() );
        rmdir( ( root + "/config" ).c_str() );
        rmdir( root.c_str() );
    }

    TEST_CASE("0.4's own font file with a name in UTF-8 is found where the file system has it")
    {
        char dir[] = "/tmp/rc-import-testXXXXXX";
        REQUIRE( mkdtemp( dir ) != nullptr );
        std::string const root( dir );
        REQUIRE( mkdir( ( root + "/config" ).c_str(), 0700 ) == 0 );
        // the file system has the UTF-8 bytes; the line in user_3_1_utf8.cfg too
        std::string const font = root + "/f\xC3\xB6nt.ttf";
        std::ofstream( font.c_str() ) << "x";
        std::string const file = root + "/config/user_3_1_utf8.cfg";
        std::ofstream( file.c_str() ) << "USE_CUSTOM_FONT 1\nFONT_FILE_CUSTOM " << font << "\n";

        Install install;
        REQUIRE( Inspect( root, install ) );
        Result const result = Read( install, ConfigKind );
        // the game's lines are Latin-1
        CHECK( Has( result.saved, "FONT_FILE_CUSTOM " + root + "/f\xF6nt.ttf" ) );
        CHECK( Has( result.saved, "USE_CUSTOM_FONT 1" ) );

        std::remove( font.c_str() );
        std::remove( file.c_str() );
        rmdir( ( root + "/config" ).c_str() );
        rmdir( root.c_str() );
    }

    TEST_CASE("the player's own HUD files: no link to a folder is followed, and cockpits/ has no 0.4 folder rules")
    {
        char dir[] = "/tmp/rc-cockpit-testXXXXXX";
        REQUIRE( mkdtemp( dir ) != nullptr );
        std::string const root( dir );
        for ( char const * folder : { "/resource", "/resource/vov", "/outside", "/cockpits", "/cockpits/automatic", "/cockpits/included",
                                      "/cockpits/z-man", "/cockpits/vov" } )
            REQUIRE( mkdir( ( root + folder ).c_str(), 0700 ) == 0 );
        for ( char const * file : { "/resource/vov/mine.aacockpit.xml", "/outside/far.aacockpit.xml", "/cockpits/automatic/a.aacockpit.xml",
                                    "/cockpits/included/i.aacockpit.xml", "/cockpits/z-man/z.aacockpit.xml", "/cockpits/vov/mine.aacockpit.xml",
                                    "/cockpits/vov/MINE.aacockpit.xml", "/cockpits/vov/notes.txt" } )
            std::ofstream( ( root + file ).c_str() ) << "<Resource type=\"aacockpit\"/>\n";
        REQUIRE( symlink( ( root + "/outside" ).c_str(), ( root + "/resource/linked" ).c_str() ) == 0 );
        REQUIRE( symlink( ( root + "/outside" ).c_str(), ( root + "/cockpits/linked" ).c_str() ) == 0 );

        std::vector< CockpitFile > const resource = FindCockpits( root + "/resource" );
        REQUIRE( resource.size() == 1 );
        CHECK( resource[0].name == "vov/mine.aacockpit.xml" );

        std::vector< CockpitFile > const own = FindUserCockpits( root + "/cockpits" );
        REQUIRE( own.size() == 4 );
        CHECK( own[0].name == "automatic/a.aacockpit.xml" );
        CHECK( own[0].from == root + "/cockpits/automatic/a.aacockpit.xml" );
        CHECK( own[1].name == "included/i.aacockpit.xml" );
        // one of the names that differ only in case
        CHECK( ( own[2].name == "vov/MINE.aacockpit.xml" || own[2].name == "vov/mine.aacockpit.xml" ) );
        CHECK( own[3].name == "z-man/z.aacockpit.xml" );

        std::string const command = "rm -rf '" + root + "'";
        CHECK( std::system( command.c_str() ) == 0 );
    }

    TEST_CASE("two imports, then the undo: the files from before the first, and none where there was none")
    {
        char dir[] = "/tmp/rc-import-testXXXXXX";
        REQUIRE( mkdtemp( dir ) != nullptr );
        std::string const root( dir );
        std::string const user = root + "/user.cfg", userBackup = user + ".before-import", userAbsent = user + ".absent-before-import";
        std::string const autoexec = root + "/autoexec.cfg", autoexecBackup = autoexec + ".before-import", autoexecAbsent = autoexec + ".absent-before-import";
        auto const read = []( std::string const & path ) {
            std::ifstream in( path.c_str() );
            if ( !in.good() )
                return std::string( "(none)" );
            std::stringstream text;
            text << in.rdbuf();
            return text.str();
        };
        auto const exists = []( std::string const & path ) { return std::ifstream( path.c_str() ).good(); };

        // user.cfg is there, autoexec.cfg is not
        std::ofstream( user.c_str() ) << "PLAYER_1 Before\n";
        CHECK( !HasBefore( userBackup, userAbsent ) );

        // the first import
        KeepBefore( user, userBackup, userAbsent );
        KeepBefore( autoexec, autoexecBackup, autoexecAbsent );
        CHECK( HasBefore( userBackup, userAbsent ) );
        CHECK( HasBefore( autoexecBackup, autoexecAbsent ) );
        CHECK( !exists( autoexecBackup ) );
        std::ofstream( user.c_str() ) << "PLAYER_1 First\n";
        std::ofstream( autoexec.c_str() ) << "LAG_O_METER_SCALE 1e309\n";

        // the second import keeps what the first kept
        KeepBefore( user, userBackup, userAbsent );
        KeepBefore( autoexec, autoexecBackup, autoexecAbsent );
        CHECK( read( userBackup ) == "PLAYER_1 Before\n" );
        CHECK( !exists( autoexecBackup ) );
        std::ofstream( user.c_str() ) << "PLAYER_1 Second\n";

        // the undo
        RestoreBefore( user, userBackup, userAbsent );
        RestoreBefore( autoexec, autoexecBackup, autoexecAbsent );
        CHECK( read( user ) == "PLAYER_1 Before\n" );
        CHECK( !exists( autoexec ) );
        CHECK( !HasBefore( userBackup, userAbsent ) );
        CHECK( !HasBefore( autoexecBackup, autoexecAbsent ) );

        // a user.cfg that did not exist before either: gone after the undo
        std::remove( user.c_str() );
        KeepBefore( user, userBackup, userAbsent );
        std::ofstream( user.c_str() ) << "PLAYER_1 First\n";
        KeepBefore( user, userBackup, userAbsent );
        RestoreBefore( user, userBackup, userAbsent );
        CHECK( !exists( user ) );

        std::string const command = "rm -rf '" + root + "'";
        CHECK( std::system( command.c_str() ) == 0 );
    }
#endif

    TEST_CASE("an imported name is cut by the characters it shows, never inside a colour code")
    {
        CHECK( CutName( "Plain" ) == "Plain" );
        CHECK( CutName( "SixteenLettersAB" ) == "SixteenLettersA" );
        // the QA's name: 23 characters show; the codes stay whole and do not count
        CHECK( CutName( "0xff0000Very0x00ff00LongName0x0000ffWithColours" ) == "0xff0000Very0x00ff00LongName0x0000ffWit" );
        // 15 shown and a code after them: it would colour nothing
        CHECK( CutName( "FifteenLettersA0x123456B" ) == "FifteenLettersA" );
        CHECK( CutName( "Name0x123456" ) == "Name" );
        CHECK( CutName( "0xRESETTName" ) == "0xRESETTName" );
        // a cut name loses what looks like a piece of a code at its end
        CHECK( CutName( "FifteenLetter0x0zzz" ) == "FifteenLetter" );
        CHECK( CutName( "ThirteenLett0x1Rest" ) == "ThirteenLett" );
        // a whole name keeps what looks like a piece: the player typed it
        CHECK( CutName( "10x" ) == "10x" );
        CHECK( CutName( "0xff0000Very0x00" ) == "0xff0000Very0x00" );
        CHECK( CutName( "0x" ) == "0x" );
        CHECK( CutName( "Name0x12" ) == "Name0x12" );
        // 15 that show and only codes after them: nothing was cut, the codes go
        CHECK( CutName( "ABCDEFGHIJKLM0x0x123456" ) == "ABCDEFGHIJKLM0x" );
        CHECK( CutName( "10x0x123456" ) == "10x" );
        // what is not a code shows, and counts
        CHECK( CutName( "0xzzzzzzABCDEFGHIJ" ) == "0xzzzzzzABCDEFG" );

        // the line as the import runs it, and the name the list shows
        Result const result = Run( "PLAYER_1 0xff0000Very0x00ff00LongName0x0000ffWithColours\n" );
        REQUIRE( result.saved.size() == 1 );
        CHECK( result.saved[0] == "PLAYER_1 0xff0000Very0x00ff00LongName0x0000ffWit" );
    }

    TEST_CASE("a key map without a menu key or turn keys: Esc opens the menu, its own action named")
    {
        std::string moved;
        // a hand-edited 0.4 map: Esc brakes, nothing turns, nothing opens the menu
        std::vector< KeyBind > binds = { { 27, "CYCLE_BRAKE", 1 }, { 32, "CYCLE_ACCELERATE", 1 }, { 9, "SCORE", 0 } };
        CHECK( !HasTurnKeys( binds ) );
        CHECK( MenuKeyLine( binds, moved ) == "KEYBOARD 27 PLAYER_BIND INGAME_MENU 0" );
        CHECK( moved == "CYCLE_BRAKE" );

        // Esc free: the same line, nothing moved
        binds = { { 100, "CYCLE_TURN_LEFT", 1 }, { 107, "CYCLE_TURN_RIGHT", 1 } };
        CHECK( HasTurnKeys( binds ) );
        CHECK( MenuKeyLine( binds, moved ) == "KEYBOARD 27 PLAYER_BIND INGAME_MENU 0" );
        CHECK( moved.empty() );

        // another key opens the menu: nothing changes, Esc keeps its action
        binds = { { 27, "CYCLE_BRAKE", 1 }, { 109, "INGAME_MENU", 0 }, { 276, "CYCLE_TURN_LEFT", 1 } };
        CHECK( MenuKeyLine( binds, moved ).empty() );
        CHECK( moved.empty() );

        // only player 2 turns: player 1 has no turn keys
        binds = { { 276, "CYCLE_TURN_LEFT", 2 }, { 275, "CYCLE_TURN_RIGHT", 2 } };
        CHECK( !HasTurnKeys( binds ) );
    }

    TEST_CASE("the names an INCLUDE gives, in lines, instant chats and files")
    {
        CHECK( IncludedNames( "INSTANT_CHAT_STRING_1_10 /console\\ include\\ Sanity.cfg" ) == std::vector< std::string >{ "Sanity.cfg" } );
        CHECK( IncludedNames( "INSTANT_CHAT_STRING_1_1 /console include nanuCam.cfg" ) == std::vector< std::string >{ "nanuCam.cfg" } );
        CHECK( IncludedNames( "INCLUDE a.cfg\nsinclude cams/b.cfg\nINCLUDE a.cfg\n" ) == std::vector< std::string >{ "a.cfg", "cams/b.cfg" } );
        // no path out of the folder, no other kind of file, no other word before the name
        CHECK( IncludedNames( "INCLUDE ../x.cfg INCLUDE /etc/x.cfg INCLUDE .x.cfg INCLUDE x.txt RINCLUDE r.cfg" ).empty() );
        CHECK( IsConfigName( "Sanity2.cfg" ) );
        CHECK( IsConfigName( "cams/far.cfg" ) );
        CHECK_FALSE( IsConfigName( "a/../b.cfg" ) );
        CHECK_FALSE( IsConfigName( ".cfg" ) );
        CHECK( IsStockConfigName( "Default.cfg" ) );
        CHECK( IsStockConfigName( "keys_x.cfg" ) );
        CHECK( IsStockConfigName( "page_settings.cfg" ) );
        CHECK_FALSE( IsStockConfigName( "keys_mine.cfg" ) );
    }

#ifndef WIN32
    TEST_CASE("the player's .cfg files where INCLUDE finds them: var/, config/, and those an INCLUDE names in the folder itself")
    {
        char dir[] = "/tmp/rc-import-testXXXXXX";
        REQUIRE( mkdtemp( dir ) != nullptr );
        std::string const root( dir );
        REQUIRE( mkdir( ( root + "/var" ).c_str(), 0700 ) == 0 );
        REQUIRE( mkdir( ( root + "/config" ).c_str(), 0700 ) == 0 );
        std::vector< std::string > const files = { root + "/var/user.cfg", root + "/var/cam.cfg", root + "/config/Sanity.cfg",
                                                   root + "/config/settings.cfg", root + "/config/CAM.cfg", root + "/play.cfg",
                                                   root + "/Sanity2.cfg", root + "/deep.cfg", root + "/stray.cfg" };
        std::ofstream( files[0].c_str() ) << "PLAYER_1 Sanity\nINSTANT_CHAT_STRING_1_10 /console\\ include\\ Sanity.cfg\n"
                                          << "INSTANT_CHAT_STRING_1_25 /console\\ include\\ play.cfg\n"
                                          << "INSTANT_CHAT_STRING_1_11 /console\\ include\\ gone.cfg\n";
        std::ofstream( files[1].c_str() ) << "CAMERA_CUSTOM_BACK 9\n";
        // Sanity.cfg includes the next one, which lies in the folder itself, and that one another
        std::ofstream( files[2].c_str() ) << "CAMERA_CUSTOM_RISE 5\nINCLUDE Sanity2.cfg\n";
        std::ofstream( files[3].c_str() ) << "# the old program's own\n";
        std::ofstream( files[4].c_str() ) << "# the same name as var/cam.cfg in another case\n";
        std::ofstream( files[5].c_str() ) << "CAMERA_CUSTOM_PITCH -1\n";
        std::ofstream( files[6].c_str() ) << "INCLUDE deep.cfg\n";
        std::ofstream( files[7].c_str() ) << "SHOW_FPS 1\n";
        std::ofstream( files[8].c_str() ) << "# named by nothing\n";

        Install install;
        REQUIRE( Inspect( root, install ) );
        std::vector< std::string > names;
        for ( ConfigFile const & file : install.extraConfigs )
            names.push_back( file.name );
        // var/ before config/; the program's own settings.cfg and a second cam.cfg stay out
        CHECK( names == std::vector< std::string >{ "cam.cfg", "Sanity.cfg" } );
        CHECK( install.extraConfigs[1].from == root + "/config/Sanity.cfg" );

        Result const result = Read( install, []( std::string const & name ) { return name.compare( 0, 8, "INSTANT_" ) == 0 || name == "PLAYER_1" ? Kind_Saved : Kind_Unknown; } );
        std::vector< ConfigFile > found;
        std::vector< std::string > missing;
        IncludedConfigs( install, result, found, missing );
        names.clear();
        for ( ConfigFile const & file : found )
            names.push_back( file.name );
        CHECK( names == std::vector< std::string >{ "play.cfg", "Sanity2.cfg", "deep.cfg" } );
        CHECK( missing == std::vector< std::string >{ "gone.cfg" } );

        for ( std::string const & file : files )
            std::remove( file.c_str() );
        rmdir( ( root + "/var" ).c_str() );
        rmdir( ( root + "/config" ).c_str() );
        rmdir( root.c_str() );
    }
#endif

#ifndef WIN32
    TEST_CASE("the player's moviepack: pictures, models and settings.cfg, and MOVIEPACK only with it")
    {
        char dir[] = "/tmp/rc-import-testXXXXXX";
        REQUIRE( mkdtemp( dir ) != nullptr );
        std::string const root( dir ), pack = root + "/moviepack";
        for ( std::string const & folder : { root + "/var", pack, pack + "/other cycles", root + "/second" } )
            REQUIRE( mkdir( folder.c_str(), 0700 ) == 0 );
        std::ofstream( ( root + "/var/user.cfg" ).c_str() ) << "PLAYER_1 Tester\nMOVIEPACK 0\n";
        for ( char const * name : { "/cycle.ase", "/bike.png", "/title.JPG", "/other cycles/dot.ase", "/readme.txt", "/run.exe", "/more.cfg", "/.hidden.png" } )
            std::ofstream( ( pack + name ).c_str() ) << name;
        std::ofstream( ( pack + "/empty.png" ).c_str() );
        REQUIRE( symlink( ( root + "/second" ).c_str(), ( pack + "/link" ).c_str() ) == 0 );
        std::ofstream( ( root + "/second/cycle.ase" ).c_str() ) << "second";
        std::ofstream( ( root + "/second/sky.png" ).c_str() ) << "second";

        // no settings.cfg: the old game showed no pack, so there is none, and its MOVIEPACK stays out
        Install install;
        REQUIRE( Inspect( root, install ) );
        CHECK( install.moviepack.empty() );
        Result const without = Read( install, AllSaved_ );
        CHECK( Count( without.saved, "MOVIEPACK" ) == 0 );
        CHECK( Has( without.machine, "MOVIEPACK" ) );

        // an empty one is enough, and it comes last
        std::ofstream( ( pack + "/settings.cfg" ).c_str() );
        REQUIRE( Inspect( root, install ) );
        std::vector< std::string > names;
        for ( MoviepackFile const & file : install.moviepack )
            names.push_back( file.name );
        CHECK( names == std::vector< std::string >{ "bike.png", "cycle.ase", "title.JPG", "other cycles/dot.ase", "settings.cfg" } );
        CHECK( install.moviepack[3].from == pack + "/other cycles/dot.ase" );
        Result const with = Read( install, AllSaved_ );
        CHECK( Has( with.saved, "MOVIEPACK 0" ) );
        CHECK_FALSE( Has( with.machine, "MOVIEPACK" ) );

        // two folders: the first one's file wins, the second one's others come along
        std::vector< MoviepackFile > const both = FindMoviepack( { pack, root + "/second" } );
        CHECK( both.size() == 6 );
        for ( MoviepackFile const & file : both )
            if ( file.name == "cycle.ase" )
                CHECK( file.from == pack + "/cycle.ase" );

        std::string const command = "rm -rf '" + root + "'";
        CHECK( std::system( command.c_str() ) == 0 );
    }
#endif

    TEST_CASE("Steam: the library folders and the app's folder name")
    {
        // libraryfolders.vdf now: numbered blocks with "path"; before 2021: the number and the path on one line
        // the files write a \ as \\ ; R"(...)" keeps them as they are in the file
        std::string const vdf = R"("libraryfolders"
{
	"0"
	{
		"path"		"C:\\Program Files (x86)\\Steam"
		"label"		""
		"apps"
		{
			"1306180"		"123"
		}
	}
	"1"
	{
		"path"		"D:\\SteamLibrary"
	}
}
)";
        std::vector< std::string > const libraries = SteamLibraries( vdf );
        REQUIRE( libraries.size() == 2 );
        CHECK( libraries[0] == R"(C:\Program Files (x86)\Steam)" );
        CHECK( libraries[1] == R"(D:\SteamLibrary)" );
        std::vector< std::string > const old = SteamLibraries( "\"LibraryFolders\"\r\n{\r\n\t\"TimeNextStatsReport\"\t\t\"1\"\r\n\t\"1\"\t\t\"E:" R"(\\Games\\Steam)" "\"\r\n}\r\n" );
        REQUIRE( old.size() == 1 );
        CHECK( old[0] == R"(E:\Games\Steam)" );
        CHECK( SteamLibraries( "" ).empty() );

        CHECK( SteamInstallDir( "\"AppState\"\n{\n\t\"appid\"\t\t\"1306180\"\n\t\"name\"\t\t\"Retrocycles\"\n\t\"installdir\"\t\t\"Retroycles\"\n}\n" ) == "Retroycles" );
        CHECK( SteamInstallDir( "\"AppState\"\n{\n}\n" ).empty() );
    }
}
