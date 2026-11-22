// The fuzz target of client integrity. Input: a selector byte, an extra byte, then bytes that go to a decoder or the image reader as a message or a file.
// Any crash, sanitizer report or broken limit is a bug. What decodes as a challenge also runs through the fixed check, over a small image.

#include "gIntegrityImage.h"
#include "gIntegrityProtocol.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

static gIntegrityImageView const & FakeView()
{
    static gIntegrityImageView * const view = []
    {
        std::vector< uint8_t > file( 13 + 5 + 65536 );
        memcpy( file.data(), "RCIMAGE1", 8 );
        file[ 8 ] = 5;
        file[ 9 ] = 0;
        file[ 10 ] = 0;
        file[ 11 ] = 1;
        file[ 12 ] = 0;
        memcpy( file.data() + 13, "other", 5 );
        for ( size_t i = 18; i < file.size(); ++i )
            file[ i ] = uint8_t( i * 13 + 1 );
        gIntegrityImageView * const fresh = new gIntegrityImageView;
        std::string error;
        if ( !fresh->LoadImageFile( file.data(), file.size(), std::string(), error ) )
            abort();
        return fresh;
    }();
    return *view;
}

// a challenge that decodes: its limits hold, the check stays inside the image, and a fault leaves nothing behind
static void Limits( gIntegrityParameters const & parameters )
{
    if ( parameters.ranges.empty() || parameters.ranges.size() > gINTEGRITY_MAX_RANGES || parameters.slots.size() > gINTEGRITY_SLOTS )
        abort();
    uint64_t total = 0;
    for ( gIntegrityRange const & range : parameters.ranges )
        total += range.length;
    if ( total > gINTEGRITY_MAX_HASH_BYTES )
        abort();
    for ( uint8_t const slot : parameters.slots )
        if ( slot >= gINTEGRITY_SLOTS )
            abort();
}

static void RunIt( gIntegrityChallenge const & challenge )
{
    int32_t const slots[ gINTEGRITY_SLOTS ] = { 1, -2, 3, 4 };
    gIntegrityCheckResult result;
    gIntegrityRunCheck( challenge, FakeView(), slots, result );
    if ( result.fault )
    {
        if ( !result.values.empty() )
            abort();
        for ( uint8_t byte : result.hash )
            if ( byte )
                abort();
    }
    else if ( result.values.size() != challenge.parameters.slots.size() )
        abort();
}

extern "C" int LLVMFuzzerTestOneInput( uint8_t const * data, size_t size )
{
    if ( size < 2 )
        return 0;
    uint8_t const selector = data[ 0 ];
    uint8_t const extra = data[ 1 ];
    data += 2;
    size -= 2;

    switch ( selector % 6 )
    {
    case 0:
    {
        // the parameters alone: the same bytes are what the platform signs
        gIntegrityParameters parameters;
        if ( gIntegrityDecodeParameters( data, size, parameters ) )
        {
            Limits( parameters );
            if ( gIntegrityEncodeParameters( parameters ) != std::vector< uint8_t >( data, data + size ) )
                abort();
            gIntegrityChallenge challenge;
            challenge.parameters = parameters;
            RunIt( challenge );
        }
        break;
    }
    case 1:
    {
        gIntegrityHello hello;
        if ( gIntegrityDecode( data, size, hello ) )
        {
            if ( hello.serverId.size() > gINTEGRITY_MAX_ID || hello.addresses.empty() || hello.addresses.size() > gINTEGRITY_MAX_ADDRESSES )
                abort();
            for ( std::string const & address : hello.addresses )
                if ( address.size() > gINTEGRITY_MAX_ADDRESS )
                    abort();
            // the whole check, with a key it was not signed with: it must never pass, at any address. If the bytes come back the same, the format has one form.
            uint8_t const seed[ 32 ] = { extra };
            std::vector< gIntegrityKey > const keys( 1, gIntegrityPublicKey( seed ) );
            if ( gIntegrityCheckHello( hello, keys, hello.addresses.front(), 1000 ) == gIntegrityRefusedNone )
                abort();
            if ( gIntegrityEncode( hello ) != std::vector< uint8_t >( data, data + size ) )
                abort();
        }
        break;
    }
    case 2:
    {
        gIntegrityAnswer answer;
        if ( gIntegrityDecode( data, size, answer ) )
        {
            if ( answer.releaseId.size() > gINTEGRITY_MAX_RELEASE || answer.installId.size() > gINTEGRITY_MAX_ID || answer.connection.size() > gINTEGRITY_MAX_ADDRESS )
                abort();
            if ( gIntegrityEncode( answer ) != std::vector< uint8_t >( data, data + size ) )
                abort();
        }
        break;
    }
    case 3:
    {
        gIntegrityChallenge challenge;
        if ( gIntegrityDecode( data, size, challenge ) )
        {
            Limits( challenge.parameters );
            if ( gIntegrityEncode( challenge ) != std::vector< uint8_t >( data, data + size ) )
                abort();
            // a decoded challenge goes through the whole check, with a key it was not signed with
            gIntegrityHello hello;
            hello.serverId = challenge.serverId;
            hello.session = challenge.session;
            uint8_t const seed[ 32 ] = { extra };
            std::vector< gIntegrityKey > const keys( 1, gIntegrityPublicKey( seed ) );
            gIntegrityReplayGuard replay;
            if ( gIntegrityCheckChallenge( challenge, hello, keys, 1000, replay ) == gIntegrityRefusedNone )
                abort();
            RunIt( challenge );
        }
        break;
    }
    case 4:
    {
        gIntegrityResult result;
        if ( gIntegrityDecode( data, size, result ) && result.check.values.size() > gINTEGRITY_SLOTS )
            abort();
        break;
    }
    case 5:
    {
        gIntegrityImageView view;
        std::string error;
        if ( extra & 1 ? view.LoadImageFile( data, size, std::string(), error ) : view.LoadExecutable( data, size, error ) )
        {
            uint8_t out[ 16 ];
            for ( uint32_t at : { 0u, view.Size() / 2, view.Size() > 16 ? view.Size() - 16 : 0u, view.Size() } )
                view.Read( at, out, 16 );
        }
        break;
    }
    }
    return 0;
}
