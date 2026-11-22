// See gCrashCapture.h. What runs at a crash allocates nothing and uses only what was made ready at the start.

#include "gCrashCapture.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <system_error>

#ifdef WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <csignal>
#else
#include <cerrno>
#include <csignal>
#include <dlfcn.h>
#include <execinfo.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <time.h>
#ifdef __APPLE__
// ucontext_t only: macOS's <ucontext.h> refuses without _XOPEN_SOURCE (its deprecated routines)
#include <sys/ucontext.h>
#else
#include <ucontext.h>
#endif
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <sys/sysctl.h>
#else
#include <link.h>
#endif
#endif

namespace fs = std::filesystem;

namespace
{
gCrashContext sg_context;
gCrashEvent sg_event;
char sg_text[ 16384 ];
bool sg_installed = false;
bool sg_hasBuildId = false;
std::terminate_handler sg_previousTerminate = nullptr;

// the code of a crash, as text
void SetCode( char const * code )
{
    size_t i = 0;
    for ( ; code[i] && i + 1 < sizeof( sg_event.code ); ++i )
        sg_event.code[i] = code[i];
    sg_event.code[i] = 0;
}

void SetCodeHex( unsigned long value )
{
    static char const hex[] = "0123456789abcdef";
    char code[11] = "0x";
    for ( int i = 0; i < 8; ++i )
        code[ 2 + i ] = hex[ ( value >> ( 28 - 4 * i ) ) & 15 ];
    code[10] = 0;
    SetCode( code );
}

void Copy( char * out, size_t size, char const * text )
{
    size_t i = 0;
    for ( ; text && text[i] && i + 1 < size; ++i )
        out[i] = text[i];
    out[i] = 0;
}

char const * Arch()
{
#if defined( __x86_64__ ) || defined( _M_X64 )
    return "x86_64";
#elif defined( __aarch64__ ) || defined( __arm64__ )
    return "arm64";
#elif defined( __i386__ ) || defined( _M_IX86 )
    return "x86";
#else
    return "other";
#endif
}

// the characters the report allows in osVersion, others as -
void VersionText( char * out, size_t size, std::string const & text )
{
    size_t n = 0;
    for ( char c : text )
    {
        if ( n + 1 >= size )
            break;
        bool const ok = ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' ) || c == ' ' || c == '.' || c == '_'
                        || c == '+' || c == ',' || c == '(' || c == ')' || c == '-';
        out[ n++ ] = ok ? c : '-';
    }
    out[n] = 0;
}
}

gCrashContext & gCrashCaptureContext()
{
    return sg_context;
}

bool gCrashCaptureHasBuildId()
{
    return sg_hasBuildId;
}

#ifdef WIN32
// ---- Windows ---------------------------------------------------------------------------------------------------------

namespace
{
wchar_t sg_folder[ 2048 ]; // with a backslash at the end
wchar_t sg_path[ 2200 ];
wchar_t sg_moduleText[ MAX_PATH + 1 ];
char sg_moduleNarrow[ MAX_PATH + 1 ];
CONTEXT sg_walk;
LONG volatile sg_busy = 0;
ULONGLONG sg_start = 0;

void AddFrame( DWORD64 pc )
{
    if ( sg_event.count >= gCRASH_MAX_FRAMES )
        return;
    gCrashFrame & frame = sg_event.frames[ sg_event.count++ ];
    HMODULE module = nullptr;
    if ( GetModuleHandleExW( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast< LPCWSTR >( pc ), &module ) && module )
    {
        DWORD const n = GetModuleFileNameW( module, sg_moduleText, MAX_PATH );
        sg_moduleText[ n < MAX_PATH ? n : MAX_PATH ] = 0;
        // only the file name, and in ASCII: the folder holds the user's name
        wchar_t const * name = sg_moduleText;
        for ( wchar_t const * c = sg_moduleText; *c; ++c )
            if ( *c == L'\\' || *c == L'/' )
                name = c + 1;
        size_t i = 0;
        for ( ; name[i] && i < MAX_PATH; ++i )
            sg_moduleNarrow[i] = name[i] < 128 ? char( name[i] ) : '_';
        sg_moduleNarrow[i] = 0;
        gCrashModuleName( frame.module, sizeof( frame.module ), sg_moduleNarrow );
        frame.offset = pc - reinterpret_cast< DWORD64 >( module );
    }
    else
    {
        Copy( frame.module, sizeof( frame.module ), "unknown" );
        frame.offset = pc;
    }
}

// from a CONTEXT up the stack, as the system's own unwinder does, leaving out the first skip frames
void Walk( CONTEXT & context, int skip )
{
    NT_TIB const * const tib = reinterpret_cast< NT_TIB const * >( NtCurrentTeb() );
    DWORD64 const low = reinterpret_cast< DWORD64 >( tib->StackLimit ), high = reinterpret_cast< DWORD64 >( tib->StackBase );
    for ( int i = 0; i < gCRASH_MAX_FRAMES + skip && context.Rip; ++i )
    {
        if ( i >= skip )
            AddFrame( context.Rip );
        DWORD64 base = 0;
        PRUNTIME_FUNCTION const function = RtlLookupFunctionEntry( context.Rip, &base, nullptr );
        if ( function )
        {
            PVOID data = nullptr;
            DWORD64 establisher = 0;
            RtlVirtualUnwind( UNW_FLAG_NHANDLER, base, context.Rip, function, &context, &data, &establisher, nullptr );
        }
        else
        {
            // a leaf function: the return address is on top of the stack
            if ( context.Rsp < low || context.Rsp + 8 > high )
                break;
            context.Rip = *reinterpret_cast< DWORD64 const * >( context.Rsp );
            context.Rsp += 8;
        }
        if ( context.Rsp < low || context.Rsp > high )
            break;
    }
}

void AppendWide( wchar_t * out, size_t size, wchar_t const * text )
{
    size_t n = 0;
    while ( out[n] && n + 1 < size )
        ++n;
    for ( ; *text && n + 1 < size; ++text )
        out[ n++ ] = *text;
    out[n] = 0;
}

void AppendWideNumber( wchar_t * out, size_t size, unsigned long long value )
{
    wchar_t digits[24];
    int n = 0;
    do
    {
        digits[ n++ ] = wchar_t( L'0' + value % 10 );
        value /= 10;
    } while ( value && n < 23 );
    wchar_t text[24];
    for ( int i = 0; i < n; ++i )
        text[i] = digits[ n - 1 - i ];
    text[n] = 0;
    AppendWide( out, size, text );
}

// the event into a new file of the folder. Returns the file name's start in sg_path, or null.
wchar_t const * Write()
{
    sg_event.uptime = ( GetTickCount64() - sg_start ) / 1000;
    size_t const length = gCrashFormat( sg_context, sg_event, sg_text, sizeof( sg_text ) );
    if ( length == 0 )
        return nullptr;
    FILETIME now;
    GetSystemTimeAsFileTime( &now );
    unsigned long long const ticks = ( static_cast< unsigned long long >( now.dwHighDateTime ) << 32 ) | now.dwLowDateTime;
    sg_path[0] = 0;
    AppendWide( sg_path, 2200, sg_folder );
    size_t const nameAt = wcslen( sg_path );
    AppendWide( sg_path, 2200, L"crash-" );
    AppendWideNumber( sg_path, 2200, ( ticks - 116444736000000000ULL ) / 10000000ULL );
    AppendWide( sg_path, 2200, L"-" );
    AppendWideNumber( sg_path, 2200, GetCurrentProcessId() );
    AppendWide( sg_path, 2200, L".txt" );
    HANDLE const file = CreateFileW( sg_path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr );
    if ( file == INVALID_HANDLE_VALUE )
        return nullptr;
    DWORD written = 0;
    WriteFile( file, sg_text, DWORD( length ), &written, nullptr );
    CloseHandle( file );
    return sg_path + nameAt;
}

LONG WINAPI Filter( EXCEPTION_POINTERS * info )
{
    if ( InterlockedExchange( &sg_busy, 1 ) == 0 && info && info->ContextRecord )
    {
        sg_event.kind = "exception";
        SetCodeHex( info->ExceptionRecord ? info->ExceptionRecord->ExceptionCode : 0 );
        sg_event.count = 0;
        sg_walk = *info->ContextRecord;
        Walk( sg_walk, 0 );
        Write();
    }
    // on to the system: the process ends with the exception's code, as without this filter
    return EXCEPTION_CONTINUE_SEARCH;
}

// skip: the frames of the capture itself, this function's own included
void __attribute__( ( noinline ) ) CaptureHere( char const * kind, char const * code, int skip )
{
    sg_event.kind = kind;
    SetCode( code );
    sg_event.count = 0;
    RtlCaptureContext( &sg_walk );
    Walk( sg_walk, skip );
}

void OnAbort( int )
{
    if ( InterlockedExchange( &sg_busy, 1 ) == 0 )
    {
        CaptureHere( "signal", "SIGABRT", 1 );
        Write();
    }
}

void BuildId()
{
    // the CodeView record that ld --build-id writes: the GUID as objdump -p shows it, then the age
    unsigned char const * const base = reinterpret_cast< unsigned char const * >( GetModuleHandleW( nullptr ) );
    IMAGE_DOS_HEADER const * const dos = reinterpret_cast< IMAGE_DOS_HEADER const * >( base );
    IMAGE_NT_HEADERS const * const nt = reinterpret_cast< IMAGE_NT_HEADERS const * >( base + dos->e_lfanew );
    IMAGE_DATA_DIRECTORY const & directory = nt->OptionalHeader.DataDirectory[ IMAGE_DIRECTORY_ENTRY_DEBUG ];
    if ( !directory.VirtualAddress || !directory.Size )
        return;
    IMAGE_DEBUG_DIRECTORY const * const entries = reinterpret_cast< IMAGE_DEBUG_DIRECTORY const * >( base + directory.VirtualAddress );
    for ( size_t i = 0; i < directory.Size / sizeof( IMAGE_DEBUG_DIRECTORY ); ++i )
    {
        if ( entries[i].Type != IMAGE_DEBUG_TYPE_CODEVIEW || !entries[i].AddressOfRawData || entries[i].SizeOfData < 24 )
            continue;
        unsigned char const * const record = base + entries[i].AddressOfRawData;
        if ( memcmp( record, "RSDS", 4 ) != 0 )
            continue;
        GUID guid;
        DWORD age;
        memcpy( &guid, record + 4, sizeof( guid ) );
        memcpy( &age, record + 20, sizeof( age ) );
        snprintf( sg_context.build, sizeof( sg_context.build ), "%08lx%04x%04x%02x%02x%02x%02x%02x%02x%02x%02x%lx", static_cast< unsigned long >( guid.Data1 ), guid.Data2,
                  guid.Data3, guid.Data4[0], guid.Data4[1], guid.Data4[2], guid.Data4[3], guid.Data4[4], guid.Data4[5], guid.Data4[6], guid.Data4[7],
                  static_cast< unsigned long >( age ) );
        sg_hasBuildId = true;
        return;
    }
}

void OsVersion()
{
    typedef LONG( WINAPI * GetVersion )( OSVERSIONINFOW * );
    GetVersion const get = reinterpret_cast< GetVersion >( reinterpret_cast< void * >( GetProcAddress( GetModuleHandleW( L"ntdll.dll" ), "RtlGetVersion" ) ) );
    OSVERSIONINFOW info;
    memset( &info, 0, sizeof( info ) );
    info.dwOSVersionInfoSize = sizeof( info );
    if ( get && get( &info ) == 0 )
        snprintf( sg_context.osVersion, sizeof( sg_context.osVersion ), "%lu.%lu.%lu", info.dwMajorVersion, info.dwMinorVersion, info.dwBuildNumber );
    else
        Copy( sg_context.osVersion, sizeof( sg_context.osVersion ), "unknown" );
}

bool InstallSystem( std::string const & folder )
{
    int const size = MultiByteToWideChar( CP_UTF8, 0, folder.c_str(), -1, sg_folder, 2000 );
    if ( size <= 1 )
        return false;
    AppendWide( sg_folder, 2048, L"\\" );
    sg_start = GetTickCount64();
    Copy( sg_context.os, sizeof( sg_context.os ), "windows" );
    OsVersion();
    BuildId();
    // room for the filter on a thread whose stack ran out
    ULONG guarantee = 64 * 1024;
    SetThreadStackGuarantee( &guarantee );
    SetUnhandledExceptionFilter( &Filter );
    signal( SIGABRT, &OnAbort );
    return true;
}

// CaptureHere, this function and gCrashCaptureNow are no part of the report
std::string __attribute__( ( noinline ) ) CaptureNow( char const * kind, char const * code )
{
    if ( InterlockedExchange( &sg_busy, 1 ) != 0 )
        return std::string();
    CaptureHere( kind, code, 3 );
    wchar_t const * const name = Write();
    std::string out;
    for ( wchar_t const * c = name; c && *c; ++c )
        out += char( *c );
    // a caught error: the program goes on, and a crash after it still gets its report
    if ( !strcmp( kind, "caught" ) )
        InterlockedExchange( &sg_busy, 0 );
    return out;
}
}

#else
// ---- Linux and macOS -------------------------------------------------------------------------------------------------

namespace
{
char sg_folder[ 4096 ];  // with a / at the end
char sg_temp[ 4200 ];    // the file opened at the start
char sg_path[ 4200 ];
int sg_fd = -1;
int volatile sg_busy = 0;
timespec sg_start;
void * sg_addresses[ gCRASH_MAX_FRAMES + 16 ];
char sg_alternate[ 64 * 1024 ];
int const sg_signals[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };

bool Claim()
{
    return __sync_lock_test_and_set( &sg_busy, 1 ) == 0;
}

void Append( char * out, size_t size, char const * text )
{
    size_t n = 0;
    while ( out[n] && n + 1 < size )
        ++n;
    for ( ; *text && n + 1 < size; ++text )
        out[ n++ ] = *text;
    out[n] = 0;
}

void AppendNumber( char * out, size_t size, unsigned long long value )
{
    char digits[24];
    int n = 0;
    do
    {
        digits[ n++ ] = char( '0' + value % 10 );
        value /= 10;
    } while ( value && n < 23 );
    char text[24];
    for ( int i = 0; i < n; ++i )
        text[i] = digits[ n - 1 - i ];
    text[n] = 0;
    Append( out, size, text );
}

void AddFrame( void * address )
{
    if ( sg_event.count >= gCRASH_MAX_FRAMES )
        return;
    gCrashFrame & frame = sg_event.frames[ sg_event.count++ ];
    Dl_info info;
    if ( dladdr( address, &info ) && info.dli_fbase )
    {
        // dli_fname may be a whole path: only its file name goes in
        gCrashModuleName( frame.module, sizeof( frame.module ), info.dli_fname );
        if ( !frame.module[0] )
            Copy( frame.module, sizeof( frame.module ), "unknown" );
        frame.offset = reinterpret_cast< uintptr_t >( address ) - reinterpret_cast< uintptr_t >( info.dli_fbase );
    }
    else
    {
        Copy( frame.module, sizeof( frame.module ), "unknown" );
        frame.offset = reinterpret_cast< uintptr_t >( address );
    }
}

// the stack from here; from pc on if it is in it, else pc and then all of it
void __attribute__( ( noinline ) ) Collect( void * pc, int skip )
{
    sg_event.count = 0;
    int const n = backtrace( sg_addresses, gCRASH_MAX_FRAMES + 16 );
    int from = skip;
    if ( pc )
    {
        from = -1;
        for ( int i = 0; i < n; ++i )
            if ( sg_addresses[i] == pc )
            {
                from = i;
                break;
            }
        if ( from < 0 )
        {
            AddFrame( pc );
            from = skip;
        }
    }
    for ( int i = from; i < n; ++i )
        AddFrame( sg_addresses[i] );
}

char const * Write()
{
    timespec now;
    clock_gettime( CLOCK_MONOTONIC, &now );
    sg_event.uptime = uint64_t( now.tv_sec > sg_start.tv_sec ? now.tv_sec - sg_start.tv_sec : 0 );
    size_t const length = gCrashFormat( sg_context, sg_event, sg_text, sizeof( sg_text ) );
    if ( length == 0 )
        return nullptr;
    timespec wall;
    clock_gettime( CLOCK_REALTIME, &wall );
    sg_path[0] = 0;
    Append( sg_path, sizeof( sg_path ), sg_folder );
    size_t const nameAt = strlen( sg_path );
    Append( sg_path, sizeof( sg_path ), "crash-" );
    AppendNumber( sg_path, sizeof( sg_path ), (unsigned long long)wall.tv_sec );
    Append( sg_path, sizeof( sg_path ), "-" );
    AppendNumber( sg_path, sizeof( sg_path ), (unsigned long long)getpid() );
    Append( sg_path, sizeof( sg_path ), ".txt" );
    // the file of the start; after the end of the program's own exit, a new one
    int fd = sg_fd;
    sg_fd = -1;
    bool const opened = fd < 0;
    if ( opened )
        fd = open( sg_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600 );
    if ( fd < 0 )
        return nullptr;
    size_t done = 0;
    while ( done < length )
    {
        ssize_t const got = write( fd, sg_text + done, length - done );
        if ( got <= 0 )
            break;
        done += size_t( got );
    }
    close( fd );
    if ( !opened && rename( sg_temp, sg_path ) != 0 )
        return nullptr;
    return sg_path + nameAt;
}

char const * SignalName( int signal )
{
    switch ( signal )
    {
    case SIGSEGV: return "SIGSEGV";
    case SIGBUS: return "SIGBUS";
    case SIGILL: return "SIGILL";
    case SIGFPE: return "SIGFPE";
    case SIGABRT: return "SIGABRT";
    default: return "signal";
    }
}

void * ProgramCounter( void * context )
{
    if ( !context )
        return nullptr;
    ucontext_t const * const uc = static_cast< ucontext_t const * >( context );
#if defined( __APPLE__ ) && defined( __x86_64__ )
    return reinterpret_cast< void * >( uc->uc_mcontext->__ss.__rip );
#elif defined( __APPLE__ ) && defined( __arm64__ )
    return reinterpret_cast< void * >( __darwin_arm_thread_state64_get_pc( uc->uc_mcontext->__ss ) );
#elif defined( __linux__ ) && defined( __x86_64__ )
    return reinterpret_cast< void * >( uc->uc_mcontext.gregs[ REG_RIP ] );
#elif defined( __linux__ ) && defined( __aarch64__ )
    return reinterpret_cast< void * >( uc->uc_mcontext.pc );
#else
    (void)uc;
    return nullptr;
#endif
}

void OnSignal( int signal, siginfo_t *, void * context )
{
    int const saved = errno;
    if ( Claim() )
    {
        sg_event.kind = "signal";
        SetCode( SignalName( signal ) );
        Collect( ProgramCounter( context ), 0 );
        Write();
    }
    errno = saved;
    // SA_RESETHAND gave the signal its default action back: once this returns, it ends the process as before
    ::raise( signal );
}

#ifdef __APPLE__
void BuildId()
{
    mach_header_64 const * const header = reinterpret_cast< mach_header_64 const * >( _dyld_get_image_header( 0 ) );
    if ( !header || header->magic != MH_MAGIC_64 )
        return;
    load_command const * command = reinterpret_cast< load_command const * >( header + 1 );
    for ( uint32_t i = 0; i < header->ncmds; ++i )
    {
        if ( command->cmd == LC_UUID )
        {
            uuid_command const * const uuid = reinterpret_cast< uuid_command const * >( command );
            gCrashHex( sg_context.build, sizeof( sg_context.build ), uuid->uuid, 16 );
            sg_hasBuildId = true;
            return;
        }
        command = reinterpret_cast< load_command const * >( reinterpret_cast< char const * >( command ) + command->cmdsize );
    }
}

void OsVersion()
{
    char version[64] = "";
    size_t size = sizeof( version );
    if ( sysctlbyname( "kern.osproductversion", version, &size, nullptr, 0 ) != 0 )
        Copy( version, sizeof( version ), "unknown" );
    VersionText( sg_context.osVersion, sizeof( sg_context.osVersion ), version );
}
#else
int BuildIdOf( dl_phdr_info * info, size_t, void * )
{
    // the first object is the program itself
    for ( int i = 0; i < info->dlpi_phnum; ++i )
    {
        ElfW( Phdr ) const & header = info->dlpi_phdr[i];
        if ( header.p_type != PT_NOTE )
            continue;
        char const * at = reinterpret_cast< char const * >( info->dlpi_addr + header.p_vaddr );
        char const * const end = at + header.p_memsz;
        while ( at + sizeof( ElfW( Nhdr ) ) <= end )
        {
            ElfW( Nhdr ) const * const note = reinterpret_cast< ElfW( Nhdr ) const * >( at );
            char const * const name = at + sizeof( ElfW( Nhdr ) );
            char const * const desc = name + ( ( note->n_namesz + 3 ) & ~3u );
            if ( note->n_type == NT_GNU_BUILD_ID && note->n_namesz == 4 && memcmp( name, "GNU", 4 ) == 0 && desc + note->n_descsz <= end )
            {
                gCrashHex( sg_context.build, sizeof( sg_context.build ), reinterpret_cast< unsigned char const * >( desc ), note->n_descsz );
                sg_hasBuildId = true;
                return 1;
            }
            at = desc + ( ( note->n_descsz + 3 ) & ~3u );
        }
    }
    return 1;
}

void BuildId()
{
    dl_iterate_phdr( &BuildIdOf, nullptr );
}

void OsVersion()
{
    // the distribution and the kernel: "ubuntu 24.04, kernel 6.8.0-45-generic"
    std::string id, version;
    std::ifstream in( "/etc/os-release" );
    std::string line;
    while ( std::getline( in, line ) )
    {
        auto value = [&line]( size_t at )
        {
            std::string v = line.substr( at );
            if ( v.size() >= 2 && ( v[0] == '"' || v[0] == '\'' ) )
                v = v.substr( 1, v.size() - 2 );
            return v;
        };
        if ( line.compare( 0, 3, "ID=" ) == 0 )
            id = value( 3 );
        else if ( line.compare( 0, 11, "VERSION_ID=" ) == 0 )
            version = value( 11 );
    }
    utsname name;
    std::string kernel = uname( &name ) == 0 ? name.release : "";
    std::string text = id.empty() ? std::string( "linux" ) : id;
    if ( !version.empty() )
        text += " " + version;
    if ( !kernel.empty() )
        text += ", kernel " + kernel;
    VersionText( sg_context.osVersion, sizeof( sg_context.osVersion ), text );
}
#endif

void RemoveOldTemps( std::string const & folder )
{
    // a file of a start whose process is gone: it ended without the cleanup of its exit
    std::error_code error;
    std::string const prefix = ".run-";
    for ( fs::directory_iterator it( folder, error ), end; !error && it != end; it.increment( error ) )
    {
        std::string const name = it->path().filename().string();
        if ( name.compare( 0, prefix.size(), prefix ) != 0 )
            continue;
        long const pid = strtol( name.c_str() + prefix.size(), nullptr, 10 );
        if ( pid > 0 && pid != long( getpid() ) && kill( pid_t( pid ), 0 ) != 0 && errno == ESRCH )
            fs::remove( it->path(), error );
    }
}

void CloseAtExit()
{
    if ( sg_fd >= 0 && __sync_lock_test_and_set( &sg_busy, 1 ) == 0 )
    {
        close( sg_fd );
        sg_fd = -1;
        unlink( sg_temp );
        // a crash after this point still writes its report, into a file it opens itself
        __sync_lock_release( &sg_busy );
    }
}

bool InstallSystem( std::string const & folder )
{
    if ( folder.size() + 64 > sizeof( sg_folder ) )
        return false;
    sg_folder[0] = 0;
    Append( sg_folder, sizeof( sg_folder ), folder.c_str() );
    Append( sg_folder, sizeof( sg_folder ), "/" );
    clock_gettime( CLOCK_MONOTONIC, &sg_start );
#ifdef __APPLE__
    Copy( sg_context.os, sizeof( sg_context.os ), "macos" );
#else
    Copy( sg_context.os, sizeof( sg_context.os ), "linux" );
#endif
    OsVersion();
    BuildId();
    RemoveOldTemps( folder );

    sg_temp[0] = 0;
    Append( sg_temp, sizeof( sg_temp ), sg_folder );
    Append( sg_temp, sizeof( sg_temp ), ".run-" );
    AppendNumber( sg_temp, sizeof( sg_temp ), (unsigned long long)getpid() );
    Append( sg_temp, sizeof( sg_temp ), ".tmp" );
    sg_fd = open( sg_temp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600 );
    if ( sg_fd >= 0 )
        atexit( &CloseAtExit );

    // backtrace() loads its unwinder on its first call, and dladdr binds on its first: both now, not in a crash
    backtrace( sg_addresses, 2 );
    Dl_info info;
    dladdr( reinterpret_cast< void * >( &InstallSystem ), &info );

    stack_t stack;
    memset( &stack, 0, sizeof( stack ) );
    stack.ss_sp = sg_alternate;
    stack.ss_size = sizeof( sg_alternate );
    sigaltstack( &stack, nullptr );
    struct sigaction action;
    memset( &action, 0, sizeof( action ) );
    action.sa_sigaction = &OnSignal;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
    sigemptyset( &action.sa_mask );
    for ( int signal : sg_signals )
        sigaction( signal, &action, nullptr );
    return true;
}

std::string __attribute__( ( noinline ) ) CaptureNow( char const * kind, char const * code )
{
    if ( !Claim() )
        return std::string();
    sg_event.kind = kind;
    SetCode( code );
    // Collect, this function and gCrashCaptureNow are no part of the report
    Collect( nullptr, 3 );
    char const * const name = Write();
    std::string const out = name ? std::string( name ) : std::string();
    // a caught error: the program goes on, and a crash after it still gets its report (in a file it opens itself)
    if ( !strcmp( kind, "caught" ) )
        __sync_lock_release( &sg_busy );
    return out;
}
}
#endif

// ---- everywhere --------------------------------------------------------------------------------------------------------

namespace
{
void OnTerminate()
{
    char const * code = "no_exception";
    if ( std::exception_ptr const current = std::current_exception() )
    {
        try
        {
            std::rethrow_exception( current );
        }
        catch ( std::exception const & )
        {
            code = "std_exception";
        }
        catch ( ... )
        {
            code = "unknown";
        }
    }
    gCrashCaptureNow( "terminate", code );
    // the runtime's own handler says what was thrown and aborts; the abort's signal finds the report written
    if ( sg_previousTerminate )
        sg_previousTerminate();
    abort();
}
}

void gCrashCaptureInstall( std::string const & folder )
{
    if ( sg_installed || folder.empty() )
        return;
    std::error_code error;
    fs::create_directories( fs::u8path( folder ), error );
    Copy( sg_context.arch, sizeof( sg_context.arch ), Arch() );
    if ( !InstallSystem( folder ) )
        return;
    sg_installed = true;
    sg_previousTerminate = std::set_terminate( &OnTerminate );
}

std::string __attribute__( ( noinline ) ) gCrashCaptureNow( char const * kind, char const * code )
{
    if ( !sg_installed )
        return std::string();
    return CaptureNow( kind, code );
}
