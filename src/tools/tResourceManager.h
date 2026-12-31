#ifndef ArmageTron_RESOURCEMANAGER_H
#define ArmageTron_RESOURCEMANAGER_H

#include "tString.h"

#include <string>
#include <vector>

//! resource manager: fetches and caches resources from repositories or arbitrary URIs
class tResourceManager {
public:
    enum Result
    {
        RESULT_Ok = 200,       // all fine
        ERROR_Unknown = -1,    // unknown error
        ERROR_Uri = -2,        // URI not well formed
        ERROR_FileAccess = -3, // target file not writable
        ERROR_TooLarge = -4,   // the answer is larger than the limit
        ERROR_Refused = -5,    // scheme, address or redirect not allowed
        ERROR_Unreachable = -6, // the host gave no answer (name, connection, time)
        ERROR_NotFound = 404,  // URI not found
        ERROR_NoAccess = 401   // Access denied
    };

    //! the largest resource (map, configuration) a download may write
    static const size_t MaxResourceBytes = 16 * 1024 * 1024;

    //! how FetchURI may fetch
    struct FetchOptions
    {
        explicit FetchOptions( size_t maxBytes_ )
        : maxBytes( maxBytes_ ), followRedirects( true ), publicAddressesOnly( false ), allowPrivateAddresses( false ),
          connectSeconds( 10 ), stallSeconds( 0 ) {}

        size_t maxBytes;            //!< the fetch fails when the answer has more bytes
        bool followRedirects;       //!< follow redirects (to http and https only)
        bool publicAddressesOnly;   //!< connect only to public addresses (checked on each connection, after name resolution)
        bool allowPrivateAddresses; //!< with publicAddressesOnly: loopback and private networks are allowed too
        long connectSeconds;        //!< the longest wait for the connection
        long stallSeconds;          //!< the fetch ends when no byte came for so long (0: only the total time counts)
    };

    //! fetches an URI (http:// or https:// only) and stores it in the provided stream.
    //! Writes nothing to the console (it can run on a background thread): on failure,
    //! error (if given) gets a short reason.
    static Result FetchURI(const char* URI, std::ostream& o, FetchOptions const & options, tString * error = NULL);

    //! true if the URI starts with http:// or https:// (any case)
    static bool AllowedScheme( char const * URI );

    //! the kinds of addresses a fetch can connect to
    enum AddressKind
    {
        Address_Public,  //!< ordinary internet address
        Address_Private, //!< loopback, private network, carrier grade NAT, unique local
        Address_Refused  //!< unspecified, link-local, multicast, reserved, broadcast
    };
    //! classifies an IPv4 address (4 bytes, network order)
    static AddressKind ClassifyIPv4( unsigned char const * address );
    //! classifies an IPv6 address (16 bytes, network order); mapped and NAT64 IPv4 addresses as their IPv4
    static AddressKind ClassifyIPv6( unsigned char const * address );
    //! true if a fetch with the options may connect to an address of this kind
    static bool AddressAllowed( AddressKind kind, FetchOptions const & options );

    //! the addresses to try for a resource, in order. named: what the caller and the map setting name, with semicolons
    static std::vector< std::string > ResourceUrls( std::string const & named, char const * file );

    //! Return the position of the resource in the cache
    static tString locateResource(const char *uri, const char *file);
    //! opens a resource
    static FILE *openResource(const char *uri, const char *pathname);

    //! server determined resource repository
    static tString resRepoServer;

    //! client determined resource repository
    static tString resRepoClient;

#ifdef AA_PAGE_HOST
    /* The page hosts. Browser build: FetchURI cannot block, so a resource that is not in the
       local cache is fetched asynchronously before the code that needs it
       runs (gGame.cpp, GS_CREATE_GRID). The desktop client does the same on a
       thread (its frames go on while a host does not answer); a fetch that
       failed is reported by the next locateResource, without another wait. Begin() returns false when the file
       is already local (nothing to wait for) or a fetch is already running;
       true when a fetch started: poll it once per frame until Poll() returns
       true, then call locateResource/openResource as usual (it finds the
       cached copy, or fails as it does natively). The same URI list as
       locateResource is tried in order; a fetched map's DOCTYPE SYSTEM
       reference is fetched next if it is not local either. */
    static bool BrowserPrefetchBegin(const char *uri, const char *file);
    static bool BrowserPrefetchPoll();
    //! the file of the fetch in progress, empty when none
    static tString const & BrowserPrefetchFile();
#endif
};

#endif //ArmageTron_RESOURCEMANAGER_H
