// The tool of the release flow for client integrity. It runs on the release runner and on a developer's PC. README.md is beside it.
//
//   integrity_tool newkey                            a new key: the seed on line 1, the public key on line 2 (base64url)
//   integrity_tool derive <desktop.N>                the release's seed, from the secret in DESKTOP_L2_RELEASE_KEY (base64url, 32 bytes): a release's key can be made again
//   integrity_tool public <seed file>                the public key of a seed file
//   integrity_tool inc <desktop.N> <seed file> <out> writes gIntegrityReleaseKey.inc
//   integrity_tool image <executable> <out.image>    the view of an executable; prints the system, the size and the hash
//   integrity_tool bench <file.image or executable>  times the fixed check on this PC
//   integrity_tool hello <seed file> <room> <expiry> <address,address> <out>
//                                                    a signed hello as a room keeps it: for tests, and for a look at the format

#include "gIntegrityImage.h"
#include "gIntegrityProtocol.h"

#include "monocypher.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

static std::vector< uint8_t > ReadFile( char const * path )
{
    std::ifstream in( path, std::ios::binary );
    if ( !in )
    {
        std::cerr << "cannot read " << path << "\n";
        exit( 1 );
    }
    return std::vector< uint8_t >( ( std::istreambuf_iterator< char >( in ) ), std::istreambuf_iterator< char >() );
}

static void WriteFile( char const * path, uint8_t const * data, size_t size )
{
    std::ofstream out( path, std::ios::binary | std::ios::trunc );
    out.write( reinterpret_cast< char const * >( data ), std::streamsize( size ) );
    if ( !out )
    {
        std::cerr << "cannot write " << path << "\n";
        exit( 1 );
    }
}

static bool ReadSeed( std::string text, uint8_t seed[ 32 ] )
{
    while ( !text.empty() && ( text.back() == '\n' || text.back() == '\r' || text.back() == ' ' ) )
        text.pop_back();
    size_t const line = text.find( '\n' );
    if ( line != std::string::npos )
    {
        text.resize( line );
        if ( !text.empty() && text.back() == '\r' )
            text.pop_back();
    }
    std::vector< uint8_t > raw;
    if ( !gIntegrityFromBase64Url( text, raw ) || raw.size() != 32 )
        return false;
    memcpy( seed, raw.data(), 32 );
    return true;
}

static int NewKey()
{
    uint8_t seed[ 32 ];
    if ( !gIntegrityRandomBytes( seed, 32 ) )
        return 1;
    gIntegrityKey const key = gIntegrityPublicKey( seed );
    std::cout << gIntegrityBase64Url( seed, 32 ) << "\n" << gIntegrityBase64Url( key.data(), key.size() ) << "\n";
    return 0;
}

static int Derive( char const * release )
{
    char const * const secret = getenv( "DESKTOP_L2_RELEASE_KEY" );
    uint8_t master[ 32 ];
    if ( !secret || !ReadSeed( secret, master ) )
    {
        std::cerr << "DESKTOP_L2_RELEASE_KEY must be 32 bytes in base64url\n";
        return 1;
    }
    std::string const context = std::string( "rc-integrity-l2-seed-v1:" ) + release;
    uint8_t seed[ 32 ];
    crypto_blake2b_keyed( seed, 32, master, 32, reinterpret_cast< uint8_t const * >( context.data() ), context.size() );
    std::cout << gIntegrityBase64Url( seed, 32 ) << "\n";
    return 0;
}

static int Public( char const * path )
{
    std::vector< uint8_t > const file = ReadFile( path );
    uint8_t seed[ 32 ];
    if ( !ReadSeed( std::string( file.begin(), file.end() ), seed ) )
    {
        std::cerr << "no seed in the file\n";
        return 1;
    }
    gIntegrityKey const key = gIntegrityPublicKey( seed );
    std::cout << gIntegrityBase64Url( key.data(), key.size() ) << "\n";
    return 0;
}

static int Inc( std::string const & release, char const * path, char const * out )
{
    if ( release.empty() || release.size() > 32 )
    {
        std::cerr << "a bad release id\n";
        return 1;
    }
    for ( char const c : release )
        if ( !( ( c >= '0' && c <= '9' ) || ( c >= 'a' && c <= 'z' ) || c == '.' || c == '-' ) )
        {
            std::cerr << "a bad release id\n";
            return 1;
        }
    std::vector< uint8_t > const file = ReadFile( path );
    uint8_t seed[ 32 ];
    if ( !ReadSeed( std::string( file.begin(), file.end() ), seed ) )
    {
        std::cerr << "no seed in the file\n";
        return 1;
    }
    std::string text = "// written by desktop/release/l2_release_key.sh for one release. Never commit this.\n";
    text += "char gIntegrityReleaseId[ 33 ] = \"" + release + "\";\nunsigned char gIntegrityReleaseSeed[ 32 ] = {";
    char number[ 8 ];
    for ( int i = 0; i < 32; ++i )
    {
        snprintf( number, sizeof( number ), "%d,", int( seed[ i ] ) );
        text += number;
    }
    text += "};\n";
    WriteFile( out, reinterpret_cast< uint8_t const * >( text.data() ), text.size() );
    return 0;
}

static bool LoadAny( std::vector< uint8_t > const & file, gIntegrityImageView & view, std::string & error )
{
    if ( file.size() > 8 && memcmp( file.data(), "RCIMAGE1", 8 ) == 0 )
        return view.LoadImageFile( file.data(), file.size(), std::string(), error );
    return view.LoadExecutable( file.data(), file.size(), error );
}

static int Image( char const * executable, char const * out )
{
    std::vector< uint8_t > const file = ReadFile( executable );
    gIntegrityImageView view;
    std::string error;
    if ( !view.LoadExecutable( file.data(), file.size(), error ) )
    {
        std::cerr << executable << ": " << error << "\n";
        return 1;
    }
    std::vector< uint8_t > const image = view.ToImageFile();
    WriteFile( out, image.data(), image.size() );
    std::cout << view.Os() << " " << view.Size() << " " << view.HashHex() << "\n";
    return 0;
}

static int Bench( char const * path )
{
    std::vector< uint8_t > const file = ReadFile( path );
    gIntegrityImageView view;
    std::string error;
    if ( !LoadAny( file, view, error ) )
    {
        std::cerr << error << "\n";
        return 1;
    }
    int32_t const slots[ gINTEGRITY_SLOTS ] = {};
    std::cout << "view: " << view.Os() << " " << view.Size() << " bytes\n";

    for ( uint32_t bytes : { 64u * 1024u, 1024u * 1024u, 4u * 1024u * 1024u, gINTEGRITY_MAX_HASH_BYTES } )
    {
        gIntegrityChallenge challenge;
        gIntegrityRange range;
        range.length = bytes > view.Size() ? view.Size() : bytes;
        challenge.parameters.ranges.push_back( range );
        int const runs = 20;
        gIntegrityCheckResult result;
        auto const start = std::chrono::steady_clock::now();
        for ( int i = 0; i < runs; ++i )
            gIntegrityRunCheck( challenge, view, slots, result );
        double const ms = std::chrono::duration< double, std::milli >( std::chrono::steady_clock::now() - start ).count() / runs;
        std::cout << "hash " << range.length << " bytes: " << ms << " ms" << ( result.fault ? " (fault)" : "" ) << "\n";
    }
    return 0;
}

static int Hello( char const * path, char const * room, char const * expiry, std::string addresses, char const * out )
{
    std::vector< uint8_t > const file = ReadFile( path );
    uint8_t seed[ 32 ];
    if ( !ReadSeed( std::string( file.begin(), file.end() ), seed ) )
    {
        std::cerr << "no seed in the file\n";
        return 1;
    }
    gIntegrityHello hello;
    hello.flags = gINTEGRITY_HELLO_WANTS_INSTALL;
    hello.serverId = room;
    hello.expiresAt = strtoull( expiry, nullptr, 10 );
    for ( size_t comma; ( comma = addresses.find( ',' ) ) != std::string::npos; addresses.erase( 0, comma + 1 ) )
        hello.addresses.push_back( addresses.substr( 0, comma ) );
    hello.addresses.push_back( addresses );
    hello.signature = gIntegritySign( seed, gIntegrityHelloMessage( hello ) );
    std::vector< uint8_t > const bytes = gIntegrityEncode( hello );
    WriteFile( out, bytes.data(), bytes.size() );
    return 0;
}

int main( int argc, char ** argv )
{
    std::string const what = argc > 1 ? argv[ 1 ] : "";
    if ( what == "newkey" && argc == 2 )
        return NewKey();
    if ( what == "derive" && argc == 3 )
        return Derive( argv[ 2 ] );
    if ( what == "public" && argc == 3 )
        return Public( argv[ 2 ] );
    if ( what == "inc" && argc == 5 )
        return Inc( argv[ 2 ], argv[ 3 ], argv[ 4 ] );
    if ( what == "image" && argc == 4 )
        return Image( argv[ 2 ], argv[ 3 ] );
    if ( what == "bench" && argc == 3 )
        return Bench( argv[ 2 ] );
    if ( what == "hello" && argc == 7 )
        return Hello( argv[ 2 ], argv[ 3 ], argv[ 4 ], argv[ 5 ], argv[ 6 ] );
    std::cerr << "usage: integrity_tool newkey | derive <desktop.N> | public <seed file> | inc <desktop.N> <seed file> <out> | image <executable> <out.image> | bench <file> | hello <seed file> <room> <expiry> <address,address> <out>\n";
    return 2;
}
