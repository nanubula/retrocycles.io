// See gIntegrityImage.h.

#include "gIntegrityImage.h"

#include <algorithm>
#include <cstring>

#include "monocypher.h"

#ifdef WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined( __linux__ )
#include <elf.h>
#include <link.h>
#endif

namespace
{
char const sg_magic[ 8 ] = { 'R', 'C', 'I', 'M', 'A', 'G', 'E', '1' };
uint32_t const sg_maxView = 512u * 1024u * 1024u;

// little endian reads with a bounds check, for files and for the loaded headers alike
struct Bytes
{
    uint8_t const * data;
    size_t size;
    bool Has( size_t offset, size_t n ) const { return offset <= size && n <= size - offset; }
    uint16_t U16( size_t at ) const { return uint16_t( data[ at ] | data[ at + 1 ] << 8 ); }
    uint32_t U32( size_t at ) const { return uint32_t( U16( at ) ) | uint32_t( U16( at + 2 ) ) << 16; }
    uint64_t U64( size_t at ) const { return uint64_t( U32( at ) ) | uint64_t( U32( at + 4 ) ) << 32; }
};

void PutU32( std::vector< uint8_t > & out, uint32_t value )
{
    for ( int i = 0; i < 4; ++i )
        out.push_back( uint8_t( value >> ( 8 * i ) ) );
}

// a PE section: the code and read-only data that the view takes, by name, so that a linker's other sections stay out
struct PeSection
{
    uint32_t rva, virtualSize, rawSize, rawOffset;
};
bool PeSectionWanted( uint8_t const * name, uint32_t characteristics )
{
    uint32_t const memWrite = 0x80000000u, memExecute = 0x20000000u;
    if ( characteristics & memWrite )
        return false;
    return ( characteristics & memExecute ) || memcmp( name, ".rdata\0", 7 ) == 0;
}

// Reads the DOS, COFF and optional headers and the section table. Works on a file and on a loaded image, as the offsets of the headers are the same.
bool PeHeaders( Bytes const & pe, std::vector< PeSection > & sections, uint32_t & relocRva, uint32_t & relocSize, uint64_t & imageBase, std::string & error )
{
    if ( !pe.Has( 0, 64 ) || pe.data[ 0 ] != 'M' || pe.data[ 1 ] != 'Z' )
    {
        error = "not a PE file";
        return false;
    }
    size_t const header = pe.U32( 0x3c );
    if ( !pe.Has( header, 24 ) || pe.U32( header ) != 0x00004550 )
    {
        error = "no PE header";
        return false;
    }
    uint16_t const machine = pe.U16( header + 4 ), count = pe.U16( header + 6 ), optionalSize = pe.U16( header + 20 );
    size_t const optional = header + 24;
    if ( machine != 0x8664 || !pe.Has( optional, 112 ) || pe.U16( optional ) != 0x20b || optionalSize < 112 )
    {
        error = "not a 64 bit PE file";
        return false;
    }
    imageBase = pe.U64( optional + 24 );
    uint32_t const directories = pe.U32( optional + 108 );
    relocRva = relocSize = 0;
    if ( directories > 5 && optionalSize >= 112 + 6 * 8 && pe.Has( optional + 112, 6 * 8 ) )
    {
        relocRva = pe.U32( optional + 112 + 5 * 8 );
        relocSize = pe.U32( optional + 112 + 5 * 8 + 4 );
    }
    size_t const table = optional + optionalSize;
    if ( count > 96 || !pe.Has( table, size_t( count ) * 40 ) )
    {
        error = "bad PE section table";
        return false;
    }
    sections.clear();
    for ( size_t i = 0; i < count; ++i )
    {
        size_t const entry = table + i * 40;
        if ( PeSectionWanted( pe.data + entry, pe.U32( entry + 36 ) ) )
            sections.push_back( PeSection{ pe.U32( entry + 12 ), pe.U32( entry + 8 ), pe.U32( entry + 16 ), pe.U32( entry + 20 ) } );
    }
    return true;
}

// the view offset of an address of the image, or false if it is not in a wanted section
bool PeViewOffset( std::vector< PeSection > const & sections, uint32_t rva, uint32_t & view )
{
    uint32_t start = 0;
    for ( PeSection const & s : sections )
    {
        if ( rva >= s.rva && rva - s.rva < s.virtualSize )
        {
            view = start + ( rva - s.rva );
            return true;
        }
        start += s.virtualSize;
    }
    return false;
}

// Lists the eight byte pointers of the relocation table (type 10). Each block is: the page's address, its size, then 16 bit entries.
void PeRelocations( Bytes const & table, std::vector< PeSection > const & sections, std::vector< uint32_t > & out )
{
    size_t at = 0;
    while ( table.Has( at, 8 ) )
    {
        uint32_t const page = table.U32( at ), size = table.U32( at + 4 );
        if ( size < 8 || !table.Has( at, size ) )
            break;
        for ( size_t e = at + 8; e + 2 <= at + size; e += 2 )
        {
            uint16_t const entry = table.U16( e );
            uint32_t view = 0;
            if ( ( entry >> 12 ) == 10 && PeViewOffset( sections, page + ( entry & 0xfff ), view ) )
                out.push_back( view );
        }
        at += size;
    }
    std::sort( out.begin(), out.end() );
}

// Takes a pointer's base off, in a buffer that holds the view bytes from "offset" on. A pointer may hang over either end of the buffer.
void Rebase( uint8_t * buffer, uint32_t offset, uint32_t n, std::vector< uint32_t > const & relocations, uint64_t base, uint8_t const * ( *whole )( void *, uint32_t, uint8_t * ), void * context )
{
    uint32_t const lowest = offset >= 7 ? offset - 7 : 0;
    auto it = std::lower_bound( relocations.begin(), relocations.end(), lowest );
    for ( ; it != relocations.end() && *it < uint64_t( offset ) + n; ++it )
    {
        uint8_t raw[ 8 ];
        uint8_t const * pointer = whole( context, *it, raw );
        if ( !pointer )
            continue;
        uint64_t value = 0;
        for ( int i = 7; i >= 0; --i )
            value = value << 8 | pointer[ i ];
        value -= base;
        for ( uint32_t i = 0; i < 8; ++i )
        {
            uint64_t const at = uint64_t( *it ) + i;
            if ( at >= offset && at < uint64_t( offset ) + n )
                buffer[ at - offset ] = uint8_t( value >> ( 8 * i ) );
        }
    }
}

// ---- wasm ----------------------------------------------------------------------------------------------
//
// A wasm module cannot read its own code. Its view is the module file as the page fetched it, then the read-only data (.rodata) of its linear memory.
// The build appends a custom section "rc_integrity" to the file: a version byte, then the start and the end of .rodata in memory (four bytes each),
// from the linker map. The room reads the same section from the official file, and the .rodata bytes from its data segments.

char const sg_wasmSection[] = "rc_integrity";
uint32_t const sg_wasmMaxRodata = 64u * 1024u * 1024u;

// the bytes of a module, from a file in memory or, in the browser, through the page
typedef bool ( *WasmRead )( void * context, uint32_t offset, uint8_t * out, uint32_t n );

struct WasmReader
{
    WasmRead read;
    void * context;
    uint32_t size;
    uint32_t at = 0;
    bool good = true;
    uint8_t U8()
    {
        uint8_t value = 0;
        if ( !good || at >= size || !read( context, at, &value, 1 ) )
        {
            good = false;
            return 0;
        }
        ++at;
        return value;
    }
    uint32_t Leb()
    {
        uint32_t value = 0;
        for ( int shift = 0; shift < 35 && good; shift += 7 )
        {
            uint8_t const byte = U8();
            value |= uint32_t( byte & 0x7f ) << shift;
            if ( !( byte & 0x80 ) )
                return value;
        }
        good = false;
        return 0;
    }
    int32_t SignedLeb()
    {
        int64_t value = 0;
        int shift = 0;
        uint8_t byte = 0;
        do
        {
            byte = U8();
            value |= int64_t( byte & 0x7f ) << shift;
            shift += 7;
        } while ( good && ( byte & 0x80 ) && shift < 35 );
        if ( byte & 0x80 )
            good = false;
        if ( shift < 64 && ( byte & 0x40 ) )
            value |= -( int64_t( 1 ) << shift );
        return int32_t( value );
    }
    bool Skip( uint32_t n )
    {
        if ( !good || n > size - at )
            return good = false;
        at += n;
        return true;
    }
};

struct WasmSegment
{
    uint32_t memory, file, size;
};

// The rc_integrity section, and with segments set the active data segments. Bounds checked: the file may be anything.
bool WasmLayout( WasmReader & r, uint32_t & rodataStart, uint32_t & rodataEnd, std::vector< WasmSegment > * segments, std::string & error )
{
    uint8_t head[ 8 ];
    if ( r.size < 8 || !r.read( r.context, 0, head, 8 ) || memcmp( head, "\0asm\1\0\0\0", 8 ) != 0 )
    {
        error = "not a wasm module";
        return false;
    }
    r.at = 8;
    bool found = false;
    while ( r.good && r.at < r.size )
    {
        uint8_t const id = r.U8();
        uint32_t const length = r.Leb();
        if ( !r.good || length > r.size - r.at )
        {
            error = "a damaged wasm section";
            return false;
        }
        uint32_t const end = r.at + length;
        if ( id == 0 )
        {
            uint32_t const nameLength = r.Leb();
            char name[ sizeof( sg_wasmSection ) ] = {};
            bool mine = r.good && nameLength == sizeof( sg_wasmSection ) - 1 && nameLength <= end - r.at && r.read( r.context, r.at, reinterpret_cast< uint8_t * >( name ), nameLength )
                && memcmp( name, sg_wasmSection, nameLength ) == 0;
            if ( mine )
            {
                r.at += nameLength;
                uint8_t payload[ 9 ];
                if ( found || end - r.at != 9 || !r.read( r.context, r.at, payload, 9 ) || payload[ 0 ] != 1 )
                {
                    error = "a damaged rc_integrity section";
                    return false;
                }
                Bytes const p{ payload, 9 };
                rodataStart = p.U32( 1 );
                rodataEnd = p.U32( 5 );
                found = true;
            }
        }
        else if ( id == 11 && segments )
        {
            uint32_t const count = r.Leb();
            for ( uint32_t i = 0; i < count && r.good; ++i )
            {
                uint32_t const flags = r.Leb();
                if ( flags == 1 )
                {
                    error = "a passive data segment";
                    return false;
                }
                if ( flags == 2 && r.Leb() != 0 )
                {
                    error = "a data segment for another memory";
                    return false;
                }
                if ( flags > 2 || r.U8() != 0x41 )
                {
                    error = "a data segment without a constant offset";
                    return false;
                }
                int32_t const offset = r.SignedLeb();
                if ( r.U8() != 0x0b )
                {
                    error = "a data segment without a constant offset";
                    return false;
                }
                uint32_t const size = r.Leb();
                WasmSegment segment{ uint32_t( offset ), r.at, size };
                if ( !r.Skip( size ) )
                    break;
                segments->push_back( segment );
            }
        }
        if ( !r.good || r.at > end )
        {
            error = "a damaged wasm section";
            return false;
        }
        r.at = end;
    }
    if ( !r.good )
    {
        error = "a damaged wasm module";
        return false;
    }
    if ( !found || rodataEnd <= rodataStart || rodataEnd - rodataStart > sg_wasmMaxRodata )
    {
        error = "no rc_integrity section";
        return false;
    }
    return true;
}

bool WasmReadFile( void * context, uint32_t offset, uint8_t * out, uint32_t n )
{
    Bytes const & file = *static_cast< Bytes const * >( context );
    if ( !file.Has( offset, n ) )
        return false;
    memcpy( out, file.data + offset, n );
    return true;
}
}

#ifdef __EMSCRIPTEN__
#include <emscripten.h>

// The module bytes that aa_api.js kept when it compiled the module (Module.__aaModuleBytes). 0: the page has none.
EM_JS( int, gIntegrityModuleSize, (), {
    var bytes = Module["__aaModuleBytes"];
    return bytes ? bytes.length : 0;
} );
EM_JS( int, gIntegrityModuleRead, ( int offset, uint8_t * out, int n ), {
    var bytes = Module["__aaModuleBytes"];
    if ( !bytes || offset < 0 || n < 0 || offset + n > bytes.length )
        return 0;
    HEAPU8.set( bytes.subarray( offset, offset + n ), out );
    return 1;
} );

namespace
{
bool WasmReadModule( void *, uint32_t offset, uint8_t * out, uint32_t n )
{
    return gIntegrityModuleRead( int( offset ), out, int( n ) ) != 0;
}
}
#endif

char const * gIntegrityImageView::ThisOs()
{
#ifdef WIN32
    return "windows-x64";
#elif defined( __EMSCRIPTEN__ )
    return "wasm";
#elif defined( __linux__ )
    return "linux-x64";
#else
    return "other";
#endif
}

bool gIntegrityImageView::Finish( std::string & error )
{
    uint64_t total = 0;
    for ( Range const & r : ranges_ )
        total += r.size;
    if ( !bytes_.empty() )
        total = bytes_.size();
    if ( total == 0 || total > sg_maxView )
    {
        error = "the image has no code, or is too large";
        return false;
    }
    size_ = uint32_t( total );
    return true;
}

bool gIntegrityImageView::LoadExecutable( uint8_t const * file, size_t size, std::string & error )
{
    ranges_.clear();
    relocations_.clear();
    bytes_.clear();
    base_ = 0;
    module_ = 0;
    Bytes const in{ file, size };
    if ( in.Has( 0, 4 ) && file[ 0 ] == 0 && file[ 1 ] == 'a' && file[ 2 ] == 's' && file[ 3 ] == 'm' )
    {
        // wasm: the whole file, then .rodata as the data segments put it into memory
        if ( size > sg_maxView )
        {
            error = "the image has no code, or is too large";
            return false;
        }
        WasmReader r{ &WasmReadFile, const_cast< Bytes * >( &in ), uint32_t( size ) };
        uint32_t start = 0, end = 0;
        std::vector< WasmSegment > segments;
        if ( !WasmLayout( r, start, end, &segments, error ) )
            return false;
        if ( uint64_t( size ) + ( end - start ) > sg_maxView )
        {
            error = "the image has no code, or is too large";
            return false;
        }
        bytes_.assign( file, file + size );
        bytes_.resize( size + ( end - start ), 0 );
        for ( WasmSegment const & s : segments )
        {
            // the part of each segment inside .rodata; memory outside every segment is zero
            uint64_t const from = std::max< uint64_t >( s.memory, start ), to = std::min< uint64_t >( uint64_t( s.memory ) + s.size, end );
            if ( from < to )
                memcpy( bytes_.data() + size + ( from - start ), file + s.file + ( from - s.memory ), size_t( to - from ) );
        }
        os_ = "wasm";
        return Finish( error );
    }
    if ( in.Has( 0, 4 ) && file[ 0 ] == 0x7f && file[ 1 ] == 'E' && file[ 2 ] == 'L' && file[ 3 ] == 'F' )
    {
        // ELF: the loaded segments that are not writable. Nothing relocates them in a position independent program.
        if ( !in.Has( 0, 64 ) || file[ 4 ] != 2 || file[ 5 ] != 1 )
        {
            error = "not a 64 bit little endian ELF file";
            return false;
        }
        uint64_t const table = in.U64( 32 );
        uint16_t const entry = in.U16( 54 ), count = in.U16( 56 );
        if ( entry < 56 || table > size || !in.Has( size_t( table ), size_t( entry ) * count ) )
        {
            error = "bad ELF program headers";
            return false;
        }
        for ( size_t i = 0; i < count; ++i )
        {
            size_t const h = size_t( table ) + i * entry;
            if ( in.U32( h ) != 1 /* PT_LOAD */ || ( in.U32( h + 4 ) & 2 ) /* PF_W */ )
                continue;
            uint64_t const offset = in.U64( h + 8 ), fileSize = in.U64( h + 32 );
            if ( offset > size || fileSize > size - offset || bytes_.size() + fileSize > sg_maxView )
            {
                error = "ELF segment outside the file";
                return false;
            }
            bytes_.insert( bytes_.end(), file + offset, file + offset + fileSize );
        }
        os_ = "linux-x64";
        return Finish( error );
    }

    std::vector< PeSection > sections;
    uint32_t relocRva = 0, relocSize = 0;
    uint64_t imageBase = 0;
    if ( !PeHeaders( in, sections, relocRva, relocSize, imageBase, error ) )
        return false;
    uint64_t total = 0;
    for ( PeSection const & s : sections )
        total += s.virtualSize;
    if ( total == 0 || total > sg_maxView )
    {
        error = "the image has no code, or is too large";
        return false;
    }
    bytes_.assign( size_t( total ), 0 );
    size_t at = 0;
    for ( PeSection const & s : sections )
    {
        // past the raw data a section is zero, in memory and here
        uint32_t const fromFile = std::min( s.virtualSize, s.rawSize );
        if ( !in.Has( s.rawOffset, fromFile ) )
        {
            error = "PE section outside the file";
            return false;
        }
        memcpy( bytes_.data() + at, file + s.rawOffset, fromFile );
        at += s.virtualSize;
    }
    // find the relocation table in the file, through the section it sits in, of any kind
    size_t const header = in.U32( 0x3c );
    size_t const table = header + 24 + in.U16( header + 20 );
    uint16_t const count = in.U16( header + 6 );
    std::vector< uint32_t > relocations;
    for ( size_t i = 0; i < count && relocSize; ++i )
    {
        size_t const entry = table + i * 40;
        uint32_t const rva = in.U32( entry + 12 ), raw = in.U32( entry + 16 ), rawOffset = in.U32( entry + 20 );
        if ( relocRva >= rva && relocRva - rva < raw && relocSize <= raw - ( relocRva - rva ) && in.Has( size_t( rawOffset ) + ( relocRva - rva ), relocSize ) )
        {
            PeRelocations( Bytes{ file + rawOffset + ( relocRva - rva ), relocSize }, sections, relocations );
            break;
        }
    }
    for ( uint32_t view : relocations )
    {
        if ( view + uint64_t( 8 ) > bytes_.size() )
            continue;
        uint64_t value = 0;
        for ( int i = 7; i >= 0; --i )
            value = value << 8 | bytes_[ view + size_t( i ) ];
        value -= imageBase;
        for ( int i = 0; i < 8; ++i )
            bytes_[ view + size_t( i ) ] = uint8_t( value >> ( 8 * i ) );
    }
    os_ = "windows-x64";
    return Finish( error );
}

bool gIntegrityImageView::LoadImageFile( uint8_t const * file, size_t size, std::string const & expectedOs, std::string & error )
{
    ranges_.clear();
    relocations_.clear();
    bytes_.clear();
    module_ = 0;
    Bytes const in{ file, size };
    if ( !in.Has( 0, 13 ) || memcmp( file, sg_magic, 8 ) != 0 )
    {
        error = "not an image file";
        return false;
    }
    uint8_t const osLength = file[ 8 ];
    uint32_t const length = in.U32( 9 );
    if ( osLength == 0 || osLength > 32 || !in.Has( 13, osLength ) || !in.Has( size_t( 13 ) + osLength, length ) || length != size - 13 - osLength )
    {
        error = "a damaged image file";
        return false;
    }
    os_.assign( reinterpret_cast< char const * >( file + 13 ), osLength );
    if ( !expectedOs.empty() && expectedOs != os_ )
    {
        error = "an image of another system";
        return false;
    }
    bytes_.assign( file + 13 + osLength, file + size );
    return Finish( error );
}

std::vector< uint8_t > gIntegrityImageView::ToImageFile() const
{
    std::vector< uint8_t > out( sg_magic, sg_magic + 8 );
    out.push_back( uint8_t( os_.size() ) );
    PutU32( out, uint32_t( bytes_.size() ) );
    out.insert( out.end(), os_.begin(), os_.end() );
    out.insert( out.end(), bytes_.begin(), bytes_.end() );
    return out;
}

std::string gIntegrityImageView::HashHex() const
{
    crypto_blake2b_ctx hash;
    crypto_blake2b_init( &hash, 32 );
    std::vector< uint8_t > chunk( 65536 );
    uint32_t done = 0;
    while ( done < size_ )
    {
        uint32_t const n = std::min< uint32_t >( size_ - done, 65536 );
        if ( !Read( done, chunk.data(), n ) )
            return std::string();
        crypto_blake2b_update( &hash, chunk.data(), n );
        done += n;
    }
    uint8_t digest[ 32 ];
    crypto_blake2b_final( &hash, digest );
    std::string hex;
    char const * const digits = "0123456789abcdef";
    for ( uint8_t byte : digest )
    {
        hex.push_back( digits[ byte >> 4 ] );
        hex.push_back( digits[ byte & 15 ] );
    }
    return hex;
}

bool gIntegrityImageView::ReadLive( uint32_t offset, uint8_t * out, uint32_t n ) const
{
#ifdef __EMSCRIPTEN__
    // the module bytes come first, through the page
    if ( offset < module_ )
    {
        uint32_t const take = std::min( n, module_ - offset );
        if ( !WasmReadModule( nullptr, offset, out, take ) )
            return false;
        out += take;
        offset += take;
        n -= take;
    }
#endif
    while ( n )
    {
        Range const * range = nullptr;
        for ( Range const & r : ranges_ )
            if ( offset >= r.view && offset - r.view < r.size )
            {
                range = &r;
                break;
            }
        if ( !range )
            return false;
        uint32_t const inRange = offset - range->view;
        uint32_t const take = std::min( n, range->size - inRange );
        memcpy( out, range->memory + inRange, take );
        out += take;
        offset += take;
        n -= take;
    }
    return true;
}

bool gIntegrityImageView::Read( uint32_t offset, uint8_t * out, uint32_t n ) const
{
    if ( uint64_t( offset ) + n > size_ )
        return false;
    if ( !bytes_.empty() )
    {
        memcpy( out, bytes_.data() + offset, n );
        return true;
    }
    if ( !ReadLive( offset, out, n ) )
        return false;
    if ( !relocations_.empty() )
    {
        struct Whole
        {
            static uint8_t const * Get( void * self, uint32_t at, uint8_t * raw )
            {
                return static_cast< gIntegrityImageView const * >( self )->ReadLive( at, raw, 8 ) ? raw : nullptr;
            }
        };
        Rebase( out, offset, n, relocations_, base_, &Whole::Get, const_cast< gIntegrityImageView * >( this ) );
    }
    return true;
}

bool gIntegrityImageView::LoadSelf( std::string & error )
{
    ranges_.clear();
    relocations_.clear();
    bytes_.clear();
    module_ = 0;
    os_ = ThisOs();
#if defined( __EMSCRIPTEN__ )
    // the module bytes as the page fetched them, then .rodata of this memory, in place. The bounds come from the module bytes: a page that gives
    // other bytes or other bounds only makes the answer wrong.
    int const moduleSize = gIntegrityModuleSize();
    if ( moduleSize <= 0 || uint32_t( moduleSize ) > sg_maxView )
    {
        error = "the page kept no module bytes";
        return false;
    }
    WasmReader r{ &WasmReadModule, nullptr, uint32_t( moduleSize ) };
    uint32_t start = 0, end = 0;
    if ( !WasmLayout( r, start, end, nullptr, error ) )
        return false;
    uint64_t const memory = uint64_t( __builtin_wasm_memory_size( 0 ) ) * 65536;
    if ( end > memory || uint64_t( moduleSize ) + ( end - start ) > sg_maxView )
    {
        error = "rc_integrity names memory that is not there";
        return false;
    }
    module_ = uint32_t( moduleSize );
    Range range;
    range.view = module_;
    range.size = end - start;
    range.memory = reinterpret_cast< uint8_t const * >( uintptr_t( start ) );
    ranges_.push_back( range );
    if ( !Finish( error ) )
        return false;
    // Finish counts only the ranges: the module bytes come before them
    size_ = module_ + range.size;
    return true;
#elif defined( WIN32 )
    uint8_t const * const base = reinterpret_cast< uint8_t const * >( GetModuleHandleW( nullptr ) );
    if ( !base )
    {
        error = "no module handle";
        return false;
    }
    // the headers fit the first page. The loader writes the real base into them, so the file's base is of no use here: base_ is the real one.
    Bytes const headers{ base, 4096 };
    std::vector< PeSection > sections;
    uint32_t relocRva = 0, relocSize = 0;
    uint64_t imageBase = 0;
    if ( !PeHeaders( headers, sections, relocRva, relocSize, imageBase, error ) )
        return false;
    uint32_t view = 0;
    for ( PeSection const & s : sections )
    {
        Range range;
        range.view = view;
        range.size = s.virtualSize;
        range.memory = base + s.rva;
        ranges_.push_back( range );
        view += s.virtualSize;
    }
    base_ = uint64_t( reinterpret_cast< uintptr_t >( base ) );
    if ( relocSize )
        PeRelocations( Bytes{ base + relocRva, relocSize }, sections, relocations_ );
    return Finish( error );
#elif defined( __linux__ )
    struct Walk
    {
        static int One( dl_phdr_info * info, size_t, void * self )
        {
            auto & ranges = *static_cast< std::vector< Range > * >( self );
            uint32_t view = 0;
            for ( int i = 0; i < info->dlpi_phnum; ++i )
            {
                ElfW( Phdr ) const & p = info->dlpi_phdr[ i ];
                if ( p.p_type != PT_LOAD || ( p.p_flags & PF_W ) )
                    continue;
                Range range;
                range.view = view;
                range.size = uint32_t( p.p_filesz );
                range.memory = reinterpret_cast< uint8_t const * >( info->dlpi_addr + p.p_vaddr );
                ranges.push_back( range );
                view += range.size;
            }
            return 1; // the first object is the program itself
        }
    };
    dl_iterate_phdr( &Walk::One, &ranges_ );
    return Finish( error );
#else
    error = "no image view on this system";
    return false;
#endif
}
