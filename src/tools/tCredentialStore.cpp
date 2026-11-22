// see tCredentialStore.h
#include "tCredentialStore.h"

#ifdef WIN32

#include <windows.h>
#include <wincred.h>

#include <cstring>
#include <vector>

namespace tCredentialStore
{

// Latin-1 to UTF-16 is one to one
static std::wstring Wide( std::string const & text )
{
    std::wstring out;
    out.reserve( text.size() );
    for ( unsigned char c : text )
        out += static_cast< wchar_t >( c );
    return out;
}

bool Available()
{
    return true;
}

bool Save( std::string const & key, std::string const & user, std::string const & secret )
{
    std::wstring target = Wide( key ), name = Wide( user );
    std::vector< BYTE > blob( secret.begin(), secret.end() );

    CREDENTIALW credential;
    std::memset( &credential, 0, sizeof( credential ) );
    credential.Type = CRED_TYPE_GENERIC;
    credential.TargetName = &target[0];
    credential.UserName = &name[0];
    credential.CredentialBlob = blob.empty() ? NULL : &blob[0];
    credential.CredentialBlobSize = static_cast< DWORD >( blob.size() );
    credential.Persist = CRED_PERSIST_LOCAL_MACHINE; // this user on this PC, no roaming
    bool const saved = CredWriteW( &credential, 0 ) != FALSE;

    if ( !blob.empty() )
        SecureZeroMemory( &blob[0], blob.size() );
    return saved;
}

bool Load( std::string const & key, std::string & secret )
{
    PCREDENTIALW credential = NULL;
    if ( !CredReadW( Wide( key ).c_str(), CRED_TYPE_GENERIC, 0, &credential ) )
        return false;
    secret.assign( reinterpret_cast< char const * >( credential->CredentialBlob ), credential->CredentialBlobSize );
    CredFree( credential );
    return true;
}

bool Remove( std::string const & key )
{
    return CredDeleteW( Wide( key ).c_str(), CRED_TYPE_GENERIC, 0 ) != FALSE || GetLastError() == ERROR_NOT_FOUND;
}

}

#elif defined(__linux__)

#include <dlfcn.h>

#include <cstring>

// libsecret without a build dependency: the client runs fine on a system that does not have it, and then saves nothing.
// These declarations follow libsecret-1's stable API (secret/secret-schema.h, secret/secret-password.h).
namespace
{

enum { SECRET_SCHEMA_ATTRIBUTE_STRING = 0, SECRET_SCHEMA_NONE = 0 };

struct SecretSchemaAttribute
{
    char const * name;
    int type;
};

struct SecretSchema
{
    char const * name;
    int flags;
    SecretSchemaAttribute attributes[32];
    int reserved;
    void * reserved1, * reserved2, * reserved3, * reserved4, * reserved5, * reserved6, * reserved7;
};

struct GError;

typedef int ( *StoreFn )( SecretSchema const *, char const * collection, char const * label, char const * password, void * cancellable, GError **, ... );
typedef char * ( *LookupFn )( SecretSchema const *, void * cancellable, GError **, ... );
typedef int ( *ClearFn )( SecretSchema const *, void * cancellable, GError **, ... );
typedef void ( *FreeFn )( char * );
typedef void ( *ErrorFreeFn )( GError * );

struct Library
{
    StoreFn store = nullptr;
    LookupFn lookup = nullptr;
    ClearFn clear = nullptr;
    FreeFn free = nullptr;
    ErrorFreeFn errorFree = nullptr;

    Library()
    {
        void * const handle = dlopen( "libsecret-1.so.0", RTLD_NOW | RTLD_LOCAL );
        if ( !handle )
            return;
        store = reinterpret_cast< StoreFn >( dlsym( handle, "secret_password_store_sync" ) );
        lookup = reinterpret_cast< LookupFn >( dlsym( handle, "secret_password_lookup_sync" ) );
        clear = reinterpret_cast< ClearFn >( dlsym( handle, "secret_password_clear_sync" ) );
        free = reinterpret_cast< FreeFn >( dlsym( handle, "secret_password_free" ) );
        errorFree = reinterpret_cast< ErrorFreeFn >( dlsym( handle, "g_error_free" ) );
    }

    bool Usable() const
    {
        return store && lookup && clear && free && errorFree;
    }
};

Library const & Secret()
{
    static Library library;
    return library;
}

SecretSchema const & Schema()
{
    static SecretSchema schema = [] {
        SecretSchema s;
        std::memset( &s, 0, sizeof( s ) );
        s.name = "io.retrocycles.ClassicLogin";
        s.flags = SECRET_SCHEMA_NONE;
        s.attributes[0].name = "key";
        s.attributes[0].type = SECRET_SCHEMA_ATTRIBUTE_STRING;
        return s;
    }();
    return schema;
}

// the store's text is UTF-8, the game's Latin-1
std::string Utf8( std::string const & text )
{
    std::string out;
    for ( unsigned char c : text )
    {
        if ( c < 0x80 )
            out += static_cast< char >( c );
        else
        {
            out += static_cast< char >( 0xC0 | ( c >> 6 ) );
            out += static_cast< char >( 0x80 | ( c & 0x3F ) );
        }
    }
    return out;
}

bool Failed( GError * & error )
{
    if ( !error )
        return false;
    Secret().errorFree( error );
    error = nullptr;
    return true;
}

}

namespace tCredentialStore
{

bool Available()
{
    if ( !Secret().Usable() )
        return false;
    // a lookup under our own schema shows whether a Secret Service answers
    static int answer = -1;
    if ( answer < 0 )
    {
        GError * error = nullptr;
        char * const value = Secret().lookup( &Schema(), nullptr, &error, "key", "availability check", nullptr );
        if ( value )
            Secret().free( value );
        answer = Failed( error ) ? 0 : 1;
    }
    return answer > 0;
}

bool Save( std::string const & key, std::string const & user, std::string const & secret )
{
    if ( !Available() )
        return false;
    GError * error = nullptr;
    std::string const label = "Retrocycles classic login " + Utf8( user );
    int const saved = Secret().store( &Schema(), nullptr, label.c_str(), secret.c_str(), nullptr, &error, "key", Utf8( key ).c_str(), nullptr );
    return !Failed( error ) && saved;
}

bool Load( std::string const & key, std::string & secret )
{
    if ( !Available() )
        return false;
    GError * error = nullptr;
    char * const value = Secret().lookup( &Schema(), nullptr, &error, "key", Utf8( key ).c_str(), nullptr );
    if ( Failed( error ) || !value )
        return false;
    secret = value;
    Secret().free( value );
    return true;
}

bool Remove( std::string const & key )
{
    if ( !Available() )
        return true;
    GError * error = nullptr;
    Secret().clear( &Schema(), nullptr, &error, "key", Utf8( key ).c_str(), nullptr );
    return !Failed( error );
}

}

#elif defined(__APPLE__)

// the player's login keychain: one generic password item per key (service = key, account = user). Security framework
// (configure.ac links it on macOS). An item belongs to the program that made it: a build with another signature has to ask
// the player once before it reads it, so releases must keep one signing identity (desktop/mac/README.md).
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>

namespace tCredentialStore
{

// the game's Latin-1 as a CFString
static CFStringRef Text( std::string const & text )
{
    return CFStringCreateWithBytes( kCFAllocatorDefault, reinterpret_cast< UInt8 const * >( text.data() ), static_cast< CFIndex >( text.size() ), kCFStringEncodingISOLatin1, false );
}

// the query for one key; the caller adds what it needs and releases it
static CFMutableDictionaryRef Query( std::string const & key )
{
    CFMutableDictionaryRef query = CFDictionaryCreateMutable( kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks );
    CFStringRef service = Text( key );
    CFDictionarySetValue( query, kSecClass, kSecClassGenericPassword );
    CFDictionarySetValue( query, kSecAttrService, service );
    CFRelease( service );
    return query;
}

bool Available()
{
    return true;
}

bool Save( std::string const & key, std::string const & user, std::string const & secret )
{
    CFDataRef data = CFDataCreate( kCFAllocatorDefault, reinterpret_cast< UInt8 const * >( secret.data() ), static_cast< CFIndex >( secret.size() ) );
    CFMutableDictionaryRef query = Query( key );
    OSStatus status = SecItemCopyMatching( query, nullptr );
    if ( status == errSecSuccess )
    {
        CFMutableDictionaryRef change = CFDictionaryCreateMutable( kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks );
        CFDictionarySetValue( change, kSecValueData, data );
        status = SecItemUpdate( query, change );
        CFRelease( change );
    }
    else
    {
        CFStringRef account = Text( user ), label = Text( "Retrocycles classic login " + user );
        CFDictionarySetValue( query, kSecAttrAccount, account );
        CFDictionarySetValue( query, kSecAttrLabel, label );
        CFDictionarySetValue( query, kSecValueData, data );
        status = SecItemAdd( query, nullptr );
        CFRelease( account );
        CFRelease( label );
    }
    CFRelease( query );
    CFRelease( data );
    return status == errSecSuccess;
}

bool Load( std::string const & key, std::string & secret )
{
    CFMutableDictionaryRef query = Query( key );
    CFDictionarySetValue( query, kSecReturnData, kCFBooleanTrue );
    CFDictionarySetValue( query, kSecMatchLimit, kSecMatchLimitOne );
    CFTypeRef result = nullptr;
    OSStatus const status = SecItemCopyMatching( query, &result );
    CFRelease( query );
    if ( status != errSecSuccess || !result )
        return false;
    bool const ok = CFGetTypeID( result ) == CFDataGetTypeID();
    if ( ok )
    {
        CFDataRef data = static_cast< CFDataRef >( result );
        secret.assign( reinterpret_cast< char const * >( CFDataGetBytePtr( data ) ), static_cast< size_t >( CFDataGetLength( data ) ) );
    }
    CFRelease( result );
    return ok;
}

bool Remove( std::string const & key )
{
    CFMutableDictionaryRef query = Query( key );
    OSStatus const status = SecItemDelete( query );
    CFRelease( query );
    return status == errSecSuccess || status == errSecItemNotFound;
}

}

#else

// no store on this system: nothing is saved
namespace tCredentialStore
{
bool Available() { return false; }
bool Save( std::string const &, std::string const &, std::string const & ) { return false; }
bool Load( std::string const &, std::string & ) { return false; }
bool Remove( std::string const & ) { return true; }
}

#endif
