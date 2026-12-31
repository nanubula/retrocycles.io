#include "config.h"
#include "doctest.h"
#include "tConfiguration.h"
#include "tDirectories.h"
#include "tResourceManager.h"

#include "MockConsole.h"

#include <initializer_list>
#include <sstream>
#include <string>

#if defined(LIBCURL_PROTOCOL_HTTP) && !defined(DEDICATED) && !defined(WIN32)
#include <arpa/inet.h>
#include <atomic>
#include <chrono>
#include <fstream>
#include <iterator>
#include <netinet/in.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#endif

// Tests for tResourceManager system
// Purpose: Document the status quo behavior and detect regressions

TEST_SUITE("tResourceManager")
{
    TEST_CASE("OpenResource")
    {
        MockConsole con;

        GIVEN("A local resource")
        {
            auto* const DEFAULT_MAP = "Anonymous/polygon/regular/square-1.0.1.aamap.xml";
            THEN("openResource works")
            {
                auto* file = tResourceManager::openResource(nullptr, DEFAULT_MAP);
                REQUIRE(file);
                fclose(file);
            }
        }

        // not testing remote sources
    }

    TEST_CASE("tResourceManager repository strings")
    {
        GIVEN("repository string variables")
        {
            // Note: These are static strings that can be modified
            // (but should not be modified by random code, they are part of the configuration)

            THEN("resRepoServer exists")
            {
                CHECK(tResourceManager::resRepoServer.Len() > 5);
            }

            THEN("resRepoClient exists")
            {
                CHECK(tResourceManager::resRepoClient.Len() > 5);
            }
        }
    }

    TEST_CASE("FetchURI with invalid URI")
    {
        MockConsole con;

        GIVEN("an invalid URI")
        {
            WHEN("FetchURI is called with NULL URI")
            {
                std::ostringstream oss;
                tResourceManager::Result result = tResourceManager::FetchURI(nullptr, oss, tResourceManager::FetchOptions(tResourceManager::MaxResourceBytes));
                
                THEN("returns an error code")
                {
                    // Should return an error for NULL URI
                    CHECK(result != tResourceManager::RESULT_Ok);
                }
            }

            WHEN("FetchURI is called with empty URI")
            {
                std::ostringstream oss;
                tResourceManager::Result result = tResourceManager::FetchURI("", oss, tResourceManager::FetchOptions(tResourceManager::MaxResourceBytes));
                
                THEN("returns an error code")
                {
                    // Should return an error for empty URI
                    CHECK(result != tResourceManager::RESULT_Ok);
                }
            }
        }
    }
}

// TODO: More comprehensive tResourceManager tests could be added, but the system
// has dependencies on file system and network which make isolated unit testing
// challenging. The current tests focus on:
// 1. Result enum value verification
// 2. Static method existence
// 3. Repository string variables
// 4. Basic error handling for invalid inputs
//
// Additional tests that could be added:
// 1. Resource loading from various paths (proto, included, user) - requires file system
// 2. Caching behavior with repeated loads - requires cache initialization
// 3. Fallback to alternate paths when primary path missing - requires multiple paths
// 4. Resource unloading and cache invalidation - requires cache setup
// 5. Reference counting behavior - requires resource objects
//
// These would need to be integration tests rather than unit tests, or would
// require significant refactoring to make the resource manager more testable.

// Z-Man says: File system access to known files from the repo is fine.
static bool st_Public4( unsigned char a, unsigned char b, unsigned char c, unsigned char d )
{
    unsigned char const address[4] = { a, b, c, d };
    return tResourceManager::ClassifyIPv4( address ) == tResourceManager::Address_Public;
}

static bool st_Public6( std::initializer_list< unsigned char > head, std::initializer_list< unsigned char > tail = {} )
{
    unsigned char address[16] = { 0 };
    size_t i = 0;
    for ( unsigned char byte: head )
        address[i++] = byte;
    i = 16 - tail.size();
    for ( unsigned char byte: tail )
        address[i++] = byte;
    return tResourceManager::ClassifyIPv6( address ) == tResourceManager::Address_Public;
}

TEST_CASE( "server-named resources come only from public addresses" )
{
    CHECK( st_Public4( 8, 8, 8, 8 ) );
    CHECK( st_Public4( 172, 15, 0, 1 ) );
    CHECK( st_Public4( 172, 32, 0, 1 ) );
    CHECK( st_Public4( 100, 63, 0, 1 ) );
    CHECK( st_Public4( 192, 169, 0, 1 ) );
    CHECK( !st_Public4( 0, 0, 0, 0 ) );
    CHECK( !st_Public4( 127, 0, 0, 1 ) );
    CHECK( !st_Public4( 10, 1, 2, 3 ) );
    CHECK( !st_Public4( 172, 16, 0, 1 ) );
    CHECK( !st_Public4( 172, 31, 255, 255 ) );
    CHECK( !st_Public4( 192, 168, 1, 1 ) );
    CHECK( !st_Public4( 169, 254, 169, 254 ) );
    CHECK( !st_Public4( 100, 64, 0, 1 ) );
    CHECK( !st_Public4( 198, 18, 0, 1 ) );
    CHECK( !st_Public4( 224, 0, 0, 1 ) );
    CHECK( !st_Public4( 255, 255, 255, 255 ) );

    CHECK( st_Public6( { 0x26, 0x06, 0x47, 0x00 }, { 0x11 } ) );
    CHECK( !st_Public6( {} ) );                                             // ::
    CHECK( !st_Public6( {}, { 1 } ) );                                      // ::1
    CHECK( !st_Public6( { 0xfe, 0x80 }, { 1 } ) );
    CHECK( !st_Public6( { 0xfe, 0xc0 }, { 1 } ) );
    CHECK( !st_Public6( { 0xfd, 0x12 }, { 1 } ) );
    CHECK( !st_Public6( { 0xfc, 0x00 }, { 1 } ) );
    CHECK( !st_Public6( { 0xff, 0x02 }, { 1 } ) );
    CHECK( !st_Public6( {}, { 0xff, 0xff, 127, 0, 0, 1 } ) );               // ::ffff:127.0.0.1
    CHECK( !st_Public6( {}, { 0xff, 0xff, 192, 168, 0, 1 } ) );
    CHECK( st_Public6( {}, { 0xff, 0xff, 8, 8, 8, 8 } ) );
    CHECK( !st_Public6( { 0x00, 0x64, 0xff, 0x9b }, { 10, 0, 0, 1 } ) );    // NAT64 of a private address
    CHECK( st_Public6( { 0x00, 0x64, 0xff, 0x9b }, { 8, 8, 8, 8 } ) );

    // loopback and private networks are a LAN's; link-local and unspecified never
    using R = tResourceManager;
    unsigned char const loopback[4] = { 127, 0, 0, 1 }, lan[4] = { 192, 168, 1, 2 }, metadata[4] = { 169, 254, 169, 254 };
    CHECK( R::ClassifyIPv4( loopback ) == R::Address_Private );
    CHECK( R::ClassifyIPv4( lan ) == R::Address_Private );
    CHECK( R::ClassifyIPv4( metadata ) == R::Address_Refused );
    R::FetchOptions lanOk( R::MaxResourceBytes );
    lanOk.publicAddressesOnly = true;
    lanOk.allowPrivateAddresses = true;
    CHECK( R::AddressAllowed( R::Address_Private, lanOk ) );
    CHECK_FALSE( R::AddressAllowed( R::Address_Refused, lanOk ) );
    lanOk.allowPrivateAddresses = false;
    CHECK_FALSE( R::AddressAllowed( R::Address_Private, lanOk ) );
    CHECK( R::AddressAllowed( R::Address_Public, lanOk ) );

    CHECK( R::AllowedScheme( "http://a/b" ) );
    CHECK( R::AllowedScheme( "HTTPS://a/b" ) );
    CHECK_FALSE( R::AllowedScheme( "file:///etc/passwd" ) );
    CHECK_FALSE( R::AllowedScheme( "ftp://a/b" ) );
    CHECK_FALSE( R::AllowedScheme( "http:/a" ) );
    CHECK_FALSE( R::AllowedScheme( nullptr ) );
}

#if defined(LIBCURL_PROTOCOL_HTTP) && !defined(DEDICATED) && !defined(WIN32)
// a one-answer HTTP server on the loopback: counts the connections it takes
struct st_LoopbackServer
{
    int listener = -1;
    int port = 0;
    std::atomic< int > taken{ 0 };
    std::string answer;
    std::thread thread;

    explicit st_LoopbackServer( std::string const & a = "HTTP/1.0 200 OK\r\nContent-Length: 2\r\n\r\nhi" ): answer( a )
    {
        listener = socket( AF_INET, SOCK_STREAM, 0 );
        sockaddr_in address = {};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl( INADDR_LOOPBACK );
        bind( listener, reinterpret_cast< sockaddr * >( &address ), sizeof( address ) );
        socklen_t length = sizeof( address );
        getsockname( listener, reinterpret_cast< sockaddr * >( &address ), &length );
        port = ntohs( address.sin_port );
        listen( listener, 4 );
        thread = std::thread( [this]
        {
            for ( ;; )
            {
                int const client = accept( listener, nullptr, nullptr );
                if ( client < 0 )
                    return;
                ++taken;
                char buffer[1024];
                ssize_t const got = recv( client, buffer, sizeof( buffer ), 0 );
                (void)got;
                ssize_t const sent = send( client, answer.data(), answer.size(), 0 );
                (void)sent;
                close( client );
            }
        } );
    }
    ~st_LoopbackServer()
    {
        shutdown( listener, SHUT_RDWR );
        close( listener );
        thread.join();
    }
};

TEST_CASE( "a fetch for public addresses only takes no connection to this computer" )
{
    MockConsole con;
    st_LoopbackServer server;
    REQUIRE( server.port > 0 );
    std::string const byAddress = "http://127.0.0.1:" + std::to_string( server.port ) + "/x.aamap.xml";
    std::string const byName = "http://localhost:" + std::to_string( server.port ) + "/x.aamap.xml";

    // what the client uses for the URLs a server names (RESOURCE_PRIVATE_NETWORKS 0)
    tResourceManager::FetchOptions options( tResourceManager::MaxResourceBytes );
    options.publicAddressesOnly = true;
    {
        std::ostringstream body;
        tString error;
        CHECK( tResourceManager::FetchURI( byAddress.c_str(), body, options, &error ) == tResourceManager::ERROR_Refused );
        CHECK( error == "the address is not allowed" );
        CHECK( tResourceManager::FetchURI( byName.c_str(), body, options ) == tResourceManager::ERROR_Refused );
        CHECK( body.str().empty() );
        CHECK( server.taken == 0 );
    }

    // RESOURCE_PRIVATE_NETWORKS 1
    options.allowPrivateAddresses = true;
    {
        std::ostringstream body;
        CHECK( tResourceManager::FetchURI( byAddress.c_str(), body, options ) == tResourceManager::RESULT_Ok );
        CHECK( body.str() == "hi" );
        CHECK( server.taken == 1 );
    }

    // the byte limit
    tResourceManager::FetchOptions small( 1 );
    {
        std::ostringstream body;
        CHECK( tResourceManager::FetchURI( byAddress.c_str(), body, small ) == tResourceManager::ERROR_TooLarge );
    }
}

// a resource folder of its own, and the loopback server as the only repository
struct st_ResourceSandbox
{
    tString userData = tDirectories::UserData();
    tString repoServer = tResourceManager::resRepoServer;
    tString repoClient = tResourceManager::resRepoClient;
    char folder[32] = "/tmp/aa_resource_XXXXXX";

    explicit st_ResourceSandbox( int port )
    {
        REQUIRE( mkdtemp( folder ) != nullptr );
        tDirectories::SetUserData( tString( folder ) );
        tResourceManager::resRepoServer = tString( ( "http://127.0.0.1:" + std::to_string( port ) + "/" ).c_str() );
        tResourceManager::resRepoClient = tString( "" );
        PrivateNetworks( "1" );
    }
    ~st_ResourceSandbox()
    {
        PrivateNetworks( "0" );
        tResourceManager::resRepoServer = repoServer;
        tResourceManager::resRepoClient = repoClient;
        tDirectories::SetUserData( userData );
    }
    static void PrivateNetworks( char const * value )
    {
        tCurrentAccessLevel level( tAccessLevel_Owner, true );
        std::istringstream line( std::string( "RESOURCE_PRIVATE_NETWORKS " ) + value + "\n" );
        tConfItemBase::LoadLine( line );
    }
};

static std::string st_FileText( tString const & path )
{
    std::ifstream in( static_cast< char const * >( path ), std::ios::binary );
    return std::string( std::istreambuf_iterator< char >( in ), std::istreambuf_iterator< char >() );
}
static bool st_FileThere( std::string const & path )
{
    return std::ifstream( path ).good();
}

TEST_CASE( "a broken download leaves nothing in the resource cache" )
{
    MockConsole con;
    char const * const map = "Tester/cache/broken-1.aamap.xml";
    std::string answer;
    SUBCASE( "an empty answer" ) { answer = "HTTP/1.0 200 OK\r\nContent-Length: 0\r\n\r\n"; }
    SUBCASE( "an answer cut off" ) { answer = "HTTP/1.0 200 OK\r\nContent-Length: 200\r\n\r\n<Resource"; }
    st_LoopbackServer server( answer );
    st_ResourceSandbox sandbox( server.port );
    std::string const path = static_cast< char const * >( tDirectories::Resource().GetWritePath( map ) );
    REQUIRE( path.find( sandbox.folder ) == 0 );

    CHECK( tResourceManager::openResource( nullptr, map ) == nullptr );
    CHECK( server.taken == 1 );
    CHECK_FALSE( st_FileThere( path ) );
    CHECK_FALSE( st_FileThere( path + ".part" ) );
    // the next time it is asked for again
    CHECK( tResourceManager::openResource( nullptr, map ) == nullptr );
    CHECK( server.taken == 2 );
}

TEST_CASE( "an empty resource in the cache is downloaded again, a whole one is not" )
{
    MockConsole con;
    char const * const map = "Tester/cache/empty-1.aamap.xml";
    st_LoopbackServer server;
    st_ResourceSandbox sandbox( server.port );
    tString const path = tDirectories::Resource().GetWritePath( map );
    REQUIRE( std::string( static_cast< char const * >( path ) ).find( sandbox.folder ) == 0 );
    { std::ofstream empty( static_cast< char const * >( path ) ); }
    REQUIRE( st_FileThere( static_cast< char const * >( path ) ) );

    FILE * file = tResourceManager::openResource( nullptr, map );
    REQUIRE( file );
    fclose( file );
    CHECK( server.taken == 1 );
    CHECK( st_FileText( path ) == "hi" );
    CHECK_FALSE( st_FileThere( std::string( static_cast< char const * >( path ) ) + ".part" ) );

    file = tResourceManager::openResource( nullptr, map );
    REQUIRE( file );
    fclose( file );
    CHECK( server.taken == 1 );
}

static std::string st_LoopbackRepository( int port )
{
    return "http://127.0.0.1:" + std::to_string( port ) + "/";
}

TEST_CASE( "a host that does not answer is asked once, then the next address gives the resource" )
{
    MockConsole con;
    char const * const map = "Tester/cache/next-1.aamap.xml";
    int closed = 0;
    { st_LoopbackServer gone; closed = gone.port; }
    st_LoopbackServer server;
    st_ResourceSandbox sandbox( closed );
    tResourceManager::resRepoClient = tString( st_LoopbackRepository( server.port ).c_str() );

    // two addresses on the closed port, then the one that answers
    FILE * file = tResourceManager::openResource( ( st_LoopbackRepository( closed ) + "other.aamap.xml" ).c_str(), map );
    REQUIRE( file );
    fclose( file );
    CHECK( server.taken == 1 );
    CHECK( st_FileText( tDirectories::Resource().GetReadPath( map ) ) == "hi" );
}

#ifdef AA_PAGE_HOST
struct st_CopiesSetting
{
    explicit st_CopiesSetting( char const * value ) { Set( value ); }
    ~st_CopiesSetting() { Set( "https://retrocycles.io/resource/" ); }
    static void Set( char const * value )
    {
        tCurrentAccessLevel level( tAccessLevel_Owner, true );
        std::istringstream line( std::string( "RESOURCE_REPOSITORY_COPIES " ) + value + "\n" );
        tConfItemBase::LoadLine( line );
    }
};

TEST_CASE( "the official repository's maps have a second address, others do not" )
{
    MockConsole con;
    typedef std::vector< std::string > Urls;
    char const * const map = "A/b/c-1.aamap.xml";
    tString const repoServer = tResourceManager::resRepoServer;
    tString const repoClient = tResourceManager::resRepoClient;
    std::string const official = "https://resource.armagetronad.net/resource/A/b/c-1.aamap.xml";
    std::string const copy = "https://retrocycles.io/resource/resource.armagetronad.net/resource/A/b/c-1.aamap.xml";

    CHECK( tResourceManager::ResourceUrls( "", map ) == Urls{ official, copy } );
    // the address in brackets names the same file with http: one copy
    CHECK( tResourceManager::ResourceUrls( " http://Resource.ArmagetronAd.net/resource/A/b/c-1.aamap.xml ;;", map ) ==
           Urls{ "http://Resource.ArmagetronAd.net/resource/A/b/c-1.aamap.xml", official, copy } );
    // a configuration is not in the copies
    CHECK( tResourceManager::ResourceUrls( "", "A/b/c.cfg" ) == Urls{ "https://resource.armagetronad.net/resource/A/b/c.cfg" } );
    CHECK( tResourceManager::ResourceUrls( "", "A/b/c.dtd" ).size() == 2 );

    tResourceManager::resRepoServer = "https://maps.example.org/";
    CHECK( tResourceManager::ResourceUrls( "", map ) == Urls{ "https://maps.example.org/A/b/c-1.aamap.xml", official, copy } );
    tResourceManager::resRepoClient = "";
    CHECK( tResourceManager::ResourceUrls( "", map ) == Urls{ "https://maps.example.org/A/b/c-1.aamap.xml" } );
    CHECK( tResourceManager::ResourceUrls( "https://resource.armagetronad.net.example.org/x.xml", map ).size() == 2 );

    tResourceManager::resRepoServer = repoServer;
    tResourceManager::resRepoClient = repoClient;
    {
        st_CopiesSetting other( "http://127.0.0.1:9/copies" );
        CHECK( tResourceManager::ResourceUrls( "", map ) ==
               Urls{ official, "http://127.0.0.1:9/copies/resource.armagetronad.net/resource/A/b/c-1.aamap.xml" } );
    }
    {
        st_CopiesSetting off( "0" );
        CHECK( tResourceManager::ResourceUrls( "", map ) == Urls{ official } );
    }
}

static bool st_PollToEnd()
{
    for ( int i = 0; i < 1000; ++i )
    {
        if ( tResourceManager::BrowserPrefetchPoll() )
            return true;
        std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
    }
    return false;
}

TEST_CASE( "a map is downloaded in the background, with its DTD" )
{
    MockConsole con;
    char const * const map = "Tester/cache/background-1.aamap.xml";
    std::string const body = "<?xml version=\"1.0\"?>\n<!DOCTYPE Resource SYSTEM \"Tester/cache/background-1.dtd\">\n";
    st_LoopbackServer server( "HTTP/1.0 200 OK\r\nContent-Length: " + std::to_string( body.size() ) + "\r\n\r\n" + body );
    st_ResourceSandbox sandbox( server.port );

    std::string const spec = std::string( map ) + "(" + st_LoopbackRepository( server.port ) + "named.xml)";
    REQUIRE( tResourceManager::BrowserPrefetchBegin( "", spec.c_str() ) );
    CHECK( tResourceManager::BrowserPrefetchFile() == map );
    // asked again while it runs: the same download
    CHECK( tResourceManager::BrowserPrefetchBegin( "", map ) );
    REQUIRE( st_PollToEnd() );
    CHECK( server.taken == 2 );
    CHECK( tResourceManager::BrowserPrefetchFile() == "" );
    CHECK( st_FileText( tDirectories::Resource().GetReadPath( map ) ) == body );
    CHECK( st_FileThere( static_cast< char const * >( tDirectories::Resource().GetReadPath( "Tester/cache/background-1.dtd" ) ) ) );

    // it is here now: nothing to wait for
    CHECK_FALSE( tResourceManager::BrowserPrefetchBegin( "", spec.c_str() ) );
    FILE * file = tResourceManager::openResource( "", spec.c_str() );
    REQUIRE( file );
    fclose( file );
    CHECK( server.taken == 2 );
}

TEST_CASE( "a failed background download is not waited for a second time" )
{
    MockConsole con;
    char const * const map = "Tester/cache/background-2.aamap.xml";
    st_LoopbackServer server( "HTTP/1.0 404 Not Found\r\nContent-Length: 0\r\n\r\n" );
    st_ResourceSandbox sandbox( server.port );

    REQUIRE( tResourceManager::BrowserPrefetchBegin( "", map ) );
    REQUIRE( st_PollToEnd() );
    CHECK( server.taken == 1 );
    // the map loader: fails at once
    CHECK( tResourceManager::openResource( "", map ) == nullptr );
    CHECK( server.taken == 1 );
    // later it is asked for again
    CHECK( tResourceManager::openResource( "", map ) == nullptr );
    CHECK( server.taken == 2 );
}

TEST_CASE( "names outside the resource folder are not downloaded in the background" )
{
    MockConsole con;
    CHECK_FALSE( tResourceManager::BrowserPrefetchBegin( "", "" ) );
    CHECK_FALSE( tResourceManager::BrowserPrefetchBegin( "", "../user/autoexec.cfg" ) );
    CHECK_FALSE( tResourceManager::BrowserPrefetchBegin( "", "/etc/x.xml" ) );
}
#endif
#endif
