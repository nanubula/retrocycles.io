/*
SPDX-License-Identifier: GPL-2.0-or-later

This file is part of the browser and platform additions to Armagetron Advanced.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

// See gDesktopUpdateCore.h.

#include "gDesktopUpdateCore.h"
#include "gDesktopUpdateState.h"
#include "gDesktopUpdateDisk.h"

#include "monocypher.h"
#include "monocypher-ed25519.h"
#include "thirdparty/nlohmann/json.hpp"

#include <zlib.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <cstdlib>

namespace fs = std::filesystem;

namespace gDesktopUpdate
{

char const * RefusalName( Refusal refusal )
{
    switch ( refusal )
    {
    case Refusal::None: return "none";
    case Refusal::NoKeys: return "this build has no update key";
    case Refusal::BadSignature: return "bad signature";
    case Refusal::UnknownKey: return "signed by an unknown key";
    case Refusal::RetiredKey: return "signed by a retired key";
    case Refusal::Malformed: return "malformed manifest";
    case Refusal::WrongProduct: return "manifest of another product";
    case Refusal::WrongChannel: return "manifest of another channel";
    case Refusal::Rollback: return "lower release than already seen";
    case Refusal::Expired: return "stale manifest";
    case Refusal::NoPackage: return "no package for this install";
    case Refusal::BadPath: return "unsafe file name";
    case Refusal::BadUrl: return "unsafe download address";
    case Refusal::TooLarge: return "over the limits";
    case Refusal::Network: return "no answer";
    case Refusal::Oversized: return "download larger than the manifest says";
    case Refusal::Truncated: return "download stopped short";
    case Refusal::WrongHash: return "package hash differs";
    case Refusal::NotAZip: return "the package is not a usable zip";
    case Refusal::MissingFile: return "a file is missing from the package";
    case Refusal::ExtraFile: return "the package holds an unlisted file";
    case Refusal::WrongFileHash: return "a file's hash differs";
    case Refusal::WrongRelease: return "the package names another release";
    case Refusal::Disk: return "cannot write to the install folder";
    case Refusal::Aborted: return "stopped";
    }
    return "unknown";
}

// ---- SHA-256 ---------------------------------------------------------------------------------

static uint32_t const sha256Round[64] =
{
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

static inline uint32_t Rotr( uint32_t x, int n )
{
    return ( x >> n ) | ( x << ( 32 - n ) );
}

Sha256::Sha256()
    : total_( 0 ), used_( 0 )
{
    static uint32_t const init[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    memcpy( state_, init, sizeof( state_ ) );
}

void Sha256::Block( unsigned char const * block )
{
    uint32_t w[64];
    for ( int i = 0; i < 16; ++i )
        w[i] = ( uint32_t( block[i * 4] ) << 24 ) | ( uint32_t( block[i * 4 + 1] ) << 16 ) | ( uint32_t( block[i * 4 + 2] ) << 8 ) | block[i * 4 + 3];
    for ( int i = 16; i < 64; ++i )
    {
        uint32_t const s0 = Rotr( w[i - 15], 7 ) ^ Rotr( w[i - 15], 18 ) ^ ( w[i - 15] >> 3 );
        uint32_t const s1 = Rotr( w[i - 2], 17 ) ^ Rotr( w[i - 2], 19 ) ^ ( w[i - 2] >> 10 );
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3], e = state_[4], f = state_[5], g = state_[6], h = state_[7];
    for ( int i = 0; i < 64; ++i )
    {
        uint32_t const t1 = h + ( Rotr( e, 6 ) ^ Rotr( e, 11 ) ^ Rotr( e, 25 ) ) + ( ( e & f ) ^ ( ~e & g ) ) + sha256Round[i] + w[i];
        uint32_t const t2 = ( Rotr( a, 2 ) ^ Rotr( a, 13 ) ^ Rotr( a, 22 ) ) + ( ( a & b ) ^ ( a & c ) ^ ( b & c ) );
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    state_[0] += a; state_[1] += b; state_[2] += c; state_[3] += d;
    state_[4] += e; state_[5] += f; state_[6] += g; state_[7] += h;
}

void Sha256::Update( void const * data, size_t size )
{
    unsigned char const * bytes = static_cast< unsigned char const * >( data );
    total_ += size;
    while ( size > 0 )
    {
        if ( used_ == 0 && size >= 64 )
        {
            Block( bytes );
            bytes += 64;
            size -= 64;
            continue;
        }
        size_t const take = std::min( size, size_t( 64 ) - used_ );
        memcpy( buffer_ + used_, bytes, take );
        used_ += take;
        bytes += take;
        size -= take;
        if ( used_ == 64 )
        {
            Block( buffer_ );
            used_ = 0;
        }
    }
}

std::string Sha256::Hex()
{
    uint64_t const bits = total_ * 8;
    unsigned char const one = 0x80, zero = 0;
    Update( &one, 1 );
    while ( used_ != 56 )
        Update( &zero, 1 );
    unsigned char length[8];
    for ( int i = 0; i < 8; ++i )
        length[i] = static_cast< unsigned char >( bits >> ( 56 - i * 8 ) );
    Update( length, 8 );
    static char const digits[] = "0123456789abcdef";
    std::string out;
    for ( int i = 0; i < 8; ++i )
        for ( int shift = 28; shift >= 0; shift -= 4 )
            out += digits[( state_[i] >> shift ) & 15];
    return out;
}

std::string Sha256::Of( std::string const & data )
{
    Sha256 hash;
    hash.Update( data.data(), data.size() );
    return hash.Hex();
}

// ---- the signature ---------------------------------------------------------------------------

static bool Base64Decode( std::string const & text, std::string & out )
{
    out.clear();
    uint32_t bits = 0;
    int count = 0;
    size_t padding = 0;
    for ( char const c : text )
    {
        int value;
        if ( c >= 'A' && c <= 'Z' ) value = c - 'A';
        else if ( c >= 'a' && c <= 'z' ) value = c - 'a' + 26;
        else if ( c >= '0' && c <= '9' ) value = c - '0' + 52;
        else if ( c == '+' ) value = 62;
        else if ( c == '/' ) value = 63;
        else if ( c == '=' ) { ++padding; continue; }
        else return false;
        if ( padding > 0 )
            return false;
        bits = ( bits << 6 ) | uint32_t( value );
        if ( ++count == 4 )
        {
            out += char( bits >> 16 );
            out += char( bits >> 8 );
            out += char( bits );
            count = 0;
            bits = 0;
        }
    }
    if ( padding > 2 || ( count + int( padding ) ) % 4 != 0 )
        return false;
    if ( count == 3 )
    {
        out += char( bits >> 10 );
        out += char( bits >> 2 );
    }
    else if ( count == 2 )
        out += char( bits >> 4 );
    else if ( count != 0 )
        return false;
    return true;
}

std::string Key::IdHex() const
{
    static char const digits[] = "0123456789abcdef";
    std::string out;
    // as minisign prints it: most significant byte first
    for ( int i = 7; i >= 0; --i )
    {
        out += digits[id[i] >> 4];
        out += digits[id[i] & 15];
    }
    return out;
}

bool ParsePublicKey( std::string const & base64, Key & key )
{
    std::string raw;
    if ( !Base64Decode( base64, raw ) || raw.size() != 42 || raw[0] != 'E' || raw[1] != 'd' )
        return false;
    memcpy( key.id.data(), raw.data() + 2, 8 );
    memcpy( key.pub.data(), raw.data() + 10, 32 );
    return true;
}

std::vector< Key > BuiltInKeys()
{
    static char const * const lines[] = {
#include "gDesktopUpdateKeys.inc"
        nullptr
    };
    std::vector< Key > keys;
    for ( int i = 0; lines[i]; ++i )
    {
        Key key;
        if ( ParsePublicKey( lines[i], key ) )
            keys.push_back( key );
    }
    return keys;
}

static std::vector< std::string > SplitLines( std::string const & text )
{
    std::vector< std::string > lines;
    size_t at = 0;
    while ( at < text.size() )
    {
        size_t end = text.find( '\n', at );
        if ( end == std::string::npos )
            end = text.size();
        std::string line = text.substr( at, end - at );
        if ( !line.empty() && line.back() == '\r' )
            line.pop_back();
        lines.push_back( line );
        at = end + 1;
    }
    return lines;
}

Refusal VerifySignature( std::string const & message, std::string const & minisig, std::vector< Key > const & keys, int retiredBelow, int & used )
{
    used = -1;
    std::vector< std::string > const lines = SplitLines( minisig );
    static char const trustedPrefix[] = "trusted comment: ";
    size_t const prefixLength = sizeof( trustedPrefix ) - 1;
    if ( lines.size() < 4 || lines[0].compare( 0, 19, "untrusted comment: " ) != 0 || lines[2].compare( 0, prefixLength, trustedPrefix ) != 0 )
        return Refusal::BadSignature;
    std::string signature, global;
    if ( !Base64Decode( lines[1], signature ) || signature.size() != 74 || !Base64Decode( lines[3], global ) || global.size() != 64 )
        return Refusal::BadSignature;
    bool const prehashed = signature[0] == 'E' && signature[1] == 'D';
    bool const plain = signature[0] == 'E' && signature[1] == 'd';
    if ( !prehashed && !plain )
        return Refusal::BadSignature;

    int found = -1;
    for ( size_t i = 0; i < keys.size(); ++i )
        if ( !memcmp( keys[i].id.data(), signature.data() + 2, 8 ) )
            found = int( i );
    if ( found < 0 )
        return Refusal::UnknownKey;
    if ( found < retiredBelow )
        return Refusal::RetiredKey;
    Key const & key = keys[found];

    unsigned char const * const bytes = reinterpret_cast< unsigned char const * >( signature.data() ) + 10;
    bool good;
    if ( prehashed )
    {
        unsigned char hash[64];
        crypto_blake2b( hash, sizeof( hash ), reinterpret_cast< unsigned char const * >( message.data() ), message.size() );
        good = crypto_ed25519_check( bytes, key.pub.data(), hash, sizeof( hash ) ) == 0;
    }
    else
        good = crypto_ed25519_check( bytes, key.pub.data(), reinterpret_cast< unsigned char const * >( message.data() ), message.size() ) == 0;
    if ( !good )
        return Refusal::BadSignature;

    // the global signature covers the file's signature and the trusted comment
    std::string const signedAgain = signature.substr( 10 ) + lines[2].substr( prefixLength );
    if ( crypto_ed25519_check( reinterpret_cast< unsigned char const * >( global.data() ), key.pub.data(),
                               reinterpret_cast< unsigned char const * >( signedAgain.data() ), signedAgain.size() ) != 0 )
        return Refusal::BadSignature;
    used = found;
    return Refusal::None;
}

// ---- the manifest ----------------------------------------------------------------------------

static bool ValidUtf8( std::string const & text )
{
    size_t i = 0;
    while ( i < text.size() )
    {
        unsigned char const c = static_cast< unsigned char >( text[i] );
        int extra;
        if ( c < 0x80 ) extra = 0;
        else if ( c >= 0xc2 && c <= 0xdf ) extra = 1;
        else if ( c >= 0xe0 && c <= 0xef ) extra = 2;
        else if ( c >= 0xf0 && c <= 0xf4 ) extra = 3;
        else return false;
        // i is inside text, so with no continuation bytes this never refuses
        if ( i + size_t( extra ) >= text.size() )
            return false;
        for ( int k = 1; k <= extra; ++k )
            if ( ( static_cast< unsigned char >( text[i + size_t( k )] ) & 0xc0 ) != 0x80 )
                return false;
        i += size_t( extra ) + 1;
    }
    return true;
}

static std::string Lower( std::string text )
{
    for ( char & c : text )
        if ( c >= 'A' && c <= 'Z' )
            c = char( c - 'A' + 'a' );
    return text;
}

bool SafePath( std::string const & path )
{
    if ( path.empty() || path.size() > 200 || !ValidUtf8( path ) || path[0] == '/' )
        return false;
    size_t at = 0;
    while ( true )
    {
        size_t end = path.find( '/', at );
        if ( end == std::string::npos )
            end = path.size();
        std::string const part = path.substr( at, end - at );
        if ( part.empty() || part == "." || part == ".." || part.back() == '.' || part.back() == ' ' )
            return false;
        for ( char const c : part )
        {
            unsigned char const u = static_cast< unsigned char >( c );
            if ( u < 0x20 || u == 0x7f || strchr( "<>:\"\\|?*", c ) )
                return false;
        }
        // the names Windows keeps for its devices, with any extension
        std::string const stem = Lower( part.substr( 0, part.find( '.' ) ) );
        if ( stem == "con" || stem == "prn" || stem == "aux" || stem == "nul" )
            return false;
        if ( stem.size() == 4 && ( stem.compare( 0, 3, "com" ) == 0 || stem.compare( 0, 3, "lpt" ) == 0 ) && stem[3] >= '0' && stem[3] <= '9' )
            return false;
        if ( end == path.size() )
            return true;
        at = end + 1;
    }
}

bool SafeUrl( std::string const & url )
{
    if ( url.size() > 2000 )
        return false;
    for ( char const c : url )
        if ( static_cast< unsigned char >( c ) <= 0x20 || c == 0x7f )
            return false;
    if ( url.compare( 0, 8, "https://" ) == 0 )
        return url.size() > 8 && url[8] != '/';
    static char const local[] = "http://127.0.0.1";
    size_t const n = sizeof( local ) - 1;
    if ( url.compare( 0, n, local ) != 0 )
        return false;
    size_t at = n;
    if ( at < url.size() && url[at] == ':' )
    {
        ++at;
        size_t const digits = at;
        while ( at < url.size() && url[at] >= '0' && url[at] <= '9' )
            ++at;
        if ( at == digits )
            return false;
    }
    return at == url.size() || url[at] == '/';
}

bool ParseUtc( std::string const & text, time_t & out )
{
    // 2026-11-05T12:00:00Z
    static char const shape[] = "dddd-dd-ddTdd:dd:ddZ";
    if ( text.size() != sizeof( shape ) - 1 )
        return false;
    for ( size_t i = 0; i < text.size(); ++i )
    {
        if ( shape[i] == 'd' ? ( text[i] < '0' || text[i] > '9' ) : text[i] != shape[i] )
            return false;
    }
    int const y = atoi( text.substr( 0, 4 ).c_str() ), m = atoi( text.substr( 5, 2 ).c_str() ), d = atoi( text.substr( 8, 2 ).c_str() );
    int const hh = atoi( text.substr( 11, 2 ).c_str() ), mm = atoi( text.substr( 14, 2 ).c_str() ), ss = atoi( text.substr( 17, 2 ).c_str() );
    if ( y < 2000 || m < 1 || m > 12 || d < 1 || d > 31 || hh > 23 || mm > 59 || ss > 60 )
        return false;
    // days from the civil date (no timegm on every system)
    int const shifted = m <= 2 ? y - 1 : y;
    int const era = shifted / 400;
    int const yearOfEra = shifted - era * 400;
    int const dayOfYear = ( 153 * ( m + ( m > 2 ? -3 : 9 ) ) + 2 ) / 5 + d - 1;
    int const dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
    long long const days = (long long)era * 146097 + dayOfEra - 719468;
    out = time_t( days * 86400 + hh * 3600 + mm * 60 + ss );
    return true;
}

static bool IsSha256( std::string const & text )
{
    if ( text.size() != 64 )
        return false;
    for ( char const c : text )
        if ( !( ( c >= '0' && c <= '9' ) || ( c >= 'a' && c <= 'f' ) ) )
            return false;
    return true;
}

// one of the manifest's numbers: an integer from 0 up, within limit
static bool GetSize( nlohmann::json const & object, char const * name, uint64_t limit, uint64_t & out )
{
    auto const it = object.find( name );
    if ( it == object.end() || !it->is_number_unsigned() )
        return false;
    out = it->get< uint64_t >();
    return out <= limit;
}

static bool GetString( nlohmann::json const & object, char const * name, std::string & out )
{
    auto const it = object.find( name );
    if ( it == object.end() || !it->is_string() )
        return false;
    out = it->get< std::string >();
    return true;
}

Refusal ParseManifest( std::string const & json, Manifest & manifest )
{
    manifest = Manifest();
    nlohmann::json const root = nlohmann::json::parse( json, nullptr, false );
    if ( root.is_discarded() || !root.is_object() )
        return Refusal::Malformed;

    auto const format = root.find( "format" );
    if ( format == root.end() || !format->is_number_integer() || format->get< int >() != 1 )
        return Refusal::Malformed;
    std::string text;
    if ( !GetString( root, "product", text ) )
        return Refusal::Malformed;
    if ( text != "retrocycles-desktop" )
        return Refusal::WrongProduct;
    if ( !GetString( root, "release", text ) || ( manifest.release = gUpdParseRelease( text.c_str() ) ) <= 0 )
        return Refusal::Malformed;
    if ( !GetString( root, "channel", manifest.channel ) || ( manifest.channel != "stable" && manifest.channel != "test" ) )
        return Refusal::Malformed;
    if ( !GetString( root, "issued", text ) || !ParseUtc( text, manifest.issued ) )
        return Refusal::Malformed;
    if ( !GetString( root, "expires", text ) || !ParseUtc( text, manifest.expires ) )
        return Refusal::Malformed;

    auto const packages = root.find( "packages" );
    if ( packages == root.end() || !packages->is_object() )
        return Refusal::Malformed;
    for ( auto const & item : packages->items() )
    {
        Package package;
        nlohmann::json const & value = item.value();
        if ( !value.is_object() )
            return Refusal::Malformed;
        if ( !GetString( value, "url", package.url ) || !GetString( value, "sha256", package.sha256 ) || !GetString( value, "prefix", package.prefix ) || !IsSha256( package.sha256 ) )
            return Refusal::Malformed;
        if ( !SafeUrl( package.url ) )
            return Refusal::BadUrl;
        if ( package.prefix.empty() || package.prefix.back() != '/' || !SafePath( package.prefix.substr( 0, package.prefix.size() - 1 ) ) )
            return Refusal::BadPath;
        if ( !value.contains( "size" ) || !value["size"].is_number_unsigned() )
            return Refusal::Malformed;
        if ( !GetSize( value, "size", MaxPackageBytes, package.size ) )
            return Refusal::TooLarge;
        auto const files = value.find( "files" );
        if ( files == value.end() || !files->is_array() || files->empty() )
            return Refusal::Malformed;
        if ( files->size() > MaxFiles )
            return Refusal::TooLarge;
        std::set< std::string > seen;
        uint64_t total = 0;
        for ( nlohmann::json const & f : *files )
        {
            FileEntry file;
            if ( !f.is_object() || !GetString( f, "path", file.path ) || !GetString( f, "sha256", file.sha256 ) || !IsSha256( file.sha256 ) )
                return Refusal::Malformed;
            if ( !SafePath( file.path ) )
                return Refusal::BadPath;
            // two names one file on Windows
            if ( !seen.insert( Lower( file.path ) ).second )
                return Refusal::BadPath;
            if ( !f.contains( "size" ) || !f["size"].is_number_unsigned() )
                return Refusal::Malformed;
            if ( !GetSize( f, "size", MaxPackageBytes * 4, file.size ) )
                return Refusal::TooLarge;
            total += file.size;
            if ( total > MaxPackageBytes * 4 )
                return Refusal::TooLarge;
            auto const exec = f.find( "exec" );
            if ( exec != f.end() )
            {
                if ( !exec->is_boolean() )
                    return Refusal::Malformed;
                file.exec = exec->get< bool >();
            }
            package.files.push_back( file );
        }
        manifest.packages[item.key()] = package;
    }
    return Refusal::None;
}

CheckResult Check( CheckInput const & in )
{
    CheckResult out;
    if ( in.keys.empty() )
    {
        out.refusal = Refusal::NoKeys;
        return out;
    }
    if ( in.manifest.size() > MaxManifestBytes || in.signature.size() > MaxSignatureBytes )
    {
        out.refusal = Refusal::TooLarge;
        return out;
    }
    // keys before the newest one seen in use are retired
    int retiredBelow = 0;
    for ( size_t i = 0; i < in.keys.size(); ++i )
        if ( in.keys[i].IdHex() == in.keySeen )
            retiredBelow = int( i );
    int used = -1;
    out.refusal = VerifySignature( in.manifest, in.signature, in.keys, retiredBelow, used );
    if ( out.refusal != Refusal::None )
        return out;
    out.keyUsed = in.keys[used].IdHex();

    // only signed bytes get this far
    out.refusal = ParseManifest( in.manifest, out.manifest );
    if ( out.refusal != Refusal::None )
        return out;
    if ( out.manifest.channel != in.channel )
        out.refusal = Refusal::WrongChannel;
    else if ( out.manifest.release < std::max( in.installed, in.highest ) )
        out.refusal = Refusal::Rollback;
    else if ( in.now > out.manifest.expires )
        out.refusal = Refusal::Expired;
    else if ( out.manifest.release > in.installed && out.manifest.packages.find( in.package ) == out.manifest.packages.end() )
        out.refusal = Refusal::NoPackage;
    return out;
}

// ---- the download ------------------------------------------------------------------------------

Refusal FetchText( Fetch const & fetch, std::string const & url, size_t limit, std::string & out )
{
    out.clear();
    bool over = false;
    bool const done = fetch( url, [&]( char const * data, size_t size )
    {
        if ( out.size() + size > limit )
        {
            over = true;
            return false;
        }
        out.append( data, size );
        return true;
    } );
    if ( over )
        return Refusal::TooLarge;
    return done ? Refusal::None : Refusal::Network;
}

Refusal DownloadPackage( Fetch const & fetch, Package const & package, std::string const & path, std::atomic< bool > const * abort )
{
    fs::path const file = fs::u8path( path );
    Refusal result = Refusal::None;
    {
        std::ofstream out( file, std::ios::binary | std::ios::trunc );
        if ( !out )
            return Refusal::Disk;
        Sha256 hash;
        uint64_t got = 0;
        bool over = false, aborted = false, diskFailed = false;
        bool const done = fetch( package.url, [&]( char const * data, size_t size )
        {
            if ( abort && abort->load() )
            {
                aborted = true;
                return false;
            }
            if ( got + size > package.size )
            {
                over = true;
                return false;
            }
            out.write( data, std::streamsize( size ) );
            if ( !out )
            {
                diskFailed = true;
                return false;
            }
            hash.Update( data, size );
            got += size;
            return true;
        } );
        out.close();
        if ( aborted ) result = Refusal::Aborted;
        else if ( over ) result = Refusal::Oversized;
        else if ( diskFailed || !out ) result = Refusal::Disk;
        else if ( !done ) result = got > 0 ? Refusal::Truncated : Refusal::Network;
        else if ( got != package.size ) result = Refusal::Truncated;
        else if ( hash.Hex() != package.sha256 ) result = Refusal::WrongHash;
    }
    if ( result != Refusal::None )
    {
        std::error_code ignored;
        fs::remove( file, ignored );
    }
    return result;
}

// ---- the zip -----------------------------------------------------------------------------------

static uint32_t Read16( unsigned char const * p )
{
    return uint32_t( p[0] ) | ( uint32_t( p[1] ) << 8 );
}

static uint32_t Read32( unsigned char const * p )
{
    return uint32_t( p[0] ) | ( uint32_t( p[1] ) << 8 ) | ( uint32_t( p[2] ) << 16 ) | ( uint32_t( p[3] ) << 24 );
}

namespace
{
struct ZipEntry
{
    uint32_t method = 0, compressed = 0, size = 0, offset = 0;
};
}

// the central directory: names to where their data is
static Refusal ReadZipDirectory( std::ifstream & in, uint64_t fileSize, std::map< std::string, ZipEntry > & entries, uint64_t & directoryAt )
{
    size_t const tail = size_t( std::min< uint64_t >( fileSize, 22 + 65535 ) );
    if ( tail < 22 )
        return Refusal::NotAZip;
    std::vector< unsigned char > buffer( tail );
    in.seekg( std::streamoff( fileSize - tail ) );
    if ( !in.read( reinterpret_cast< char * >( buffer.data() ), std::streamsize( tail ) ) )
        return Refusal::NotAZip;
    // the end record is the last thing in the file, followed only by its comment
    size_t end = 0;
    bool found = false;
    for ( size_t at = tail - 22 + 1; at-- > 0 && !found; )
    {
        if ( Read32( &buffer[at] ) == 0x06054b50 && at + 22 + Read16( &buffer[at + 20] ) == tail )
        {
            end = at;
            found = true;
        }
    }
    if ( !found )
        return Refusal::NotAZip;
    uint32_t const count = Read16( &buffer[end + 10] );
    uint32_t const directorySize = Read32( &buffer[end + 12] );
    uint32_t const directoryOffset = Read32( &buffer[end + 16] );
    // no zip64: the packages are far below its limits, so its markers are a package this client did not get from our script
    if ( directoryOffset == 0xffffffffu || count == 0xffffu || uint64_t( directoryOffset ) + directorySize > fileSize )
        return Refusal::NotAZip;
    directoryAt = directoryOffset;

    std::vector< unsigned char > directory( directorySize );
    in.seekg( std::streamoff( directoryOffset ) );
    if ( directorySize > 0 && !in.read( reinterpret_cast< char * >( directory.data() ), std::streamsize( directorySize ) ) )
        return Refusal::NotAZip;
    size_t at = 0;
    for ( uint32_t i = 0; i < count; ++i )
    {
        if ( at + 46 > directory.size() || Read32( &directory[at] ) != 0x02014b50 )
            return Refusal::NotAZip;
        uint32_t const nameLength = Read16( &directory[at + 28] ), extra = Read16( &directory[at + 30] ), comment = Read16( &directory[at + 32] );
        if ( at + 46 + nameLength + extra + comment > directory.size() )
            return Refusal::NotAZip;
        ZipEntry entry;
        entry.method = Read16( &directory[at + 10] );
        entry.compressed = Read32( &directory[at + 20] );
        entry.size = Read32( &directory[at + 24] );
        entry.offset = Read32( &directory[at + 42] );
        std::string const name( reinterpret_cast< char const * >( &directory[at + 46] ), nameLength );
        // one name, one file
        if ( !entries.insert( std::make_pair( name, entry ) ).second )
            return Refusal::NotAZip;
        at += 46 + nameLength + extra + comment;
    }
    return Refusal::None;
}

namespace
{
// a file written for the update: close() puts its data on the disk (gDesktopUpdateDisk.h) before anything names it
struct OutFile
{
    FILE * file;
    bool failed = false;
    explicit OutFile( fs::path const & path )
#ifdef _WIN32
        : file( _wfopen( path.c_str(), L"wb" ) )
#else
        : file( fopen( path.c_str(), "wb" ) )
#endif
    {
    }
    ~OutFile()
    {
        if ( file )
            fclose( file );
    }
    OutFile( OutFile const & ) = delete;
    OutFile & operator=( OutFile const & ) = delete;
    void write( char const * data, std::streamsize size )
    {
        if ( !file || fwrite( data, 1, size_t( size ), file ) != size_t( size ) )
            failed = true;
    }
    void close()
    {
        if ( !file )
            return;
        if ( !gUpdSyncOpen( file ) )
            failed = true;
        if ( fclose( file ) != 0 )
            failed = true;
        file = nullptr;
    }
    bool operator!() const
    {
        return failed;
    }
};
}

// text to path through a temporary file of this process and this call: on the disk before the rename, and the folder's names after it
static bool WriteDurable( fs::path const & path, std::string const & text )
{
    static std::atomic< unsigned > counter( 0 );
    fs::path const folder = path.parent_path();
    std::error_code error;
    fs::create_directories( folder, error );
    fs::path const temporary = folder / ( path.filename().u8string() + "." + std::to_string( gUpdProcessId() ) + "-" + std::to_string( ++counter ) + ".tmp" );
    bool good;
    {
        OutFile out( temporary );
        if ( !out.file )
            return false;
        out.write( text.data(), std::streamsize( text.size() ) );
        out.close();
        good = !!out;
    }
    if ( good )
    {
        fs::rename( temporary, path, error );
        good = !error;
    }
    if ( !good )
    {
        fs::remove( temporary, error );
        return false;
    }
    gUpdSyncFolder( folder.c_str() );
    return true;
}

// the names of every folder of a staged release to the disk (the files are there already: OutFile)
static void SyncFolders( fs::path const & base )
{
    std::error_code error;
    for ( fs::recursive_directory_iterator it( base, error ), end; !error && it != end; it.increment( error ) )
        if ( it->is_directory( error ) && !it->is_symlink( error ) )
            gUpdSyncFolder( it->path().c_str() );
    gUpdSyncFolder( base.c_str() );
}

// one file out of the zip into target: never more than the manifest says, and then its hash
static Refusal UnpackFile( std::ifstream & in, ZipEntry const & entry, FileEntry const & file, uint64_t directoryAt, fs::path const & target, std::atomic< bool > const * abort )
{
    unsigned char local[30];
    in.clear();
    in.seekg( std::streamoff( entry.offset ) );
    if ( !in.read( reinterpret_cast< char * >( local ), sizeof( local ) ) || Read32( local ) != 0x04034b50 )
        return Refusal::NotAZip;
    uint64_t const dataAt = uint64_t( entry.offset ) + 30 + Read16( local + 26 ) + Read16( local + 28 );
    if ( dataAt + entry.compressed > directoryAt )
        return Refusal::NotAZip;
    if ( entry.size != file.size )
        return Refusal::WrongFileHash;
    if ( entry.method != 0 && entry.method != 8 )
        return Refusal::NotAZip;
    in.seekg( std::streamoff( dataAt ) );

    std::error_code error;
    fs::create_directories( target.parent_path(), error );
    if ( error )
        return Refusal::Disk;
    OutFile out( target );
    if ( !out.file )
        return Refusal::Disk;

    z_stream stream;
    memset( &stream, 0, sizeof( stream ) );
    if ( entry.method == 8 && inflateInit2( &stream, -15 ) != Z_OK )
        return Refusal::NotAZip;
    struct Done
    {
        z_stream & s; bool on;
        ~Done() { if ( on ) inflateEnd( &s ); }
    } done{ stream, entry.method == 8 };

    Sha256 hash;
    uint64_t left = entry.compressed, written = 0;
    std::vector< char > input( 65536 ), output( 65536 );
    bool finished = false;
    while ( !finished )
    {
        if ( abort && abort->load() )
            return Refusal::Aborted;
        size_t const take = size_t( std::min< uint64_t >( left, input.size() ) );
        if ( take > 0 && !in.read( input.data(), std::streamsize( take ) ) )
            return Refusal::NotAZip;
        left -= take;
        if ( entry.method == 0 )
        {
            written += take;
            if ( written > file.size )
                return Refusal::WrongFileHash;
            out.write( input.data(), std::streamsize( take ) );
            hash.Update( input.data(), take );
            finished = left == 0;
        }
        else
        {
            stream.next_in = reinterpret_cast< Bytef * >( input.data() );
            stream.avail_in = uInt( take );
            do
            {
                stream.next_out = reinterpret_cast< Bytef * >( output.data() );
                stream.avail_out = uInt( output.size() );
                int const code = inflate( &stream, Z_NO_FLUSH );
                if ( code != Z_OK && code != Z_STREAM_END && code != Z_BUF_ERROR )
                    return Refusal::NotAZip;
                size_t const have = output.size() - stream.avail_out;
                written += have;
                // the zip's own numbers mean nothing: a small entry can inflate without end
                if ( written > file.size )
                    return Refusal::WrongFileHash;
                out.write( output.data(), std::streamsize( have ) );
                hash.Update( output.data(), have );
                if ( code == Z_STREAM_END )
                {
                    finished = true;
                    break;
                }
                if ( code == Z_BUF_ERROR && take == 0 )
                    return Refusal::NotAZip;
            }
            while ( stream.avail_out == 0 );
            if ( left == 0 && !finished && stream.avail_in == 0 && stream.avail_out != 0 )
                return Refusal::NotAZip;
        }
        if ( !out )
            return Refusal::Disk;
    }
    // on the disk now: state.txt names the release only later, and a power cut must not leave a file of zeros that the launcher swaps in
    out.close();
    if ( !out )
        return Refusal::Disk;
    if ( written != file.size || hash.Hex() != file.sha256 )
        return Refusal::WrongFileHash;
    if ( file.exec )
    {
        fs::permissions( target, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, error );
        if ( error )
            return Refusal::Disk;
    }
    return Refusal::None;
}

Refusal Unpack( std::string const & zipPath, Package const & package, std::string const & folder, std::atomic< bool > const * abort )
{
    try
    {
        std::error_code error;
        fs::path const zip = fs::u8path( zipPath ), base = fs::u8path( folder );
        uint64_t const size = fs::file_size( zip, error );
        if ( error )
            return Refusal::NotAZip;
        std::ifstream in( zip, std::ios::binary );
        if ( !in )
            return Refusal::NotAZip;

        std::map< std::string, ZipEntry > entries;
        uint64_t directoryAt = 0;
        Refusal refusal = ReadZipDirectory( in, size, entries, directoryAt );
        if ( refusal != Refusal::None )
            return refusal;

        std::set< std::string > listed;
        for ( FileEntry const & file : package.files )
            listed.insert( package.prefix + file.path );
        for ( auto const & item : entries )
        {
            std::string const & name = item.first;
            if ( name.compare( 0, package.prefix.size(), package.prefix ) != 0 )
                continue;
            // folders have no data and are not listed
            if ( name.back() == '/' && item.second.size == 0 )
                continue;
            if ( listed.find( name ) == listed.end() )
                return Refusal::ExtraFile;
        }
        for ( FileEntry const & file : package.files )
            if ( entries.find( package.prefix + file.path ) == entries.end() )
                return Refusal::MissingFile;

        fs::remove_all( base, error );
        fs::create_directories( base, error );
        if ( error )
            return Refusal::Disk;
        for ( FileEntry const & file : package.files )
        {
            refusal = UnpackFile( in, entries[package.prefix + file.path], file, directoryAt, base / fs::u8path( file.path ), abort );
            if ( refusal != Refusal::None )
            {
                fs::remove_all( base, error );
                return refusal;
            }
        }
        SyncFolders( base );
        return Refusal::None;
    }
    catch ( std::exception const & )
    {
        return Refusal::Disk;
    }
}

// ---- the install -------------------------------------------------------------------------------

static std::string ReadSmallFile( fs::path const & path )
{
    std::ifstream in( path, std::ios::binary );
    std::string out;
    if ( !in )
        return out;
    char buffer[4096];
    while ( in.read( buffer, sizeof( buffer ) ), in.gcount() > 0 )
    {
        out.append( buffer, size_t( in.gcount() ) );
        if ( out.size() > 64 * 1024 )
            break;
    }
    return out;
}

std::string StateFile::Path( std::string const & root )
{
    return ( fs::u8path( root ) / "update" / "state.txt" ).u8string();
}

std::string StateFile::Read( std::string const & root )
{
    return ReadSmallFile( fs::u8path( root ) / "update" / "state.txt" );
}

bool StateFile::Write( std::string const & root, std::string const & text )
{
    return WriteDurable( fs::u8path( root ) / "update" / "state.txt", text );
}

static void LoadState( std::string const & root, gUpdState & state )
{
    gUpdStateParse( StateFile::Read( root ).c_str(), &state );
}

bool StateFile::Change( std::string const & root, std::function< bool( gUpdState & ) > const & change )
{
    // the game's threads one at a time, then the launcher's lock (gDesktopUpdateDisk.h)
    static std::mutex mutex;
    std::lock_guard< std::mutex > hold( mutex );
    fs::path const folder = fs::u8path( root ) / "update";
    std::error_code error;
    fs::create_directories( folder, error );
    gUpdLock const lock = gUpdStateLock( folder.c_str(), 10000 );
    gUpdState state;
    LoadState( root, state );
    bool good = true;
    if ( change( state ) )
    {
        char text[2048];
        good = gUpdStateFormat( &state, text, sizeof( text ) ) >= 0 && Write( root, text );
    }
    gUpdStateUnlock( lock );
    return good;
}

std::string FileListPath( std::string const & root )
{
    return ( fs::u8path( root ) / "update" / GUPD_FILE_LIST ).u8string();
}

std::string FormatFileList( int release, Package const & package )
{
    std::string out = "desktop." + std::to_string( release ) + "\n";
    for ( FileEntry const & file : package.files )
        out += file.sha256 + " " + std::to_string( file.size ) + " " + file.path + "\n";
    return out;
}

// the list names this release: the staged folder may be counted on
static bool FileListNames( std::string const & root, int release )
{
    std::ifstream in( fs::u8path( FileListPath( root ) ), std::ios::binary );
    std::string first;
    std::getline( in, first );
    if ( !first.empty() && first.back() == '\r' )
        first.pop_back();
    return in && first == "desktop." + std::to_string( release );
}

bool ReadInstalled( std::string const & root, int & release, std::string & package )
{
    char id[64];
    std::string const text = ReadSmallFile( fs::u8path( root ) / "app" / "release.txt" );
    release = gUpdParseReleaseFile( text.c_str(), id, sizeof( id ) );
    package = id;
    return release > 0;
}

static std::string VersionFolderName( int release )
{
    return "desktop." + std::to_string( release );
}

Result CheckAndStage( Install const & install, Fetch const & fetch )
{
    Result result;
    auto refused = [&result]( Refusal refusal )
    {
        result.outcome = Outcome::Refused;
        result.refusal = refusal;
        return result;
    };

    try
    {
        if ( install.keys.empty() )
            return refused( Refusal::NoKeys );

        std::string const base = install.baseUrl + "/" + install.channel + ".json";
        CheckInput check;
        Refusal refusal = FetchText( fetch, base, MaxManifestBytes, check.manifest );
        if ( refusal == Refusal::None )
            refusal = FetchText( fetch, base + ".minisig", MaxSignatureBytes, check.signature );
        if ( refusal != Refusal::None )
            return refused( refusal );

        gUpdState state;
        LoadState( install.root, state );
        // the release that runs has not said yet that it starts: the launcher decides about it first
        if ( state.trying > 0 )
            return result;
        check.keys = install.keys;
        check.keySeen = state.key;
        check.channel = install.channel;
        check.package = install.package;
        check.installed = install.installed;
        check.highest = state.highest;
        check.now = install.now;
        CheckResult const checked = Check( check );
        if ( checked.refusal != Refusal::None )
            return refused( checked.refusal );

        Manifest const & manifest = checked.manifest;
        result.release = manifest.release;

        // what a verified manifest teaches stays, whatever happens to its package
        if ( !StateFile::Change( install.root, [&]( gUpdState & now )
            {
                now.highest = std::max( now.highest, manifest.release );
                strncpy( now.key, checked.keyUsed.c_str(), GUPD_KEY_CHARS );
                now.key[GUPD_KEY_CHARS] = 0;
                state = now;
                return true;
            } ) )
            return refused( Refusal::Disk );

        if ( manifest.release <= install.installed || gUpdStateIsBad( &state, manifest.release ) )
            return result;

        fs::path const root = fs::u8path( install.root );
        fs::path const versions = root / "versions";
        fs::path const target = versions / VersionFolderName( manifest.release );
        std::error_code error;
        // staged before, and its list is there for the launcher's check
        if ( state.pending == manifest.release && fs::is_directory( target, error ) && FileListNames( install.root, manifest.release ) )
        {
            result.outcome = Outcome::Ready;
            return result;
        }

        Package const & package = manifest.packages.find( install.package )->second;
        fs::create_directories( versions, error );
        fs::create_directories( root / "update", error );
        if ( error )
            return refused( Refusal::Disk );

        std::string const download = ( root / "update" / "download.part" ).u8string();
        if ( install.onDownload )
            install.onDownload( manifest.release, package.size );
        refusal = DownloadPackage( fetch, package, download, install.abort );
        if ( refusal != Refusal::None )
            return refused( refusal );

        fs::path const staging = versions / ( ".staging-" + std::to_string( manifest.release ) );
        refusal = Unpack( download, package, staging.u8string(), install.abort );
        fs::remove( fs::u8path( download ), error );
        if ( refusal != Refusal::None )
            return refused( refusal );

        // the package says itself which one it is: a signed package of another release or kind must not land here
        char id[64];
        std::string const named = ReadSmallFile( staging / "release.txt" );
        if ( gUpdParseReleaseFile( named.c_str(), id, sizeof( id ) ) != manifest.release || install.package != id )
        {
            fs::remove_all( staging, error );
            return refused( Refusal::WrongRelease );
        }

        fs::remove_all( target, error );
        error.clear();
        fs::rename( staging, target, error );
        if ( error )
        {
            fs::remove_all( staging, error );
            return refused( Refusal::Disk );
        }
        gUpdSyncFolder( versions.c_str() );

        // on the disk in this order: the files, the list of the files that the launcher checks before the swap, then "pending"
        if ( !WriteDurable( fs::u8path( FileListPath( install.root ) ), FormatFileList( manifest.release, package ) ) )
            return refused( Refusal::Disk );
        int overtaken = 0;
        if ( !StateFile::Change( install.root, [&]( gUpdState & now )
            {
                // a pending release this one overtakes
                if ( now.pending > 0 && now.pending != manifest.release && now.pending != now.previous )
                    overtaken = now.pending;
                now.pending = manifest.release;
                return true;
            } ) )
            return refused( Refusal::Disk );
        if ( overtaken > 0 )
            fs::remove_all( versions / VersionFolderName( overtaken ), error );

        result.outcome = Outcome::Ready;
        return result;
    }
    catch ( std::exception const & )
    {
        return refused( Refusal::Disk );
    }
}

bool TooOldReason( std::string const & reason )
{
    // colour codes (0xRRGGBB) out, lower case: the room may colour or capitalise its text
    std::string plain;
    for ( size_t i = 0; i < reason.size(); ++i )
    {
        if ( reason[i] == '0' && i + 8 <= reason.size() && ( reason[i + 1] == 'x' || reason[i + 1] == 'X' ) )
        {
            bool hex = true;
            for ( size_t j = i + 2; j < i + 8; ++j )
                hex = hex && std::isxdigit( static_cast< unsigned char >( reason[j] ) );
            if ( hex )
            {
                i += 7;
                continue;
            }
        }
        plain += static_cast< char >( std::tolower( static_cast< unsigned char >( reason[i] ) ) );
    }
    // the client's own words, and the version gate's reason in an official build's refusal text
    return plain.find( "needs the newest retrocycles release" ) != std::string::npos || plain.find( "release older than this room admits" ) != std::string::npos;
}

} // namespace gDesktopUpdate

// ---- the check at the start, and the way back into a room ----------------------------------------------

namespace gDesktopUpdate
{

std::string StartSettingsPath( std::string const & root )
{
    return ( fs::u8path( root ) / "update" / "settings.txt" ).u8string();
}

bool ParseStartSettings( std::string const & text, int & channel )
{
    if ( text.size() > 256 )
        return false;
    std::istringstream in( text );
    std::string line;
    bool haveChannel = false;
    int readChannel = 0;
    while ( std::getline( in, line ) )
    {
        if ( !line.empty() && line.back() == '\r' )
            line.pop_back();
        // the file of an earlier test build: accepted, and it changes nothing
        if ( line == "on 0" || line == "on 1" )
            continue;
        if ( line == "channel 0" || line == "channel 1" )
        {
            readChannel = line[8] - '0';
            haveChannel = true;
        }
        else if ( !line.empty() )
            return false;
    }
    if ( !haveChannel )
        return false;
    channel = readChannel;
    return true;
}

std::string FormatStartSettings( int channel )
{
    return std::string( "channel " ) + ( channel == 1 ? "1" : "0" ) + "\n";
}

static bool AllOf( std::string const & text, char const * allowed )
{
    for ( char c : text )
        if ( !( ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' ) || ( c != 0 && strchr( allowed, c ) ) ) )
            return false;
    return true;
}

bool ValidRejoinAddress( std::string const & target )
{
    size_t const colon = target.rfind( ':' );
    if ( colon == std::string::npos || colon == 0 || colon + 1 >= target.size() || target.size() - colon - 1 > 5 )
        return false;
    std::string const host = target.substr( 0, colon ), port = target.substr( colon + 1 );
    for ( char c : port )
        if ( c < '0' || c > '9' )
            return false;
    long const number = strtol( port.c_str(), nullptr, 10 );
    if ( port[0] == '0' || number < 1 || number > 65535 )
        return false;
    if ( host.front() == '[' )
    {
        // IPv6 in brackets: hex digits and colons only
        if ( host.size() < 4 || host.size() > 41 || host.back() != ']' )
            return false;
        for ( size_t i = 1; i + 1 < host.size(); ++i )
        {
            char const c = host[i];
            if ( !( ( c >= '0' && c <= '9' ) || ( c >= 'a' && c <= 'f' ) || ( c >= 'A' && c <= 'F' ) || c == ':' ) )
                return false;
        }
        return true;
    }
    return host.size() <= 253 && host.front() != '-' && host.front() != '.' && AllOf( host, ".-" );
}

bool ValidRejoinRoom( std::string const & target )
{
    return !target.empty() && target.size() <= 64 && AllOf( target, "-_" );
}

bool ValidRejoinMatch( std::string const & target )
{
    size_t const first = target.find( '/' );
    size_t const second = first == std::string::npos ? std::string::npos : target.find( '/', first + 1 );
    if ( second == std::string::npos )
        return false;
    std::string const room = target.substr( second + 1 );
    return ValidRejoinRoom( target.substr( 0, first ) ) && ValidRejoinRoom( target.substr( first + 1, second - first - 1 ) ) &&
           ( room == "active" || room == "main" || room == "backup" );
}

bool ValidRejoin( Rejoin const & rejoin )
{
    if ( rejoin.release <= 0 || rejoin.release > 999999999 || rejoin.written <= 0 )
        return false;
    if ( rejoin.kind == "udp" )
        return ValidRejoinAddress( rejoin.target );
    if ( rejoin.kind == "room" )
        return ValidRejoinRoom( rejoin.target );
    if ( rejoin.kind == "match" )
        return ValidRejoinMatch( rejoin.target );
    return false;
}

std::string FormatRejoin( Rejoin const & rejoin )
{
    if ( !ValidRejoin( rejoin ) )
        return std::string();
    return "rejoin 1\nrelease " + std::to_string( rejoin.release ) + "\nwritten " + std::to_string( rejoin.written ) + "\n" + rejoin.kind + " " +
           rejoin.target + "\n";
}

static bool PositiveNumber( std::string const & text, long long max, long long & out )
{
    if ( text.empty() || text.size() > 12 || text[0] == '0' )
        return false;
    for ( char c : text )
        if ( c < '0' || c > '9' )
            return false;
    out = strtoll( text.c_str(), nullptr, 10 );
    return out > 0 && out <= max;
}

bool ParseRejoin( std::string const & text, Rejoin & rejoin )
{
    if ( text.size() > 512 )
        return false;
    std::vector< std::string > lines;
    size_t start = 0;
    while ( start < text.size() )
    {
        size_t const end = text.find( '\n', start );
        if ( end == std::string::npos )
            return false; // every line ends with a newline
        lines.push_back( text.substr( start, end - start ) );
        start = end + 1;
    }
    if ( lines.size() != 4 || lines[0] != "rejoin 1" )
        return false;
    Rejoin out;
    long long release = 0;
    if ( lines[1].compare( 0, 8, "release " ) != 0 || !PositiveNumber( lines[1].substr( 8 ), 999999999, release ) )
        return false;
    if ( lines[2].compare( 0, 8, "written " ) != 0 || !PositiveNumber( lines[2].substr( 8 ), 99999999999LL, out.written ) )
        return false;
    size_t const space = lines[3].find( ' ' );
    if ( space == std::string::npos )
        return false;
    out.release = int( release );
    out.kind = lines[3].substr( 0, space );
    out.target = lines[3].substr( space + 1 );
    if ( !ValidRejoin( out ) )
        return false;
    rejoin = out;
    return true;
}

std::string RejoinPath( std::string const & root )
{
    return ( fs::u8path( root ) / "update" / "rejoin.txt" ).u8string();
}

bool WriteRejoin( std::string const & root, Rejoin const & rejoin )
{
    std::string const text = FormatRejoin( rejoin );
    if ( text.empty() )
        return false;
    fs::path const path = fs::u8path( RejoinPath( root ) );
    fs::path const temp = path.parent_path() / "rejoin.tmp";
    std::error_code error;
    fs::create_directories( path.parent_path(), error );
    {
        std::ofstream out( temp, std::ios::binary | std::ios::trunc );
        out << text;
        if ( !out )
            return false;
    }
    fs::rename( temp, path, error );
    return !error;
}

bool TakeRejoin( std::string const & root, int installed, long long now, Rejoin & rejoin, std::string & why )
{
    why.clear();
    fs::path const path = fs::u8path( RejoinPath( root ) );
    std::error_code error;
    if ( !fs::exists( path, error ) )
        return false;
    std::string text;
    {
        std::ifstream in( path, std::ios::binary );
        char buffer[513];
        in.read( buffer, sizeof( buffer ) );
        text.assign( buffer, size_t( in.gcount() ) );
    }
    // used once: it is gone before anything else happens
    fs::remove( path, error );
    if ( fs::exists( path, error ) )
    {
        why = "rejoin: the file cannot be removed, not used";
        return false;
    }
    Rejoin read;
    if ( !ParseRejoin( text, read ) )
    {
        why = "rejoin: malformed, not used";
        return false;
    }
    if ( read.release != installed )
    {
        why = "rejoin: for desktop." + std::to_string( read.release ) + ", this is desktop." + std::to_string( installed ) + ", not used";
        return false;
    }
    if ( read.written > now + 60 || now - read.written > RejoinMaxAge )
    {
        why = "rejoin: too old, not used";
        return false;
    }
    rejoin = read;
    why = "rejoin: " + read.kind + " " + read.target;
    return true;
}

} // namespace gDesktopUpdate
