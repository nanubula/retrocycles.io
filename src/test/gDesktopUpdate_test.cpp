#include "doctest.h"

#include "gDesktopUpdateCore.h"
#include "gDesktopUpdateState.h"
#include "gDesktopUpdateDisk.h"
#ifdef AA_SDL3
#include "gDesktopUpdate.h"
#include "MockConsole.h"
#include "tConfiguration.h"
#endif

#include "monocypher.h"
#include "monocypher-ed25519.h"

#include <zlib.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <thread>
#include <vector>

// The desktop client's updater without the game: the manifest and every refusal. Keys here are made at run time and live
// only for the test. A real minisign and a real HTTP server: desktop/release/e2e.
using namespace gDesktopUpdate;
namespace fs = std::filesystem;

namespace
{
std::string Base64( std::string const & in )
{
    static char const table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    size_t i = 0;
    for ( ; i + 3 <= in.size(); i += 3 )
    {
        uint32_t const v = ( uint32_t( uint8_t( in[i] ) ) << 16 ) | ( uint32_t( uint8_t( in[i + 1] ) ) << 8 ) | uint8_t( in[i + 2] );
        out += table[v >> 18];
        out += table[( v >> 12 ) & 63];
        out += table[( v >> 6 ) & 63];
        out += table[v & 63];
    }
    if ( in.size() - i == 1 )
    {
        uint32_t const v = uint32_t( uint8_t( in[i] ) ) << 16;
        out += table[v >> 18];
        out += table[( v >> 12 ) & 63];
        out += "==";
    }
    else if ( in.size() - i == 2 )
    {
        uint32_t const v = ( uint32_t( uint8_t( in[i] ) ) << 16 ) | ( uint32_t( uint8_t( in[i + 1] ) ) << 8 );
        out += table[v >> 18];
        out += table[( v >> 12 ) & 63];
        out += table[( v >> 6 ) & 63];
        out += '=';
    }
    return out;
}

// a key pair that signs as minisign does
struct TestKey
{
    uint8_t secret[64];
    uint8_t pub[32];
    std::string id;

    explicit TestKey( uint8_t seedByte, char idByte = 0 )
    {
        uint8_t seed[32];
        memset( seed, seedByte, sizeof( seed ) );
        crypto_ed25519_key_pair( secret, pub, seed );
        id = std::string( 8, idByte ? idByte : char( seedByte ) );
    }

    Key Public() const
    {
        Key key;
        REQUIRE( ParsePublicKey( Base64( "Ed" + id + std::string( reinterpret_cast< char const * >( pub ), 32 ) ), key ) );
        return key;
    }

    std::string Sign( std::string const & message, bool prehash = true, std::string const & trusted = "timestamp:1" ) const
    {
        uint8_t signature[64];
        if ( prehash )
        {
            uint8_t hash[64];
            crypto_blake2b( hash, sizeof( hash ), reinterpret_cast< uint8_t const * >( message.data() ), message.size() );
            crypto_ed25519_sign( signature, secret, hash, sizeof( hash ) );
        }
        else
            crypto_ed25519_sign( signature, secret, reinterpret_cast< uint8_t const * >( message.data() ), message.size() );
        std::string const raw( reinterpret_cast< char const * >( signature ), 64 );
        std::string const again = raw + trusted;
        uint8_t global[64];
        crypto_ed25519_sign( global, secret, reinterpret_cast< uint8_t const * >( again.data() ), again.size() );
        return "untrusted comment: test\n" + Base64( std::string( prehash ? "ED" : "Ed" ) + id + raw ) + "\ntrusted comment: " + trusted + "\n"
               + Base64( std::string( reinterpret_cast< char const * >( global ), 64 ) ) + "\n";
    }
};

// a zip, written by hand so a test can make it wrong
struct ZipBuilder
{
    struct Item
    {
        std::string name;
        std::string stored;
        uint32_t size, crc, offset;
        uint16_t method;
    };
    std::vector< Item > items;
    std::string body;

    static void Put16( std::string & out, uint32_t v )
    {
        out += char( v );
        out += char( v >> 8 );
    }
    static void Put32( std::string & out, uint32_t v )
    {
        Put16( out, v );
        Put16( out, v >> 16 );
    }

    void Add( std::string const & name, std::string const & data, bool deflated = true, int claimSize = -1 )
    {
        std::string stored = data;
        if ( deflated )
        {
            z_stream s;
            memset( &s, 0, sizeof( s ) );
            REQUIRE( deflateInit2( &s, 9, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY ) == Z_OK );
            std::vector< unsigned char > out( deflateBound( &s, uLong( data.size() ) ) + 64 );
            s.next_in = reinterpret_cast< Bytef * >( const_cast< char * >( data.data() ) );
            s.avail_in = uInt( data.size() );
            s.next_out = out.data();
            s.avail_out = uInt( out.size() );
            REQUIRE( deflate( &s, Z_FINISH ) == Z_STREAM_END );
            stored.assign( reinterpret_cast< char * >( out.data() ), s.total_out );
            deflateEnd( &s );
        }
        Item item;
        item.name = name;
        item.stored = stored;
        item.size = claimSize >= 0 ? uint32_t( claimSize ) : uint32_t( data.size() );
        item.crc = uint32_t( crc32( 0, reinterpret_cast< Bytef const * >( data.data() ), uInt( data.size() ) ) );
        item.offset = uint32_t( body.size() );
        item.method = deflated ? 8 : 0;
        Put32( body, 0x04034b50 );
        Put16( body, 20 );
        Put16( body, 0 );
        Put16( body, item.method );
        Put32( body, 0 );
        Put32( body, item.crc );
        Put32( body, uint32_t( stored.size() ) );
        Put32( body, item.size );
        Put16( body, uint32_t( name.size() ) );
        Put16( body, 0 );
        body += name;
        body += stored;
        items.push_back( item );
    }

    std::string Finish() const
    {
        std::string directory;
        for ( Item const & item : items )
        {
            Put32( directory, 0x02014b50 );
            Put16( directory, 20 );
            Put16( directory, 20 );
            Put16( directory, 0 );
            Put16( directory, item.method );
            Put32( directory, 0 );
            Put32( directory, item.crc );
            Put32( directory, uint32_t( item.stored.size() ) );
            Put32( directory, item.size );
            Put16( directory, uint32_t( item.name.size() ) );
            Put16( directory, 0 );
            Put16( directory, 0 );
            Put16( directory, 0 );
            Put16( directory, 0 );
            Put32( directory, 0 );
            Put32( directory, item.offset );
            directory += item.name;
        }
        std::string out = body + directory;
        Put32( out, 0x06054b50 );
        Put16( out, 0 );
        Put16( out, 0 );
        Put16( out, uint32_t( items.size() ) );
        Put16( out, uint32_t( items.size() ) );
        Put32( out, uint32_t( directory.size() ) );
        Put32( out, uint32_t( body.size() ) );
        Put16( out, 0 );
        return out;
    }
};

std::string const zeroHash( 64, 'a' );

std::string ManifestJson( std::string const & release = "desktop.5", std::string const & channel = "stable", std::string const & expires = "2030-01-01T00:00:00Z",
                          std::string const & packageBody = "\"url\":\"https://example.test/a.zip\",\"size\":10,\"sha256\":\"" + zeroHash + "\",\"prefix\":\"R/app/\",\"files\":[{\"path\":\"a/b.txt\",\"size\":3,\"sha256\":\"" + zeroHash + "\"}]" )
{
    return "{\"format\":1,\"product\":\"retrocycles-desktop\",\"release\":\"" + release + "\",\"channel\":\"" + channel + "\",\"issued\":\"2026-01-01T00:00:00Z\",\"expires\":\"" + expires
           + "\",\"packages\":{\"win\":{" + packageBody + "}}}";
}

std::string PackageBody( std::string const & url, uint64_t size, std::string const & sha, std::string const & files )
{
    return "\"url\":\"" + url + "\",\"size\":" + std::to_string( size ) + ",\"sha256\":\"" + sha + "\",\"prefix\":\"R/app/\",\"files\":[" + files + "]";
}

std::string FileJson( std::string const & path, std::string const & data )
{
    return "{\"path\":\"" + path + "\",\"size\":" + std::to_string( data.size() ) + ",\"sha256\":\"" + Sha256::Of( data ) + "\"}";
}

Refusal Parsed( std::string const & json )
{
    Manifest manifest;
    return ParseManifest( json, manifest );
}

time_t const when = 1800000000; // January 2027

CheckInput Input( std::string const & json, TestKey const & key )
{
    CheckInput in;
    in.manifest = json;
    in.signature = key.Sign( json );
    in.keys = { key.Public() };
    in.channel = "stable";
    in.package = "win";
    in.installed = 4;
    in.highest = 4;
    in.now = when;
    return in;
}

Fetch FromMap( std::map< std::string, std::string > const & files, size_t chunk = 4096 )
{
    return [&files, chunk]( std::string const & url, std::function< bool( char const *, size_t ) > const & sink )
    {
        auto const it = files.find( url );
        if ( it == files.end() )
            return false;
        std::string const & data = it->second;
        for ( size_t at = 0; at < data.size(); at += chunk )
            if ( !sink( data.data() + at, std::min( chunk, data.size() - at ) ) )
                return false;
        return true;
    };
}

struct Scratch
{
    fs::path path;
    Scratch()
    {
        static int counter = 0;
        path = fs::temp_directory_path() / ( "rc-update-test-" + std::to_string( std::chrono::steady_clock::now().time_since_epoch().count() ) + "-" + std::to_string( ++counter ) );
        fs::create_directories( path );
    }
    ~Scratch()
    {
        std::error_code ignored;
        fs::remove_all( path, ignored );
    }
    std::string Str( char const * name = "" ) const
    {
        return ( path / name ).u8string();
    }
};

void WriteFile( fs::path const & path, std::string const & data )
{
    fs::create_directories( path.parent_path() );
    std::ofstream out( path, std::ios::binary );
    out << data;
}

std::string ReadFile( fs::path const & path )
{
    std::ifstream in( path, std::ios::binary );
    std::stringstream out;
    out << in.rdbuf();
    return out.str();
}

Package OnePackage( std::string const & zip, std::vector< std::pair< std::string, std::string > > const & files )
{
    Package package;
    package.url = "https://example.test/a.zip";
    package.size = zip.size();
    package.sha256 = Sha256::Of( zip );
    package.prefix = "R/app/";
    for ( auto const & f : files )
    {
        FileEntry entry;
        entry.path = f.first;
        entry.size = f.second.size();
        entry.sha256 = Sha256::Of( f.second );
        package.files.push_back( entry );
    }
    return package;
}
} // namespace

TEST_CASE( "gDesktopUpdate: SHA-256 known answers" )
{
    CHECK( Sha256::Of( "" ) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" );
    CHECK( Sha256::Of( "abc" ) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" );
    CHECK( Sha256::Of( "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq" ) == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1" );
    // in pieces that cross block ends
    Sha256 hash;
    std::string const million( 1000000, 'a' );
    for ( size_t at = 0; at < million.size(); at += 997 )
        hash.Update( million.data() + at, std::min< size_t >( 997, million.size() - at ) );
    CHECK( hash.Hex() == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0" );
}

TEST_CASE( "gDesktopUpdate: minisign signatures" )
{
    TestKey const key( 1 );
    std::vector< Key > const keys = { key.Public() };
    std::string const message = "hello";
    int used = -1;

    SUBCASE( "prehashed and plain both verify" )
    {
        CHECK( VerifySignature( message, key.Sign( message ), keys, 0, used ) == Refusal::None );
        CHECK( used == 0 );
        CHECK( VerifySignature( message, key.Sign( message, false ), keys, 0, used ) == Refusal::None );
        CHECK( VerifySignature( message, key.Sign( message ), keys, 0, used ) == Refusal::None );
    }
    SUBCASE( "another message" )
    {
        CHECK( VerifySignature( "hellp", key.Sign( message ), keys, 0, used ) == Refusal::BadSignature );
        CHECK( used == -1 );
    }
    SUBCASE( "a changed trusted comment" )
    {
        std::string signature = key.Sign( message );
        size_t const at = signature.find( "timestamp:1" );
        signature[at + 10] = '2';
        CHECK( VerifySignature( message, signature, keys, 0, used ) == Refusal::BadSignature );
    }
    SUBCASE( "another key, unknown id" )
    {
        TestKey const other( 2 );
        CHECK( VerifySignature( message, other.Sign( message ), keys, 0, used ) == Refusal::UnknownKey );
    }
    SUBCASE( "another key that claims our key's id" )
    {
        TestKey const forger( 3, char( 1 ) );
        CHECK( VerifySignature( message, forger.Sign( message ), keys, 0, used ) == Refusal::BadSignature );
    }
    SUBCASE( "not a signature" )
    {
        CHECK( VerifySignature( message, "", keys, 0, used ) == Refusal::BadSignature );
        CHECK( VerifySignature( message, "untrusted comment: x\nAAAA\ntrusted comment: y\nAAAA\n", keys, 0, used ) == Refusal::BadSignature );
        CHECK( VerifySignature( message, "<html>Not Found</html>", keys, 0, used ) == Refusal::BadSignature );
    }
    SUBCASE( "CRLF line ends still verify" )
    {
        std::string const signature = key.Sign( message );
        std::string crlf;
        for ( char const c : signature )
        {
            if ( c == '\n' )
                crlf += '\r';
            crlf += c;
        }
        CHECK( VerifySignature( message, crlf, keys, 0, used ) == Refusal::None );
    }
}

TEST_CASE( "gDesktopUpdate: key rotation" )
{
    TestKey const current( 1 ), next( 2 ), later( 3 );
    std::string const json = ManifestJson();
    CheckInput in = Input( json, current );
    in.keys = { current.Public(), next.Public() };

    SUBCASE( "the current key works" )
    {
        CheckResult const out = Check( in );
        CHECK( out.refusal == Refusal::None );
        CHECK( out.keyUsed == current.Public().IdHex() );
    }
    SUBCASE( "the next key works in a client that has it" )
    {
        in.signature = next.Sign( json );
        CheckResult const out = Check( in );
        CHECK( out.refusal == Refusal::None );
        CHECK( out.keyUsed == next.Public().IdHex() );
    }
    SUBCASE( "once the next key was seen in use the old one is refused" )
    {
        in.keySeen = next.Public().IdHex();
        CHECK( Check( in ).refusal == Refusal::RetiredKey );
        in.signature = next.Sign( json );
        CHECK( Check( in ).refusal == Refusal::None );
    }
    SUBCASE( "a key the client does not hold" )
    {
        in.signature = later.Sign( json );
        CHECK( Check( in ).refusal == Refusal::UnknownKey );
    }
    SUBCASE( "a client with no keys, a build from source" )
    {
        in.keys.clear();
        CHECK( Check( in ).refusal == Refusal::NoKeys );
    }
}

TEST_CASE( "gDesktopUpdate: the built-in keys" )
{
    // a build from source holds none; the build scripts (embed_keys.py) put in desktop/release/update-keys.txt: the current
    // key, then the next one. A key rotation changes that file and these two lines together.
    std::vector< Key > const keys = BuiltInKeys();
    if ( keys.empty() )
        return;
    Key current, next;
    REQUIRE( ParsePublicKey( "RWQ1yV97DdiBnwMuemRjSsXo/pSxuEu3yDFbG5ZsQFGHRtU+FHrkonka", current ) );
    REQUIRE( ParsePublicKey( "RWSR2CpMJxSUJ76XvREbZK3FBZTAJZnASoEKWifUkXj8tUu+1M+76Hv0", next ) );
    REQUIRE( keys.size() == 2 );
    CHECK( keys[0].IdHex() == current.IdHex() );
    CHECK( keys[1].IdHex() == next.IdHex() );
    CHECK( keys[0].pub == current.pub );
    CHECK( keys[1].pub == next.pub );
}

TEST_CASE( "gDesktopUpdate: the manifest's fields" )
{
    SUBCASE( "a good one" )
    {
        Manifest manifest;
        REQUIRE( ParseManifest( ManifestJson(), manifest ) == Refusal::None );
        CHECK( manifest.release == 5 );
        CHECK( manifest.channel == "stable" );
        REQUIRE( manifest.packages.count( "win" ) == 1 );
        CHECK( manifest.packages["win"].files.size() == 1 );
        CHECK( manifest.packages["win"].files[0].path == "a/b.txt" );
    }
    SUBCASE( "malformed" )
    {
        CHECK( Parsed( "" ) == Refusal::Malformed );
        CHECK( Parsed( "not json" ) == Refusal::Malformed );
        CHECK( Parsed( "[]" ) == Refusal::Malformed );
        CHECK( Parsed( ManifestJson().substr( 0, 50 ) ) == Refusal::Malformed );
        CHECK( Parsed( "{\"format\":2}" ) == Refusal::Malformed );
        CHECK( Parsed( "{\"format\":1,\"product\":\"retrocycles-desktop\"}" ) == Refusal::Malformed );
        CHECK( Parsed( ManifestJson( "desktop.0" ) ) == Refusal::Malformed );
        CHECK( Parsed( ManifestJson( "desktop.05" ) ) == Refusal::Malformed );
        CHECK( Parsed( ManifestJson( "desktop.-1" ) ) == Refusal::Malformed );
        CHECK( Parsed( ManifestJson( "desktop.99999999999" ) ) == Refusal::Malformed );
        CHECK( Parsed( ManifestJson( "5" ) ) == Refusal::Malformed );
        CHECK( Parsed( ManifestJson( "desktop.5", "beta" ) ) == Refusal::Malformed );
        CHECK( Parsed( ManifestJson( "desktop.5", "stable", "tomorrow" ) ) == Refusal::Malformed );
        CHECK( Parsed( ManifestJson( "desktop.5", "stable", "2030-13-01T00:00:00Z" ) ) == Refusal::Malformed );
        // sizes that are not plain whole numbers
        std::string const url = "\"url\":\"https://example.test/a.zip\"";
        std::string const file = "{\"path\":\"a\",\"size\":1,\"sha256\":\"" + zeroHash + "\"}";
        CHECK( Parsed( ManifestJson( "desktop.5", "stable", "2030-01-01T00:00:00Z", url + ",\"size\":-1,\"sha256\":\"" + zeroHash + "\",\"prefix\":\"R/\",\"files\":[" + file + "]" ) ) == Refusal::Malformed );
        CHECK( Parsed( ManifestJson( "desktop.5", "stable", "2030-01-01T00:00:00Z", url + ",\"size\":1.5,\"sha256\":\"" + zeroHash + "\",\"prefix\":\"R/\",\"files\":[" + file + "]" ) ) == Refusal::Malformed );
        CHECK( Parsed( ManifestJson( "desktop.5", "stable", "2030-01-01T00:00:00Z", url + ",\"size\":\"1\",\"sha256\":\"" + zeroHash + "\",\"prefix\":\"R/\",\"files\":[" + file + "]" ) ) == Refusal::Malformed );
        // hashes that are not 64 lower case hex digits
        CHECK( Parsed( ManifestJson( "desktop.5", "stable", "2030-01-01T00:00:00Z", url + ",\"size\":1,\"sha256\":\"abc\",\"prefix\":\"R/\",\"files\":[" + file + "]" ) ) == Refusal::Malformed );
        CHECK( Parsed( ManifestJson( "desktop.5", "stable", "2030-01-01T00:00:00Z", url + ",\"size\":1,\"sha256\":\"" + std::string( 64, 'A' ) + "\",\"prefix\":\"R/\",\"files\":[" + file + "]" ) ) == Refusal::Malformed );
        // no files
        CHECK( Parsed( ManifestJson( "desktop.5", "stable", "2030-01-01T00:00:00Z", url + ",\"size\":1,\"sha256\":\"" + zeroHash + "\",\"prefix\":\"R/\",\"files\":[]" ) ) == Refusal::Malformed );
    }
    SUBCASE( "another product" )
    {
        std::string json = ManifestJson();
        json.replace( json.find( "retrocycles-desktop" ), 19, "retrocycles-server" );
        CHECK( Parsed( json ) == Refusal::WrongProduct );
    }
    SUBCASE( "addresses" )
    {
        CHECK( SafeUrl( "https://github.com/a/b.zip" ) );
        CHECK( SafeUrl( "http://127.0.0.1:8000/a.zip" ) );
        CHECK( SafeUrl( "http://127.0.0.1/a.zip" ) );
        CHECK_FALSE( SafeUrl( "http://example.test/a.zip" ) );
        CHECK_FALSE( SafeUrl( "http://127.0.0.1.example.test/a.zip" ) );
        CHECK_FALSE( SafeUrl( "http://127.0.0.1@example.com/a.zip" ) );
        CHECK_FALSE( SafeUrl( "ftp://example.test/a.zip" ) );
        CHECK_FALSE( SafeUrl( "file:///c:/a.zip" ) );
        CHECK_FALSE( SafeUrl( "https:///a.zip" ) );
        CHECK_FALSE( SafeUrl( "https://a b/c" ) );
        std::string const body = PackageBody( "http://example.test/a.zip", 1, zeroHash, FileJson( "a", "x" ) );
        CHECK( Parsed( ManifestJson( "desktop.5", "stable", "2030-01-01T00:00:00Z", body ) ) == Refusal::BadUrl );
    }
    SUBCASE( "paths" )
    {
        CHECK( SafePath( "a" ) );
        CHECK( SafePath( "data/page/index.html" ) );
        CHECK( SafePath( "SDL3.dll" ) );
        char const * const bad[] = { "", "/etc/passwd", "../a", "a/../b", "a/..", "./a", "a/./b", "a//b", "a/", "a\\b", "..\\a", "C:/a", "C:a", "a:b", "a.", "a ", "a./b",
                                     "con", "CON.txt", "nul", "aux.x", "com1", "LPT9.dat", "a/prn/b", "a?b", "a*b", "a|b", "a\"b", "a<b", "a>b", "a\tb" };
        for ( char const * const path : bad )
        {
            CAPTURE( path );
            CHECK_FALSE( SafePath( path ) );
        }
        CHECK_FALSE( SafePath( std::string( 201, 'a' ) ) );
        CHECK_FALSE( SafePath( std::string( "a\0b", 3 ) ) );
        CHECK_FALSE( SafePath( "a\xff" "b" ) );
        CHECK_FALSE( SafePath( "a\xc3" ) );
        CHECK( SafePath( "caf\xc3\xa9" ) );

        for ( char const * const path : { "../evil.dll", "a/../../evil", "..\\\\evil", "/evil" } )
        {
            CAPTURE( path );
            std::string const body = PackageBody( "https://example.test/a.zip", 1, zeroHash, "{\"path\":\"" + std::string( path ) + "\",\"size\":1,\"sha256\":\"" + zeroHash + "\"}" );
            CHECK( Parsed( ManifestJson( "desktop.5", "stable", "2030-01-01T00:00:00Z", body ) ) == Refusal::BadPath );
        }
        // the prefix too
        std::string const prefix = "\"url\":\"https://example.test/a.zip\",\"size\":1,\"sha256\":\"" + zeroHash + "\",\"prefix\":\"../\",\"files\":[" + FileJson( "a", "x" ) + "]";
        CHECK( Parsed( ManifestJson( "desktop.5", "stable", "2030-01-01T00:00:00Z", prefix ) ) == Refusal::BadPath );
        // two names for one file on Windows
        std::string const twice = PackageBody( "https://example.test/a.zip", 1, zeroHash, FileJson( "A.txt", "x" ) + "," + FileJson( "a.TXT", "y" ) );
        CHECK( Parsed( ManifestJson( "desktop.5", "stable", "2030-01-01T00:00:00Z", twice ) ) == Refusal::BadPath );
    }
    SUBCASE( "numbers over the limits" )
    {
        std::string const big = PackageBody( "https://example.test/a.zip", MaxPackageBytes + 1, zeroHash, FileJson( "a", "x" ) );
        CHECK( Parsed( ManifestJson( "desktop.5", "stable", "2030-01-01T00:00:00Z", big ) ) == Refusal::TooLarge );
        std::string const bigFile = PackageBody( "https://example.test/a.zip", 1, zeroHash, "{\"path\":\"a\",\"size\":99999999999999,\"sha256\":\"" + zeroHash + "\"}" );
        CHECK( Parsed( ManifestJson( "desktop.5", "stable", "2030-01-01T00:00:00Z", bigFile ) ) == Refusal::TooLarge );
    }
    SUBCASE( "dates" )
    {
        time_t out = 0;
        REQUIRE( ParseUtc( "1970-01-01T00:00:00Z", out ) == false ); // before 2000: not a release date
        REQUIRE( ParseUtc( "2026-11-05T12:00:00Z", out ) );
        CHECK( out == 1793880000 );
        REQUIRE( ParseUtc( "2028-02-29T00:00:00Z", out ) );
        CHECK( out == 1835395200 );
        CHECK_FALSE( ParseUtc( "2026-11-05 12:00:00Z", out ) );
        CHECK_FALSE( ParseUtc( "2026-11-05T12:00:00+01:00", out ) );
    }
}

TEST_CASE( "gDesktopUpdate: what a client refuses" )
{
    TestKey const key( 1 );

    SUBCASE( "a good manifest" )
    {
        CheckResult const out = Check( Input( ManifestJson(), key ) );
        CHECK( out.refusal == Refusal::None );
        CHECK( out.manifest.release == 5 );
    }
    SUBCASE( "the installed release passes: nothing to do" )
    {
        CheckInput in = Input( ManifestJson( "desktop.4" ), key );
        CHECK( Check( in ).refusal == Refusal::None );
    }
    SUBCASE( "bad signature, before anything reads the manifest" )
    {
        CheckInput in = Input( ManifestJson(), key );
        in.manifest = ManifestJson( "desktop.6" );
        CHECK( Check( in ).refusal == Refusal::BadSignature );
        in.manifest = "not json at all";
        CHECK( Check( in ).refusal == Refusal::BadSignature );
    }
    SUBCASE( "signed but malformed" )
    {
        CHECK( Check( Input( "not json at all", key ) ).refusal == Refusal::Malformed );
    }
    SUBCASE( "wrong key" )
    {
        CheckInput in = Input( ManifestJson(), key );
        in.signature = TestKey( 9 ).Sign( in.manifest );
        CHECK( Check( in ).refusal == Refusal::UnknownKey );
    }
    SUBCASE( "a lower release than installed" )
    {
        CheckInput in = Input( ManifestJson( "desktop.3" ), key );
        CHECK( Check( in ).refusal == Refusal::Rollback );
    }
    SUBCASE( "a lower release than one seen before, even if higher than installed" )
    {
        CheckInput in = Input( ManifestJson(), key );
        in.highest = 7;
        CHECK( Check( in ).refusal == Refusal::Rollback );
    }
    SUBCASE( "expired" )
    {
        CheckInput in = Input( ManifestJson( "desktop.5", "stable", "2026-12-01T00:00:00Z" ), key );
        CHECK( Check( in ).refusal == Refusal::Expired );
        in.now = 1700000000;
        CHECK( Check( in ).refusal == Refusal::None );
    }
    SUBCASE( "the other channel, correctly signed" )
    {
        CHECK( Check( Input( ManifestJson( "desktop.5", "test" ), key ) ).refusal == Refusal::WrongChannel );
    }
    SUBCASE( "no package for this install" )
    {
        CheckInput in = Input( ManifestJson(), key );
        in.package = "linux";
        CHECK( Check( in ).refusal == Refusal::NoPackage );
    }
    SUBCASE( "oversized manifest or signature" )
    {
        CheckInput in = Input( ManifestJson(), key );
        in.manifest.resize( MaxManifestBytes + 1, ' ' );
        CHECK( Check( in ).refusal == Refusal::TooLarge );
        in = Input( ManifestJson(), key );
        in.signature.resize( MaxSignatureBytes + 1, ' ' );
        CHECK( Check( in ).refusal == Refusal::TooLarge );
    }
}

TEST_CASE( "gDesktopUpdate: downloads" )
{
    Scratch scratch;
    std::string const zip = "0123456789abcdef";
    std::string const target = scratch.Str( "download.part" );
    Package package;
    package.url = "https://example.test/a.zip";
    package.size = zip.size();
    package.sha256 = Sha256::Of( zip );
    std::map< std::string, std::string > files;

    SUBCASE( "a good one" )
    {
        files[package.url] = zip;
        CHECK( DownloadPackage( FromMap( files, 3 ), package, target, nullptr ) == Refusal::None );
        CHECK( ReadFile( target ) == zip );
    }
    SUBCASE( "truncated" )
    {
        files[package.url] = zip.substr( 0, 10 );
        CHECK( DownloadPackage( FromMap( files ), package, target, nullptr ) == Refusal::Truncated );
        CHECK_FALSE( fs::exists( target ) );
    }
    SUBCASE( "a connection that dies half way" )
    {
        Fetch const dies = []( std::string const &, std::function< bool( char const *, size_t ) > const & sink )
        {
            sink( "012", 3 );
            return false;
        };
        CHECK( DownloadPackage( dies, package, target, nullptr ) == Refusal::Truncated );
        CHECK_FALSE( fs::exists( target ) );
    }
    SUBCASE( "oversized, and it stops reading at once" )
    {
        std::string const large( 1024 * 1024, 'x' );
        size_t delivered = 0;
        Fetch const endless = [&]( std::string const &, std::function< bool( char const *, size_t ) > const & sink )
        {
            for ( size_t at = 0; at < large.size(); at += 16 )
            {
                if ( !sink( large.data() + at, 16 ) )
                    return false;
                delivered += 16;
            }
            return true;
        };
        CHECK( DownloadPackage( endless, package, target, nullptr ) == Refusal::Oversized );
        CHECK( delivered <= package.size );
        CHECK_FALSE( fs::exists( target ) );
    }
    SUBCASE( "wrong hash" )
    {
        std::string changed = zip;
        changed[0] = 'X';
        files[package.url] = changed;
        CHECK( DownloadPackage( FromMap( files ), package, target, nullptr ) == Refusal::WrongHash );
        CHECK_FALSE( fs::exists( target ) );
    }
    SUBCASE( "no answer" )
    {
        CHECK( DownloadPackage( FromMap( files ), package, target, nullptr ) == Refusal::Network );
    }
    SUBCASE( "stops when the game closes" )
    {
        files[package.url] = zip;
        std::atomic< bool > abort( true );
        CHECK( DownloadPackage( FromMap( files ), package, target, &abort ) == Refusal::Aborted );
    }
    SUBCASE( "small answers have a limit" )
    {
        std::string out;
        files["u"] = std::string( 100, 'x' );
        CHECK( FetchText( FromMap( files, 7 ), "u", 50, out ) == Refusal::TooLarge );
        CHECK( FetchText( FromMap( files, 7 ), "u", 100, out ) == Refusal::None );
        CHECK( out.size() == 100 );
        CHECK( FetchText( FromMap( files ), "gone", 100, out ) == Refusal::Network );
    }
}

TEST_CASE( "gDesktopUpdate: unpacking" )
{
    Scratch scratch;
    fs::path const folder = scratch.path / "out";
    std::string const zipPath = scratch.Str( "p.zip" );
    std::string const a = "hello world", b( 200000, 'b' );
    auto unpack = [&]( ZipBuilder const & zip, std::vector< std::pair< std::string, std::string > > const & listed )
    {
        std::string const bytes = zip.Finish();
        WriteFile( zipPath, bytes );
        return Unpack( zipPath, OnePackage( bytes, listed ), folder.u8string(), nullptr );
    };

    SUBCASE( "stored and deflated, with what is outside the prefix left alone" )
    {
        ZipBuilder zip;
        zip.Add( "R/launcher.exe", "launcher" );
        zip.Add( "R/app/a.txt", a, false );
        zip.Add( "R/app/data/b.bin", b, true );
        zip.Add( "R/app/empty", "", true );
        CHECK( unpack( zip, { { "a.txt", a }, { "data/b.bin", b }, { "empty", "" } } ) == Refusal::None );
        CHECK( ReadFile( folder / "a.txt" ) == a );
        CHECK( ReadFile( folder / "data" / "b.bin" ) == b );
        CHECK( fs::file_size( folder / "empty" ) == 0 );
        CHECK_FALSE( fs::exists( folder / "launcher.exe" ) );
    }
    SUBCASE( "a listed file is missing" )
    {
        ZipBuilder zip;
        zip.Add( "R/app/a.txt", a );
        CHECK( unpack( zip, { { "a.txt", a }, { "b.txt", a } } ) == Refusal::MissingFile );
    }
    SUBCASE( "a file nobody listed" )
    {
        ZipBuilder zip;
        zip.Add( "R/app/a.txt", a );
        zip.Add( "R/app/evil.dll", "x" );
        CHECK( unpack( zip, { { "a.txt", a } } ) == Refusal::ExtraFile );
        CHECK_FALSE( fs::exists( folder / "evil.dll" ) );
    }
    SUBCASE( "a traversal name in the zip is never written" )
    {
        ZipBuilder zip;
        zip.Add( "R/app/a.txt", a );
        zip.Add( "../../evil.txt", "x" );
        zip.Add( "R/app/../../evil2.txt", "x" );
        Refusal const refusal = unpack( zip, { { "a.txt", a } } );
        CHECK( refusal == Refusal::ExtraFile );
        CHECK_FALSE( fs::exists( scratch.path / "evil.txt" ) );
        CHECK_FALSE( fs::exists( scratch.path.parent_path() / "evil.txt" ) );
        CHECK_FALSE( fs::exists( scratch.path / "evil2.txt" ) );
    }
    SUBCASE( "a file's content differs" )
    {
        ZipBuilder zip;
        zip.Add( "R/app/a.txt", "hello w0rld" );
        CHECK( unpack( zip, { { "a.txt", a } } ) == Refusal::WrongFileHash );
        CHECK_FALSE( fs::exists( folder ) );
    }
    SUBCASE( "a deflate bomb that lies about its size stops at the manifest's size" )
    {
        std::string const huge( 50 * 1024 * 1024, 0 );
        ZipBuilder zip;
        zip.Add( "R/app/a.txt", huge, true, int( a.size() ) );
        CHECK( unpack( zip, { { "a.txt", a } } ) == Refusal::WrongFileHash );
        CHECK_FALSE( fs::exists( folder ) );
    }
    SUBCASE( "the manifest's size and the zip's differ" )
    {
        ZipBuilder zip;
        zip.Add( "R/app/a.txt", a + "more" );
        CHECK( unpack( zip, { { "a.txt", a } } ) == Refusal::WrongFileHash );
    }
    SUBCASE( "not a zip, and a zip cut short" )
    {
        WriteFile( zipPath, "this is no zip, not even at the end of it" );
        Package package = OnePackage( "x", { { "a.txt", a } } );
        CHECK( Unpack( zipPath, package, folder.u8string(), nullptr ) == Refusal::NotAZip );
        ZipBuilder zip;
        zip.Add( "R/app/a.txt", a );
        std::string const bytes = zip.Finish();
        WriteFile( zipPath, bytes.substr( 0, bytes.size() / 2 ) );
        CHECK( Unpack( zipPath, package, folder.u8string(), nullptr ) == Refusal::NotAZip );
        WriteFile( zipPath, "" );
        CHECK( Unpack( zipPath, package, folder.u8string(), nullptr ) == Refusal::NotAZip );
    }
}

TEST_CASE( "gDesktopUpdate: one whole check" )
{
    Scratch scratch;
    TestKey const key( 1 );
    fs::path const root = scratch.path;
    WriteFile( root / "app" / "release.txt", "desktop.4\nwin\n" );
    WriteFile( root / "app" / "data.txt", "old" );

    std::string const releaseFile = "desktop.5\nwin\n", data = "new";
    ZipBuilder builder;
    builder.Add( "R/app/release.txt", releaseFile );
    builder.Add( "R/app/data.txt", data );
    std::string const zip = builder.Finish();
    std::string const url = "https://example.test/a.zip";
    std::string const files = FileJson( "release.txt", releaseFile ) + "," + FileJson( "data.txt", data );
    std::string const json = ManifestJson( "desktop.5", "stable", "2030-01-01T00:00:00Z", PackageBody( url, zip.size(), Sha256::Of( zip ), files ) );

    std::map< std::string, std::string > site;
    site["https://example.test/c/stable.json"] = json;
    site["https://example.test/c/stable.json.minisig"] = key.Sign( json );
    site[url] = zip;

    Install install;
    install.root = root.u8string();
    REQUIRE( ReadInstalled( install.root, install.installed, install.package ) );
    CHECK( install.installed == 4 );
    CHECK( install.package == "win" );
    install.channel = "stable";
    install.keys = { key.Public() };
    install.baseUrl = "https://example.test/c";
    install.now = when;

    auto state = [&]()
    {
        gUpdState out;
        gUpdStateParse( StateFile::Read( install.root ).c_str(), &out );
        return out;
    };

    SUBCASE( "a newer release lands in versions/, app/ untouched" )
    {
        Result const result = CheckAndStage( install, FromMap( site ) );
        CHECK( result.outcome == Outcome::Ready );
        CHECK( result.release == 5 );
        CHECK( ReadFile( root / "app" / "data.txt" ) == "old" );
        CHECK( ReadFile( root / "versions" / "desktop.5" / "data.txt" ) == "new" );
        CHECK( state().pending == 5 );
        CHECK( state().highest == 5 );
        CHECK( std::string( state().key ) == key.Public().IdHex() );
        CHECK_FALSE( fs::exists( root / "update" / "download.part" ) );
        // and the next check does not download it again
        site.erase( url );
        CHECK( CheckAndStage( install, FromMap( site ) ).outcome == Outcome::Ready );
    }
    SUBCASE( "the list of the files is on the disk before \"pending\", and the launcher's check passes it" )
    {
        REQUIRE( CheckAndStage( install, FromMap( site ) ).outcome == Outcome::Ready );
        std::string const list = ReadFile( FileListPath( install.root ) );
        CHECK( list == "desktop.5\n" + Sha256::Of( releaseFile ) + " " + std::to_string( releaseFile.size() ) + " release.txt\n" + Sha256::Of( data ) + " " + std::to_string( data.size() ) + " data.txt\n" );
        char why[256];
        CHECK( gUpdCheckFiles( ( root / "versions" / "desktop.5" ).c_str(), list.c_str(), 5, why, sizeof( why ) ) == 1 );
        CHECK( std::string( why ).empty() );
        // no temporary file of the state or the list stays
        for ( auto const & entry : fs::directory_iterator( root / "update" ) )
            CHECK( entry.path().extension() != ".tmp" );
    }
    SUBCASE( "a power cut after \"pending\" left a file of zeros: the launcher's check refuses it" )
    {
        REQUIRE( CheckAndStage( install, FromMap( site ) ).outcome == Outcome::Ready );
        REQUIRE( state().pending == 5 );
        WriteFile( root / "versions" / "desktop.5" / "data.txt", std::string( data.size(), '\0' ) );
        char why[256];
        CHECK( gUpdCheckFiles( ( root / "versions" / "desktop.5" ).c_str(), ReadFile( FileListPath( install.root ) ).c_str(), 5, why, sizeof( why ) ) == 0 );
        CHECK( std::string( why ) == "wrong hash: data.txt" );
    }
    SUBCASE( "a staged release without its list is staged again" )
    {
        REQUIRE( CheckAndStage( install, FromMap( site ) ).outcome == Outcome::Ready );
        fs::remove( fs::u8path( FileListPath( install.root ) ) );
        int downloads = 0;
        install.onDownload = [&]( int, uint64_t ) { ++downloads; };
        CHECK( CheckAndStage( install, FromMap( site ) ).outcome == Outcome::Ready );
        CHECK( downloads == 1 );
        CHECK( ReadFile( FileListPath( install.root ) ).compare( 0, 10, "desktop.5\n" ) == 0 );
    }
    SUBCASE( "a newer release overtakes the one that waits: its folder goes after \"pending\" names the new one" )
    {
        WriteFile( root / "versions" / "desktop.4x" / "keep.txt", "not a release" );
        REQUIRE( StateFile::Write( install.root, "pending 3\n" ) );
        WriteFile( root / "versions" / "desktop.3" / "release.txt", "desktop.3\nwin\n" );
        CHECK( CheckAndStage( install, FromMap( site ) ).outcome == Outcome::Ready );
        CHECK( state().pending == 5 );
        CHECK_FALSE( fs::exists( root / "versions" / "desktop.3" ) );
        CHECK( fs::exists( root / "versions" / "desktop.4x" ) );
    }
    SUBCASE( "the check at the start learns the release and the size before the download, once" )
    {
        int calls = 0, release = 0;
        uint64_t size = 0;
        bool downloadedBefore = false;
        install.onDownload = [&]( int r, uint64_t s )
        {
            ++calls;
            release = r;
            size = s;
            downloadedBefore = fs::exists( root / "versions" / "desktop.5" );
        };
        CHECK( CheckAndStage( install, FromMap( site ) ).outcome == Outcome::Ready );
        CHECK( calls == 1 );
        CHECK( release == 5 );
        CHECK( size == zip.size() );
        CHECK_FALSE( downloadedBefore );
        // ready already: no second download, no second call
        CHECK( CheckAndStage( install, FromMap( site ) ).outcome == Outcome::Ready );
        CHECK( calls == 1 );
    }
    SUBCASE( "the check at the start: nothing new, no download announced" )
    {
        int calls = 0;
        install.onDownload = [&]( int, uint64_t ) { ++calls; };
        install.installed = 5;
        CHECK( CheckAndStage( install, FromMap( site ) ).outcome == Outcome::UpToDate );
        CHECK( calls == 0 );
    }
    SUBCASE( "the check at the start stopped by PLAY NOW: nothing lands, the next check downloads again" )
    {
        std::atomic< bool > abort{ false };
        install.abort = &abort;
        install.onDownload = [&]( int, uint64_t ) { abort = true; };
        CHECK( CheckAndStage( install, FromMap( site ) ).outcome == Outcome::Refused );
        CHECK_FALSE( fs::exists( root / "versions" / "desktop.5" ) );
        CHECK( state().pending == 0 );
        install.abort = nullptr;
        install.onDownload = nullptr;
        CHECK( CheckAndStage( install, FromMap( site ) ).outcome == Outcome::Ready );
        CHECK( state().pending == 5 );
    }
    SUBCASE( "the installed release: nothing to do, and no download" )
    {
        install.installed = 5;
        site.erase( url );
        CHECK( CheckAndStage( install, FromMap( site ) ).outcome == Outcome::UpToDate );
    }
    SUBCASE( "a release that failed to start here is not tried again" )
    {
        gUpdState bad;
        gUpdStateInit( &bad );
        gUpdStateAddBad( &bad, 5 );
        char text[512];
        REQUIRE( gUpdStateFormat( &bad, text, sizeof( text ) ) > 0 );
        REQUIRE( StateFile::Write( install.root, text ) );
        CHECK( CheckAndStage( install, FromMap( site ) ).outcome == Outcome::UpToDate );
        CHECK_FALSE( fs::exists( root / "versions" / "desktop.5" ) );
    }
    SUBCASE( "while a new release has not said yet that it starts, nothing moves" )
    {
        REQUIRE( StateFile::Write( install.root, "trying 4\ntrying_from 3\n" ) );
        CHECK( CheckAndStage( install, FromMap( site ) ).outcome == Outcome::UpToDate );
        CHECK_FALSE( fs::exists( root / "versions" / "desktop.5" ) );
    }
    SUBCASE( "a bad signature changes nothing at all" )
    {
        site["https://example.test/c/stable.json.minisig"] = TestKey( 9, char( 1 ) ).Sign( json );
        Result const result = CheckAndStage( install, FromMap( site ) );
        CHECK( result.outcome == Outcome::Refused );
        CHECK( result.refusal == Refusal::BadSignature );
        CHECK_FALSE( fs::exists( root / "versions" ) );
        CHECK( state().highest == 0 );
    }
    SUBCASE( "a rollback changes nothing, once the floor is known" )
    {
        REQUIRE( StateFile::Write( install.root, "highest 9\n" ) );
        Result const result = CheckAndStage( install, FromMap( site ) );
        CHECK( result.refusal == Refusal::Rollback );
        CHECK_FALSE( fs::exists( root / "versions" ) );
        CHECK( state().highest == 9 );
    }
    SUBCASE( "a package with a changed byte: nothing lands, the floor stays" )
    {
        site[url][site[url].size() / 2] ^= 1;
        Result const result = CheckAndStage( install, FromMap( site ) );
        CHECK( result.refusal == Refusal::WrongHash );
        CHECK_FALSE( fs::exists( root / "versions" / "desktop.5" ) );
        CHECK( state().pending == 0 );
        CHECK( state().highest == 5 );
        CHECK_FALSE( fs::exists( root / "update" / "download.part" ) );
    }
    SUBCASE( "a signed package that says it is another release" )
    {
        std::string const wrong = "desktop.6\nwin\n";
        ZipBuilder other;
        other.Add( "R/app/release.txt", wrong );
        std::string const otherZip = other.Finish();
        std::string const otherJson = ManifestJson( "desktop.5", "stable", "2030-01-01T00:00:00Z", PackageBody( url, otherZip.size(), Sha256::Of( otherZip ), FileJson( "release.txt", wrong ) ) );
        site["https://example.test/c/stable.json"] = otherJson;
        site["https://example.test/c/stable.json.minisig"] = key.Sign( otherJson );
        site[url] = otherZip;
        CHECK( CheckAndStage( install, FromMap( site ) ).refusal == Refusal::WrongRelease );
        CHECK_FALSE( fs::exists( root / "versions" / "desktop.5" ) );
    }
    SUBCASE( "no network" )
    {
        site.clear();
        CHECK( CheckAndStage( install, FromMap( site ) ).refusal == Refusal::Network );
    }
    SUBCASE( "a manifest address that answers forever" )
    {
        Fetch const endless = []( std::string const &, std::function< bool( char const *, size_t ) > const & sink )
        {
            std::string const chunk( 65536, 'x' );
            for ( int i = 0; i < 100000; ++i )
                if ( !sink( chunk.data(), chunk.size() ) )
                    return false;
            return true;
        };
        CHECK( CheckAndStage( install, endless ).refusal == Refusal::TooLarge );
    }
}

TEST_CASE( "gDesktopUpdate: the state file" )
{
    SUBCASE( "round trip" )
    {
        gUpdState state;
        gUpdStateInit( &state );
        state.pending = 7;
        state.trying = 6;
        state.trying_from = 5;
        state.attempts = 1;
        state.previous = 4;
        state.highest = 7;
        state.rolled_back = 3;
        gUpdStateAddBad( &state, 3 );
        gUpdStateAddBad( &state, 2 );
        strcpy( state.key, "0123456789abcdef" );
        char text[1024];
        REQUIRE( gUpdStateFormat( &state, text, sizeof( text ) ) > 0 );
        gUpdState back;
        gUpdStateParse( text, &back );
        CHECK( back.pending == 7 );
        CHECK( back.trying == 6 );
        CHECK( back.trying_from == 5 );
        CHECK( back.attempts == 1 );
        CHECK( back.previous == 4 );
        CHECK( back.highest == 7 );
        CHECK( back.rolled_back == 3 );
        CHECK( back.n_bad == 2 );
        CHECK( gUpdStateIsBad( &back, 2 ) );
        CHECK_FALSE( gUpdStateIsBad( &back, 5 ) );
        CHECK( std::string( back.key ) == "0123456789abcdef" );
    }
    SUBCASE( "a damaged file costs an update, never the game" )
    {
        gUpdState state;
        gUpdStateParse( "pending x\r\nhighest 12\r\nbad -1\r\nkey NOTHEX\r\ngarbage\n\n\xff\xfe nonsense 1\ntrying 99999999999\n", &state );
        CHECK( state.pending == 0 );
        CHECK( state.highest == 12 );
        CHECK( state.n_bad == 0 );
        CHECK( state.key[0] == 0 );
        CHECK( state.trying == 0 );
    }
    SUBCASE( "the bad list keeps the newest" )
    {
        gUpdState state;
        gUpdStateInit( &state );
        for ( int i = 1; i <= GUPD_MAX_BAD + 5; ++i )
            gUpdStateAddBad( &state, i );
        CHECK( state.n_bad == GUPD_MAX_BAD );
        CHECK_FALSE( gUpdStateIsBad( &state, 1 ) );
        CHECK( gUpdStateIsBad( &state, GUPD_MAX_BAD + 5 ) );
    }
    SUBCASE( "release names" )
    {
        CHECK( gUpdParseRelease( "desktop.1" ) == 1 );
        CHECK( gUpdParseRelease( "desktop.999999999" ) == 999999999 );
        CHECK( gUpdParseRelease( "desktop.0" ) == 0 );
        CHECK( gUpdParseRelease( "desktop.1234567890" ) == 0 );
        CHECK( gUpdParseRelease( "desktop." ) == 0 );
        CHECK( gUpdParseRelease( "desktop.1x" ) == 0 );
        CHECK( gUpdParseRelease( "v0.2.9" ) == 0 );
        char name[32];
        CHECK( std::string( gUpdReleaseName( 90000, name, sizeof( name ) ) ) == "0.9.0 beta" );
        CHECK( std::string( gUpdReleaseName( 90001, name, sizeof( name ) ) ) == "0.9.0.1 beta" );
        CHECK( std::string( gUpdReleaseName( 100000, name, sizeof( name ) ) ) == "0.10.0 beta" );
        CHECK( std::string( gUpdReleaseName( 1000000, name, sizeof( name ) ) ) == "1.0.0" );
        CHECK( std::string( gUpdReleaseName( 999999999, name, sizeof( name ) ) ) == "999.99.99.99" );
        CHECK( std::string( gUpdVersionTag( 91000, name, sizeof( name ) ) ) == "io-0.9.10" );
        CHECK( std::string( gUpdVersionTag( 90001, name, sizeof( name ) ) ) == "io-0.9.0.1" );
        CHECK( std::string( gUpdVersionTag( 1000000, name, sizeof( name ) ) ) == "io-1.0.0" );
        CHECK( std::string( gUpdVersionTag( 999999999, name, sizeof( name ) ) ) == "io-999.99.99.99" );
        char package[8];
        CHECK( gUpdParseReleaseFile( "desktop.3\r\nwin\r\n", package, sizeof( package ) ) == 3 );
        CHECK( std::string( package ) == "win" );
        CHECK( gUpdParseReleaseFile( "desktop.3\nmuch-too-long-a-name\n", package, sizeof( package ) ) == 3 );
        CHECK( package[0] == 0 );
        CHECK( gUpdParseReleaseFile( "", package, sizeof( package ) ) == 0 );
    }
}

TEST_CASE( "gDesktopUpdate: a room's text that asks for a newer release" )
{
    CHECK( TooOldReason( "This room needs the newest Retrocycles release. Update and restart." ) );
    CHECK( TooOldReason( "0xff8888This room NEEDS the newest 0xffffffRetrocycles release (desktop.7)." ) );
    CHECK( TooOldReason( "login denied (This room needs the newest Retrocycles release.)" ) );
    CHECK_FALSE( TooOldReason( "This room admits official Retrocycles builds only (retired release). Update the game, or play in another room." ) );
    CHECK( TooOldReason( "This room admits official Retrocycles builds only (release older than this room admits: desktop.5, the room admits desktop.7 or newer). Update the game to desktop.7 or newer, then join again." ) );
    CHECK_FALSE( TooOldReason( "" ) );
    CHECK_FALSE( TooOldReason( "needs the newest" ) );
}

TEST_CASE( "gDesktopUpdate: the settings for the check at the start" )
{
    int channel = 5;
    CHECK( ParseStartSettings( FormatStartSettings( 1 ), channel ) );
    CHECK( channel == 1 );
    CHECK( ParseStartSettings( FormatStartSettings( 0 ), channel ) );
    CHECK( channel == 0 );
    CHECK( FormatStartSettings( 1 ) == "channel 1\n" );
    CHECK( ParseStartSettings( "channel 1\r\n", channel ) );
    CHECK( channel == 1 );
    // the file of an earlier test build, with "on 0": the channel counts, and "on 0" turns nothing off (there is nothing to turn off)
    channel = 0;
    CHECK( ParseStartSettings( "on 0\nchannel 1\n", channel ) );
    CHECK( channel == 1 );
    CHECK( ParseStartSettings( "on 1\r\nchannel 0\r\n", channel ) );
    CHECK( channel == 0 );
    // no file, no channel, other values, other lines: not valid, and the channel is not changed (the check at the start then uses the
    // stable channel)
    channel = 1;
    CHECK_FALSE( ParseStartSettings( "", channel ) );
    CHECK_FALSE( ParseStartSettings( "on 1\n", channel ) );
    CHECK_FALSE( ParseStartSettings( "on 0\n", channel ) );
    CHECK_FALSE( ParseStartSettings( "on 2\nchannel 0\n", channel ) );
    CHECK_FALSE( ParseStartSettings( "channel 2\n", channel ) );
    CHECK_FALSE( ParseStartSettings( "channel 0\nurl http://x\n", channel ) );
    CHECK_FALSE( ParseStartSettings( std::string( 300, '\n' ), channel ) );
    CHECK( channel == 1 );
}

#ifdef AA_SDL3
// the game's side (gDesktopUpdate.cpp) is in the SDL3 client's library only
TEST_CASE( "gDesktopUpdate: an old DESKTOP_UPDATE 0 line changes nothing and says nothing" )
{
    // the status has no on/off field (and this links the game's side, with its configuration items)
    CHECK( gDesktopUpdateStatusJson().find( "\"on\"" ) == std::string::npos );

    tConfItemBase::tConfItemMap const & items = tConfItemBase::GetConfItemMap();
    auto const channel = items.find( tString( "DESKTOP_UPDATE_CHANNEL" ) );
    REQUIRE( channel != items.end() );
    // a known name: no "unknown command" line
    REQUIRE( items.find( tString( "DESKTOP_UPDATE" ) ) != items.end() );
    std::ostringstream before;
    channel->second->WriteVal( before );

    bool const printErrors = tConfItemBase::printErrors;
    tConfItemBase::printErrors = true;
    {
        MockConsole console;
        tCurrentAccessLevel level( tAccessLevel_Owner, true );
        std::stringstream in( "DESKTOP_UPDATE 0\nDESKTOP_UPDATE 1\n" );
        tConfItemBase::LoadAll( in );
        CHECK( std::string( console.GetLastPrinted() ) == "" );
    }
    tConfItemBase::printErrors = printErrors;

    std::ostringstream after;
    channel->second->WriteVal( after );
    CHECK( before.str() == after.str() );
    // not written again: the next user.cfg has no such line
    std::ostringstream saved;
    tConfItemBase::SaveAll( saved );
    std::istringstream lines( saved.str() );
    std::string line;
    bool written = false;
    while ( std::getline( lines, line ) )
        written = written || line.compare( 0, 15, "DESKTOP_UPDATE " ) == 0;
    CHECK_FALSE( written );
}
#endif

TEST_CASE( "gDesktopUpdate: the way back into a room" )
{
    SUBCASE( "addresses" )
    {
        CHECK( ValidRejoinAddress( "127.0.0.1:4551" ) );
        CHECK( ValidRejoinAddress( "play.example.org:4534" ) );
        CHECK( ValidRejoinAddress( "[::1]:4534" ) );
        CHECK( ValidRejoinAddress( "[2001:db8::7]:65535" ) );
        CHECK_FALSE( ValidRejoinAddress( "127.0.0.1" ) );
        CHECK_FALSE( ValidRejoinAddress( "127.0.0.1:" ) );
        CHECK_FALSE( ValidRejoinAddress( ":4534" ) );
        CHECK_FALSE( ValidRejoinAddress( "host:0" ) );
        CHECK_FALSE( ValidRejoinAddress( "host:65536" ) );
        CHECK_FALSE( ValidRejoinAddress( "host:04534" ) );
        CHECK_FALSE( ValidRejoinAddress( "host:45x4" ) );
        CHECK_FALSE( ValidRejoinAddress( "-host:4534" ) );
        CHECK_FALSE( ValidRejoinAddress( "host name:4534" ) );
        CHECK_FALSE( ValidRejoinAddress( "host;QUIT:4534" ) );
        CHECK_FALSE( ValidRejoinAddress( "host\nCONSOLE_MESSAGE x:4534" ) );
        CHECK_FALSE( ValidRejoinAddress( "user@host:4534" ) );
        CHECK_FALSE( ValidRejoinAddress( "[::1:4534" ) );
        CHECK_FALSE( ValidRejoinAddress( "[::g]:4534" ) );
        CHECK_FALSE( ValidRejoinAddress( std::string( 254, 'a' ) + ":4534" ) );
    }
    SUBCASE( "rooms and matches" )
    {
        CHECK( ValidRejoinRoom( "room-1" ) );
        CHECK( ValidRejoinRoom( "dev_local-1" ) );
        CHECK_FALSE( ValidRejoinRoom( "" ) );
        CHECK_FALSE( ValidRejoinRoom( std::string( 65, 'a' ) ) );
        CHECK_FALSE( ValidRejoinRoom( "a/b" ) );
        CHECK_FALSE( ValidRejoinRoom( "a b" ) );
        CHECK( ValidRejoinMatch( "ladle-182/m-17/active" ) );
        CHECK( ValidRejoinMatch( "ladle-182/m-17/backup" ) );
        CHECK_FALSE( ValidRejoinMatch( "ladle-182/m-17/other" ) );
        CHECK_FALSE( ValidRejoinMatch( "ladle-182/m-17" ) );
        CHECK_FALSE( ValidRejoinMatch( "ladle 182/m-17/main" ) );
        CHECK_FALSE( ValidRejoinMatch( "ladle/m/main/x" ) );
    }
    SUBCASE( "the file's format is strict" )
    {
        Rejoin rejoin;
        rejoin.release = 702;
        rejoin.written = 1795000000;
        rejoin.kind = "udp";
        rejoin.target = "127.0.0.1:4551";
        std::string const text = FormatRejoin( rejoin );
        CHECK( text == "rejoin 1\nrelease 702\nwritten 1795000000\nudp 127.0.0.1:4551\n" );
        Rejoin read;
        REQUIRE( ParseRejoin( text, read ) );
        CHECK( read.release == 702 );
        CHECK( read.written == 1795000000 );
        CHECK( read.kind == "udp" );
        CHECK( read.target == "127.0.0.1:4551" );
        CHECK_FALSE( ParseRejoin( text + "QUIT\n", read ) );
        CHECK_FALSE( ParseRejoin( text.substr( 0, text.size() - 1 ), read ) );
        CHECK_FALSE( ParseRejoin( "rejoin 2\nrelease 702\nwritten 1795000000\nudp 127.0.0.1:4551\n", read ) );
        CHECK_FALSE( ParseRejoin( "rejoin 1\nrelease 0702\nwritten 1795000000\nudp 127.0.0.1:4551\n", read ) );
        CHECK_FALSE( ParseRejoin( "rejoin 1\nrelease 702\nwritten -5\nudp 127.0.0.1:4551\n", read ) );
        CHECK_FALSE( ParseRejoin( "rejoin 1\nrelease 702\nwritten 1795000000\nconsole QUIT\n", read ) );
        CHECK_FALSE( ParseRejoin( "rejoin 1\nrelease 702\nwritten 1795000000\nudp 127.0.0.1:4551 ; QUIT\n", read ) );
        CHECK_FALSE( ParseRejoin( "rejoin 1\r\nrelease 702\r\nwritten 1795000000\r\nudp 127.0.0.1:4551\r\n", read ) );
        CHECK_FALSE( ParseRejoin( std::string( 600, 'x' ), read ) );
        rejoin.kind = "room";
        rejoin.target = "room-1";
        CHECK( ParseRejoin( FormatRejoin( rejoin ), read ) );
        rejoin.kind = "match";
        rejoin.target = "ladle-182/m-17/main";
        CHECK( ParseRejoin( FormatRejoin( rejoin ), read ) );
        rejoin.kind = "exec";
        CHECK( FormatRejoin( rejoin ).empty() );
    }
    SUBCASE( "used once, by the release it names, while it is fresh" )
    {
        Scratch scratch;
        std::string const root = scratch.path.u8string();
        long long const now = 1795000000;
        Rejoin rejoin;
        rejoin.release = 702;
        rejoin.written = now - 10;
        rejoin.kind = "udp";
        rejoin.target = "127.0.0.1:4551";
        Rejoin got;
        std::string why;
        CHECK_FALSE( TakeRejoin( root, 702, now, got, why ) );
        CHECK( why.empty() );

        REQUIRE( WriteRejoin( root, rejoin ) );
        CHECK( TakeRejoin( root, 702, now, got, why ) );
        CHECK( got.target == "127.0.0.1:4551" );
        CHECK_FALSE( fs::exists( fs::u8path( RejoinPath( root ) ) ) );
        // once only
        CHECK_FALSE( TakeRejoin( root, 702, now, got, why ) );

        // a rollback: the old release starts, and only removes it
        REQUIRE( WriteRejoin( root, rejoin ) );
        CHECK_FALSE( TakeRejoin( root, 701, now, got, why ) );
        CHECK( why.find( "not used" ) != std::string::npos );
        CHECK_FALSE( fs::exists( fs::u8path( RejoinPath( root ) ) ) );
        CHECK_FALSE( TakeRejoin( root, 702, now, got, why ) );

        // too old, or from the future
        rejoin.written = now - RejoinMaxAge - 1;
        REQUIRE( WriteRejoin( root, rejoin ) );
        CHECK_FALSE( TakeRejoin( root, 702, now, got, why ) );
        CHECK_FALSE( fs::exists( fs::u8path( RejoinPath( root ) ) ) );
        rejoin.written = now + 3600;
        REQUIRE( WriteRejoin( root, rejoin ) );
        CHECK_FALSE( TakeRejoin( root, 702, now, got, why ) );

        // what another program wrote there: removed, not used
        WriteFile( fs::u8path( RejoinPath( root ) ), "rejoin 1\nrelease 702\nwritten 1795000000\nudp 1.2.3.4:4534\nQUIT\n" );
        CHECK_FALSE( TakeRejoin( root, 702, now, got, why ) );
        CHECK( why == "rejoin: malformed, not used" );
        CHECK_FALSE( fs::exists( fs::u8path( RejoinPath( root ) ) ) );
        // an invalid one is never written
        rejoin.written = now;
        rejoin.target = "1.2.3.4:4534\nQUIT";
        CHECK_FALSE( WriteRejoin( root, rejoin ) );
        CHECK_FALSE( fs::exists( fs::u8path( RejoinPath( root ) ) ) );
    }
}

TEST_CASE( "gDesktopUpdate: the launcher's SHA-256 in C is the game's" )
{
    auto c = []( std::string const & data, size_t step )
    {
        gUpdSha256 hash;
        gUpdSha256Init( &hash );
        for ( size_t at = 0; at < data.size(); at += step )
            gUpdSha256Update( &hash, data.data() + at, std::min( step, data.size() - at ) );
        char hex[65];
        gUpdSha256Hex( &hash, hex );
        return std::string( hex );
    };
    CHECK( c( "", 1 ) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" );
    CHECK( c( "abc", 1 ) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" );
    std::string data;
    for ( int i = 0; i < 70000; ++i )
        data += char( ( i * 7919 ) >> 3 );
    for ( size_t size : { size_t( 55 ), size_t( 56 ), size_t( 63 ), size_t( 64 ), size_t( 65 ), size_t( 1000 ), data.size() } )
        for ( size_t step : { size_t( 1 ), size_t( 13 ), size_t( 64 ), size_t( 4096 ) } )
            CHECK( c( data.substr( 0, size ), step ) == Sha256::Of( data.substr( 0, size ) ) );
}

TEST_CASE( "gDesktopUpdate: the launcher's check of a staged release" )
{
    Scratch scratch;
    fs::path const folder = scratch.path / "desktop.5";
    WriteFile( folder / "release.txt", "desktop.5\nwin\n" );
    WriteFile( folder / "data" / "a b.txt", "with a space" );
    Package package;
    for ( auto const & file : { std::make_pair( std::string( "release.txt" ), std::string( "desktop.5\nwin\n" ) ), std::make_pair( std::string( "data/a b.txt" ), std::string( "with a space" ) ) } )
    {
        FileEntry entry;
        entry.path = file.first;
        entry.size = file.second.size();
        entry.sha256 = Sha256::Of( file.second );
        package.files.push_back( entry );
    }
    std::string const list = FormatFileList( 5, package );
    auto check = [&]( std::string const & text, int release = 5 )
    {
        char why[256];
        int const whole = gUpdCheckFiles( folder.c_str(), text.c_str(), release, why, sizeof( why ) );
        return whole ? std::string( "whole" ) : std::string( why );
    };
    CHECK( check( list ) == "whole" );
    CHECK( check( list, 6 ) == "the list of its files is for another release" );
    CHECK( check( "" ) == "no list of its files" );
    CHECK( check( "desktop.5\n" ) == "an empty list of its files" );
    CHECK( check( list.substr( 0, list.size() - 1 ) ) == "a damaged list of its files" );
    CHECK( check( "desktop.5\nnot a hash 1 release.txt\n" ) == "a damaged list of its files" );
    std::string const zeros( 64, '0' );
    for ( char const * name : { "../x", "/etc/passwd", "a/../../x", "a//b", "a\b", "c:x", "./a" } )
        CHECK( check( "desktop.5\n" + zeros + " 1 " + name + "\n" ) == "an unsafe name in the list of its files" );
    CHECK( check( list + zeros + " 1 data/gone.txt\n" ) == "missing file: data/gone.txt" );
    WriteFile( folder / "data" / "a b.txt", "with a spac" );
    CHECK( check( list ) == "wrong size: data/a b.txt" );
    WriteFile( folder / "data" / "a b.txt", "with a spacE" );
    CHECK( check( list ) == "wrong hash: data/a b.txt" );
    WriteFile( folder / "data" / "a b.txt", "with a space and more" );
    CHECK( check( list ) == "wrong size: data/a b.txt" );
}

TEST_CASE( "gDesktopUpdate: the state has one writer at a time" )
{
    Scratch scratch;
    std::string const root = scratch.Str();
    SUBCASE( "two threads that change it lose nothing" )
    {
        // the updater's thread and the main thread (the rollback notice seen) both read, change and write state.txt
        int const changes = 300;
        auto writer = [&]( bool highest )
        {
            for ( int i = 0; i < changes; ++i )
                StateFile::Change( root, [&]( gUpdState & state )
                {
                    if ( highest )
                        ++state.highest;
                    else
                        ++state.previous;
                    return true;
                } );
        };
        std::thread a( writer, true ), b( writer, false );
        a.join();
        b.join();
        gUpdState state;
        gUpdStateParse( StateFile::Read( root ).c_str(), &state );
        CHECK( state.highest == changes );
        CHECK( state.previous == changes );
        for ( auto const & entry : fs::directory_iterator( scratch.path / "update" ) )
            CHECK( entry.path().extension() != ".tmp" );
    }
    SUBCASE( "a change that writes nothing leaves the file as it is" )
    {
        REQUIRE( StateFile::Write( root, "rolled_back 3\nhighest 4\n" ) );
        CHECK( StateFile::Change( root, []( gUpdState & state ) { return state.rolled_back == 0; } ) );
        CHECK( StateFile::Read( root ) == "rolled_back 3\nhighest 4\n" );
    }
    SUBCASE( "the lock that the launcher takes keeps a second one out until it ends" )
    {
        fs::path const folder = scratch.path / "update";
        fs::create_directories( folder );
        gUpdLock const first = gUpdStateLock( folder.c_str(), 0 );
        REQUIRE( first != GUPD_NO_LOCK );
        CHECK( gUpdStateLock( folder.c_str(), 50 ) == GUPD_NO_LOCK );
        // the game waits for it: the change comes after the launcher's
        std::atomic< bool > changed{ false };
        std::thread game( [&]()
        {
            StateFile::Change( root, []( gUpdState & state )
            {
                state.highest = 7;
                return true;
            } );
            changed = true;
        } );
        std::this_thread::sleep_for( std::chrono::milliseconds( 100 ) );
        CHECK_FALSE( changed.load() );
        REQUIRE( StateFile::Write( root, "previous 2\n" ) );
        gUpdStateUnlock( first );
        game.join();
        CHECK( changed.load() );
        CHECK( StateFile::Read( root ) == "previous 2\nhighest 7\n" );
        gUpdLock const again = gUpdStateLock( folder.c_str(), 0 );
        CHECK( again != GUPD_NO_LOCK );
        gUpdStateUnlock( again );
    }
}
