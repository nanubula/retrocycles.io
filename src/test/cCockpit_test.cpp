#include "doctest.h"

#include "cockpit/cCockpit.h"
#include "cockpit/cCockpitFiles.h"
#include "cockpit/cValue.h"
#include "cockpit/cXml.h"
#include "tConfiguration.h"
#include "tDirectories.h"
#include "tSettingsImport.h"
#if defined(AA_SDL3) && !defined(DEDICATED)
#include "gSettingsImport.h"
#include "gStuff.h"
#endif

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#ifndef WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace
{

tSettingsImport::Kind RealLookup( std::string const & name )
{
    return tSettingsImport::ConfigKind( name );
}

bool Has( std::vector< std::string > const & list, std::string const & entry )
{
    return std::find( list.begin(), list.end(), entry ) != list.end();
}

std::string Value( char const * name )
{
    tConfItemBase::tConfItemMap const & items = tConfItemBase::GetConfItemMap();
    auto const found = items.find( tString( name ) );
    if ( found == items.end() )
        return "<none>";
    std::ostringstream value;
    found->second->WriteVal( value );
    return value.str();
}

void Run( std::string const & line )
{
    tCurrentAccessLevel level( tAccessLevel_Owner, true );
    std::stringstream in( line );
    tConfItemBase::LoadLine( in );
}

// the attribute values of one kind in a file's text
std::set< std::string > Attributes( std::string const & text, std::string const & attribute )
{
    std::set< std::string > values;
    std::string const key = " " + attribute + "=\"";
    for ( size_t at = text.find( key ); at != std::string::npos; at = text.find( key, at + 1 ) )
    {
        size_t const start = at + key.size();
        values.insert( text.substr( start, text.find( '"', start ) - start ) );
    }
    return values;
}

// part of a 0.4 config/user_3_1_utf8.cfg: what 0.4 writes for these settings, with some changed
char const * const sc_user04 =
    "PLAYER_1 Tester\n"
    "START_CAM_1 5\n"
    "ALLOW_CAM_1_5 1\n"
    "ALLOW_CAM_1_6 0\n"
    "ALLOW_CAM_1_7 1\n"
    "CAMERA_EYE_DISTANCE 0\n"
    "CAMERA_FREE_START_PITCH 0.5\n"
    "CAMERA_FREE_START_ROTATE 30\n"
    "CAMERA_GLANCE_ANGULAR_VELOCITY 20\n"
    "CAMERA_GLANCE_ANGULAR_VELOCITY_BONUS 12\n"
    "CAMERA_GLANCE_MODE 1\n"
    "CAMERA_GLANCE_RETURN 1\n"
    "CAMERA_GLANCE_RETURN_STOP 0.99\n"
    "CAMERA_GLANCE_RETURN_STOP_SMART 0\n"
    "CAMERA_GLANCE_SNAP -0.5\n"
    "CAMERA_GLANCE_STACKING 1\n"
    "CAMERA_MER_XYDIST 25\n"
    "CAMERA_MER_Z 12\n"
    "CAMERA_SMART_GLANCING_BACK 20\n"
    "CAMERA_SMART_GLANCING_HEIGHT 10\n"
    "COCKPIT_FILE Lucifer/sick/playroom-0.0.3.aacockpit.xml\n"
    "EXPLOSION_HUD 0\n"
    "SAVED_IN_VERSION 0.4.0\n";

#ifndef WIN32
// a HUD file of a player: widgets of each kind of viewport, data this game has and data it has not
char const * const sc_mine =
    "<?xml version=\"1.0\"?>\n"
    "<!DOCTYPE Resource SYSTEM \"../../cockpit.dtd\">\n"
    "<Resource type=\"aacockpit\" name=\"mine\" version=\"0.0.1\" author=\"vov\" category=\"\">\n"
    "<Cockpit version=\"0.0.1\">\n"
    "  <Label><DataSet id=\"a\"><AtomicData source=\"player_speed\"/></DataSet></Label>\n"
    "  <Label><DataSet id=\"b\"><AtomicData source=\"time_to_impact_front\"/></DataSet></Label>\n"
    "  <Label viewport=\"cycle\"><DataSet id=\"c\"><AtomicData source=\"player_rubber\"/></DataSet></Label>\n"
    "  <Label><DataSet id=\"d\"><AtomicData source=\"current_pos_x\"/></DataSet></Label>\n"
    "  <Camview viewport=\"all\"/>\n"
    "  <Graphic viewport=\"all\"/>\n"
    "  <Label viewport=\"top\"><DataSet id=\"e\"><AtomicData source=\"current_framerate\"/></DataSet></Label>\n"
    "</Cockpit>\n"
    "</Resource>\n";

// a user data folder of its own for a test, given back at the end
struct UserDataFolder
{
    std::string root;
    tString before;

    UserDataFolder()
    : before( tDirectories::UserData() )
    {
        char dir[] = "/tmp/rc-cockpits-XXXXXX";
        REQUIRE( mkdtemp( dir ) != nullptr );
        root = dir;
        tDirectories::SetUserData( tString( dir ) );
        cCockpitImportedRefresh();
    }

    ~UserDataFolder()
    {
        tDirectories::SetUserData( before );
        cCockpitImportedRefresh();
        std::string const command = "rm -rf '" + root + "'";
        CHECK( std::system( command.c_str() ) == 0 );
    }

    void Write( std::string const & name, std::string const & text )
    {
        std::string const path = root + "/cockpits/" + name;
        for ( size_t slash = path.find( '/', root.size() + 1 ); slash != std::string::npos; slash = path.find( '/', slash + 1 ) )
            mkdir( path.substr( 0, slash ).c_str(), 0700 );
        std::ofstream( path.c_str(), std::ios::out | std::ios::binary ) << text;
    }
};
#endif

}

TEST_SUITE("cCockpit")
{
    TEST_CASE("the new settings change nothing by default")
    {
        CHECK( Value( "COCKPIT_FILE" ) == "" );
        CHECK( Value( "CAMERA_GLANCE_MODE" ) == "-1" );
        CHECK( Value( "CAMERA_EYE_DISTANCE" ) == "0" );
        CHECK( Value( "CAMERA_FREE_START_PITCH" ) == "0" );
        CHECK( Value( "CAMERA_FREE_START_ROTATE" ) == "0" );
        CHECK( Value( "EXPLOSION_HUD" ) == "1" );
        CHECK( Value( "FORBID_COCKPIT_DATA" ) == "" );
        CHECK( Value( "COCKPIT_SHOW_CLOCK" ) == "1" );
        CHECK( Value( "COCKPIT_SHOW_FPS_BAR" ) == "1" );
        CHECK( Value( "COCKPIT_SHOW_MAP" ) == "1" );
        CHECK( Value( "SHOW_MAP" ) == "0" );
        CHECK( Value( "MINIMAP_X" ) == "0.78" );
        CHECK( Value( "MINIMAP_Y" ) == "-0.3" );
        CHECK( Value( "MINIMAP_SIZE" ) == "0.2" );
        CHECK_FALSE( cCockpitActive() );
    }

    TEST_CASE("the map alone sits where MINIMAP_X, MINIMAP_Y and MINIMAP_SIZE say, all of it in the window")
    {
        float x, y, size;
        cCockpitMinimapPlace( x, y, size );
        CHECK( x == doctest::Approx( 0.78 ) );
        CHECK( y == doctest::Approx( -0.3 ) );
        CHECK( size == doctest::Approx( 0.2 ) );
        std::string const stock = cCockpitMinimapText( x, y, size );
        CHECK( stock.find( "<Position x=\"0.78\" y=\"-0.3\" />" ) != std::string::npos );
        CHECK( stock.find( "<Size height=\"0.2\" width=\"0.2\" />" ) != std::string::npos );

        Run( "MINIMAP_X -0.5" );
        Run( "MINIMAP_Y 0.1" );
        Run( "MINIMAP_SIZE 0.3" );
        cCockpitMinimapPlace( x, y, size );
        CHECK( x == doctest::Approx( -0.5 ) );
        CHECK( y == doctest::Approx( 0.1 ) );
        CHECK( size == doctest::Approx( 0.3 ) );
        cCockpit map( cCockpit::VIEWPORT_ALL );
        CHECK( map.ProcessCockpit( tString( cCockpitMinimapName() ) ) );
        CHECK( map.WidgetCount() == 1 );

        // past the edges: the map stops at them; the size stays 0.05 to 0.5
        Run( "MINIMAP_X 5" );
        Run( "MINIMAP_Y -5" );
        Run( "MINIMAP_SIZE 0.01" );
        cCockpitMinimapPlace( x, y, size );
        CHECK( size == doctest::Approx( 0.05 ) );
        CHECK( x == doctest::Approx( 0.95 ) );
        CHECK( y == doctest::Approx( -0.95 ) );
        Run( "MINIMAP_X -5" );
        Run( "MINIMAP_Y 5" );
        Run( "MINIMAP_SIZE 3" );
        cCockpitMinimapPlace( x, y, size );
        CHECK( size == doctest::Approx( 0.5 ) );
        CHECK( x == doctest::Approx( -0.5 ) );
        CHECK( y == doctest::Approx( 0 ) );
        // at the stock size, the top edge
        Run( "MINIMAP_SIZE 0.2" );
        cCockpitMinimapPlace( x, y, size );
        CHECK( y == doctest::Approx( 0.3 ) );

        Run( "MINIMAP_X 0.78" );
        Run( "MINIMAP_Y -0.3" );
        Run( "MINIMAP_SIZE 0.2" );
    }

    TEST_CASE("the HUD files that come with the game are valid cockpit files")
    {
        int count = 0;
        cCockpitFile const * files = cCockpitFiles( count );
        REQUIRE( count == 2 );
        CHECK( std::string( files[0].name ) == "Anonymous/standard-0.0.1.aacockpit.xml" );
        for ( int i = 0; i < count; ++i )
        {
            CAPTURE( files[i].name );
            cXmlDocument doc;
            CHECK( doc.ReadValid( files[i].text, files[i].name ) );
            CHECK( doc.Root().IsOfType( "Resource" ) );
            CHECK( doc.Root().GetProp( "type" ) == "aacockpit" );
        }
    }

    TEST_CASE("the DTD gives the default attributes")
    {
        cXmlDocument doc;
        REQUIRE( doc.Read( "<?xml version=\"1.0\"?>\n<!DOCTYPE Resource SYSTEM \"cockpit.dtd\">\n"
                           "<Resource name=\"t\" version=\"1\"><Cockpit version=\"0.0.1\"><Label><DataSet id=\"a\">"
                           "<AtomicData source=\"player_speed\"/></DataSet></Label></Cockpit></Resource>", "test" ) );
        cXmlNode cockpit = doc.Root().GetFirstChild();
        REQUIRE( cockpit.IsOfType( "Cockpit" ) );
        cXmlNode label = cockpit.GetFirstChild();
        CHECK( label.GetProp( "camera" ) == "*" );
        CHECK( label.GetProp( "viewport" ) == "all" );
        CHECK( label.GetProp( "toggleDefault" ) == "on" );
        cXmlNode data = label.GetFirstChild().GetFirstChild();
        REQUIRE( data.IsOfType( "AtomicData" ) );
        CHECK( data.GetProp( "field" ) == "source" );
        CHECK( data.GetProp( "precision" ) == "1" );
        CHECK( data.GetProp( "fill" ) == "0" );
        int width = -1;
        data.GetProp( "minwidth", width );
        CHECK( width == 0 );
    }

    TEST_CASE("COCKPIT_FILE takes the names of the HUD files that come with the game")
    {
        CHECK( cCockpitFileName( tString( "AATeam/classic.aacockpit.xml" ) ) == "AATeam/classic.aacockpit.xml" );
        // the names of files the game no longer has give the default
        for ( char const * gone : { "AATeam/lucifer-0.0.1.aacockpit.xml", "AATeam/wrtlprnft-0.0.1.aacockpit.xml", "AATeam/tutorials/spartanic.aacockpit.xml" } )
            CHECK( cCockpitFileName( tString( gone ) ) == "Anonymous/standard-0.0.1.aacockpit.xml" );
        CHECK( cCockpitFileName( tString( "Someone/mine-1.aacockpit.xml" ) ) == "Anonymous/standard-0.0.1.aacockpit.xml" );
        CHECK( cCockpitFileName( tString( "../../etc/passwd" ) ) == "Anonymous/standard-0.0.1.aacockpit.xml" );
        CHECK( cCockpitFileName( tString() ) == "" );
        CHECK( cCockpitFileNames().size() == 2 );

        tString const before = cCockpitCurrentFile();
        Run( "COCKPIT_FILE AATeam/classic.aacockpit.xml" );
        CHECK( cCockpitCurrentFile() == "AATeam/classic.aacockpit.xml" );
        Run( "COCKPIT_FILE Lucifer/other.aacockpit.xml" );
        CHECK( cCockpitCurrentFile() == "Anonymous/standard-0.0.1.aacockpit.xml" );
        Run( "COCKPIT_FILE" );
        CHECK( cCockpitCurrentFile() == "" );
        cCockpitSetFile( before );
        CHECK( cCockpitCurrentFile() == before );
    }

    TEST_CASE("COCKPIT_FILE takes the whole line as the name and writes it so that it reads back the same")
    {
        // the rest of the line, trimmed, without the quotes around it
        CHECK( cCockpitFileFromLine( "  AATeam/classic.aacockpit.xml \r" ) == "AATeam/classic.aacockpit.xml" );
        CHECK( cCockpitFileFromLine( "my hud.aacockpit.xml" ) == "my hud.aacockpit.xml" );
        CHECK( cCockpitFileFromLine( "\"my hud.aacockpit.xml\"" ) == "my hud.aacockpit.xml" );
        CHECK( cCockpitFileFromLine( "'my hud.aacockpit.xml'" ) == "my hud.aacockpit.xml" );
        CHECK( cCockpitFileFromLine( "\"a \\\"b\\\" \\\\c\"" ) == "a \"b\" \\c" );
        CHECK( cCockpitFileFromLine( "\"x" ) == "\"x" );
        CHECK( cCockpitFileFromLine( " \t" ) == "" );
        // written as it is, or in quotes when it needs them; each reads back the same
        CHECK( cCockpitFileLine( tString( "AATeam/classic.aacockpit.xml" ) ) == "AATeam/classic.aacockpit.xml" );
        CHECK( cCockpitFileLine( tString( "my hud.aacockpit.xml" ) ) == "\"my hud.aacockpit.xml\"" );
        CHECK( cCockpitFileLine( tString( "a\"b" ) ) == "\"a\\\"b\"" );
        for ( char const * name : { "", "AATeam/classic.aacockpit.xml", "my hud.aacockpit.xml", " lead and end ", "a\"b", "\"q\"", "'q'",
                                    "a\\b", "end\\", "tab\there", "two  blanks" } )
        {
            CAPTURE( name );
            CHECK( cCockpitFileFromLine( cCockpitFileLine( tString( name ) ) ) == name );
        }

        // the item: a quoted name of a file that comes with the game; a name with a blank as a whole, not its first word
        tString const before = cCockpitCurrentFile();
        Run( "COCKPIT_FILE \"AATeam/classic.aacockpit.xml\"" );
        CHECK( cCockpitCurrentFile() == "AATeam/classic.aacockpit.xml" );
        Run( "COCKPIT_FILE" );
        CHECK( cCockpitCurrentFile() == "" );
        Run( "COCKPIT_FILE AATeam/classic.aacockpit.xml and more" );
        CHECK( cCockpitCurrentFile() == "Anonymous/standard-0.0.1.aacockpit.xml" );
        Run( "COCKPIT_FILE   AATeam/classic.aacockpit.xml  " );
        CHECK( Value( "COCKPIT_FILE" ) == "AATeam/classic.aacockpit.xml" );
        cCockpitSetFile( before );
    }

    TEST_CASE("values format and compare as in 0.4")
    {
        cValue::Int minutes( 5 );
        minutes.SetMinsize( 2 );
        CHECK( minutes.GetString() == "05" );
        cValue::Float speed( 23.456f );
        CHECK( speed.GetString() == "23.5" );
        speed.SetPrecision( 0 );
        CHECK( speed.GetString() == "23" );
        CHECK( cValue::String( tString( "Me:" ) ).GetString() == "Me:" );
        CHECK( cValue::Base().GetString() == "" );
        CHECK( cValue::Base().GetFloat() == 0 );

        cValue::BasePtr three( new cValue::Int( 3 ) ), four( new cValue::Int( 4 ) ), half( new cValue::Float( .5f ) );
        CHECK( cValue::Arithmetic( cValue::Arithmetic::Sum, three, four ).GetValue().i == 7 );
        CHECK( cValue::Arithmetic( cValue::Arithmetic::Sum, three, half ).GetFloat() == doctest::Approx( 3.5 ) );
        CHECK( cValue::Arithmetic( cValue::Arithmetic::Quotient, three, four ).GetFloat() == doctest::Approx( .75 ) );

        cValue::BasePtr greater( new cValue::Comparison( cValue::GT, four, three ) );
        cValue::BasePtr green( new cValue::String( tString( "0x11ff11" ) ) ), blue( new cValue::String( tString( "0x11ffff" ) ) );
        CHECK( cValue::Condition( greater, green, blue ).GetString() == "0x11ff11" );
        cValue::BasePtr notEqual( new cValue::Comparison( cValue::NE, four, four ) );
        CHECK( cValue::Condition( notEqual, green, blue ).GetString() == "0x11ffff" );

        int i = 0;
        float f = 0;
        CHECK( cValue::ParseInt( tString( "12" ), i ) );
        CHECK( i == 12 );
        CHECK_FALSE( cValue::ParseInt( tString( "0." ), i ) );
        CHECK( cValue::ParseFloat( tString( ".2" ), f ) );
        CHECK_FALSE( cValue::ParseFloat( tString( "player_speed" ), f ) );
    }

    TEST_CASE("a HUD file's widths, digits and numbers stay in range")
    {
        cValue::Int wide( 5 );
        wide.SetMinsize( 2000000000 );
        CHECK( std::strlen( wide.GetString() ) == 64 );
        wide.SetMinsize( -3 );
        CHECK( wide.GetString() == "5" );
        cValue::Float exact( 2.25f );
        exact.SetPrecision( 1000 );
        CHECK( exact.GetString() == "2.250000000" );
        exact.SetPrecision( -1 );
        CHECK( exact.GetString() == "2" );

        cXmlDocument doc;
        REQUIRE( doc.Read( "<Resource type=\"aacockpit\"><Position x=\"nan\" y=\"inf\"/><Size width=\"1e39\" height=\"0.5\"/></Resource>", "range" ) );
        cXmlNode position = doc.Root().GetFirstChild();
        while ( position && !position.IsOfType( "Position" ) )
            ++position;
        REQUIRE( position );
        float x = 7, y = 7;
        position.GetProp( "x", x );
        position.GetProp( "y", y );
        CHECK( x == 7 );
        CHECK( y == 7 );
        cXmlNode size = position;
        ++size;
        while ( size && !size.IsOfType( "Size" ) )
            ++size;
        REQUIRE( size );
        float width = 1, height = 1;
        size.GetProp( "width", width );
        size.GetProp( "height", height );
        CHECK( width == 1 );
        CHECK( height == doctest::Approx( 0.5 ) );
    }

    TEST_CASE("a 0.4 user.cfg brings its camera settings, EXPLOSION_HUD and COCKPIT_FILE")
    {
        std::istringstream in( sc_user04 );
        tSettingsImport::Result result;
        tSettingsImport::ReadLines( in, true, RealLookup, result );

        // the camera settings are settings user.cfg does not keep, in 0.4 too: they go to the game's own autoexec.cfg. Here
        // user.cfg keeps 0.4's glance settings (the Settings page sets them; no stock .cfg file sets them at the start)
        for ( char const * name : { "CAMERA_EYE_DISTANCE", "CAMERA_FREE_START_PITCH", "CAMERA_FREE_START_ROTATE",
                                    "CAMERA_GLANCE_ANGULAR_VELOCITY", "CAMERA_GLANCE_ANGULAR_VELOCITY_BONUS", "CAMERA_GLANCE_MODE",
                                    "CAMERA_GLANCE_RETURN", "CAMERA_GLANCE_RETURN_STOP", "CAMERA_GLANCE_RETURN_STOP_SMART",
                                    "CAMERA_GLANCE_STACKING", "CAMERA_MER_XYDIST", "CAMERA_MER_Z", "CAMERA_SMART_GLANCING_BACK",
                                    "CAMERA_SMART_GLANCING_HEIGHT", "COCKPIT_FILE", "EXPLOSION_HUD" } )
        {
            CAPTURE( name );
            std::string const n( name );
            bool const user = n == "COCKPIT_FILE" || n == "EXPLOSION_HUD" || n.compare( 0, 14, "CAMERA_GLANCE_" ) == 0 ||
                              n.compare( 0, 21, "CAMERA_SMART_GLANCING" ) == 0;
            CHECK( RealLookup( name ) == ( user ? tSettingsImport::Kind_Saved : tSettingsImport::Kind_Unsaved ) );
            bool found = false;
            for ( std::string const & line : user ? result.saved : result.unsaved )
                if ( line.compare( 0, std::strlen( name ) + 1, std::string( name ) + " " ) == 0 )
                    found = true;
            CHECK( found );
        }
#ifndef DEDICATED
        // the cameras in this game's numbers: 0.4's mer camera (5) is 7 here, its server custom camera (6) is 5
        CHECK( Has( result.saved, "START_CAM_1 7" ) );
        CHECK( Has( result.saved, "ALLOW_CAM_1_7 1" ) );
        CHECK( Has( result.saved, "ALLOW_CAM_1_5 0" ) );
        CHECK( Has( result.saved, "ALLOW_CAM_1_6 1" ) );
        // PLAYER_1, the four camera lines, COCKPIT_FILE, EXPLOSION_HUD and the nine glance lines
        size_t const saved = 16;
#else
        // the player settings are the client's
        size_t const saved = 11;
#endif
        CHECK( Has( result.unknown, "CAMERA_GLANCE_SNAP" ) );
        CHECK( Has( result.machine, "SAVED_IN_VERSION" ) );
        CHECK( result.saved.size() == saved );
        CHECK( result.unsaved.size() == 5 );
        CHECK( result.keys == 0 );

        tSettingsImport::Install install;
        install.root = "/old";
        install.file = "/old/config/user_3_1_utf8.cfg";
        install.version = "0.4.0";
        std::string const report = tSettingsImport::Report( install, result );
        std::ostringstream imported;
        imported << "Imported: " << saved + 5 << " settings, 0 key binds";
        CHECK( report.find( imported.str() ) != std::string::npos );

        // run them: the cockpit file that is not one of the game's gives the default
        std::string const before = Value( "COCKPIT_FILE" ), glance = Value( "CAMERA_GLANCE_MODE" ), hud = Value( "EXPLOSION_HUD" );
        std::vector< std::string > lines( result.saved );
        lines.insert( lines.end(), result.unsaved.begin(), result.unsaved.end() );
        for ( std::string const & line : lines )
            if ( line.compare( 0, 7, "CAMERA_" ) == 0 || line.compare( 0, 8, "COCKPIT_" ) == 0 || line.compare( 0, 10, "EXPLOSION_" ) == 0 )
                Run( line );
        CHECK( Value( "COCKPIT_FILE" ) == "Anonymous/standard-0.0.1.aacockpit.xml" );
        CHECK( Value( "CAMERA_GLANCE_MODE" ) == "1" );
        CHECK( Value( "CAMERA_MER_XYDIST" ) == "25" );
        CHECK( Value( "EXPLOSION_HUD" ) == "0" );
        cCockpitSetFile( tString( before.c_str() ) );
        Run( "CAMERA_GLANCE_MODE " + glance );
        Run( "EXPLOSION_HUD " + hud );
        Run( "CAMERA_MER_XYDIST 20" );
        Run( "CAMERA_MER_Z 16" );
        Run( "CAMERA_FREE_START_PITCH 0" );
        Run( "CAMERA_FREE_START_ROTATE 0" );
        Run( "CAMERA_GLANCE_ANGULAR_VELOCITY 12.5664" );
        Run( "CAMERA_GLANCE_STACKING 0" );
    }

#ifndef DEDICATED
    TEST_CASE("every HUD file reads into widgets with data sources this game has")
    {
        int count = 0;
        cCockpitFile const * files = cCockpitFiles( count );
        cCockpit cockpit( cCockpit::VIEWPORT_ALL );
        cCockpit top( cCockpit::VIEWPORT_TOP );
        for ( int i = 0; i < count; ++i )
        {
            CAPTURE( files[i].name );
            CHECK( cockpit.ProcessCockpit( tString( files[i].name ) ) );
            CHECK( top.ProcessCockpit( tString( files[i].name ) ) );
            CHECK( cockpit.WidgetCount() + top.WidgetCount() > 0 );

            std::string const text( files[i].text );
            std::set< std::string > sources = Attributes( text, "source" );
            for ( char const * attribute : { "lvalue", "rvalue" } )
                for ( std::string const & value : Attributes( text, attribute ) )
                    sources.insert( value );
            for ( std::string const & source : sources )
            {
                int n = 0;
                float f = 0;
                tString const name( source.c_str() );
                if ( source.compare( 0, 2, "0x" ) == 0 || cValue::ParseInt( name, n ) || cValue::ParseFloat( name, f ) || source == "AM" || source == "PM" )
                    continue;
                CAPTURE( source );
                cValue::Callback::Source callback;
                CHECK( cockpit.Source( name, callback ) );
            }
        }
        CHECK_FALSE( cockpit.ProcessCockpit( tString( "Someone/mine-1.aacockpit.xml" ) ) );
        CHECK( cockpit.WidgetCount() == 0 );
    }

    TEST_CASE("every widget of the HUD files is a part with a HUD switch")
    {
        int count = 0;
        cCockpitFile const * files = cCockpitFiles( count );
        std::set< std::string > const known = { "speed", "rubber", "brakes", "ping", "score", "alive", "fastest", "clock", "fpsbar", "map" };
        for ( int i = 0; i < count; ++i )
        {
            CAPTURE( files[i].name );
            std::string const text( files[i].text );
            for ( char const * kind : { "<NeedleGauge", "<BarGauge", "<VerticalBarGauge", "<Label", "<Map", "<Rectangle" } )
                for ( size_t at = text.find( kind ); at != std::string::npos; at = text.find( kind, at + 1 ) )
                {
                    std::string const tag = text.substr( at, text.find( '>', at ) - at );
                    CAPTURE( tag );
                    std::set< std::string > const part = Attributes( tag, "part" );
                    REQUIRE( part.size() == 1 );
                    CHECK( known.count( *part.begin() ) == 1 );
                }
        }

        cCockpit map( cCockpit::VIEWPORT_ALL );
        CHECK( map.ProcessCockpit( tString( cCockpitMinimapName() ) ) );
        CHECK( map.WidgetCount() == 1 );
        Run( "COCKPIT_FILE minimap" );
        CHECK( cCockpitCurrentFile() == "Anonymous/standard-0.0.1.aacockpit.xml" );
        Run( "COCKPIT_FILE" );
    }

    TEST_CASE("FORBID_COCKPIT_DATA takes a source away")
    {
        cCockpit cockpit( cCockpit::VIEWPORT_ALL );
        cValue::Callback::Source source;
        REQUIRE( cockpit.Source( tString( "player_speed" ), source ) );
        CHECK( bool( source ) );
        Run( "FORBID_COCKPIT_DATA current_ping:player_speed" );
        REQUIRE( cockpit.Source( tString( "player_speed" ), source ) );
        CHECK_FALSE( bool( source ) );
        REQUIRE( cockpit.Source( tString( "player_rubber" ), source ) );
        CHECK( bool( source ) );
        Run( "FORBID_COCKPIT_DATA" );
        Run( "FORBID_COCKPIT_DATA :" );
        CHECK_FALSE( cockpit.Source( tString( "no_such_source" ), source ) );
    }

    TEST_CASE("0.4's sources this game has not give nothing")
    {
        cCockpit cockpit( cCockpit::VIEWPORT_ALL );
        cValue::Callback::Source source;
        for ( char const * name : { "time_to_impact_front", "time_to_impact_left", "time_to_impact_right" } )
        {
            REQUIRE( cockpit.Source( tString( name ), source ) );
            CHECK_FALSE( bool( source ) );
        }
        CHECK( cockpit.SourceCount() == 0 );
    }

    TEST_CASE("COCKPIT_DEBUG_DATA gives the position sources; off, they give nothing")
    {
        CHECK( Value( "COCKPIT_DEBUG_DATA" ) == "0" );
        CHECK( RealLookup( "COCKPIT_DEBUG_DATA" ) == tSettingsImport::Kind_Saved );
        cCockpit cockpit( cCockpit::VIEWPORT_ALL );
        cValue::Callback::Source source;
        // a known name that gives nothing, not the name as text
        REQUIRE( cockpit.Source( tString( "current_pos_x" ), source ) );
        CHECK_FALSE( bool( source ) );
        REQUIRE( cockpit.Source( tString( "current_pos_y" ), source ) );
        CHECK_FALSE( bool( source ) );
        Run( "COCKPIT_DEBUG_DATA 1" );
        REQUIRE( cockpit.Source( tString( "current_pos_x" ), source ) );
        CHECK( bool( source ) );
        REQUIRE( cockpit.Source( tString( "current_pos_y" ), source ) );
        CHECK( bool( source ) );
        Run( "FORBID_COCKPIT_DATA current_pos_x" );
        REQUIRE( cockpit.Source( tString( "current_pos_x" ), source ) );
        CHECK_FALSE( bool( source ) );
        Run( "FORBID_COCKPIT_DATA :" );
        Run( "COCKPIT_DEBUG_DATA 0" );
        REQUIRE( cockpit.Source( tString( "current_pos_x" ), source ) );
        CHECK_FALSE( bool( source ) );
    }

#ifndef WIN32
    TEST_CASE("a HUD file of the cockpit folder reads with the same widgets and data sources")
    {
        UserDataFolder folder;
        folder.Write( "vov/mine-0.0.1.aacockpit.xml", sc_mine );
        folder.Write( "vov/broken.aacockpit.xml", "<Resource type=\"aacockpit\"><Cockpit" );
        folder.Write( "AATeam/classic.aacockpit.xml", sc_mine );
        folder.Write( "vov/notes.txt", "x" );
        // the folder's own folders of any name, as they are: no 0.4 resource folder rules here
        folder.Write( "automatic/auto.aacockpit.xml", sc_mine );
        folder.Write( "included/inc.aacockpit.xml", sc_mine );
        folder.Write( "z-man/zed.aacockpit.xml", sc_mine );
        folder.Write( "wrtlprnft/w.aacockpit.xml", sc_mine );
        cCockpitImportedRefresh();

        // after the files that come with the game, by name; a name of one of those is that file
        std::vector< tString > const names = cCockpitFileNames();
        REQUIRE( names.size() == 8 );
        CHECK( names[0] == "Anonymous/standard-0.0.1.aacockpit.xml" );
        CHECK( names[2] == "automatic/auto.aacockpit.xml" );
        CHECK( names[3] == "included/inc.aacockpit.xml" );
        CHECK( names[4] == "vov/broken.aacockpit.xml" );
        CHECK( names[5] == "vov/mine-0.0.1.aacockpit.xml" );
        CHECK( names[6] == "wrtlprnft/w.aacockpit.xml" );
        CHECK( names[7] == "z-man/zed.aacockpit.xml" );
        CHECK( cCockpitFileNames( false ).size() == 2 );
        // each reads from the path it is listed by
        for ( char const * name : { "automatic/auto.aacockpit.xml", "included/inc.aacockpit.xml", "z-man/zed.aacockpit.xml", "wrtlprnft/w.aacockpit.xml" } )
        {
            CAPTURE( name );
            cCockpit one( cCockpit::VIEWPORT_ALL );
            CHECK( one.ProcessCockpit( tString( name ) ) );
            CHECK( one.WidgetCount() == 3 );
        }

        // COCKPIT_FILE takes the name in any case, and keeps the folder's
        Run( "COCKPIT_FILE VOV/Mine-0.0.1.aacockpit.xml" );
        CHECK( cCockpitCurrentFile() == "vov/mine-0.0.1.aacockpit.xml" );
        Run( "COCKPIT_FILE vov/other.aacockpit.xml" );
        CHECK( cCockpitCurrentFile() == "Anonymous/standard-0.0.1.aacockpit.xml" );
        Run( "COCKPIT_FILE ../vov/mine-0.0.1.aacockpit.xml" );
        CHECK( cCockpitCurrentFile() == "Anonymous/standard-0.0.1.aacockpit.xml" );
        // a name with blanks and brackets (tSettingsImport::IsUserCockpitName), with quotes or without; written in quotes
        folder.Write( "vov/my hud (1).aacockpit.xml", sc_mine );
        cCockpitImportedRefresh();
        CHECK( cCockpitFileNames().size() == 9 );
        Run( "COCKPIT_FILE \"vov/my hud (1).aacockpit.xml\"" );
        CHECK( cCockpitCurrentFile() == "vov/my hud (1).aacockpit.xml" );
        CHECK( Value( "COCKPIT_FILE" ) == "\"vov/my hud (1).aacockpit.xml\"" );
        Run( "COCKPIT_FILE" );
        Run( "COCKPIT_FILE vov/my hud (1).aacockpit.xml" );
        CHECK( cCockpitCurrentFile() == "vov/my hud (1).aacockpit.xml" );
        Run( "COCKPIT_FILE" );
        // a file put in the folder after the list was read: COCKPIT_FILE reads the folder again
        folder.Write( "later.xml", sc_mine );
        CHECK( cCockpitFileNames().size() == 9 );
        Run( "COCKPIT_FILE later.xml" );
        CHECK( cCockpitCurrentFile() == "later.xml" );
        CHECK( cCockpitFileNames().size() == 10 );
        Run( "COCKPIT_FILE" );

        // the widgets of the viewport (not the cycle's, no camera view, no graphic); the sources this game has
        cCockpit cockpit( cCockpit::VIEWPORT_ALL );
        REQUIRE( cockpit.ProcessCockpit( tString( "vov/mine-0.0.1.aacockpit.xml" ) ) );
        CHECK( cockpit.WidgetCount() == 3 );
        CHECK( cockpit.SourceCount() == 1 );
        cCockpit top( cCockpit::VIEWPORT_TOP );
        REQUIRE( top.ProcessCockpit( tString( "vov/mine-0.0.1.aacockpit.xml" ) ) );
        CHECK( top.WidgetCount() == 1 );
        CHECK( top.SourceCount() == 1 );

        Run( "COCKPIT_DEBUG_DATA 1" );
        REQUIRE( cockpit.ProcessCockpit( tString( "vov/mine-0.0.1.aacockpit.xml" ) ) );
        CHECK( cockpit.WidgetCount() == 3 );
        CHECK( cockpit.SourceCount() == 2 );
        Run( "COCKPIT_DEBUG_DATA 0" );

        // a file that does not read, and names outside the list
        CHECK_FALSE( cockpit.ProcessCockpit( tString( "vov/broken.aacockpit.xml" ) ) );
        CHECK( cockpit.WidgetCount() == 0 );
        // (the game's own file of that name reads)
        CHECK( cockpit.ProcessCockpit( tString( "AATeam/classic.aacockpit.xml" ) ) );
        CHECK_FALSE( cockpit.ProcessCockpit( tString( "vov/notes.txt" ) ) );
        CHECK_FALSE( cockpit.ProcessCockpit( tString( "VOV/mine-0.0.1.aacockpit.xml" ) ) );

        // a file too large for the list
        folder.Write( "vov/big.aacockpit.xml", std::string( tSettingsImport::cockpitBytesMax + 1, ' ' ) );
        cCockpitImportedRefresh();
        CHECK( cCockpitFileNames().size() == 10 );

        // a link to a folder is not followed
        std::string const outside = folder.root + "/outside";
        REQUIRE( mkdir( outside.c_str(), 0700 ) == 0 );
        std::ofstream( ( outside + "/far.aacockpit.xml" ).c_str() ) << sc_mine;
        REQUIRE( symlink( outside.c_str(), ( folder.root + "/cockpits/linked" ).c_str() ) == 0 );
        cCockpitImportedRefresh();
        CHECK( cCockpitFileNames().size() == 10 );
    }

    TEST_CASE("COCKPIT_FILE with a full path copies the file into the cockpit folder")
    {
        UserDataFolder folder;
        std::string const outside = folder.root + "/Downloads";
        REQUIRE( mkdir( outside.c_str(), 0700 ) == 0 );
        std::ofstream( ( outside + "/my hud (1).xml" ).c_str() ) << sc_mine;
        std::ofstream( ( outside + "/big.xml" ).c_str() ) << std::string( tSettingsImport::cockpitBytesMax + 1, ' ' );

        // in quotes, as Windows copies a path; the cockpit folder is made for it
        Run( "COCKPIT_FILE \"" + outside + "/my hud (1).xml\"" );
        CHECK( cCockpitCurrentFile() == "my hud (1).aacockpit.xml" );
        CHECK( std::ifstream( ( folder.root + "/cockpits/my hud (1).aacockpit.xml" ).c_str() ).good() );
        CHECK( Value( "COCKPIT_FILE" ) == "\"my hud (1).aacockpit.xml\"" );
        cCockpit cockpit( cCockpit::VIEWPORT_ALL );
        CHECK( cockpit.ProcessCockpit( cCockpitCurrentFile() ) );
        CHECK( cockpit.WidgetCount() == 3 );
        Run( "COCKPIT_FILE" );

        // the same file again, without quotes: the copy there is used, no second one
        Run( "COCKPIT_FILE " + outside + "/my hud (1).xml" );
        CHECK( cCockpitCurrentFile() == "my hud (1).aacockpit.xml" );
        CHECK( cCockpitFileNames().size() == 3 );
        Run( "COCKPIT_FILE" );

        // no such file, a folder, a file too large: the default file, nothing copied
        for ( std::string const & bad : { outside + "/none.xml", outside, outside + "/big.xml" } )
        {
            CAPTURE( bad );
            Run( "COCKPIT_FILE " + bad );
            CHECK( cCockpitCurrentFile() == "Anonymous/standard-0.0.1.aacockpit.xml" );
            Run( "COCKPIT_FILE" );
        }
        CHECK( cCockpitFileNames().size() == 3 );
    }

#if defined(AA_SDL3) && !defined(DEDICATED)
    TEST_CASE("the import copies the player's own HUD files, and undo takes them away")
    {
        UserDataFolder folder;
        std::string const old = folder.root + "/old";
        REQUIRE( mkdir( old.c_str(), 0700 ) == 0 );
        std::ofstream( ( old + "/mine.xml" ).c_str() ) << sc_mine;

        tSettingsImport::Install install;
        install.root = old;
        tSettingsImport::CockpitFile file;
        file.from = old + "/mine.xml";
        file.name = "vov/mine-0.0.1.aacockpit.xml";
        install.cockpits.push_back( file );
        file.name = "wrtlprnft/wrtlprnft-0.0.1.aacockpit.xml";
        install.cockpits.push_back( file );
        file.name = "../escape.aacockpit.xml";
        install.cockpits.push_back( file );

        std::vector< std::string > copied, kept;
        gSettingsImportCopyCockpits( install, copied, kept );
        REQUIRE( copied.size() == 1 );
        CHECK( copied[0] == "vov/mine-0.0.1.aacockpit.xml" );
        CHECK( kept.empty() );
        std::string const to = folder.root + "/cockpits/vov/mine-0.0.1.aacockpit.xml";
        CHECK( std::ifstream( to.c_str() ).good() );
        CHECK_FALSE( std::ifstream( ( folder.root + "/escape.aacockpit.xml" ).c_str() ).good() );
        CHECK_FALSE( std::ifstream( ( folder.root + "/cockpits/wrtlprnft/wrtlprnft-0.0.1.aacockpit.xml" ).c_str() ).good() );
        // the list knows it at once: COCKPIT_FILE of the old user.cfg takes it
        Run( "COCKPIT_FILE vov/mine-0.0.1.aacockpit.xml" );
        CHECK( cCockpitCurrentFile() == "vov/mine-0.0.1.aacockpit.xml" );
        Run( "COCKPIT_FILE" );

        // again: the file there stays
        copied.clear();
        gSettingsImportCopyCockpits( install, copied, kept );
        CHECK( copied.empty() );
        REQUIRE( kept.size() == 1 );
        CHECK( kept[0] == "cockpits/vov/mine-0.0.1.aacockpit.xml" );

        // a file there under the name in another case is the same HUD for COCKPIT_FILE: it stays, nothing is copied
        {
            tSettingsImport::Install other;
            other.root = old;
            tSettingsImport::CockpitFile upper;
            upper.from = old + "/mine.xml";
            upper.name = "VOV/Mine-0.0.1.aacockpit.xml";
            other.cockpits.push_back( upper );
            std::vector< std::string > copiedOther, keptOther;
            gSettingsImportCopyCockpits( other, copiedOther, keptOther );
            CHECK( copiedOther.empty() );
            REQUIRE( keptOther.size() == 1 );
            CHECK( keptOther[0] == "cockpits/VOV/Mine-0.0.1.aacockpit.xml" );
            CHECK_FALSE( std::ifstream( ( folder.root + "/cockpits/VOV/Mine-0.0.1.aacockpit.xml" ).c_str() ).good() );
        }

        // undo removes what the import copied, at the next start (the undo list is in var/ of this folder)
        std::string const list( static_cast< char const * >( tDirectories::Var().GetWritePath( "import_copied.txt" ) ) );
        if ( list.compare( 0, folder.root.size(), folder.root ) == 0 )
        {
            gSettingsImportUndoAtNextStart();
            gSettingsImportBeforeLoad();
            CHECK_FALSE( std::ifstream( to.c_str() ).good() );
            CHECK( std::ifstream( ( old + "/mine.xml" ).c_str() ).good() );
            cCockpitImportedRefresh();
            CHECK( cCockpitFileNames().size() == 2 );
        }
        else
            MESSAGE( "VAR_DIR is set: undo not checked" );
    }

    TEST_CASE("the import copies the player's moviepack, shows it at once, keeps one that is there, and undo takes it away")
    {
        UserDataFolder folder;
        std::string const old = folder.root + "/old", to = folder.root + "/moviepack";
        for ( std::string const & name : { old, old + "/moviepack", old + "/moviepack/other cycles" } )
            REQUIRE( mkdir( name.c_str(), 0700 ) == 0 );
        for ( char const * name : { "cycle.ase", "floor_a.png", "floor_b.png", "other cycles/dot.ase" } )
            std::ofstream( ( old + "/moviepack/" + name ).c_str() ) << name;
        // a setting this program links (gStuff.cpp), not the value it has
        std::string const grab = Value( "MOUSE_GRAB" ), other = grab == "0" ? "1" : "0";
        std::ofstream( ( old + "/moviepack/settings.cfg" ).c_str() ) << "MOUSE_GRAB " << other << "\n";
        auto const text = []( std::string const & path )
        {
            std::ifstream in( path.c_str() );
            std::ostringstream out;
            out << in.rdbuf();
            return out.str();
        };

        tSettingsImport::Install install;
        install.root = old;
        install.moviepack = tSettingsImport::FindMoviepack( { old + "/moviepack" } );
        REQUIRE( install.moviepack.size() == 5 );
        sg_FindMoviePack();
        CHECK_FALSE( sg_moviepackInstalled );

        std::vector< std::string > copied, kept;
        gSettingsImportCopyMoviepack( install, copied, kept );
        CHECK( copied.size() == 5 );
        CHECK( kept.empty() );
        CHECK( text( to + "/other cycles/dot.ase" ) == "other cycles/dot.ase" );
        CHECK( sg_moviepackInstalled );
        CHECK( sg_moviepackTwoTextureFloor );
        CHECK( Value( "MOUSE_GRAB" ) == other );
        Run( "MOUSE_GRAB " + grab );

        // the same pack again: nothing to do, nothing to say; a pack the player changed since stays
        copied.clear();
        gSettingsImportCopyMoviepack( install, copied, kept );
        CHECK( copied.empty() );
        CHECK( kept.empty() );
        std::ofstream( ( to + "/cycle.ase" ).c_str() ) << "changed";
        gSettingsImportCopyMoviepack( install, copied, kept );
        CHECK( copied.empty() );
        CHECK( kept == std::vector< std::string >{ "moviepack" } );
        CHECK( text( to + "/cycle.ase" ) == "changed" );

        // another pack, here with the same settings.cfg: the one there stays whole
        REQUIRE( mkdir( ( old + "/other" ).c_str(), 0700 ) == 0 );
        std::ofstream( ( old + "/other/sky.png" ).c_str() ) << "sky";
        std::ofstream( ( old + "/other/settings.cfg" ).c_str() ) << "MOUSE_GRAB " << other << "\n";
        tSettingsImport::Install second;
        second.moviepack = tSettingsImport::FindMoviepack( { old + "/other" } );
        kept.clear();
        gSettingsImportCopyMoviepack( second, copied, kept );
        CHECK( copied.empty() );
        CHECK( kept == std::vector< std::string >{ "moviepack" } );
        CHECK( Value( "MOUSE_GRAB" ) == grab );
        CHECK_FALSE( std::ifstream( ( to + "/sky.png" ).c_str() ).good() );

        // a single floor texture: the floor setting is used as it is
        std::ofstream( ( to + "/floor.png" ).c_str() ) << "floor";
        sg_FindMoviePack();
        CHECK_FALSE( sg_moviepackTwoTextureFloor );

        std::string const list( static_cast< char const * >( tDirectories::Var().GetWritePath( "import_copied.txt" ) ) );
        if ( list.compare( 0, folder.root.size(), folder.root ) == 0 )
        {
            gSettingsImportUndoAtNextStart();
            gSettingsImportBeforeLoad();
            sg_FindMoviePack();
            CHECK_FALSE( sg_moviepackInstalled );
            CHECK_FALSE( std::ifstream( ( to + "/other cycles/dot.ase" ).c_str() ).good() );
            // the player's own file stays, and the old folder was only read
            CHECK( std::ifstream( ( to + "/floor.png" ).c_str() ).good() );
            CHECK( text( old + "/moviepack/cycle.ase" ) == "cycle.ase" );
        }
        else
            MESSAGE( "VAR_DIR is set: undo not checked" );
        sg_moviepackInstalled = sg_moviepackTwoTextureFloor = false;
    }
#endif
#endif
#endif
}
