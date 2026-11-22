// See gIntegrityNet.h.

#include "gIntegrityNet.h"
#include "gIntegrityProtocol.h"

#include "nNetwork.h"

static gIntegrityNetHandler * sg_handlers[ 5 ] = {};

static void sg_Handle( unsigned short descriptor, nMessage & m )
{
    gIntegrityNetHandler * const handler = sg_handlers[ descriptor - gINTEGRITY_HELLO_DESCRIPTOR ];
    if ( !handler || m.End() )
        return;
    unsigned short length = 0;
    m.Read( length );
    // no read past the end, on any input: a short message is dropped without the network layer's error
    if ( length > gINTEGRITY_MAX_MESSAGE || size_t( m.DataLen() ) < 1 + ( size_t( length ) + 1 ) / 2 )
        return;
    std::vector< uint8_t > bytes;
    bytes.reserve( length );
    for ( size_t i = 0; i < length; i += 2 )
    {
        unsigned short word = 0;
        m.Read( word );
        bytes.push_back( uint8_t( word ) );
        if ( i + 1 < length )
            bytes.push_back( uint8_t( word >> 8 ) );
    }
    handler( m.SenderID(), bytes );
}

static void sg_HandleHello( nMessage & m ) { sg_Handle( gINTEGRITY_HELLO_DESCRIPTOR, m ); }
static void sg_HandleAnswer( nMessage & m ) { sg_Handle( gINTEGRITY_ANSWER_DESCRIPTOR, m ); }
static void sg_HandleChallenge( nMessage & m ) { sg_Handle( gINTEGRITY_CHALLENGE_DESCRIPTOR, m ); }
static void sg_HandleResult( nMessage & m ) { sg_Handle( gINTEGRITY_RESULT_DESCRIPTOR, m ); }
static void sg_HandleInput( nMessage & m ) { sg_Handle( gINTEGRITY_INPUT_DESCRIPTOR, m ); }

static nDescriptor sg_helloDescriptor( gINTEGRITY_HELLO_DESCRIPTOR, &sg_HandleHello, "integrity_hello" );
static nDescriptor sg_answerDescriptor( gINTEGRITY_ANSWER_DESCRIPTOR, &sg_HandleAnswer, "integrity_answer" );
static nDescriptor sg_challengeDescriptor( gINTEGRITY_CHALLENGE_DESCRIPTOR, &sg_HandleChallenge, "integrity_challenge" );
static nDescriptor sg_resultDescriptor( gINTEGRITY_RESULT_DESCRIPTOR, &sg_HandleResult, "integrity_result" );
static nDescriptor sg_inputDescriptor( gINTEGRITY_INPUT_DESCRIPTOR, &sg_HandleInput, "integrity_input" );

void gIntegrityNetSetHandler( unsigned short descriptor, gIntegrityNetHandler * handler )
{
    if ( descriptor >= gINTEGRITY_HELLO_DESCRIPTOR && descriptor <= gINTEGRITY_INPUT_DESCRIPTOR )
        sg_handlers[ descriptor - gINTEGRITY_HELLO_DESCRIPTOR ] = handler;
}

void gIntegrityNetSend( unsigned short descriptor, std::vector< uint8_t > const & bytes, int peer )
{
    if ( bytes.size() > gINTEGRITY_MAX_MESSAGE )
        return;
    nDescriptor const * target = &sg_helloDescriptor;
    if ( descriptor == gINTEGRITY_ANSWER_DESCRIPTOR )
        target = &sg_answerDescriptor;
    else if ( descriptor == gINTEGRITY_CHALLENGE_DESCRIPTOR )
        target = &sg_challengeDescriptor;
    else if ( descriptor == gINTEGRITY_RESULT_DESCRIPTOR )
        target = &sg_resultDescriptor;
    else if ( descriptor == gINTEGRITY_INPUT_DESCRIPTOR )
        target = &sg_inputDescriptor;
    nMessage * const m = new nMessage( *target );
    m->Write( static_cast< unsigned short >( bytes.size() ) );
    for ( size_t i = 0; i < bytes.size(); i += 2 )
    {
        unsigned short const word = static_cast< unsigned short >( bytes[ i ] | ( i + 1 < bytes.size() ? bytes[ i + 1 ] << 8 : 0 ) );
        m->Write( word );
    }
    m->Send( peer );
}
