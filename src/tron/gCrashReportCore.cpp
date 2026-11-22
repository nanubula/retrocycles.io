// See gCrashReportCore.h.

#include "gCrashReportCore.h"

#include "thirdparty/nlohmann/json.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;

// ---- writing: nothing here allocates or calls a library function ---------------------------------------------------

namespace
{
struct Out
{
    char * at;
    size_t left;
    bool ok;

    void Char( char c )
    {
        if ( left <= 1 )
        {
            ok = false;
            return;
        }
        *at++ = c;
        --left;
    }
    void Text( char const * text )
    {
        while ( text && *text )
            Char( *text++ );
    }
    void Decimal( uint64_t value )
    {
        char digits[24];
        int n = 0;
        do
        {
            digits[ n++ ] = char( '0' + value % 10 );
            value /= 10;
        } while ( value && n < 24 );
        while ( n > 0 )
            Char( digits[ --n ] );
    }
    void Hex( uint64_t value )
    {
        static char const hex[] = "0123456789abcdef";
        char digits[20];
        int n = 0;
        do
        {
            digits[ n++ ] = hex[ value & 15 ];
            value >>= 4;
        } while ( value && n < 20 );
        Text( "0x" );
        while ( n > 0 )
            Char( digits[ --n ] );
    }
    void Line( char const * key, char const * value )
    {
        Text( key );
        Char( ' ' );
        Text( value );
        Char( '\n' );
    }
};

bool ModuleChar( char c )
{
    return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' ) || c == '.' || c == '_' || c == '+' || c == '-';
}
}

size_t gCrashFormat( gCrashContext const & context, gCrashEvent const & event, char * out, size_t size )
{
    if ( !out || size == 0 )
        return 0;
    Out o{ out, size, true };
    o.Text( "retrocycles crash report\n" );
    o.Text( "format " );
    o.Decimal( gCRASH_FORMAT );
    o.Char( '\n' );
    o.Line( "release", context.release[0] ? context.release : "none" );
    o.Line( "build", context.build );
    o.Line( "os", context.os );
    o.Line( "osversion", context.osVersion );
    o.Line( "arch", context.arch );
    o.Line( "gpu", context.gpu );
    o.Line( "quality", context.quality );
    o.Line( "where", context.inGame ? "game" : "menu" );
    o.Text( "uptime " );
    o.Decimal( event.uptime > 1000000000u ? 1000000000u : event.uptime );
    o.Char( '\n' );
    o.Line( "kind", event.kind ? event.kind : "unknown" );
    o.Line( "code", event.code[0] ? event.code : "unknown" );
    for ( int i = 0; i < event.count && i < gCRASH_MAX_FRAMES; ++i )
    {
        o.Text( "frame " );
        o.Text( event.frames[i].module[0] ? event.frames[i].module : "unknown" );
        o.Char( ' ' );
        o.Hex( event.frames[i].offset );
        o.Char( '\n' );
    }
    if ( !o.ok )
        return 0;
    *o.at = 0;
    return size - o.left;
}

void gCrashModuleName( char * out, size_t size, char const * path )
{
    if ( !out || size == 0 )
        return;
    char const * name = path ? path : "";
    for ( char const * c = name; *c; ++c )
        if ( *c == '/' || *c == '\\' || *c == ':' )
            name = c + 1;
    size_t n = 0;
    size_t const most = size - 1 < size_t( gCRASH_MAX_MODULE ) ? size - 1 : size_t( gCRASH_MAX_MODULE );
    for ( ; *name && n < most; ++name )
        out[ n++ ] = ModuleChar( *name ) ? *name : '_';
    out[n] = 0;
}

void gCrashPrintable( char * out, size_t size, char const * text )
{
    if ( !out || size == 0 )
        return;
    size_t n = 0;
    for ( ; text && *text && n + 1 < size; ++text )
    {
        unsigned char const c = static_cast< unsigned char >( *text );
        out[ n++ ] = c >= 0x20 && c <= 0x7e ? char( c ) : '?';
    }
    out[n] = 0;
}

void gCrashHex( char * out, size_t size, unsigned char const * bytes, size_t count )
{
    static char const hex[] = "0123456789abcdef";
    if ( !out || size == 0 )
        return;
    size_t n = 0;
    for ( size_t i = 0; i < count && n + 2 < size; ++i )
    {
        out[ n++ ] = hex[ bytes[i] >> 4 ];
        out[ n++ ] = hex[ bytes[i] & 15 ];
    }
    out[n] = 0;
}

// ---- reading: the platform's schema, the same rules --------------------------------------------------------------------

namespace
{
bool AllOf( std::string const & text, size_t least, size_t most, bool ( *allowed )( char ) )
{
    if ( text.size() < least || text.size() > most )
        return false;
    for ( char c : text )
        if ( !allowed( c ) )
            return false;
    return true;
}
bool Digit( char c ) { return c >= '0' && c <= '9'; }
bool LowerHex( char c ) { return Digit( c ) || ( c >= 'a' && c <= 'f' ); }
bool VersionChar( char c )
{
    return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || Digit( c ) || c == ' ' || c == '.' || c == '_' || c == '+' || c == ','
           || c == '(' || c == ')' || c == '-';
}
bool ArchChar( char c ) { return ( c >= 'a' && c <= 'z' ) || Digit( c ) || c == '_'; }
bool Printable( char c ) { return static_cast< unsigned char >( c ) >= 0x20 && static_cast< unsigned char >( c ) <= 0x7e; }
bool QualityChar( char c ) { return ( c >= 'a' && c <= 'z' ) || Digit( c ) || c == ':' || c == '_' || c == '-'; }
bool CodeChar( char c ) { return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || Digit( c ) || c == '_'; }
bool ModuleCharTest( char c ) { return ModuleChar( c ); }

bool ValidRelease( std::string const & text )
{
    std::string const prefix = "desktop.";
    if ( text.compare( 0, prefix.size(), prefix ) != 0 )
        return false;
    std::string const number = text.substr( prefix.size() );
    return AllOf( number, 1, 9, Digit ) && number[0] != '0';
}

bool ValidOffset( std::string const & text, uint64_t & value )
{
    if ( text.compare( 0, 2, "0x" ) != 0 || !AllOf( text.substr( 2 ), 1, 16, LowerHex ) )
        return false;
    value = strtoull( text.c_str() + 2, nullptr, 16 );
    return true;
}
}

bool gCrashParse( std::string const & text, gCrashReportData & out )
{
    out = gCrashReportData();
    if ( text.size() > 16384 )
        return false;
    std::istringstream in( text );
    std::string line;
    if ( !std::getline( in, line ) || line != "retrocycles crash report" )
        return false;
    std::vector< std::string > seen;
    bool format = false, uptime = false;
    while ( std::getline( in, line ) )
    {
        size_t const space = line.find( ' ' );
        if ( space == std::string::npos )
            return false;
        std::string const key = line.substr( 0, space ), value = line.substr( space + 1 );
        if ( key == "frame" )
        {
            size_t const split = value.find( ' ' );
            uint64_t offset = 0;
            if ( split == std::string::npos || out.frames.size() >= size_t( gCRASH_MAX_FRAMES ) )
                return false;
            std::string const module = value.substr( 0, split );
            if ( !AllOf( module, 1, gCRASH_MAX_MODULE, ModuleCharTest ) || !ValidOffset( value.substr( split + 1 ), offset ) )
                return false;
            out.frames.emplace_back( module, offset );
            continue;
        }
        if ( std::find( seen.begin(), seen.end(), key ) != seen.end() )
            return false;
        seen.push_back( key );
        if ( key == "format" )
            format = value == "1";
        else if ( key == "release" )
            out.release = value;
        else if ( key == "build" )
            out.build = value;
        else if ( key == "os" )
            out.os = value;
        else if ( key == "osversion" )
            out.osVersion = value;
        else if ( key == "arch" )
            out.arch = value;
        else if ( key == "gpu" )
            out.gpu = value;
        else if ( key == "quality" )
            out.quality = value;
        else if ( key == "where" )
            out.where = value;
        else if ( key == "uptime" )
        {
            if ( !AllOf( value, 1, 10, Digit ) )
                return false;
            out.uptime = strtoull( value.c_str(), nullptr, 10 );
            uptime = out.uptime <= 1000000000u;
        }
        else if ( key == "kind" )
            out.kind = value;
        else if ( key == "code" )
            out.code = value;
        else
            return false;
    }
    return format && uptime && seen.size() == 12 && ValidRelease( out.release ) && AllOf( out.build, 8, 80, LowerHex )
           && ( out.os == "windows" || out.os == "linux" || out.os == "macos" ) && AllOf( out.osVersion, 1, 64, VersionChar )
           && AllOf( out.arch, 1, 16, ArchChar ) && AllOf( out.gpu, 0, 128, Printable ) && AllOf( out.quality, 0, 24, QualityChar )
           && ( out.where == "game" || out.where == "menu" )
           && ( out.kind == "exception" || out.kind == "signal" || out.kind == "terminate" || out.kind == "caught" )
           && AllOf( out.code, 1, 32, CodeChar ) && !out.frames.empty();
}

std::string gCrashJson( gCrashReportData const & report )
{
    nlohmann::json body;
    body[ "format" ] = int( gCRASH_FORMAT );
    body[ "release" ] = report.release;
    body[ "build" ] = report.build;
    body[ "os" ] = report.os;
    body[ "osVersion" ] = report.osVersion;
    body[ "arch" ] = report.arch;
    body[ "gpu" ] = report.gpu;
    body[ "quality" ] = report.quality;
    body[ "where" ] = report.where;
    body[ "uptime" ] = report.uptime;
    body[ "kind" ] = report.kind;
    body[ "code" ] = report.code;
    nlohmann::json frames = nlohmann::json::array();
    for ( auto const & frame : report.frames )
    {
        std::ostringstream offset;
        offset << "0x" << std::hex << frame.second;
        frames.push_back( { { "module", frame.first }, { "offset", offset.str() } } );
    }
    body[ "frames" ] = frames;
    return body.dump();
}

// ---- the folder ---------------------------------------------------------------------------------------------------------

bool gCrashFileTime( std::string const & name, long long & time )
{
    std::string const prefix = "crash-", suffix = ".txt";
    if ( name.size() <= prefix.size() + suffix.size() || name.compare( 0, prefix.size(), prefix ) != 0
         || name.compare( name.size() - suffix.size(), suffix.size(), suffix ) != 0 )
        return false;
    std::string const middle = name.substr( prefix.size(), name.size() - prefix.size() - suffix.size() );
    size_t const dash = middle.find( '-' );
    if ( dash == std::string::npos || !AllOf( middle.substr( 0, dash ), 1, 19, Digit ) || !AllOf( middle.substr( dash + 1 ), 1, 10, Digit ) )
        return false;
    time = strtoll( middle.c_str(), nullptr, 10 );
    return true;
}

std::vector< std::string > gCrashList( std::string const & folder )
{
    std::vector< std::pair< long long, std::string > > found;
    std::error_code error;
    for ( fs::directory_iterator it( fs::u8path( folder ), error ), end; !error && it != end; it.increment( error ) )
    {
        long long time = 0;
        std::string const name = it->path().filename().u8string();
        if ( gCrashFileTime( name, time ) && it->is_regular_file( error ) )
            found.emplace_back( time, it->path().u8string() );
    }
    std::sort( found.begin(), found.end() );
    std::vector< std::string > out;
    for ( auto const & f : found )
        out.push_back( f.second );
    return out;
}

void gCrashKeepNewest( std::string const & folder, size_t keep )
{
    std::vector< std::string > const all = gCrashList( folder );
    std::error_code error;
    for ( size_t i = 0; i + keep < all.size(); ++i )
        fs::remove( fs::u8path( all[i] ), error );
}

void gCrashRemoveAll( std::string const & folder )
{
    gCrashKeepNewest( folder, 0 );
}
