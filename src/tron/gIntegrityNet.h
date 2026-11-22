#ifndef ArmageTron_GINTEGRITYNET_H
#define ArmageTron_GINTEGRITYNET_H

// The five message numbers of client integrity (gIntegrityProtocol.h). Each message is one length word and the bytes in 16 bit words. A build
// sets handlers for what it does. A number without a handler is ignored, like in a stock program.

#include <cstdint>
#include <vector>

typedef void gIntegrityNetHandler( int sender, std::vector< uint8_t > const & bytes );

void gIntegrityNetSetHandler( unsigned short descriptor, gIntegrityNetHandler * handler );
void gIntegrityNetSend( unsigned short descriptor, std::vector< uint8_t > const & bytes, int peer );

#endif
