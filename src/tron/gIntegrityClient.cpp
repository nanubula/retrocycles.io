// See gIntegrityClient.h.

#include "gIntegrityClient.h"
#include "gIntegrityClientKey.h"
#include "gIntegrityImage.h"
#include "gIntegrityInput.h"
#include "gIntegrityNet.h"
#include "gIntegrityProtocol.h"
#include "gIntegrityState.h"
#include "gDesktopUpdateFetch.h"

#include "nNetwork.h"
#include "rScreen.h"
#include "rSysdep.h"
#include "tConsole.h"
#include "tDirectories.h"
#include "tSysTime.h"
#include "tString.h"

#include "monocypher.h"
#include "thirdparty/nlohmann/json.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <fstream>
#include <memory>
#include <mutex>
#include <system_error>
#include <thread>

#ifdef WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

//! The session of the desktop sign-in, empty if nobody signed in (gBrowserDesktop.cpp). Only the registration's rate limit reads it.
std::string gDesktopSessionToken();

namespace
{
char const * const sg_challengeKeyList[] = {
#include "gIntegrityKeys.inc"
    nullptr
};
char const * const sg_defaultPlatform = "https://api.retrocycles.io";
int const sg_maxBusy = 4; //!< checks at the same time; more are refused with "busy" and count as nothing but a late answer
int64_t const sg_registerAgainSeconds = 30 * 24 * 3600; //!< the platform removes an install it has not seen for a year, so a client says so again now and then
int const sg_maxHelloLooks = 4; //!< hellos this client looks at on one connection: a signature check is cheap, but a server must not be able to ask for many

std::vector< gIntegrityKey > const & ChallengeKeys()
{
    static std::vector< gIntegrityKey > const keys = []
    {
        std::vector< gIntegrityKey > list;
        for ( char const * const * text = sg_challengeKeyList; *text; ++text )
        {
            std::vector< uint8_t > raw;
            if ( gIntegrityFromBase64Url( *text, raw ) && raw.size() == 32 )
            {
                gIntegrityKey key{};
                memcpy( key.data(), raw.data(), 32 );
                list.push_back( key );
            }
        }
        return list;
    }();
    return keys;
}

// what the threads share. It lives as long as the longest thread, also past the end of the program's globals.
struct Shared
{
    std::mutex lock;
    struct Done
    {
        uint64_t connection;
        unsigned short descriptor;
        std::vector< uint8_t > bytes;
    };
    std::deque< Done > done;
    std::atomic< bool > anyDone{ false };
    std::atomic< int > busy{ 0 };
    gIntegrityReplayGuard replay;
    // input reports (388): the install key, from the answer thread, while this connection's room asks for them
    uint64_t inputConnection = 0;
    bool hasInputKey = false;
    uint8_t inputSeed[ 32 ] = {};
    std::unique_ptr< gIntegrityImageView > view;
    std::string viewError;
    std::string logPath;

    void Finish( uint64_t connection, unsigned short descriptor, std::vector< uint8_t > bytes )
    {
        std::lock_guard< std::mutex > guard( lock );
        done.push_back( Done{ connection, descriptor, std::move( bytes ) } );
        anyDone = true;
    }
    // the tests' record, only in a test build with RETROCYCLES_INTEGRITY_LOG set. It never holds a key, but it holds the install id.
    void Log( std::string const & line )
    {
#ifdef AA_DESKTOP_TEST_BUILD
        if ( logPath.empty() )
            return;
        std::lock_guard< std::mutex > guard( lock );
        std::ofstream out( logPath, std::ios::app );
        out << line << "\n";
#else
        (void)line;
#endif
    }
};
std::shared_ptr< Shared > const & TheShared()
{
    static std::shared_ptr< Shared > const shared = []
    {
        std::shared_ptr< Shared > s = std::make_shared< Shared >();
#ifdef AA_DESKTOP_TEST_BUILD
        char const * const path = getenv( "RETROCYCLES_INTEGRITY_LOG" );
        if ( path )
            s->logPath = path;
#endif
        return s;
    }();
    return shared;
}

// the game thread's state
gIntegrityHello sg_hello;
bool sg_hasHello = false;
int sg_helloLooks = 0;
bool sg_toldClock = false;
uint64_t sg_connection = 0;
bool sg_wantsInput = false;  //!< the good hello of this connection asks for input reports
uint32_t sg_inputSeq = 0;
double sg_nextInput = 0;
double const sg_inputSeconds = 30; //!< one report per interval

void ForgetInputKey( Shared & shared )
{
    std::lock_guard< std::mutex > guard( shared.lock );
    crypto_wipe( shared.inputSeed, sizeof( shared.inputSeed ) );
    shared.hasInputKey = false;
    shared.inputConnection = 0;
}

void LowerPriority()
{
#ifdef WIN32
    SetThreadPriority( GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL );
#endif
}

std::string PlatformUrl()
{
#ifdef AA_DESKTOP_TEST_BUILD
    // a test build can name another platform
    char const * const url = getenv( "RETROCYCLES_PLATFORM_URL" );
    return url && *url ? url : sg_defaultPlatform;
#else
    return sg_defaultPlatform;
#endif
}

// ---- the install key ------------------------------------------------------------------------------------------

struct Install
{
    uint8_t seed[ 32 ] = {};
    std::string id;
    int64_t registeredAt = 0; //!< by this computer's clock
    bool has = false;
};

// A file in the player's own folder. Not the OS password store: the key is revocable and identifies an install, it unlocks nothing.
bool LoadInstall( std::string const & path, std::string const & platform, Install & install )
{
#ifndef WIN32
    // a file of an older build may have the umask's permissions
    chmod( path.c_str(), 0600 );
#endif
    std::ifstream in( path );
    std::string seedText, id, savedPlatform;
    if ( !std::getline( in, seedText ) || !std::getline( in, id ) || !std::getline( in, savedPlatform ) )
        return false;
    std::vector< uint8_t > raw;
    if ( !gIntegrityFromBase64Url( seedText, raw ) || raw.size() != 32 || savedPlatform != platform || id.empty() || id.size() > gINTEGRITY_MAX_ID )
        return false;
    memcpy( install.seed, raw.data(), 32 );
    install.id = id;
    install.has = true;
    std::string when;
    if ( std::getline( in, when ) )
        install.registeredAt = strtoll( when.c_str(), nullptr, 10 );
    return true;
}

void SaveInstall( std::string const & path, std::string const & platform, Install const & install )
{
    std::string const text = gIntegrityBase64Url( install.seed, 32 ) + "\n" + install.id + "\n" + platform + "\n" + std::to_string( install.registeredAt ) + "\n";
#ifdef WIN32
    std::ofstream out( path, std::ios::trunc );
    out << text;
#else
    // only the player can read the seed. Not tPath::Open: this runs on a worker thread, and umask is the whole process's.
    int const fd = open( path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600 );
    if ( fd < 0 )
        return;
    fchmod( fd, 0600 );
    size_t done = 0;
    while ( done < text.size() )
    {
        ssize_t const n = write( fd, text.data() + done, text.size() - done );
        if ( n <= 0 )
            break;
        done += size_t( n );
    }
    close( fd );
#endif
}

// Makes the key, if there is none yet, and registers it. The release key proves the release and the install key proves it holds itself. The same key again is the same
// install, also if the platform removed it after a long time away. Any failure: nothing changes, and the room decides.
bool RegisterInstall( std::string const & platform, std::string const & bearer, Install & install, std::string & error )
{
    std::string const releaseId = gIntegrityReleaseId;
    std::string const os = gIntegrityImageView::ThisOs();
    std::string response;
    long status = 0;
    if ( !gDesktopUpdate::HttpPostJson( platform + "/v1/integrity/installs/nonce", "{}", std::string(), response, status ) || status != 200 )
    {
        error = "no nonce (HTTP " + std::to_string( status ) + ")";
        return false;
    }
    std::vector< uint8_t > nonce;
    try
    {
        auto const json = nlohmann::json::parse( response );
        if ( !gIntegrityFromBase64Url( json.at( "nonce" ).get< std::string >(), nonce ) || nonce.empty() || nonce.size() > 64 )
        {
            error = "a bad nonce";
            return false;
        }
    }
    catch ( std::exception const & )
    {
        error = "a bad nonce answer";
        return false;
    }

    if ( !install.has && !gIntegrityRandomBytes( install.seed, 32 ) )
    {
        error = "no secure random bytes";
        return false;
    }
    gIntegrityKey const key = gIntegrityPublicKey( install.seed );
    std::vector< uint8_t > const message = gIntegrityRegisterMessage( nonce, releaseId, os, key );
    gIntegritySignature const byRelease = gIntegritySign( gIntegrityReleaseSeed, message );
    gIntegritySignature const byInstall = gIntegritySign( install.seed, message );
    nlohmann::json body;
    body[ "releaseId" ] = releaseId;
    body[ "os" ] = os;
    body[ "publicKey" ] = gIntegrityBase64Url( key.data(), key.size() );
    body[ "nonce" ] = gIntegrityBase64Url( nonce.data(), nonce.size() );
    body[ "releaseSignature" ] = gIntegrityBase64Url( byRelease.data(), byRelease.size() );
    body[ "installSignature" ] = gIntegrityBase64Url( byInstall.data(), byInstall.size() );
    if ( !gDesktopUpdate::HttpPostJson( platform + "/v1/integrity/installs", body.dump(), bearer, response, status ) || status != 200 )
    {
        error = "registration refused (HTTP " + std::to_string( status ) + ")";
        return false;
    }
    std::string id;
    try
    {
        id = nlohmann::json::parse( response ).at( "installId" ).get< std::string >();
    }
    catch ( std::exception const & )
    {
        error = "a bad registration answer";
        return false;
    }
    if ( id.empty() || id.size() > gINTEGRITY_MAX_ID )
    {
        error = "a bad install id";
        return false;
    }
    install.id = id;
    install.has = true;
    return true;
}

// ---- the threads ---------------------------------------------------------------------------------------------------

void AnswerThread( std::shared_ptr< Shared > shared, uint64_t connection, gIntegrityHello hello, std::string address, std::string installPath, std::string bearer )
{
    LowerPriority();
    gIntegrityAnswer answer;
    answer.os = gIntegrityImageView::ThisOs();
    answer.releaseId = gIntegrityReleaseId;
    answer.connection = address;
    if ( answer.releaseId.empty() )
    {
        answer.status = gIntegrityAnswerNoKey;
        shared->Log( "hello: this build has no release key" );
    }
    else
    {
        answer.signature = gIntegritySign( gIntegrityReleaseSeed, gIntegrityReleaseMessage( hello.nonce, hello.session, answer.releaseId, answer.os, hello.serverId, answer.connection ) );
        if ( hello.flags & gINTEGRITY_HELLO_WANTS_INSTALL )
        {
            std::string const platform = PlatformUrl();
            Install install;
            bool const loaded = LoadInstall( installPath, platform, install );
            int64_t const now = int64_t( time( nullptr ) );
            if ( !loaded || now - install.registeredAt > sg_registerAgainSeconds )
            {
                std::string error;
                if ( RegisterInstall( platform, bearer, install, error ) )
                {
                    install.registeredAt = now;
                    SaveInstall( installPath, platform, install );
                    shared->Log( ( loaded ? "install registered again: " : "install registered: " ) + install.id );
                }
                else
                    shared->Log( "install not registered: " + error );
            }
            if ( install.has )
            {
                answer.installId = install.id;
                answer.installSignature = gIntegritySign( install.seed, gIntegrityInstallMessage( hello.nonce, hello.session, answer.releaseId, answer.os, hello.serverId, answer.connection, install.id ) );
                if ( hello.flags & gINTEGRITY_HELLO_WANTS_INPUT )
                {
                    // the key signs this connection's input reports; it is wiped when the connection ends
                    std::lock_guard< std::mutex > guard( shared->lock );
                    memcpy( shared->inputSeed, install.seed, sizeof( shared->inputSeed ) );
                    shared->inputConnection = connection;
                    shared->hasInputKey = true;
                }
                crypto_wipe( install.seed, sizeof( install.seed ) );
            }
        }
        shared->Log( "hello: answered as " + answer.releaseId + " " + answer.os + " install " + answer.installId );
    }
    shared->Finish( connection, gINTEGRITY_ANSWER_DESCRIPTOR, gIntegrityEncode( answer ) );
}

void LogChallenge( Shared & shared, gIntegrityResult const & result, int64_t checkMicroseconds, int64_t hashMicroseconds )
{
    shared.Log( std::string( "challenge: " ) + gIntegrityRefusalName( result.refusal ) + " fault " + std::to_string( int( result.check.fault ) )
                + " check_us " + std::to_string( checkMicroseconds ) + " hash_us " + std::to_string( hashMicroseconds ) );
}

// a challenge that passed gIntegrityCheckChallenge on the game thread
void ChallengeThread( std::shared_ptr< Shared > shared, uint64_t connection, gIntegrityChallenge challenge, std::array< int32_t, gINTEGRITY_SLOTS > slots, int64_t checkMicroseconds )
{
    LowerPriority();
    auto const started = std::chrono::steady_clock::now();
    gIntegrityResult result;
    result.nonce = challenge.nonce;
    result.refusal = gIntegrityRefusedNone;
    gIntegrityImageView const * view = nullptr;
    {
        std::lock_guard< std::mutex > guard( shared->lock );
        if ( !shared->view )
        {
            shared->view.reset( new gIntegrityImageView );
            // on failure the view has size 0: every range is outside it, and the server sees a failure
            shared->view->LoadSelf( shared->viewError );
        }
        view = shared->view.get();
    }
    gIntegrityRunCheck( challenge, *view, slots.data(), result.check, gIntegrityBuildMix() );
    auto const finished = std::chrono::steady_clock::now();
    LogChallenge( *shared, result, checkMicroseconds, std::chrono::duration_cast< std::chrono::microseconds >( finished - started ).count() );
    shared->Finish( connection, gINTEGRITY_RESULT_DESCRIPTOR, gIntegrityEncode( result ) );
    --shared->busy;
}

// ---- the game thread -----------------------------------------------------------------------------------------------

// Once per connection at most, and never a word to the server.
void WarnClock()
{
    if ( sg_toldClock )
        return;
    sg_toldClock = true;
    con << "This room checks that clients are official builds. Its check has expired for this computer. Set the computer's clock to the right time, then join again.\n";
}

void OnHello( int sender, std::vector< uint8_t > const & bytes )
{
    if ( sender != 0 || sn_GetNetState() != nCLIENT )
        return;
    // one answer per connection, and only a few looks at a hello that is no good
    if ( sg_hasHello || sg_helloLooks >= sg_maxHelloLooks )
        return;
    ++sg_helloLooks;
    std::shared_ptr< Shared > const & shared = TheShared();
    gIntegrityHello hello;
    tString peer;
    sn_GetAdr( 0, peer );
    std::string const address = static_cast< char const * >( peer );
    gIntegrityRefusal const refusal = gIntegrityDecode( bytes.data(), bytes.size(), hello )
        ? gIntegrityCheckHello( hello, ChallengeKeys(), address, int64_t( time( nullptr ) ) )
        : gIntegrityRefusedMalformed;
    if ( refusal != gIntegrityRefusedNone )
    {
        // silent: no signature, no install key, no registration, no message to the server
        shared->Log( "hello refused: " + std::string( gIntegrityRefusalName( refusal ) ) + " at " + address );
        if ( refusal == gIntegrityRefusedExpired )
            WarnClock();
        else
            con << "This server asked for a client check that the platform has not signed for this address. The game sent nothing.\n";
        return;
    }
    sg_hello = hello;
    sg_hasHello = true;
    ++sg_connection;
    // counts start only for a room whose signed hello asks for them
    sg_wantsInput = ( hello.flags & gINTEGRITY_HELLO_WANTS_INPUT ) != 0;
    sg_inputSeq = 0;
    sg_nextInput = tSysTimeFloat() + sg_inputSeconds;
    gIntegrityInputCollect( sg_wantsInput );
    // the replay memory stays: a reconnect must not make an old challenge good again
    con << "This room checks that clients are official builds.\n";
    // path and session here: both belong to the game thread
    std::string const installPath = static_cast< char const * >( tDirectories::Var().GetWritePath( "integrity_install.txt" ) );
    std::string const bearer = gDesktopSessionToken();
    try
    {
        std::thread( AnswerThread, shared, sg_connection, hello, address, installPath, bearer ).detach();
    }
    catch ( std::system_error const & )
    {
        // no thread: no answer, and the room decides as for a late one
        shared->Log( "hello: no thread for the answer" );
    }
}

void OnChallenge( int sender, std::vector< uint8_t > const & bytes )
{
    // no good hello on this connection: this server gets no word from this client
    if ( sender != 0 || sn_GetNetState() != nCLIENT || !sg_hasHello )
        return;
    gIntegrityChallenge challenge;
    if ( !gIntegrityDecode( bytes.data(), bytes.size(), challenge ) )
        return;
    std::shared_ptr< Shared > const & shared = TheShared();
    gIntegrityResult refused;
    refused.nonce = challenge.nonce;
    if ( shared->busy.load() >= sg_maxBusy )
    {
        refused.refusal = gIntegrityRefusedBusy;
        shared->Finish( sg_connection, gINTEGRITY_RESULT_DESCRIPTOR, gIntegrityEncode( refused ) );
        return;
    }
    // the limits and the signature here: only a challenge that the platform signed gets a thread
    auto const started = std::chrono::steady_clock::now();
    {
        std::lock_guard< std::mutex > guard( shared->lock );
        refused.refusal = gIntegrityCheckChallenge( challenge, sg_hello, ChallengeKeys(), int64_t( time( nullptr ) ), shared->replay );
    }
    int64_t const checkMicroseconds = std::chrono::duration_cast< std::chrono::microseconds >( std::chrono::steady_clock::now() - started ).count();
    if ( refused.refusal != gIntegrityRefusedNone )
    {
        if ( refused.refusal == gIntegrityRefusedExpired )
            WarnClock();
        LogChallenge( *shared, refused, checkMicroseconds, 0 );
        shared->Finish( sg_connection, gINTEGRITY_RESULT_DESCRIPTOR, gIntegrityEncode( refused ) );
        return;
    }
    // the copy of the live values: the thread never looks at the game
    std::array< int32_t, gINTEGRITY_SLOTS > slots{};
    gIntegrityFillSlots( -1, slots.data() );
    ++shared->busy;
    try
    {
        std::thread( ChallengeThread, shared, sg_connection, std::move( challenge ), slots, checkMicroseconds ).detach();
    }
    catch ( std::system_error const & )
    {
        // no thread: the same answer as with too many checks at once
        --shared->busy;
        refused.refusal = gIntegrityRefusedBusy;
        shared->Finish( sg_connection, gINTEGRITY_RESULT_DESCRIPTOR, gIntegrityEncode( refused ) );
    }
}

void OnLogin()
{
    if ( !nCallbackLoginLogout::Login() )
    {
        // a thread that is still running sends nothing: its connection number is old
        sg_hasHello = false;
        sg_helloLooks = 0;
        sg_toldClock = false;
        ++sg_connection;
        sg_wantsInput = false;
        gIntegrityInputCollect( false );
        ForgetInputKey( *TheShared() );
    }
}
nCallbackLoginLogout sg_login( &OnLogin );

// One input report per interval, signed with the install key (about 0.1 ms each 30 s on the game thread)
void SendInput( Shared & shared )
{
    double const now = tSysTimeFloat();
    if ( !sg_wantsInput || !sg_hasHello || now < sg_nextInput || sn_GetNetState() != nCLIENT )
        return;
    sg_nextInput = now + sg_inputSeconds;
    gIntegrityInputReport report;
    gIntegrityInputTake( report, now );
    uint8_t seed[ 32 ];
    {
        std::lock_guard< std::mutex > guard( shared.lock );
        if ( !shared.hasInputKey || shared.inputConnection != sg_connection )
            return; // no install key on this connection: no report
        memcpy( seed, shared.inputSeed, sizeof( seed ) );
    }
    report.seq = ++sg_inputSeq;
    report.signature = gIntegritySign( seed, gIntegrityInputMessage( sg_hello.serverId, sg_hello.session, report ) );
    crypto_wipe( seed, sizeof( seed ) );
    gIntegrityNetSend( gINTEGRITY_INPUT_DESCRIPTOR, gIntegrityEncode( report ), 0 );
    shared.Log( "input report " + std::to_string( report.seq ) );
}

void PerFrame()
{
    std::shared_ptr< Shared > const & shared = TheShared();
    SendInput( *shared );
    if ( !shared->anyDone.load( std::memory_order_relaxed ) )
        return;
    std::deque< Shared::Done > done;
    {
        std::lock_guard< std::mutex > guard( shared->lock );
        done.swap( shared->done );
        shared->anyDone = false;
    }
    for ( Shared::Done const & d : done )
        if ( d.connection == sg_connection && sn_GetNetState() == nCLIENT )
            gIntegrityNetSend( d.descriptor, d.bytes, 0 );
}
rPerFrameTask sg_frame( &PerFrame );
}

void gIntegrityClientStart()
{
    gIntegrityNetSetHandler( gINTEGRITY_HELLO_DESCRIPTOR, &OnHello );
    gIntegrityNetSetHandler( gINTEGRITY_CHALLENGE_DESCRIPTOR, &OnChallenge );
    gIntegrityInputStart();

#ifdef AA_DESKTOP_TEST_BUILD
    // test builds only: the view as this program sees it, to compare with the recorded image
    char const * const dump = getenv( "RETROCYCLES_INTEGRITY_DUMP" );
    if ( dump && *dump )
    {
        gIntegrityImageView view;
        std::string error;
        std::ofstream out( dump, std::ios::binary | std::ios::trunc );
        if ( view.LoadSelf( error ) )
        {
            std::vector< char > bytes( view.Size() );
            view.Read( 0, reinterpret_cast< uint8_t * >( bytes.data() ), view.Size() );
            out.write( bytes.data(), std::streamsize( bytes.size() ) );
        }
    }
#endif
}
