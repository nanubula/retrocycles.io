#ifndef ArmageTron_GDESKTOPUPDATEFETCH_H
#define ArmageTron_GDESKTOPUPDATEFETCH_H

// The updater's network: WinHTTP on Windows, libcurl if the system has it on Linux. On its own so that a test can use it against a
// real server without the game.

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace gDesktopUpdate
{
//! GET url, following redirects (https only), and hands the body to sink. False: no complete 200 answer, or sink said stop, or an unsafe address.
//! limitMs > 0: each step (resolve, connect, send, receive) has at most this many ms; 0: the usual limits of a background check.
bool HttpFetch( std::string const & url, std::function< bool( char const *, size_t ) > const & sink, int limitMs = 0 );
//! POST of a JSON body, same address rules, no redirects. bearer: empty for none. True: there was an HTTP answer, in status and response (at most 64 KB).
bool HttpPostJson( std::string const & url, std::string const & body, std::string const & bearer, std::string & response, long & status );
//! GET with request headers ("Name: value" each), no redirects, the body to sink as it comes: for a stream that stays open
//! (server-sent events). No total time limit; quietMs without a byte ends it. True: a 200 answer that ended by itself.
bool HttpGetStream( std::string const & url, std::vector< std::string > const & headers, std::function< bool( char const *, size_t ) > const & sink, int quietMs );
}

#endif
