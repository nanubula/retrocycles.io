// See gIntegrityProtocol.h.

#include "gIntegrityProtocol.h"
#include "gIntegrityImage.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

#include "monocypher.h"
#include "monocypher-ed25519.h"

namespace
{
uint8_t const sg_version = 1;
size_t const sg_replayMemory = 1024; //!< a room sends one challenge every few seconds at most, so this is far more than the slack's 10 minutes of challenges
char const sg_checkDomain[] = "rc-integrity-check-v1";
uint32_t const sg_checkChunk = 4096;

struct Writer
{
    std::vector< uint8_t > out;
    void U8( uint8_t value ) { out.push_back( value ); }
    void U32( uint32_t value )
    {
        for ( int i = 0; i < 4; ++i )
            out.push_back( uint8_t( value >> ( 8 * i ) ) );
    }
    void U64( uint64_t value )
    {
        for ( int i = 0; i < 8; ++i )
            out.push_back( uint8_t( value >> ( 8 * i ) ) );
    }
    void Raw( uint8_t const * data, size_t size ) { out.insert( out.end(), data, data + size ); }
    template < size_t N > void Fixed( std::array< uint8_t, N > const & value ) { Raw( value.data(), N ); }
    void Text( std::string const & value )
    {
        U8( uint8_t( value.size() ) );
        Raw( reinterpret_cast< uint8_t const * >( value.data() ), value.size() );
    }
    void Blob( std::vector< uint8_t > const & value )
    {
        U8( uint8_t( value.size() ) );
        U8( uint8_t( value.size() >> 8 ) );
        Raw( value.data(), value.size() );
    }
};

// each read fails for good once it fails; the caller looks at Ok() at the end
struct Reader
{
    uint8_t const * data;
    size_t left;
    bool good = true;
    bool Take( void * out, size_t n )
    {
        if ( !good || n > left )
        {
            good = false;
            return false;
        }
        if ( n )
            memcpy( out, data, n );
        data += n;
        left -= n;
        return true;
    }
    uint8_t U8()
    {
        uint8_t value = 0;
        Take( &value, 1 );
        return value;
    }
    uint32_t U32()
    {
        uint8_t b[ 4 ] = {};
        Take( b, 4 );
        return uint32_t( b[ 0 ] ) | uint32_t( b[ 1 ] ) << 8 | uint32_t( b[ 2 ] ) << 16 | uint32_t( b[ 3 ] ) << 24;
    }
    uint64_t U64()
    {
        uint64_t const low = U32();
        return low | uint64_t( U32() ) << 32;
    }
    template < size_t N > void Fixed( std::array< uint8_t, N > & value ) { Take( value.data(), N ); }
    void Text( std::string & value, size_t limit )
    {
        size_t const n = U8();
        if ( !good || n > limit || n > left )
        {
            good = false;
            return;
        }
        value.assign( reinterpret_cast< char const * >( data ), n );
        data += n;
        left -= n;
    }
    bool Ok() const { return good && left == 0; }
};

// a version byte first, so that a new format is refused cleanly by an old build
Writer Start()
{
    Writer w;
    w.U8( sg_version );
    return w;
}
bool StartRead( Reader & r )
{
    return r.U8() == sg_version && r.good;
}

Writer Signed( char const * domain )
{
    Writer w;
    w.Raw( reinterpret_cast< uint8_t const * >( domain ), strlen( domain ) + 1 );
    return w;
}
}

char const * gIntegrityRefusalName( gIntegrityRefusal refusal )
{
    switch ( refusal )
    {
    case gIntegrityRefusedNone: return "none";
    case gIntegrityRefusedMalformed: return "malformed";
    case gIntegrityRefusedOversized: return "oversized";
    case gIntegrityRefusedNoKeys: return "no challenge keys in this build";
    case gIntegrityRefusedBadSignature: return "bad signature";
    case gIntegrityRefusedWrongServer: return "wrong server";
    case gIntegrityRefusedWrongSession: return "wrong session";
    case gIntegrityRefusedExpired: return "expired";
    case gIntegrityRefusedReplay: return "replay";
    case gIntegrityRefusedNoHello: return "no hello";
    case gIntegrityRefusedBusy: return "busy";
    case gIntegrityRefusedWrongAddress: return "wrong address";
    }
    return "unknown";
}

std::vector< uint8_t > gIntegrityEncode( gIntegrityHello const & hello )
{
    Writer w = Start();
    w.U8( hello.flags );
    w.Fixed( hello.nonce );
    w.Fixed( hello.session );
    w.Text( hello.serverId );
    w.U64( hello.expiresAt );
    w.U8( uint8_t( hello.addresses.size() ) );
    for ( std::string const & address : hello.addresses )
        w.Text( address );
    w.Fixed( hello.signature );
    return w.out;
}

bool gIntegrityDecode( uint8_t const * data, size_t size, gIntegrityHello & hello )
{
    Reader r{ data, size };
    if ( size > gINTEGRITY_MAX_MESSAGE || !StartRead( r ) )
        return false;
    hello.flags = r.U8();
    r.Fixed( hello.nonce );
    r.Fixed( hello.session );
    r.Text( hello.serverId, gINTEGRITY_MAX_ID );
    hello.expiresAt = r.U64();
    size_t const count = r.U8();
    if ( !r.good || count == 0 || count > gINTEGRITY_MAX_ADDRESSES )
        return false;
    hello.addresses.assign( count, std::string() );
    for ( std::string & address : hello.addresses )
        r.Text( address, gINTEGRITY_MAX_ADDRESS );
    r.Fixed( hello.signature );
    return r.Ok() && !hello.serverId.empty();
}

std::vector< uint8_t > gIntegrityEncode( gIntegrityAnswer const & answer )
{
    Writer w = Start();
    w.U8( answer.status );
    w.Text( answer.releaseId );
    w.Text( answer.os );
    w.Text( answer.connection );
    w.Fixed( answer.signature );
    w.Text( answer.installId );
    w.Fixed( answer.installSignature );
    // a browser's part follows only its own status, so the desktop's bytes stay as they were
    if ( answer.status == gIntegrityAnswerBrowser )
    {
        w.U8( answer.hasTicket ? 1 : 0 );
        if ( answer.hasTicket )
        {
            w.Fixed( answer.ticket.key );
            w.U64( answer.ticket.expiresAt );
            w.Text( answer.ticket.account );
            w.Fixed( answer.ticket.signature );
        }
    }
    return w.out;
}

bool gIntegrityDecode( uint8_t const * data, size_t size, gIntegrityAnswer & answer )
{
    Reader r{ data, size };
    if ( size > gINTEGRITY_MAX_MESSAGE || !StartRead( r ) )
        return false;
    answer.status = r.U8();
    r.Text( answer.releaseId, gINTEGRITY_MAX_RELEASE );
    r.Text( answer.os, gINTEGRITY_MAX_RELEASE );
    r.Text( answer.connection, gINTEGRITY_MAX_ADDRESS );
    r.Fixed( answer.signature );
    r.Text( answer.installId, gINTEGRITY_MAX_ID );
    r.Fixed( answer.installSignature );
    answer.hasTicket = false;
    answer.ticket = gIntegrityBrowserTicket();
    if ( answer.status == gIntegrityAnswerBrowser )
    {
        uint8_t const has = r.U8();
        if ( has > 1 )
            return false;
        answer.hasTicket = has == 1;
        if ( answer.hasTicket )
        {
            r.Fixed( answer.ticket.key );
            answer.ticket.expiresAt = r.U64();
            r.Text( answer.ticket.account, gINTEGRITY_MAX_ID );
            r.Fixed( answer.ticket.signature );
        }
    }
    return r.Ok();
}

std::vector< uint8_t > gIntegrityEncode( gIntegrityChallenge const & challenge )
{
    Writer w = Start();
    w.Text( challenge.serverId );
    w.Fixed( challenge.session );
    w.Fixed( challenge.nonce );
    w.U64( challenge.expiresAt );
    w.Blob( gIntegrityEncodeParameters( challenge.parameters ) );
    w.Fixed( challenge.signature );
    return w.out;
}

bool gIntegrityDecode( uint8_t const * data, size_t size, gIntegrityChallenge & challenge )
{
    Reader r{ data, size };
    if ( size > gINTEGRITY_MAX_MESSAGE || !StartRead( r ) )
        return false;
    r.Text( challenge.serverId, gINTEGRITY_MAX_ID );
    r.Fixed( challenge.session );
    r.Fixed( challenge.nonce );
    challenge.expiresAt = r.U64();
    uint8_t low = r.U8(), high = r.U8();
    size_t const length = size_t( low ) | size_t( high ) << 8;
    // what asks for too much is a decode error here. gIntegrityCheckChallenge also looks, for a caller that builds a challenge some other way.
    if ( !r.good || length > r.left || !gIntegrityDecodeParameters( r.data, length, challenge.parameters ) )
        return false;
    r.data += length;
    r.left -= length;
    r.Fixed( challenge.signature );
    return r.Ok();
}

std::vector< uint8_t > gIntegrityEncode( gIntegrityResult const & result )
{
    Writer w = Start();
    w.Fixed( result.nonce );
    w.U8( result.refusal );
    w.U8( result.check.fault ? 1 : 0 );
    w.Raw( result.check.hash, gINTEGRITY_HASH );
    w.U8( uint8_t( result.check.values.size() ) );
    for ( int32_t value : result.check.values )
        w.U32( uint32_t( value ) );
    // a browser's page part, only if there is one: the desktop's bytes stay as they were
    if ( !result.page.empty() )
    {
        size_t const n = result.page.size() < gINTEGRITY_MAX_PAGE ? result.page.size() : gINTEGRITY_MAX_PAGE;
        w.U8( uint8_t( n ) );
        w.Raw( result.page.data(), n );
    }
    return w.out;
}

bool gIntegrityDecode( uint8_t const * data, size_t size, gIntegrityResult & result )
{
    Reader r{ data, size };
    if ( size > gINTEGRITY_MAX_MESSAGE || !StartRead( r ) )
        return false;
    r.Fixed( result.nonce );
    result.refusal = gIntegrityRefusal( r.U8() );
    result.check.fault = r.U8() != 0;
    r.Take( result.check.hash, gINTEGRITY_HASH );
    size_t const count = r.U8();
    if ( !r.good || count > gINTEGRITY_SLOTS )
        return false;
    result.check.values.assign( count, 0 );
    for ( int32_t & value : result.check.values )
        value = int32_t( r.U32() );
    result.page.clear();
    if ( r.good && r.left > 0 )
    {
        size_t const n = r.U8();
        if ( !r.good || n == 0 || n > gINTEGRITY_MAX_PAGE || n > r.left )
            return false;
        result.page.assign( r.data, r.data + n );
        r.data += n;
        r.left -= n;
    }
    return r.Ok();
}

uint16_t const gIntegrityHoldBinEnds[ gINTEGRITY_HOLD_BINS - 1 ] = { 15, 30, 50, 80, 120, 200, 400 };

size_t gIntegrityHoldBin( double milliseconds )
{
    for ( size_t i = 0; i < gINTEGRITY_HOLD_BINS - 1; ++i )
        if ( milliseconds < gIntegrityHoldBinEnds[ i ] )
            return i;
    return gINTEGRITY_HOLD_BINS - 1;
}

namespace
{
void InputCounts( Writer & w, gIntegrityInputReport const & report )
{
    w.U32( report.seq );
    w.U8( uint8_t( report.seconds ) );
    w.U8( uint8_t( report.seconds >> 8 ) );
    w.U8( report.system );
    for ( uint16_t const n : report.presses )
    {
        w.U8( uint8_t( n ) );
        w.U8( uint8_t( n >> 8 ) );
    }
    for ( uint16_t const n : report.holds )
    {
        w.U8( uint8_t( n ) );
        w.U8( uint8_t( n >> 8 ) );
    }
}
uint16_t U16( Reader & r )
{
    uint16_t const low = r.U8();
    return uint16_t( low | uint16_t( r.U8() ) << 8 );
}
}

std::vector< uint8_t > gIntegrityEncode( gIntegrityInputReport const & report )
{
    Writer w = Start();
    InputCounts( w, report );
    w.Fixed( report.signature );
    return w.out;
}

bool gIntegrityDecode( uint8_t const * data, size_t size, gIntegrityInputReport & report )
{
    Reader r{ data, size };
    if ( size > gINTEGRITY_MAX_MESSAGE || !StartRead( r ) )
        return false;
    report.seq = r.U32();
    report.seconds = U16( r );
    report.system = r.U8();
    for ( uint16_t & n : report.presses )
        n = U16( r );
    for ( uint16_t & n : report.holds )
        n = U16( r );
    r.Fixed( report.signature );
    return r.Ok() && report.system <= 1;
}

std::vector< uint8_t > gIntegrityInputMessage( std::string const & serverId, gIntegritySession const & session, gIntegrityInputReport const & report )
{
    Writer w = Signed( "rc-integrity-input-v1" );
    w.Text( serverId );
    w.Fixed( session );
    InputCounts( w, report );
    return w.out;
}

bool gIntegrityParametersOk( gIntegrityParameters const & parameters )
{
    if ( parameters.ranges.empty() || parameters.ranges.size() > gINTEGRITY_MAX_RANGES || parameters.slots.size() > gINTEGRITY_SLOTS )
        return false;
    uint64_t total = 0;
    for ( gIntegrityRange const & range : parameters.ranges )
    {
        if ( range.length == 0 || uint64_t( range.offset ) + range.length > 0xffffffffu )
            return false;
        total += range.length;
    }
    if ( total > gINTEGRITY_MAX_HASH_BYTES )
        return false;
    for ( uint8_t const slot : parameters.slots )
        if ( slot >= gINTEGRITY_SLOTS )
            return false;
    return true;
}

std::vector< uint8_t > gIntegrityEncodeParameters( gIntegrityParameters const & parameters )
{
    Writer w;
    w.U8( uint8_t( parameters.ranges.size() ) );
    for ( gIntegrityRange const & range : parameters.ranges )
    {
        w.U32( range.offset );
        w.U32( range.length );
    }
    w.U8( uint8_t( parameters.slots.size() ) );
    w.Raw( parameters.slots.data(), parameters.slots.size() );
    return w.out;
}

bool gIntegrityDecodeParameters( uint8_t const * data, size_t size, gIntegrityParameters & parameters )
{
    Reader r{ data, size };
    size_t const ranges = r.U8();
    if ( !r.good || ranges > gINTEGRITY_MAX_RANGES )
        return false;
    parameters.ranges.assign( ranges, gIntegrityRange() );
    for ( gIntegrityRange & range : parameters.ranges )
    {
        range.offset = r.U32();
        range.length = r.U32();
    }
    size_t const slots = r.U8();
    if ( !r.good || slots > gINTEGRITY_SLOTS )
        return false;
    parameters.slots.assign( slots, 0 );
    if ( slots )
        r.Take( parameters.slots.data(), slots );
    return r.Ok() && gIntegrityParametersOk( parameters );
}

std::vector< uint8_t > gIntegrityHelloMessage( gIntegrityHello const & hello )
{
    Writer w = Signed( "rc-integrity-hello-v1" );
    w.U8( hello.flags );
    w.Text( hello.serverId );
    w.U64( hello.expiresAt );
    w.U8( uint8_t( hello.addresses.size() ) );
    for ( std::string const & address : hello.addresses )
        w.Text( address );
    return w.out;
}

std::vector< uint8_t > gIntegrityReleaseMessage( gIntegrityNonce const & nonce, gIntegritySession const & session, std::string const & releaseId, std::string const & os, std::string const & serverId, std::string const & connection )
{
    Writer w = Signed( "rc-integrity-release-v1" );
    w.Fixed( nonce );
    w.Fixed( session );
    w.Text( releaseId );
    w.Text( os );
    w.Text( serverId );
    w.Text( connection );
    return w.out;
}

std::vector< uint8_t > gIntegrityInstallMessage( gIntegrityNonce const & nonce, gIntegritySession const & session, std::string const & releaseId, std::string const & os, std::string const & serverId, std::string const & connection, std::string const & installId )
{
    Writer w = Signed( "rc-integrity-install-v1" );
    w.Fixed( nonce );
    w.Fixed( session );
    w.Text( releaseId );
    w.Text( os );
    w.Text( serverId );
    w.Text( connection );
    w.Text( installId );
    return w.out;
}

std::vector< uint8_t > gIntegrityChallengeMessage( gIntegrityChallenge const & challenge )
{
    Writer w = Signed( "rc-integrity-challenge-v1" );
    w.Text( challenge.serverId );
    w.Fixed( challenge.session );
    w.Fixed( challenge.nonce );
    w.U64( challenge.expiresAt );
    w.Blob( gIntegrityEncodeParameters( challenge.parameters ) );
    return w.out;
}

std::vector< uint8_t > gIntegrityRegisterMessage( std::vector< uint8_t > const & nonce, std::string const & releaseId, std::string const & os, gIntegrityKey const & installKey )
{
    Writer w = Signed( "rc-integrity-register-v1" );
    w.Blob( nonce );
    w.Text( releaseId );
    w.Text( os );
    w.Fixed( installKey );
    return w.out;
}

std::vector< uint8_t > gIntegrityBrowserTicketMessage( std::string const & serverId, std::string const & releaseId, gIntegrityBrowserTicket const & ticket )
{
    Writer w = Signed( "rc-integrity-browser-v1" );
    w.Text( serverId );
    w.Text( releaseId );
    w.Fixed( ticket.key );
    w.U64( ticket.expiresAt );
    w.Text( ticket.account );
    return w.out;
}

std::vector< uint8_t > gIntegrityResultSeed( gIntegrityChallenge const & challenge )
{
    Writer w;
    w.Text( challenge.serverId );
    w.Fixed( challenge.session );
    w.Fixed( challenge.nonce );
    return w.out;
}

// ---- the shuffle of a release ---------------------------------------------------------------------------------------

gIntegrityMix const & gIntegrityIdentityMix()
{
    static gIntegrityMix const identity = []
    {
        gIntegrityMix mix;
        for ( size_t i = 0; i < gINTEGRITY_SLOTS; ++i )
            mix.order[ i ] = uint8_t( i );
        return mix;
    }();
    return identity;
}

gIntegrityMix gIntegrityMixFromSeed( uint8_t const * seed, size_t size )
{
    if ( !seed || size == 0 )
        return gIntegrityIdentityMix();
    // three blocks of BLAKE2b-512, each over the domain, its counter and the seed
    char const domain[] = "rc-integrity-shuffle-v1";
    uint8_t stream[ 3 * 64 ];
    for ( uint8_t block = 0; block < 3; ++block )
    {
        crypto_blake2b_ctx hash;
        crypto_blake2b_init( &hash, 64 );
        crypto_blake2b_update( &hash, reinterpret_cast< uint8_t const * >( domain ), sizeof( domain ) );
        crypto_blake2b_update( &hash, &block, 1 );
        crypto_blake2b_update( &hash, seed, size );
        crypto_blake2b_final( &hash, stream + 64 * block );
    }
    gIntegrityMix mix = gIntegrityIdentityMix();
    mix.keyed = true;
    memcpy( mix.key, stream, 32 );
    // Fisher-Yates from the end, with a 16 bit number for each step
    for ( size_t i = gINTEGRITY_SLOTS - 1, at = 32; i > 0; --i, at += 2 )
    {
        size_t const j = ( size_t( stream[ at ] ) | size_t( stream[ at + 1 ] ) << 8 ) % ( i + 1 );
        std::swap( mix.order[ i ], mix.order[ j ] );
    }
    for ( size_t i = 0; i < gINTEGRITY_SLOTS; ++i )
    {
        uint8_t const * const b = stream + 64 + 4 * i;
        mix.mask[ i ] = uint32_t( b[ 0 ] ) | uint32_t( b[ 1 ] ) << 8 | uint32_t( b[ 2 ] ) << 16 | uint32_t( b[ 3 ] ) << 24;
    }
    mix.placeAfter = ( stream[ 128 ] & 1 ) != 0;
    crypto_wipe( stream, sizeof( stream ) );
    return mix;
}

bool gIntegrityMixFromSeedText( std::string const & hex, gIntegrityMix & mix )
{
    if ( hex.empty() )
    {
        mix = gIntegrityIdentityMix();
        return true;
    }
    if ( hex.size() % 2 != 0 || hex.size() < 32 || hex.size() > 128 )
        return false;
    std::vector< uint8_t > bytes;
    for ( size_t i = 0; i < hex.size(); i += 2 )
    {
        int value = 0;
        for ( size_t k = i; k < i + 2; ++k )
        {
            char const c = hex[ k ];
            int const digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
            if ( digit < 0 )
                return false;
            value = value * 16 + digit;
        }
        bytes.push_back( uint8_t( value ) );
    }
    mix = gIntegrityMixFromSeed( bytes.data(), bytes.size() );
    return true;
}

#ifndef gINTEGRITY_SHUFFLE_SEED_HEX
#define gINTEGRITY_SHUFFLE_SEED_HEX ""
#endif

std::string gIntegrityBuildSeedText()
{
    // in read-only data: it is part of the image view, so the view of each release differs
    static char const seed[] = gINTEGRITY_SHUFFLE_SEED_HEX;
    return seed;
}

gIntegrityMix const & gIntegrityBuildMix()
{
    static gIntegrityMix const mix = []
    {
        gIntegrityMix made;
        if ( !gIntegrityMixFromSeedText( gIntegrityBuildSeedText(), made ) )
            made = gIntegrityIdentityMix(); // shuffle.py writes only good text; a hand-made file that is not gives answers that fail
        return made;
    }();
    return mix;
}

uint8_t gIntegritySlotIndex( gIntegrityMix const & mix, uint8_t listValue )
{
    for ( uint8_t i = 0; i < gINTEGRITY_SLOTS; ++i )
        if ( mix.order[ i ] == listValue )
            return i;
    return 0;
}

void gIntegrityRunCheck( gIntegrityChallenge const & challenge, gIntegrityImageView const & view, int32_t const * slots, gIntegrityCheckResult & result, gIntegrityMix const & mix )
{
    gIntegrityCheckRun run;
    run.Start( challenge, view, slots, mix );
    while ( !run.Step( gINTEGRITY_MAX_HASH_BYTES ) )
    {
    }
    result = run.Result();
}

static_assert( sizeof( crypto_blake2b_ctx ) <= sizeof( uint64_t ) * 32, "gIntegrityCheckRun has room for the hash state" );

gIntegrityCheckRun::gIntegrityCheckRun()
{
}

void gIntegrityCheckRun::Start( gIntegrityChallenge const & challenge, gIntegrityImageView const & view, int32_t const * slots, gIntegrityMix const & mix )
{
    challenge_ = &challenge;
    view_ = &view;
    mix_ = mix;
    memcpy( slots_, slots, sizeof( slots_ ) );
    result_ = gIntegrityCheckResult();
    range_ = 0;
    inRange_ = 0;
    done_ = false;
    // again, for a caller that builds a challenge some other way: the limits hold here too
    good_ = gIntegrityParametersOk( challenge.parameters );

    crypto_blake2b_ctx * const hash = reinterpret_cast< crypto_blake2b_ctx * >( hash_.data() );
    if ( mix_.keyed )
        crypto_blake2b_keyed_init( hash, gINTEGRITY_HASH, mix_.key, sizeof( mix_.key ) );
    else
        crypto_blake2b_init( hash, gINTEGRITY_HASH );
    crypto_blake2b_update( hash, reinterpret_cast< uint8_t const * >( sg_checkDomain ), sizeof( sg_checkDomain ) );
    std::vector< uint8_t > const seed = gIntegrityResultSeed( challenge );
    crypto_blake2b_update( hash, seed.data(), seed.size() );
}

bool gIntegrityCheckRun::Step( uint32_t bytes )
{
    if ( done_ )
        return true;
    crypto_blake2b_ctx * const hash = reinterpret_cast< crypto_blake2b_ctx * >( hash_.data() );
    std::vector< gIntegrityRange > const & ranges = challenge_->parameters.ranges;
    uint8_t chunk[ sg_checkChunk ];
    while ( good_ && range_ < ranges.size() && bytes > 0 )
    {
        gIntegrityRange const & range = ranges[ range_ ];
        if ( inRange_ == 0 )
        {
            if ( uint64_t( range.offset ) + range.length > view_->Size() )
            {
                good_ = false;
                break;
            }
            // each range's place goes in as well: two lists with the same bytes are not the same answer
            if ( !mix_.placeAfter )
                Place( range );
        }
        while ( inRange_ < range.length && bytes > 0 )
        {
            uint32_t const left = range.length - inRange_;
            uint32_t n = left < sg_checkChunk ? left : sg_checkChunk;
            if ( n > bytes )
                n = bytes;
            if ( !view_->Read( range.offset + inRange_, chunk, n ) )
            {
                good_ = false;
                break;
            }
            crypto_blake2b_update( hash, chunk, n );
            inRange_ += n;
            bytes -= n;
        }
        if ( good_ && inRange_ == range.length )
        {
            if ( mix_.placeAfter )
                Place( range );
            ++range_;
            inRange_ = 0;
        }
    }
    if ( !good_ || range_ >= ranges.size() )
        Finish();
    return done_;
}

void gIntegrityCheckRun::Place( gIntegrityRange const & range )
{
    crypto_blake2b_ctx * const hash = reinterpret_cast< crypto_blake2b_ctx * >( hash_.data() );
    Writer place;
    place.U32( range.offset );
    place.U32( range.length );
    crypto_blake2b_update( hash, place.out.data(), place.out.size() );
}

void gIntegrityCheckRun::Finish()
{
    crypto_blake2b_ctx * const hash = reinterpret_cast< crypto_blake2b_ctx * >( hash_.data() );
    uint8_t digest[ gINTEGRITY_HASH ];
    crypto_blake2b_final( hash, digest );
    done_ = true;
    if ( !good_ )
    {
        result_.fault = true;
        return;
    }
    memcpy( result_.hash, digest, gINTEGRITY_HASH );
    // a challenge index names a value of the list through this release's order, and the answer carries it under this release's mask
    for ( uint8_t const slot : challenge_->parameters.slots )
        result_.values.push_back( int32_t( uint32_t( slots_[ mix_.order[ slot ] ] ) ^ mix_.mask[ slot ] ) );
}

gIntegrityKey gIntegrityPublicKey( uint8_t const seed[ 32 ] )
{
    uint8_t copy[ 32 ], secret[ 64 ];
    memcpy( copy, seed, 32 ); // key_pair wipes its seed
    gIntegrityKey key{};
    crypto_ed25519_key_pair( secret, key.data(), copy );
    crypto_wipe( secret, sizeof( secret ) );
    return key;
}

gIntegritySignature gIntegritySign( uint8_t const seed[ 32 ], std::vector< uint8_t > const & message )
{
    uint8_t copy[ 32 ], secret[ 64 ], unused[ 32 ];
    memcpy( copy, seed, 32 );
    crypto_ed25519_key_pair( secret, unused, copy );
    gIntegritySignature signature{};
    crypto_ed25519_sign( signature.data(), secret, message.data(), message.size() );
    crypto_wipe( secret, sizeof( secret ) );
    return signature;
}

bool gIntegrityVerify( gIntegrityKey const & key, gIntegritySignature const & signature, std::vector< uint8_t > const & message )
{
    return crypto_ed25519_check( signature.data(), key.data(), message.data(), message.size() ) == 0;
}

bool gIntegrityReplayGuard::Seen( gIntegrityChallengeNonce const & nonce, uint64_t expiresAt ) const
{
    if ( expiresAt <= forgotten_ )
        return true;
    for ( Entry const & known : seen_ )
        if ( known.nonce == nonce )
            return true;
    return false;
}

void gIntegrityReplayGuard::Add( gIntegrityChallengeNonce const & nonce, uint64_t expiresAt )
{
    if ( seen_.size() >= sg_replayMemory )
    {
        size_t oldest = 0;
        for ( size_t i = 1; i < seen_.size(); ++i )
            if ( seen_[ i ].expiresAt < seen_[ oldest ].expiresAt )
                oldest = i;
        if ( seen_[ oldest ].expiresAt > forgotten_ )
            forgotten_ = seen_[ oldest ].expiresAt;
        seen_.erase( seen_.begin() + std::ptrdiff_t( oldest ) );
    }
    seen_.push_back( Entry{ nonce, expiresAt } );
}

gIntegrityRefusal gIntegrityCheckHello( gIntegrityHello const & hello, std::vector< gIntegrityKey > const & keys, std::string const & connection, int64_t now )
{
    if ( keys.empty() )
        return gIntegrityRefusedNoKeys;
    if ( hello.addresses.empty() || hello.addresses.size() > gINTEGRITY_MAX_ADDRESSES )
        return gIntegrityRefusedMalformed;
    // the signature first: the fields mean nothing until the platform has said them
    std::vector< uint8_t > const message = gIntegrityHelloMessage( hello );
    bool good = false;
    for ( gIntegrityKey const & key : keys )
        if ( gIntegrityVerify( key, hello.signature, message ) )
        {
            good = true;
            break;
        }
    if ( !good )
        return gIntegrityRefusedBadSignature;
    bool here = false;
    for ( std::string const & address : hello.addresses )
        if ( address == connection )
            here = true;
    if ( !here )
        return gIntegrityRefusedWrongAddress;
    if ( int64_t( hello.expiresAt ) + gINTEGRITY_CLOCK_SLACK < now )
        return gIntegrityRefusedExpired;
    return gIntegrityRefusedNone;
}

gIntegrityRefusal gIntegrityCheckChallenge( gIntegrityChallenge const & challenge, gIntegrityHello const & hello, std::vector< gIntegrityKey > const & keys, int64_t now, gIntegrityReplayGuard & replay )
{
    if ( !gIntegrityParametersOk( challenge.parameters ) )
        return gIntegrityRefusedOversized;
    if ( keys.empty() )
        return gIntegrityRefusedNoKeys;
    // the signature first: the fields mean nothing until the platform has said them
    std::vector< uint8_t > const message = gIntegrityChallengeMessage( challenge );
    bool good = false;
    for ( gIntegrityKey const & key : keys )
        if ( gIntegrityVerify( key, challenge.signature, message ) )
        {
            good = true;
            break;
        }
    if ( !good )
        return gIntegrityRefusedBadSignature;
    if ( challenge.serverId != hello.serverId )
        return gIntegrityRefusedWrongServer;
    if ( challenge.session != hello.session )
        return gIntegrityRefusedWrongSession;
    if ( int64_t( challenge.expiresAt ) + gINTEGRITY_CLOCK_SLACK < now )
        return gIntegrityRefusedExpired;
    if ( replay.Seen( challenge.nonce, challenge.expiresAt ) )
        return gIntegrityRefusedReplay;
    replay.Add( challenge.nonce, challenge.expiresAt );
    return gIntegrityRefusedNone;
}

std::string gIntegrityHex( uint8_t const * data, size_t size )
{
    std::string hex;
    char const * const digits = "0123456789abcdef";
    for ( size_t i = 0; i < size; ++i )
    {
        hex.push_back( digits[ data[ i ] >> 4 ] );
        hex.push_back( digits[ data[ i ] & 15 ] );
    }
    return hex;
}

#ifdef WIN32
// In the C runtime. Its header hides it unless _CRT_RAND_S came before the first include, and the build forces an include first.
// dllimport: without it the linker patches this call at start with a pseudo relocation, and the code in memory then differs from the file (gIntegrityImage.h).
extern "C" __declspec( dllimport ) int __cdecl rand_s( unsigned int * value );
#endif

bool gIntegrityRandomBytes( uint8_t * out, size_t size )
{
#ifdef WIN32
    while ( size )
    {
        unsigned int word = 0;
        if ( rand_s( &word ) != 0 )
            return false;
        size_t const n = size < sizeof( word ) ? size : sizeof( word );
        memcpy( out, &word, n );
        out += n;
        size -= n;
    }
    return true;
#else
    FILE * const random = fopen( "/dev/urandom", "rb" );
    if ( !random )
        return false;
    bool const good = fread( out, 1, size, random ) == size;
    fclose( random );
    return good;
#endif
}

std::string gIntegrityBase64Url( uint8_t const * data, size_t size )
{
    char const * const alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;
    for ( size_t i = 0; i < size; i += 3 )
    {
        uint32_t const left = uint32_t( size - i );
        uint32_t const v = uint32_t( data[ i ] ) << 16 | ( left > 1 ? uint32_t( data[ i + 1 ] ) << 8 : 0 ) | ( left > 2 ? uint32_t( data[ i + 2 ] ) : 0 );
        out.push_back( alphabet[ ( v >> 18 ) & 63 ] );
        out.push_back( alphabet[ ( v >> 12 ) & 63 ] );
        if ( left > 1 )
            out.push_back( alphabet[ ( v >> 6 ) & 63 ] );
        if ( left > 2 )
            out.push_back( alphabet[ v & 63 ] );
    }
    return out;
}

bool gIntegrityFromBase64Url( std::string const & text, std::vector< uint8_t > & out )
{
    out.clear();
    uint32_t bits = 0;
    int count = 0;
    for ( char const c : text )
    {
        int value = -1;
        if ( c >= 'A' && c <= 'Z' )
            value = c - 'A';
        else if ( c >= 'a' && c <= 'z' )
            value = c - 'a' + 26;
        else if ( c >= '0' && c <= '9' )
            value = c - '0' + 52;
        else if ( c == '-' )
            value = 62;
        else if ( c == '_' )
            value = 63;
        if ( value < 0 )
            return false;
        bits = bits << 6 | uint32_t( value );
        count += 6;
        if ( count >= 8 )
        {
            count -= 8;
            out.push_back( uint8_t( bits >> count ) );
            bits &= ( 1u << count ) - 1;
        }
    }
    // the rest must be zero bits, and six bits cannot be the rest of anything: each byte string has one encoding
    return count < 6 && bits == 0;
}
