/* See gDesktopUpdateDisk.h. */

#include "gDesktopUpdateDisk.h"

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <io.h>
#include <wchar.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

/* ---- the disk -------------------------------------------------------------------------------------------- */

int gUpdSyncOpen( FILE * file )
{
    if ( !file || fflush( file ) != 0 )
        return 0;
#ifdef _WIN32
    {
        HANDLE const handle = (HANDLE)_get_osfhandle( _fileno( file ) );
        return handle != INVALID_HANDLE_VALUE && FlushFileBuffers( handle ) != 0;
    }
#else
    return fsync( fileno( file ) ) == 0;
#endif
}

void gUpdSyncFolder( gUpdChar const * folder )
{
#ifdef _WIN32
    (void)folder;
#else
    int const fd = open( folder, O_RDONLY | O_CLOEXEC );
    if ( fd >= 0 )
    {
        fsync( fd );
        close( fd );
    }
#endif
}

unsigned long gUpdProcessId( void )
{
#ifdef _WIN32
    return (unsigned long)GetCurrentProcessId();
#else
    return (unsigned long)getpid();
#endif
}

gUpdLock gUpdStateLock( gUpdChar const * folder, int wait_ms )
{
    int waited = 0;
#ifdef _WIN32
    size_t const length = wcslen( folder ) + 16;
    wchar_t * const path = (wchar_t *)malloc( length * sizeof( wchar_t ) );
    HANDLE handle;
    if ( !path )
        return GUPD_NO_LOCK;
    _snwprintf( path, length, L"%ls\\state.lock", folder );
    path[length - 1] = 0;
    handle = CreateFileW( path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
    free( path );
    if ( handle == INVALID_HANDLE_VALUE )
        return GUPD_NO_LOCK;
    for ( ;; )
    {
        OVERLAPPED at;
        memset( &at, 0, sizeof( at ) );
        if ( LockFileEx( handle, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &at ) )
            return (gUpdLock)handle;
        if ( waited >= wait_ms )
        {
            CloseHandle( handle );
            return GUPD_NO_LOCK;
        }
        Sleep( 10 );
        waited += 10;
    }
#else
    size_t const length = strlen( folder ) + 16;
    char * const path = (char *)malloc( length );
    int fd;
    if ( !path )
        return GUPD_NO_LOCK;
    snprintf( path, length, "%s/state.lock", folder );
    fd = open( path, O_RDWR | O_CREAT | O_CLOEXEC, 0644 );
    free( path );
    if ( fd < 0 )
        return GUPD_NO_LOCK;
    for ( ;; )
    {
        if ( flock( fd, LOCK_EX | LOCK_NB ) == 0 )
            return (gUpdLock)fd;
        if ( errno != EWOULDBLOCK && errno != EINTR )
            break;
        if ( waited >= wait_ms )
            break;
        usleep( 10000 );
        waited += 10;
    }
    close( fd );
    return GUPD_NO_LOCK;
#endif
}

void gUpdStateUnlock( gUpdLock lock )
{
    if ( lock == GUPD_NO_LOCK )
        return;
    /* the system frees the lock with the last handle */
#ifdef _WIN32
    CloseHandle( (HANDLE)lock );
#else
    close( (int)lock );
#endif
}

/* ---- SHA-256 ---------------------------------------------------------------------------------------------- */

static uint32_t const sg_round[64] =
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

#define GUPD_ROTR( x, n ) ( ( ( x ) >> ( n ) ) | ( ( x ) << ( 32 - ( n ) ) ) )

static void Sha256Block( gUpdSha256 * hash, unsigned char const * block )
{
    uint32_t w[64], a, b, c, d, e, f, g, h;
    int i;
    for ( i = 0; i < 16; ++i )
        w[i] = ( (uint32_t)block[i * 4] << 24 ) | ( (uint32_t)block[i * 4 + 1] << 16 ) | ( (uint32_t)block[i * 4 + 2] << 8 ) | block[i * 4 + 3];
    for ( i = 16; i < 64; ++i )
    {
        uint32_t const s0 = GUPD_ROTR( w[i - 15], 7 ) ^ GUPD_ROTR( w[i - 15], 18 ) ^ ( w[i - 15] >> 3 );
        uint32_t const s1 = GUPD_ROTR( w[i - 2], 17 ) ^ GUPD_ROTR( w[i - 2], 19 ) ^ ( w[i - 2] >> 10 );
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = hash->state[0]; b = hash->state[1]; c = hash->state[2]; d = hash->state[3];
    e = hash->state[4]; f = hash->state[5]; g = hash->state[6]; h = hash->state[7];
    for ( i = 0; i < 64; ++i )
    {
        uint32_t const t1 = h + ( GUPD_ROTR( e, 6 ) ^ GUPD_ROTR( e, 11 ) ^ GUPD_ROTR( e, 25 ) ) + ( ( e & f ) ^ ( ~e & g ) ) + sg_round[i] + w[i];
        uint32_t const t2 = ( GUPD_ROTR( a, 2 ) ^ GUPD_ROTR( a, 13 ) ^ GUPD_ROTR( a, 22 ) ) + ( ( a & b ) ^ ( a & c ) ^ ( b & c ) );
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    hash->state[0] += a; hash->state[1] += b; hash->state[2] += c; hash->state[3] += d;
    hash->state[4] += e; hash->state[5] += f; hash->state[6] += g; hash->state[7] += h;
}

void gUpdSha256Init( gUpdSha256 * hash )
{
    static uint32_t const init[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    memcpy( hash->state, init, sizeof( init ) );
    hash->total = 0;
    hash->used = 0;
}

void gUpdSha256Update( gUpdSha256 * hash, void const * data, size_t size )
{
    unsigned char const * bytes = (unsigned char const *)data;
    hash->total += size;
    while ( size > 0 )
    {
        if ( hash->used == 0 && size >= 64 )
        {
            Sha256Block( hash, bytes );
            bytes += 64;
            size -= 64;
        }
        else
        {
            size_t const take = size < 64 - hash->used ? size : 64 - hash->used;
            memcpy( hash->buffer + hash->used, bytes, take );
            hash->used += take;
            bytes += take;
            size -= take;
            if ( hash->used == 64 )
            {
                Sha256Block( hash, hash->buffer );
                hash->used = 0;
            }
        }
    }
}

void gUpdSha256Hex( gUpdSha256 * hash, char out[65] )
{
    static char const digits[] = "0123456789abcdef";
    uint64_t const bits = hash->total * 8;
    unsigned char end[8];
    int i;
    hash->buffer[hash->used++] = 0x80;
    if ( hash->used > 56 )
    {
        memset( hash->buffer + hash->used, 0, 64 - hash->used );
        Sha256Block( hash, hash->buffer );
        hash->used = 0;
    }
    memset( hash->buffer + hash->used, 0, 56 - hash->used );
    for ( i = 0; i < 8; ++i )
        end[i] = (unsigned char)( bits >> ( 56 - 8 * i ) );
    memcpy( hash->buffer + 56, end, 8 );
    Sha256Block( hash, hash->buffer );
    hash->used = 0;
    for ( i = 0; i < 32; ++i )
    {
        unsigned char const byte = (unsigned char)( hash->state[i / 4] >> ( 24 - 8 * ( i % 4 ) ) );
        out[i * 2] = digits[byte >> 4];
        out[i * 2 + 1] = digits[byte & 15];
    }
    out[64] = 0;
}

/* ---- the list of a staged release ------------------------------------------------------------------------- */

static void Why( char * why, size_t size, char const * what, char const * path )
{
    if ( size == 0 )
        return;
    snprintf( why, size, "%s%s%s", what, path ? ": " : "", path ? path : "" );
}

/* relative, with /, and inside the folder: no empty part, no . or .., no \ or :, no control character. The list comes from a signed
   manifest whose paths passed SafePath; this is the second lock. */
static int ListPathSafe( char const * path, size_t length )
{
    size_t i, part = 0;
    if ( length == 0 || length > 1024 )
        return 0;
    for ( i = 0; i <= length; ++i )
    {
        if ( i == length || path[i] == '/' )
        {
            size_t const size = i - part;
            if ( size == 0 || ( size == 1 && path[part] == '.' ) || ( size == 2 && path[part] == '.' && path[part + 1] == '.' ) )
                return 0;
            part = i + 1;
            continue;
        }
        if ( (unsigned char)path[i] < 0x20 || path[i] == '\\' || path[i] == ':' || path[i] == 0x7f )
            return 0;
    }
    return 1;
}

/* one file: 1 when it has the size and hash, 0 with why set */
static int CheckOne( gUpdChar const * folder, char const * path, size_t length, char const * sha, unsigned long long size, char * why, size_t why_size )
{
    char name[1100];
    gUpdChar * full;
    FILE * file;
    gUpdSha256 hash;
    unsigned char * buffer;
    unsigned long long got = 0;
    char hex[65];
    size_t n, i, folder_length;
    memcpy( name, path, length );
    name[length] = 0;
#ifdef _WIN32
    {
        int wide;
        folder_length = wcslen( folder );
        full = (wchar_t *)malloc( ( folder_length + length + 2 ) * sizeof( wchar_t ) );
        if ( !full )
        {
            Why( why, why_size, "no memory", NULL );
            return 0;
        }
        memcpy( full, folder, folder_length * sizeof( wchar_t ) );
        full[folder_length] = L'\\';
        wide = MultiByteToWideChar( CP_UTF8, MB_ERR_INVALID_CHARS, name, (int)length, full + folder_length + 1, (int)length );
        if ( wide <= 0 )
        {
            free( full );
            Why( why, why_size, "a name that is not UTF-8 in the list", name );
            return 0;
        }
        full[folder_length + 1 + (size_t)wide] = 0;
        for ( i = folder_length + 1; full[i]; ++i )
            if ( full[i] == L'/' )
                full[i] = L'\\';
        file = _wfopen( full, L"rb" );
    }
#else
    folder_length = strlen( folder );
    full = (char *)malloc( folder_length + length + 2 );
    if ( !full )
    {
        Why( why, why_size, "no memory", NULL );
        return 0;
    }
    memcpy( full, folder, folder_length );
    full[folder_length] = '/';
    memcpy( full + folder_length + 1, name, length + 1 );
    (void)i;
    file = fopen( full, "rb" );
#endif
    free( full );
    if ( !file )
    {
        Why( why, why_size, "missing file", name );
        return 0;
    }
    buffer = (unsigned char *)malloc( 65536 );
    if ( !buffer )
    {
        fclose( file );
        Why( why, why_size, "no memory", NULL );
        return 0;
    }
    gUpdSha256Init( &hash );
    while ( ( n = fread( buffer, 1, 65536, file ) ) > 0 )
    {
        got += n;
        if ( got > size )
            break;
        gUpdSha256Update( &hash, buffer, n );
    }
    fclose( file );
    free( buffer );
    if ( got != size )
    {
        Why( why, why_size, "wrong size", name );
        return 0;
    }
    gUpdSha256Hex( &hash, hex );
    if ( memcmp( hex, sha, 64 ) != 0 )
    {
        Why( why, why_size, "wrong hash", name );
        return 0;
    }
    return 1;
}

int gUpdCheckFiles( gUpdChar const * folder, char const * list, int release, char * why, size_t why_size )
{
    char const * line = list;
    char head[32];
    int files = 0;
    if ( why_size > 0 )
        why[0] = 0;
    if ( !list || !*list )
    {
        Why( why, why_size, "no list of its files", NULL );
        return 0;
    }
    snprintf( head, sizeof( head ), "desktop.%d", release );
    {
        size_t const length = strlen( head );
        if ( release <= 0 || strncmp( line, head, length ) != 0 || ( line[length] != '\n' && !( line[length] == '\r' && line[length + 1] == '\n' ) ) )
        {
            Why( why, why_size, "the list of its files is for another release", NULL );
            return 0;
        }
        line = strchr( line, '\n' ) + 1;
    }
    while ( *line )
    {
        char const * end = strchr( line, '\n' );
        char const * at;
        size_t length;
        unsigned long long size = 0;
        int i, digits = 0;
        if ( !end )
        {
            /* the writer ends every line: a list cut short */
            Why( why, why_size, "a damaged list of its files", NULL );
            return 0;
        }
        length = (size_t)( end - line );
        if ( length > 0 && line[length - 1] == '\r' )
            --length;
        for ( i = 0; i < 64; ++i )
            if ( (size_t)i >= length || !( ( line[i] >= '0' && line[i] <= '9' ) || ( line[i] >= 'a' && line[i] <= 'f' ) ) )
                break;
        if ( i != 64 || length < 68 || line[64] != ' ' )
        {
            Why( why, why_size, "a damaged list of its files", NULL );
            return 0;
        }
        at = line + 65;
        while ( at < line + length && *at >= '0' && *at <= '9' && digits < 19 )
        {
            size = size * 10 + (unsigned long long)( *at - '0' );
            ++at;
            ++digits;
        }
        if ( digits == 0 || at >= line + length || *at != ' ' )
        {
            Why( why, why_size, "a damaged list of its files", NULL );
            return 0;
        }
        ++at;
        if ( !ListPathSafe( at, (size_t)( line + length - at ) ) )
        {
            Why( why, why_size, "an unsafe name in the list of its files", NULL );
            return 0;
        }
        if ( !CheckOne( folder, at, (size_t)( line + length - at ), line, size, why, why_size ) )
            return 0;
        ++files;
        line = end + 1;
    }
    if ( files == 0 )
    {
        Why( why, why_size, "an empty list of its files", NULL );
        return 0;
    }
    return 1;
}
