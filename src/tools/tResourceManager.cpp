#include "config.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <fstream>
#include <sys/types.h>

#ifndef LIBCURL_PROTOCOL_HTTP
#include <libxml/nanohttp.h>
#endif

#include "tConfiguration.h"
#include "tDirectories.h"
#include "tResourceManager.h"
#include "tString.h"

#include <ctype.h>

#ifdef LIBCURL_PROTOCOL_HTTP
#include <curl/curl.h>
#ifndef _WIN32
#include <sys/socket.h>
#include <netinet/in.h>
#endif

class tCurlGlobal
{
public:
    tCurlGlobal()
    {
        curl_global_init(CURL_GLOBAL_DEFAULT);
    };

    ~tCurlGlobal()
    {
        curl_global_cleanup();
    }
};

class tCurlLocal
{
private:
    CURL* _handle;

public:
    tCurlLocal()
    {
        static tCurlGlobal curlGlobal;
        _handle = curl_easy_init();
    };

    ~tCurlLocal()
    {
        curl_easy_cleanup(_handle);
    }

    operator CURL*()
    {
        return _handle;
    }

    //! where the answer goes, with the byte limit
    struct Sink
    {
        std::ostream * out;
        size_t written;
        size_t maxBytes;
        bool tooLarge;
    };

    static size_t write_to_ostream(char* data, size_t size, size_t nmemb, void* sinkPointer)
    {
        Sink & sink = *static_cast<Sink*>(sinkPointer);
        size_t const bytes = size * nmemb;
        // past the limit: a short count makes curl stop with CURLE_WRITE_ERROR
        if ( bytes > sink.maxBytes - sink.written )
        {
            sink.tooLarge = true;
            return 0;
        }
        sink.out->write(data, bytes);
        sink.written += bytes;
        return bytes;
    }

    //! the address check before each connection
    struct SocketCheck
    {
        tResourceManager::FetchOptions const * options;
        bool refused;
    };

    static curl_socket_t open_checked_socket(void* checkPointer, curlsocktype purpose, struct curl_sockaddr* address)
    {
        SocketCheck & check = *static_cast<SocketCheck*>(checkPointer);
        tResourceManager::AddressKind kind = tResourceManager::Address_Refused;
        if ( purpose == CURLSOCKTYPE_IPCXN && address->family == AF_INET && address->addrlen >= sizeof(sockaddr_in) )
        {
            sockaddr_in const * in = reinterpret_cast<sockaddr_in const *>(&address->addr);
            kind = tResourceManager::ClassifyIPv4(reinterpret_cast<unsigned char const *>(&in->sin_addr));
        }
        else if ( purpose == CURLSOCKTYPE_IPCXN && address->family == AF_INET6 && address->addrlen >= sizeof(sockaddr_in6) )
        {
            sockaddr_in6 const * in6 = reinterpret_cast<sockaddr_in6 const *>(&address->addr);
            kind = tResourceManager::ClassifyIPv6(reinterpret_cast<unsigned char const *>(&in6->sin6_addr));
        }
        if ( !tResourceManager::AddressAllowed(kind, *check.options) )
        {
            check.refused = true;
            return CURL_SOCKET_BAD;
        }
        return socket(address->family, address->socktype, address->protocol);
    }
};
#endif

bool tResourceManager::AllowedScheme( char const * URI )
{
    if ( !URI )
        return false;
    // the scheme, lower case, up to the colon
    char scheme[8];
    size_t length = 0;
    while ( length < sizeof(scheme) - 1 && URI[length] && URI[length] != ':' )
    {
        scheme[length] = static_cast<char>( tolower( static_cast<unsigned char>( URI[length] ) ) );
        ++length;
    }
    scheme[length] = 0;
    if ( URI[length] != ':' || URI[length + 1] != '/' || URI[length + 2] != '/' )
        return false;
    return strcmp( scheme, "http" ) == 0 || strcmp( scheme, "https" ) == 0;
}

tResourceManager::AddressKind tResourceManager::ClassifyIPv4( unsigned char const * a )
{
    if ( a[0] == 0 )                                    // 0.0.0.0/8, "this network"
        return Address_Refused;
    if ( a[0] == 169 && a[1] == 254 )                   // link-local, cloud metadata
        return Address_Refused;
    if ( a[0] >= 224 )                                  // multicast, reserved, broadcast
        return Address_Refused;
    if ( a[0] == 192 && a[1] == 0 && a[2] == 0 )        // IETF protocol assignments
        return Address_Refused;
    if ( a[0] == 198 && ( a[1] & 0xfe ) == 18 )         // 198.18.0.0/15, benchmarking
        return Address_Refused;
    if ( a[0] == 127 )                                  // loopback
        return Address_Private;
    if ( a[0] == 10 )                                   // private
        return Address_Private;
    if ( a[0] == 172 && ( a[1] & 0xf0 ) == 16 )         // 172.16.0.0/12, private
        return Address_Private;
    if ( a[0] == 192 && a[1] == 168 )                   // private
        return Address_Private;
    if ( a[0] == 100 && ( a[1] & 0xc0 ) == 64 )         // 100.64.0.0/10, carrier grade NAT and VPNs
        return Address_Private;
    return Address_Public;
}

tResourceManager::AddressKind tResourceManager::ClassifyIPv6( unsigned char const * a )
{
    static unsigned char const zero[16] = { 0 };
    bool const firstTenZero = memcmp( a, zero, 10 ) == 0;

    // ::ffff:a.b.c.d, an IPv4 address
    if ( firstTenZero && a[10] == 0xff && a[11] == 0xff )
        return ClassifyIPv4( a + 12 );
    // 64:ff9b::a.b.c.d, NAT64 of an IPv4 address
    static unsigned char const nat64[12] = { 0x00, 0x64, 0xff, 0x9b, 0, 0, 0, 0, 0, 0, 0, 0 };
    if ( memcmp( a, nat64, 12 ) == 0 )
        return ClassifyIPv4( a + 12 );
    if ( memcmp( a, zero, 15 ) == 0 )
    {
        if ( a[15] == 1 )                               // ::1, loopback
            return Address_Private;
        return Address_Refused;                         // ::, unspecified (and ::0.0.0.x)
    }
    if ( firstTenZero && a[10] == 0 && a[11] == 0 )     // ::a.b.c.d, the old IPv4 compatible form
        return Address_Refused;
    if ( a[0] == 0xff )                                 // multicast
        return Address_Refused;
    if ( a[0] == 0xfe && ( a[1] & 0x80 ) == 0x80 )      // fe80::/10 link-local, fec0::/10 site-local
        return Address_Refused;
    if ( ( a[0] & 0xfe ) == 0xfc )                      // fc00::/7, unique local
        return Address_Private;
    return Address_Public;
}

bool tResourceManager::AddressAllowed( AddressKind kind, FetchOptions const & options )
{
    if ( !options.publicAddressesOnly )
        return true;
    switch ( kind )
    {
    case Address_Public:
        return true;
    case Address_Private:
        return options.allowPrivateAddresses;
    default:
        return false;
    }
}

// server determined resource repository
tString tResourceManager::resRepoServer("http://resource.armagetronad.net/resource/");
// the nSettingItem is in gStuff.cpp

// client determined resource repository
tString tResourceManager::resRepoClient("http://resource.armagetronad.net/resource/");
static tSettingItem<tString> conf_res_repo("RESOURCE_REPOSITORY_CLIENT", tResourceManager::resRepoClient);
static tAccessLevelSetter conf_res_repoLevel( conf_res_repo, tAccessLevel_Owner );

// a reason for the caller, never printed here (the caller may be a background thread)
static void st_FetchError( tString * error, char const * reason )
{
    if ( error )
        *error = reason;
}

tResourceManager::Result tResourceManager::FetchURI(const char* URI, std::ostream& o, FetchOptions const & options, tString * error)
{
    if ( !AllowedScheme( URI ) )
    {
        st_FetchError( error, "only http:// and https:// addresses are allowed" );
        return Result::ERROR_Uri;
    }
#ifdef LIBCURL_PROTOCOL_HTTP
    {
        tCurlLocal handle;
        if (nullptr == handle)
        {
            st_FetchError( error, "curl could not start" );
            return Result::ERROR_Unknown;
        }

        tCurlLocal::Sink sink = { &o, 0, options.maxBytes, false };
        tCurlLocal::SocketCheck check = { &options, false };

        // Set the URL to request
        curl_easy_setopt(handle, CURLOPT_URL, URI);
        // http and https only, also after a redirect
#if LIBCURL_VERSION_NUM >= 0x075500
        curl_easy_setopt(handle, CURLOPT_PROTOCOLS_STR, "http,https");
        curl_easy_setopt(handle, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
#else
        curl_easy_setopt(handle, CURLOPT_PROTOCOLS, (long)(CURLPROTO_HTTP | CURLPROTO_HTTPS));
        curl_easy_setopt(handle, CURLOPT_REDIR_PROTOCOLS, (long)(CURLPROTO_HTTP | CURLPROTO_HTTPS));
#endif
        // the answer goes to the stream, up to the byte limit
        curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, &tCurlLocal::write_to_ostream);
        curl_easy_setopt(handle, CURLOPT_WRITEDATA, &sink);
        curl_easy_setopt(handle, CURLOPT_MAXFILESIZE_LARGE, (curl_off_t)options.maxBytes);
        // activate failure on HTTP errors
        curl_easy_setopt(handle, CURLOPT_FAILONERROR, 1L);
        // redirects only if the caller allows them
        curl_easy_setopt(handle, CURLOPT_FOLLOWLOCATION, options.followRedirects ? 1L : 0L);
        curl_easy_setopt(handle, CURLOPT_MAXREDIRS, 5L);
        if ( options.publicAddressesOnly )
        {
            // every connection's address is checked; no proxy from the environment goes around the check
            curl_easy_setopt(handle, CURLOPT_OPENSOCKETFUNCTION, &tCurlLocal::open_checked_socket);
            curl_easy_setopt(handle, CURLOPT_OPENSOCKETDATA, &check);
            curl_easy_setopt(handle, CURLOPT_PROXY, "");
        }
        // activate SSL verification
        curl_easy_setopt(handle, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(handle, CURLOPT_SSL_VERIFYHOST, 2L);
        // shorten timeouts (10s connect, 30s total)
        curl_easy_setopt(handle, CURLOPT_TIMEOUT, 30L);
        curl_easy_setopt(handle, CURLOPT_CONNECTTIMEOUT, 10L);
        // no signals: the fetch can run on a background thread
        curl_easy_setopt(handle, CURLOPT_NOSIGNAL, 1L);
        // set user agent
        curl_easy_setopt(handle, CURLOPT_USERAGENT, "Armagetron Advanced"); // using that instead of the variable progtitle so servers always know what to expect
        // Perform the request
        CURLcode result = curl_easy_perform(handle);
        // Check the result
        if ( sink.tooLarge || result == CURLE_FILESIZE_EXCEEDED )
        {
            st_FetchError( error, "the answer is larger than the limit" );
            return Result::ERROR_TooLarge;
        }
        if ( check.refused && result != CURLE_OK )
        {
            st_FetchError( error, "the address is not allowed" );
            return Result::ERROR_Refused;
        }
        long http_code = 0;
        curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &http_code);
        // an HTTP error goes back as its code, as with nanohttp: an authority answers a wrong
        // password or an unknown user with 401, 403 or 404
        if ( result == CURLE_HTTP_RETURNED_ERROR && http_code >= 400 && http_code < 600 )
        {
            st_FetchError( error, http_code == 404 ? "file not found (404)" : "HTTP error" );
            return static_cast<tResourceManager::Result>(http_code);
        }
        if (result != CURLE_OK)
        {
            st_FetchError( error, curl_easy_strerror(result) );
            return Result::ERROR_Unknown;
        }
        if ( http_code >= 300 && http_code < 400 )
        {
            st_FetchError( error, "redirect not followed" );
            return Result::ERROR_Refused;
        }
        // tCurlLocal cleans the handle up
    }
#else
#ifdef LIBXML_HTTP_ENABLED
    {
        void* ctxt = NULL;
        int len, rc;

        ctxt = xmlNanoHTTPOpen(URI, NULL);
        if (ctxt == NULL)
        {
            st_FetchError( error, "cannot reach the host" );
            return ERROR_Uri;
        }

        if ((rc = xmlNanoHTTPReturnCode(ctxt)) != 200)
        {
            xmlNanoHTTPClose(ctxt);
            st_FetchError( error, rc == 404 ? "file not found (404)" : "HTTP error" );
            return static_cast<tResourceManager::Result>(rc);
        }

        // xmlNanoHTTPFetchContent( ctxt, &buf, &len );
        char buf[10000];
        size_t written = 0;
        while ((len = xmlNanoHTTPRead(ctxt, buf, sizeof(buf))) > 0)
        {
            if ( static_cast<size_t>(len) > options.maxBytes - written )
            {
                xmlNanoHTTPClose(ctxt);
                st_FetchError( error, "the answer is larger than the limit" );
                return Result::ERROR_TooLarge;
            }
            o.write(buf, len);
            written += len;
        }

        xmlNanoHTTPClose(ctxt);
    }
#else
#error libcurl or libxml nanohttp required; configure should have told you. Please file a bug.
    return Result::ERROR_Unknown;
#endif
#endif
    return Result::RESULT_Ok;
}

static int myHTTPFetch(const char* URI, const char* filename, const char* savepath)
{
    con << tOutput("$resource_downloading", URI);
    // con << "Downloading " << URI << "...\n";

    try
    {
        std::ofstream o{savepath};
        tString error;
        tResourceManager::Result ret = tResourceManager::FetchURI(URI, o, tResourceManager::FetchOptions( tResourceManager::MaxResourceBytes ), &error);
        // an empty answer is no resource: it must not stay in the cache as one
        bool const empty = ret == tResourceManager::Result::RESULT_Ok && o.tellp() <= 0;
        o.close();
        if ( empty )
        {
            error = "the answer is empty";
            ret = tResourceManager::Result::ERROR_Unknown;
        }
        if (ret == tResourceManager::Result::RESULT_Ok)
        {
            con << "OK\n";
            return 0;
        }

        // some error
        con << tOutput("$resource_fetch_failed", URI, error);
        remove(savepath);
        return ret;
    }
    catch (...)
    {
        remove(savepath);

        return tResourceManager::Result::ERROR_FileAccess;
    }

    return 0;
}

static int myFetch(const char *URIs, const char *filename, const char *savepath) {
    const char *r = URIs, *p, *n;
    char *u;
    size_t len;
    int rv = -1;
    // r = unprocessed data		p = end-of-item + 1		u = item
    // n = to-be r				len = length of item	savepath = result filepath

    while (r[0] != '\0') {
        while (r[0] == ' ') ++r;			// skip spaces at the start of the item
        p = strchr(r, ';');
        if ( !p )
            p = strchr(r, '\0');
        n = (p[0] == '\0') ? p : (p + 1);	// next item starts after the semicolon
        // NOTE: skip semicolons, *NOT* nulls
        while (p[-1] == ' ' && p > r) --p;                      // skip spaces at the end of the item
        if (p > r) {                                            // skip this for null-length items
            len = (size_t)(p - r);
            u = (char*)malloc((len + 1) * sizeof(char));
            strncpy(u, r, len);
            u[len] = '\0';					// u now contains the individual URI
            rv = myHTTPFetch(u, filename, savepath);	// TODO: handle other protocols?
            free(u);
            if (rv == 0) return 0;		// If successful, return the file retrieved
        }
        r = n;								// move onto the next item
    }

    return rv;	// last error
}

/*
Allows for the fetching and caching of ressources available on the web,
such as maps (xml), texture (jpg, gif, bmp), sound and models.
Nota: On some forums (such as forums3.armagetronad.net), it is possible
for the download link not give information about the filename or type,
ie: https://forums3.armagetronad.net/download/file.php?id=1191. This is
why the filename parameter is required.
Parameters:
uri: The full uri to obtain the ressource
filename: The filename to use for the local ressource
Return a file handle to the ressource
NOTE: There must be *at least* one directory level, even if it is ./
*/
tString tResourceManager::locateResource(const char *uri, const char *file) {
    tString filepath, a_uri = tString(), savepath;
    int rv;

    char * to_free = NULL; // string to delete later

    {
        char const *pos, *posb;
        char *nf;
        size_t l;

        // Step 1: If 'file' has an open paren, cut everything after it off
        if ( (pos = strchr(file, '(')) ) {
            l = (size_t)(pos - file);
            nf = (char*)malloc((l + 1) * sizeof(char));
            strncpy(nf, file, l);
            nf[l] = '\0';
            file = nf;
            to_free = nf;

            // Step 2: Extract URI, if any
            ++pos;
            if ( (posb = strchr(pos, ')')) ) {
                l = (size_t)(posb - pos);
                nf = (char*)malloc((l + 1) * sizeof(char));
                strncpy(nf, pos, l);
                nf[l] = '\0';
                a_uri << nf << ';';
                free( nf );
            }
        }
    }
    // Validate paths and determine detination savepath
    if (!file || file[0] == '\0') {
        con << tOutput( "$resource_no_filename" );
        free( to_free );
        return (tString) NULL;
    }
    if (file[0] == '/' || file[0] == '\\') {
        con << tOutput( "$resource_abs_path" );
        free( to_free );
        return (tString) NULL;
    }
    savepath = tDirectories::Resource().GetWritePath(file);
    if (savepath == "") {
        con << tOutput( "$resource_no_writepath" );
        free( to_free );
        return (tString) NULL;
    }

    // Do we have this file locally ?
    filepath = tDirectories::Resource().GetReadPath(file);

    if (filepath != "")
    {
        if ( NULL != to_free )
            free( to_free );
        return filepath;
    }

    // Some sort of File not found
    if (uri && strcmp("0", uri))
        a_uri << uri << ';';

    // add repositories to uri
    if ( resRepoServer.Len() > 2 )
        a_uri << resRepoServer << file << ';';

    if ( resRepoClient.Len() > 2 && resRepoClient != resRepoServer )
        a_uri << resRepoClient << file << ';';

    con << tOutput( "$resource_not_cached", file );

    rv = myFetch((const char *)a_uri, file, (const char *)savepath);

    if ( NULL != to_free )
        free( to_free );

    if (rv)
        return (tString) NULL;
    return savepath;
}

FILE* tResourceManager::openResource(const char *uri, const char *file) {
    tString filepath;
    filepath = locateResource(uri, file);
    if ( filepath.Len() <= 1 )
        return NULL;
    return fopen((const char *)filepath, "r");
}

void RInclude(tString file)
{
    tString rclcl = tResourceManager::locateResource(NULL, file);
    if ( rclcl ) {
        std::ifstream rc(rclcl);
        tConfItemBase::LoadAll(rc, false );
        return;
    }

    con << tOutput( "$config_rinclude_not_found", file );
}

static void RInclude(std::istream& s)
{
    // forbid CASACL
    tCasaclPreventer preventer;

    tString file;
    s >> file;

    RInclude(file);
}

static tConfItemFunc s_RInclude("RINCLUDE",  &RInclude);
// fetches from any address: the owner only
static tAccessLevelSetter s_RIncludeLevel( s_RInclude, tAccessLevel_Owner );
