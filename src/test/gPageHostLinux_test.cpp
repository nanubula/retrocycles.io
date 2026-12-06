#include "doctest.h"
#include "gPageHostLinux.h"

#include <algorithm>
#include <cstring>
#include <string>

// What the Linux client and its page helper share: the message framing, the install command per distribution and
// the sandbox check's command. The helper process itself runs in the Docker tests (desktop/linux/page-host/README.md).
TEST_SUITE( "PageHostLinux" )
{
    TEST_CASE( "Messages Survive Any Split" )
    {
        GIVEN( "three messages, one of them empty and one with binary bytes" )
        {
            std::string stream;
            gPageWireAppend( stream, gPageWire_Post, "_state\n{}", 9 );
            gPageWireAppend( stream, gPageWire_Ack, NULL, 0 );
            gPageWireFrame const frame = { 1280, 720, 10, 20 };
            gPageWireAppend( stream, gPageWire_Frame, &frame, sizeof( frame ) );

            WHEN( "they come one byte at a time" )
            {
                gPageWireReader reader;
                std::string got;
                std::string types;
                for ( char c : stream )
                {
                    reader.Add( &c, 1 );
                    char type;
                    std::string bytes;
                    while ( reader.Next( type, bytes ) )
                    {
                        types += type;
                        got += bytes;
                    }
                }
                THEN( "all three arrive in order and whole" )
                {
                    CHECK( types == "Paf" );
                    REQUIRE( got.size() == 9 + sizeof( frame ) );
                    CHECK( got.substr( 0, 9 ) == "_state\n{}" );
                    gPageWireFrame back;
                    memcpy( &back, got.data() + 9, sizeof( back ) );
                    CHECK( back.width == 1280 );
                    CHECK( back.rows == 20 );
                    CHECK( !reader.Broken() );
                }
            }
            WHEN( "they come at once" )
            {
                gPageWireReader reader;
                reader.Add( stream.data(), stream.size() );
                char type;
                std::string bytes;
                int count = 0;
                while ( reader.Next( type, bytes ) )
                    ++count;
                THEN( "the reader finds three and then waits" )
                {
                    CHECK( count == 3 );
                    CHECK( !reader.Next( type, bytes ) );
                }
            }
        }
        GIVEN( "a length no message can have" )
        {
            std::string stream( 1, gPageWire_Message );
            uint32_t const length = 0xfffffff0u;
            stream.append( reinterpret_cast< char const * >( &length ), 4 );
            gPageWireReader reader;
            reader.Add( stream.data(), stream.size() );
            char type;
            std::string bytes;
            THEN( "the stream counts as broken" )
            {
                CHECK( !reader.Next( type, bytes ) );
                CHECK( reader.Broken() );
            }
        }
    }

    TEST_CASE( "Install Command Per Distribution" )
    {
        GIVEN( "the os-release files of common distributions" )
        {
            THEN( "each gets its family's package" )
            {
                CHECK( gPageWireInstallCommand( "NAME=\"Ubuntu\"\nID=ubuntu\nID_LIKE=debian\n" ) == "sudo apt install libwebkit2gtk-4.1-0" );
                CHECK( gPageWireInstallCommand( "ID=debian\r\nVERSION_ID=\"13\"\r\n" ) == "sudo apt install libwebkit2gtk-4.1-0" );
                CHECK( gPageWireInstallCommand( "ID=linuxmint\nID_LIKE=\"ubuntu debian\"\n" ) == "sudo apt install libwebkit2gtk-4.1-0" );
                CHECK( gPageWireInstallCommand( "ID=fedora\nVERSION_ID=41\n" ) == "sudo dnf install webkit2gtk4.1" );
                CHECK( gPageWireInstallCommand( "ID=arch\n" ) == "sudo pacman -S webkit2gtk-4.1" );
                CHECK( gPageWireInstallCommand( "ID=manjaro\nID_LIKE=arch\n" ) == "sudo pacman -S webkit2gtk-4.1" );
                CHECK( gPageWireInstallCommand( "ID=\"opensuse-tumbleweed\"\nID_LIKE=\"opensuse suse\"\n" ) == "sudo zypper install libwebkit2gtk-4_1-0" );
            }
        }
        GIVEN( "the os-release files of systems whose packages have only WebKitGTK 4.0" )
        {
            std::string const ubuntu = "NAME=\"Ubuntu\"\nVERSION_ID=\"20.04\"\nID=ubuntu\nID_LIKE=debian\nVERSION_CODENAME=focal\nUBUNTU_CODENAME=focal\n";
            std::string const mint = "NAME=\"Linux Mint\"\nVERSION_ID=\"20.3\"\nID=linuxmint\nID_LIKE=ubuntu\nVERSION_CODENAME=una\nUBUNTU_CODENAME=focal\n";
            std::string const debian = "ID=debian\nVERSION_ID=\"11\"\nVERSION_CODENAME=bullseye\n";
            std::string const lmde = "ID=linuxmint\nID_LIKE=debian\nVERSION_CODENAME=elsie\nDEBIAN_CODENAME=bullseye\n";
            THEN( "they get the 4.0 package" )
            {
                CHECK( gPageWireOlderWebKit( ubuntu ) );
                CHECK( gPageWireOlderWebKit( mint ) );
                CHECK( gPageWireOlderWebKit( debian ) );
                CHECK( gPageWireOlderWebKit( lmde ) );
                CHECK( gPageWireOlderWebKit( "ID=debian\r\nVERSION_ID=\"11\"\r\n" ) );
                CHECK( gPageWireInstallCommand( ubuntu ) == "sudo apt install libwebkit2gtk-4.0-37" );
                CHECK( gPageWireInstallCommand( mint ) == "sudo apt install libwebkit2gtk-4.0-37" );
                CHECK( gPageWireInstallCommand( debian ) == "sudo apt install libwebkit2gtk-4.0-37" );
                CHECK( gPageWireInstallCommand( lmde ) == "sudo apt install libwebkit2gtk-4.0-37" );
            }
            THEN( "newer releases keep the 4.1 package" )
            {
                std::string const jammy = "ID=ubuntu\nID_LIKE=debian\nVERSION_ID=\"22.04\"\nVERSION_CODENAME=jammy\nUBUNTU_CODENAME=jammy\n";
                std::string const bookworm = "ID=debian\nVERSION_ID=\"12\"\nVERSION_CODENAME=bookworm\n";
                CHECK_FALSE( gPageWireOlderWebKit( jammy ) );
                CHECK_FALSE( gPageWireOlderWebKit( bookworm ) );
                CHECK_FALSE( gPageWireOlderWebKit( "ID=fedora\nVERSION_ID=41\n" ) );
                CHECK_FALSE( gPageWireOlderWebKit( "" ) );
                CHECK( gPageWireInstallCommand( jammy ) == "sudo apt install libwebkit2gtk-4.1-0" );
                CHECK( gPageWireInstallCommand( bookworm ) == "sudo apt install libwebkit2gtk-4.1-0" );
            }
        }
        GIVEN( "a distribution of no known family, or no file" )
        {
            THEN( "there is no command" )
            {
                CHECK( gPageWireInstallCommand( "ID=gentoo\n" ).empty() );
                CHECK( gPageWireInstallCommand( "" ).empty() );
            }
        }
        GIVEN( "the list the install screen shows" )
        {
            std::string const all = gPageWireInstallCommands();
            THEN( "it names every family's command" )
            {
                CHECK( all.find( "apt install libwebkit2gtk-4.1-0" ) != std::string::npos );
                CHECK( all.find( "Ubuntu 20.04, Debian 11, Linux Mint 20: sudo apt install libwebkit2gtk-4.0-37" ) != std::string::npos );
                CHECK( all.find( "dnf install webkit2gtk4.1" ) != std::string::npos );
                CHECK( all.find( "pacman -S webkit2gtk-4.1" ) != std::string::npos );
                CHECK( all.find( "zypper install libwebkit2gtk-4_1-0" ) != std::string::npos );
            }
        }
    }

    TEST_CASE( "Sandbox Check Asks What WebKit Asks" )
    {
        GIVEN( "the displays GTK may run on" )
        {
            THEN( "the web process has its own network except on an X display over the network" )
            {
                CHECK( gPageWireSandboxUnshareNet( true, ":0" ) );
                CHECK( gPageWireSandboxUnshareNet( true, NULL ) );
                CHECK( gPageWireSandboxUnshareNet( false, "remote:0" ) );
                CHECK( !gPageWireSandboxUnshareNet( true, "remote:0" ) );
                CHECK( !gPageWireSandboxUnshareNet( true, "localhost:10.0" ) );
            }
        }
        GIVEN( "the check's command" )
        {
            std::vector< std::string > const args = gPageWireSandboxProbe( "/usr/bin/true", true );
            auto has = [&]( char const * arg ) { return std::find( args.begin(), args.end(), arg ) != args.end(); };
            THEN( "it runs bubblewrap with WebKit's namespaces and mounts, then the program" )
            {
                REQUIRE( args.size() > 4 );
                CHECK( args.front() == "/usr/bin/bwrap" );
                CHECK( args.back() == "/usr/bin/true" );
                CHECK( args[args.size() - 2] == "--" );
                CHECK( has( "--unshare-uts" ) );
                CHECK( has( "--unshare-pid" ) );
                CHECK( has( "--unshare-ipc" ) );
                CHECK( has( "--unshare-net" ) );
                CHECK( has( "--proc" ) );
                CHECK( has( "/sys/devices" ) );
            }
            THEN( "it asks for no user namespace and no shell, as WebKit does not" )
            {
                CHECK( !has( "--unshare-user" ) );
                CHECK( !has( "--unshare-all" ) );
                CHECK( !has( "/bin/sh" ) );
            }
            THEN( "without the network namespace where WebKit keeps the network" )
            {
                std::vector< std::string > const shared = gPageWireSandboxProbe( "/bin/true", false );
                CHECK( std::find( shared.begin(), shared.end(), "--unshare-net" ) == shared.end() );
                CHECK( shared.size() == args.size() - 1 );
            }
        }
    }
}
