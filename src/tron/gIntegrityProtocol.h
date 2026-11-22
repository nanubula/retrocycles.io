#ifndef ArmageTron_GINTEGRITYPROTOCOL_H
#define ArmageTron_GINTEGRITYPROTOCOL_H

// The protocol of client integrity. This file has the formats and the checks only: no network, no clock, no threads.
//
// Messages (a stock client ignores numbers it does not know):
//   384 integrity_hello      server to client: the room's nonce and session, and the part that the platform signed: room id, the room's addresses, expiry
//   385 integrity_answer     client to server: release id, system, the address the client connected to, signature with the release key, install id, signature with the install key
//   386 integrity_challenge  server to client: parameters signed by the platform's challenge key, for one server, one session, 60 seconds
//   387 integrity_result     client to server: the hash and the values that the parameters ask for, or why the client did not answer
//   388 integrity_input      client to server: counts of the player's own turn and brake keys over an interval (where the system says a key came from,
//                            how long it was held), signed with the install key. Only to a room whose signed hello asks for it (gINTEGRITY_HELLO_WANTS_INPUT)
//
// A challenge holds data only: a nonce, image ranges and indices into the list of game state values. The client has one fixed function, gIntegrityRunCheck. Nothing that comes
// over the network runs.
//
// Each signature covers a domain string and every field, with its length, so that bytes signed for one purpose never fit another.
// A client answers a hello only if the platform signed it, the address the client connected to is in it, and it has not expired. Otherwise the client
// stays silent: it signs nothing, makes no install key and registers nothing. So a server that is not on the platform's list cannot start any of this,
// and a server that forwards a real room's hello gets no answer.
// platform-contract/README.md has the formats and test-vectors/integrity.json has examples for other implementations.

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// this release's shuffle: its seed and the order of gIntegrityCheckRun's members (desktop/release/shuffle.py writes it; empty in the source)
#include "gIntegrityShuffle.inc"
#ifndef gINTEGRITY_RUN_FIELDS
#define gINTEGRITY_RUN_FIELDS( F ) F( 0 ) F( 1 ) F( 2 ) F( 3 ) F( 4 ) F( 5 ) F( 6 ) F( 7 ) F( 8 ) F( 9 )
#endif

class gIntegrityImageView;

unsigned short const gINTEGRITY_HELLO_DESCRIPTOR = 384;
unsigned short const gINTEGRITY_ANSWER_DESCRIPTOR = 385;
unsigned short const gINTEGRITY_CHALLENGE_DESCRIPTOR = 386;
unsigned short const gINTEGRITY_RESULT_DESCRIPTOR = 387;
unsigned short const gINTEGRITY_INPUT_DESCRIPTOR = 388;

size_t const gINTEGRITY_MAX_MESSAGE = 1100;  //!< one packet each way, at most
size_t const gINTEGRITY_MAX_ID = 64;         //!< a server id or an install id
size_t const gINTEGRITY_MAX_RELEASE = 32;    //!< a release id or a system name
size_t const gINTEGRITY_MAX_ADDRESS = 64;    //!< one address of a room, or the address a client connected to: "a.b.c.d:port"
size_t const gINTEGRITY_MAX_ADDRESSES = 4;   //!< addresses in a signed hello
size_t const gINTEGRITY_MAX_RANGES = 16;     //!< image ranges in one challenge
uint32_t const gINTEGRITY_MAX_HASH_BYTES = 16u * 1024u * 1024u; //!< the sum of the lengths of a challenge's ranges: about 25 ms on a worker thread
size_t const gINTEGRITY_SLOTS = 16;          //!< the state values that the client offers (gIntegrityState.h), and the most that one challenge asks for
size_t const gINTEGRITY_HASH = 32;
int const gINTEGRITY_CLOCK_SLACK = 540;      //!< seconds a player's clock may be fast when the client looks at an expiry: with a challenge's 60 seconds, 10 minutes. gIntegrityReplayGuard does not depend on it

typedef std::array< uint8_t, 32 > gIntegrityKey;
typedef std::array< uint8_t, 32 > gIntegrityNonce;
typedef std::array< uint8_t, 16 > gIntegritySession;
typedef std::array< uint8_t, 16 > gIntegrityChallengeNonce;
typedef std::array< uint8_t, 64 > gIntegritySignature;

//! The hello's flag: this room wants an install id as well
uint8_t const gINTEGRITY_HELLO_WANTS_INSTALL = 1;
//! The hello's flag: this room wants input reports (gIntegrityInputReport). The platform signs the flags, so a room cannot set it on its own.
uint8_t const gINTEGRITY_HELLO_WANTS_INPUT = 2;

//! nonce and session come from the room, new for each connection, and the platform does not sign them. The rest is the same for all players of a room
//! and comes signed from the platform ahead of time: a hello needs no request to the platform, and it works while the platform is down.
struct gIntegrityHello
{
    uint8_t flags = 0;
    gIntegrityNonce nonce{};
    gIntegritySession session{};
    std::string serverId{};
    uint64_t expiresAt = 0;                 //!< Unix seconds
    std::vector< std::string > addresses{}; //!< where players reach this room, "a.b.c.d:port", as the platform holds them
    gIntegritySignature signature{};        //!< by the platform's challenge key, over gIntegrityHelloMessage
};

//! What a client can say instead of a signature
enum gIntegrityAnswerStatus : uint8_t
{
    gIntegrityAnswerSigned = 0,
    gIntegrityAnswerNoKey = 1, //!< a build from source, with no release key
    gIntegrityAnswerBrowser = 2 //!< the wasm client: no release key. signature is by the session key of its ticket, if it has one
};

//! A browser's ticket: the platform signed, with the challenge key, that a page asked for this room, this web release and this session key, until the expiry.
//! The key is new for each page load and lives in memory only: a browser has no install file.
struct gIntegrityBrowserTicket
{
    gIntegrityKey key{};
    uint64_t expiresAt = 0;         //!< Unix seconds
    std::string account{};          //!< the platform account that asked, empty for a guest
    gIntegritySignature signature{};
};

struct gIntegrityAnswer
{
    uint8_t status = gIntegrityAnswerSigned;
    std::string releaseId{};
    std::string os{};
    std::string connection{};           //!< the address this client connected to; both signatures cover it. A browser: the signalling URL, without query
    gIntegritySignature signature{};
    std::string installId{};            //!< empty: this client has none
    gIntegritySignature installSignature{};
    bool hasTicket = false;             //!< only with gIntegrityAnswerBrowser
    gIntegrityBrowserTicket ticket{};
};

//! A part of the image view, by offset from its start
struct gIntegrityRange
{
    uint32_t offset = 0;
    uint32_t length = 0;
};

//! What a challenge asks for. The limits below hold for each one that decodes.
struct gIntegrityParameters
{
    std::vector< gIntegrityRange > ranges{};
    std::vector< uint8_t > slots{}; //!< indices into the list of state values, in the order of the answer
};

struct gIntegrityChallenge
{
    std::string serverId{};
    gIntegritySession session{};
    gIntegrityChallengeNonce nonce{};
    uint64_t expiresAt = 0; //!< Unix seconds
    gIntegrityParameters parameters{};
    gIntegritySignature signature{};
};

//! Why a client does not answer a challenge, or the reason a check gives. Sent to the server as is, so the numbers stay.
enum gIntegrityRefusal : uint8_t
{
    gIntegrityRefusedNone = 0,
    gIntegrityRefusedMalformed = 1,
    gIntegrityRefusedOversized = 2,
    gIntegrityRefusedNoKeys = 3,        //!< this build trusts no challenge key
    gIntegrityRefusedBadSignature = 4,  //!< a bad signature, or one by a key that this build does not trust
    gIntegrityRefusedWrongServer = 5,
    gIntegrityRefusedWrongSession = 6,
    gIntegrityRefusedExpired = 7,
    gIntegrityRefusedReplay = 8,
    gIntegrityRefusedNoHello = 9,       //!< no hello on this connection
    gIntegrityRefusedBusy = 10,         //!< the worker has too much to do
    gIntegrityRefusedWrongAddress = 11  //!< a hello for a room at another address than the one this client connected to
};
char const * gIntegrityRefusalName( gIntegrityRefusal refusal );

//! What the fixed function gives back
struct gIntegrityCheckResult
{
    bool fault = false;                 //!< a range outside the image, or a read that failed. Then the hash is all zero and there are no values.
    uint8_t hash[ gINTEGRITY_HASH ] = {};
    std::vector< int32_t > values{};    //!< one for each of the parameters' slots
};

size_t const gINTEGRITY_MAX_PAGE = 32; //!< bytes of the page's own checks in a browser's result

struct gIntegrityResult
{
    gIntegrityChallengeNonce nonce{};
    gIntegrityRefusal refusal = gIntegrityRefusedNone;
    gIntegrityCheckResult check{};
    std::vector< uint8_t > page{}; //!< a browser: what the page's own checks found, as the page gives it. Not in the hash, and nothing proves it. Empty on the desktop.
};

//! Where the system says a key event came from. Only the player's own turn and brake keys are counted, never which key or what it typed.
enum gIntegrityInputOrigin : uint8_t
{
    gIntegrityInputHardware = 0, //!< Windows: a keyboard device (IMO_HARDWARE)
    gIntegrityInputInjected = 1, //!< Windows: SendInput or a like call by a program (IMO_INJECTED)
    gIntegrityInputOther = 2,    //!< Windows: the system (IMO_SYSTEM), or no source known for this message
    gIntegrityInputUnknown = 3,  //!< a system that says nothing about it (Linux, macOS), or an event this client could not match
    gIntegrityInputOrigins = 4
};
size_t const gINTEGRITY_HOLD_BINS = 8; //!< hold time of a key press: under 15, 30, 50, 80, 120, 200, 400 ms, and longer
//! the upper ends of the hold bins, in milliseconds; the last bin has none
extern uint16_t const gIntegrityHoldBinEnds[ gINTEGRITY_HOLD_BINS - 1 ];

//! One interval's counts (388). Signed with the install key over the room's id, this connection's session, the sequence number and every count,
//! so that a report fits one room, one connection and one place in the sequence.
struct gIntegrityInputReport
{
    uint32_t seq = 0;                                //!< 1, 2, ... on one connection
    uint16_t seconds = 0;                            //!< the interval's length
    uint8_t system = 0;                              //!< 0: this system marks no origin (all presses are "unknown"); 1: Windows input message source
    uint16_t presses[ gIntegrityInputOrigins ] = {}; //!< presses of the turn and brake keys, by origin
    uint16_t holds[ gINTEGRITY_HOLD_BINS ] = {};     //!< hold times of the presses that ended in this interval
    gIntegritySignature signature{};
};
//! the bin of a hold time
size_t gIntegrityHoldBin( double milliseconds );

// The bytes on the wire. Decode is strict: every length is checked, nothing may follow, and it is safe on any input.
std::vector< uint8_t > gIntegrityEncode( gIntegrityHello const & hello );
std::vector< uint8_t > gIntegrityEncode( gIntegrityAnswer const & answer );
std::vector< uint8_t > gIntegrityEncode( gIntegrityChallenge const & challenge );
std::vector< uint8_t > gIntegrityEncode( gIntegrityResult const & result );
bool gIntegrityDecode( uint8_t const * data, size_t size, gIntegrityHello & hello );
bool gIntegrityDecode( uint8_t const * data, size_t size, gIntegrityAnswer & answer );
bool gIntegrityDecode( uint8_t const * data, size_t size, gIntegrityChallenge & challenge );
bool gIntegrityDecode( uint8_t const * data, size_t size, gIntegrityResult & result );
std::vector< uint8_t > gIntegrityEncode( gIntegrityInputReport const & report );
bool gIntegrityDecode( uint8_t const * data, size_t size, gIntegrityInputReport & report );

//! At least one range, none empty, none past the end of 32 bits, at most gINTEGRITY_MAX_RANGES and gINTEGRITY_MAX_HASH_BYTES in all; at most gINTEGRITY_SLOTS values, each one on the list.
bool gIntegrityParametersOk( gIntegrityParameters const & parameters );
//! The parameters as bytes: what the platform signs. The count of ranges (one byte), each range's offset and length (four bytes each), the count of values (one byte), the indices.
std::vector< uint8_t > gIntegrityEncodeParameters( gIntegrityParameters const & parameters );
//! Strict, like the others, and it refuses all that gIntegrityParametersOk refuses. So a challenge that decodes cannot ask for unbounded work.
bool gIntegrityDecodeParameters( uint8_t const * data, size_t size, gIntegrityParameters & parameters );

// The bytes that each signature covers.
//! The platform's part of a hello: everything but the room's nonce and session
std::vector< uint8_t > gIntegrityHelloMessage( gIntegrityHello const & hello );
std::vector< uint8_t > gIntegrityReleaseMessage( gIntegrityNonce const & nonce, gIntegritySession const & session, std::string const & releaseId, std::string const & os, std::string const & serverId, std::string const & connection );
std::vector< uint8_t > gIntegrityInstallMessage( gIntegrityNonce const & nonce, gIntegritySession const & session, std::string const & releaseId, std::string const & os, std::string const & serverId, std::string const & connection, std::string const & installId );
std::vector< uint8_t > gIntegrityChallengeMessage( gIntegrityChallenge const & challenge );
//! A registration with the platform; the release key and the new install key both sign these bytes
std::vector< uint8_t > gIntegrityRegisterMessage( std::vector< uint8_t > const & nonce, std::string const & releaseId, std::string const & os, gIntegrityKey const & installKey );
//! What the install key signs in an input report: everything but the signature, with the room and the session
std::vector< uint8_t > gIntegrityInputMessage( std::string const & serverId, gIntegritySession const & session, gIntegrityInputReport const & report );
//! What the platform's challenge key signs in a browser ticket
std::vector< uint8_t > gIntegrityBrowserTicketMessage( std::string const & serverId, std::string const & releaseId, gIntegrityBrowserTicket const & ticket );

//! The shuffle of one release (desktop/integrity/README.md, "Shuffle seed of a release"). The release flow publishes a seed with each release, and the fixed
//! function and the order of the state list come from it, so that each release answers in its own way. The seed is no secret: the published scripts
//! rebuild the release from it, and the room reads it from the release list. A build with no seed has the identity: the hash without a key, the
//! state list in its own order, no masks. Everything here is a function of the seed (gIntegrityMixFromSeed).
struct gIntegrityMix
{
    bool keyed = false;                     //!< the hash has a key
    uint8_t key[ 32 ] = {};
    uint8_t order[ gINTEGRITY_SLOTS ] = {}; //!< a challenge's value index (its "slot") names this value of the list in gIntegrityState.h
    uint32_t mask[ gINTEGRITY_SLOTS ] = {}; //!< XOR on the value of each challenge index in the answer
    bool placeAfter = false;                //!< a range's place goes into the hash after its bytes, not before them
};
//! no seed: the hash and the list as in a build from source
gIntegrityMix const & gIntegrityIdentityMix();
//! The derivation: BLAKE2b-512 of "rc-integrity-shuffle-v1", a zero byte, a block counter and the seed, three blocks. size 0: the identity.
gIntegrityMix gIntegrityMixFromSeed( uint8_t const * seed, size_t size );
//! the same from the release list's text (lowercase hex, 16 to 64 bytes); empty text: the identity. False: not such text.
bool gIntegrityMixFromSeedText( std::string const & hex, gIntegrityMix & mix );
//! this build's own seed (gIntegrityShuffle.inc), in hex; empty: none
std::string gIntegrityBuildSeedText();
//! this build's own mix, from its seed
gIntegrityMix const & gIntegrityBuildMix();
//! the challenge index that names a value of the list, with this mix
uint8_t gIntegritySlotIndex( gIntegrityMix const & mix, uint8_t listValue );

//! What goes first into a challenge's hash: a result is good for this server, this session and this nonce only.
std::vector< uint8_t > gIntegrityResultSeed( gIntegrityChallenge const & challenge );

//! The fixed function: hashes the challenge's ranges of the image view with the challenge's seed, and reads its values from the list. The client and the server run the same code.
//! slots: gINTEGRITY_SLOTS values in the list's own order, a copy that the game thread made. mix: the release's (the client: gIntegrityBuildMix; the room: from the release list).
void gIntegrityRunCheck( gIntegrityChallenge const & challenge, gIntegrityImageView const & view, int32_t const * slots, gIntegrityCheckResult & result, gIntegrityMix const & mix = gIntegrityIdentityMix() );

//! The same fixed function in steps, for a client with no threads (the browser): Step hashes at most the given count of bytes and says if it is done. Start to the end gives the
//! same result as gIntegrityRunCheck, which is this class run in one step. The view and the challenge must stay as they are until it is done.
class gIntegrityCheckRun
{
public:
    gIntegrityCheckRun();
    void Start( gIntegrityChallenge const & challenge, gIntegrityImageView const & view, int32_t const * slots, gIntegrityMix const & mix = gIntegrityIdentityMix() );
    bool Step( uint32_t bytes );
    bool Done() const { return done_; }
    gIntegrityCheckResult const & Result() const { return result_; }

private:
    void Finish();
    void Place( gIntegrityRange const & range );
    // the members, in the order of this release's seed (gIntegrityShuffle.inc): the layout of this object changes from release to release
#define gINTEGRITY_RUN_FIELD_0 gIntegrityChallenge const * challenge_ = nullptr;
#define gINTEGRITY_RUN_FIELD_1 gIntegrityImageView const * view_ = nullptr;
#define gINTEGRITY_RUN_FIELD_2 int32_t slots_[ gINTEGRITY_SLOTS ] = {};
#define gINTEGRITY_RUN_FIELD_3 std::array< uint64_t, 32 > hash_{}; /* room for a crypto_blake2b_ctx, so that this header needs no monocypher.h */
#define gINTEGRITY_RUN_FIELD_4 size_t range_ = 0;                  /* the range under way */
#define gINTEGRITY_RUN_FIELD_5 uint32_t inRange_ = 0;              /* bytes of it that are done */
#define gINTEGRITY_RUN_FIELD_6 bool good_ = true;
#define gINTEGRITY_RUN_FIELD_7 bool done_ = true;
#define gINTEGRITY_RUN_FIELD_8 gIntegrityCheckResult result_{};
#define gINTEGRITY_RUN_FIELD_9 gIntegrityMix mix_{};
#define gINTEGRITY_RUN_FIELD( n ) gINTEGRITY_RUN_FIELD_##n
    gINTEGRITY_RUN_FIELDS( gINTEGRITY_RUN_FIELD )
#undef gINTEGRITY_RUN_FIELD
};

// Ed25519. Sign takes a 32 byte seed.
gIntegrityKey gIntegrityPublicKey( uint8_t const seed[ 32 ] );
gIntegritySignature gIntegritySign( uint8_t const seed[ 32 ], std::vector< uint8_t > const & message );
bool gIntegrityVerify( gIntegrityKey const & key, gIntegritySignature const & signature, std::vector< uint8_t > const & message );

//! The challenges this client has already answered, on any connection, until the client exits. A replay is refused for as long as an expiry would accept it, and with a clock that is
//! slow that has no end, so the memory does not rest on the clock: when it is full the oldest expiry goes, and from then on every challenge with that expiry or an older one counts
//! as seen. Expiries come signed from the platform, so nobody can move this line.
class gIntegrityReplayGuard
{
public:
    bool Seen( gIntegrityChallengeNonce const & nonce, uint64_t expiresAt ) const;
    void Add( gIntegrityChallengeNonce const & nonce, uint64_t expiresAt );

private:
    struct Entry
    {
        gIntegrityChallengeNonce nonce;
        uint64_t expiresAt;
    };
    std::vector< Entry > seen_{};
    uint64_t forgotten_ = 0; //!< the newest expiry that has left the memory
};

//! The client's whole check of a hello before it may answer. keys: the challenge keys in this build. connection: the address this client connected to.
//! Any other result than gIntegrityRefusedNone: the client sends nothing. gINTEGRITY_CLOCK_SLACK applies to the expiry.
gIntegrityRefusal gIntegrityCheckHello( gIntegrityHello const & hello, std::vector< gIntegrityKey > const & keys, std::string const & connection, int64_t now );

//! The client's whole check of a challenge before it answers. Marks it as seen if it passes.
//! keys: the challenge keys in this build. An empty list refuses everything: the client answers no unsigned challenge.
gIntegrityRefusal gIntegrityCheckChallenge( gIntegrityChallenge const & challenge, gIntegrityHello const & hello, std::vector< gIntegrityKey > const & keys, int64_t now, gIntegrityReplayGuard & replay );

//! Bytes from the system's secure source
bool gIntegrityRandomBytes( uint8_t * out, size_t size );
std::string gIntegrityBase64Url( uint8_t const * data, size_t size );
bool gIntegrityFromBase64Url( std::string const & text, std::vector< uint8_t > & out );

//! Lowercase hex, for ids and logs
std::string gIntegrityHex( uint8_t const * data, size_t size );

#endif
