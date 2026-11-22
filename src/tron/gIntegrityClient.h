#ifndef ArmageTron_GINTEGRITYCLIENT_H
#define ArmageTron_GINTEGRITYCLIENT_H

// The client's side of client integrity. It does nothing until a server sends a hello, and a server sends one only in a room
// that checks clients. Then: the answer with the release key and the install key, and the signed challenges, on a short-lived thread of their own.
// The game thread only checks a challenge's limits and signature, and starts no thread for one that fails. It answers no challenge unless the platform's challenge key signed it for this server and this connection. A challenge is data: nothing that comes over the network runs.

//! The hook that the program start calls, so that the linker keeps this part
void gIntegrityClientStart();

#endif
