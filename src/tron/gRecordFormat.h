// The game record: one compact binary event stream per round. This file is the format only, with no game code:
// it encodes, decodes and frames events, so the tests, the fuzz run and the dump tool link it alone. The client's replay
// player (gReplay.h) reads it. The format is public; the program that writes records in a room is not part of this tree.
//
// An event is: type (u8), payload length (u16), payload. All numbers are little endian. A reader skips a type it does
// not know, so a newer or other writer stays readable. Every read checks its bounds. A decoder returns false for bad input and
// never trusts a length or a number: floats must be finite and inside the limits of Limits below.
//
// A record file is: file header, then blocks (raw length u32, stored length u32, CRC-32 u32, deflate data).
//
// Version 2 is the compact public form (WriteCompactFile): the same events with what a viewer does not need left out
// (clocks but the first one's time, text lines, pings), and the cycle states in columns of quantised deltas: time in ms, positions and distance in 1/256 unit, the position as the rest
// from where the previous direction and the distance gained put it, the distance as the rest from the previous speed over
// the time gained, direction in 1/16384, speed and rubber in 1/64, rubber malus and brake reservoir in 1/256. The blocks
// together hold: u8 layout 1, u8 has start, f32 start, varints: other events, cycle states, players; u16 player ids; each
// other event as varint (cycle states before it) and its frame; then the columns: varint slot, u8 flags (kind |
// (turn + 1) << 2 | braking << 4), and zigzag varints of time, turns, dx, dy, distance, x, y, speed, rubber, malus,
// reservoir. The reader gives the round's start back as one clock after the setup.

#ifndef ArmageTron_gRecordFormat_H
#define ArmageTron_gRecordFormat_H

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <vector>

namespace gRecord
{
enum { kVersion = 1, kVersionCompact = 2 };

//! Limits for all decoded data. Input outside them is bad input.
struct Limits
{
    enum
    {
        kMaxBlockRaw = 1 << 20,     //!< a block's raw size
        kMaxText = 4096,            //!< a string inside an event
        kMaxSettings = 60000,       //!< the settings text of one event
        kMaxCompact = 64 << 20,     //!< a compact stream, all its blocks together
        kMaxRaw = 256 << 20,        //!< a version 1 file's blocks together, inflated
        kMaxEvents = 4000000,       //!< the events of a file
    };
};

enum EventType
{
    Ev_Settings = 1,    //!< setting lines ("NAME value\n"), changes since the last one
    Ev_RoundBegin = 2,  //!< a new round: its serial, map and mode. Setup events follow up to Ev_SetupDone.
    Ev_Team = 3,        //!< a team's look and score
    Ev_Player = 4,      //!< a player's name, colour, team, score, ping
    Ev_PlayerGone = 5,  //!< a player left
    Ev_Spawn = 6,       //!< a new cycle, with its full state
    Ev_Cycle = 7,       //!< a cycle's state: a turn, a brake change or a sample
    Ev_Death = 8,       //!< a cycle died
    Ev_Zone = 9,        //!< a zone's state: what the clients get in a zone sync
    Ev_ZoneGone = 10,   //!< a zone was removed
    Ev_SetupDone = 11,  //!< the setup of this round is complete
    Ev_Clock = 12,      //!< the round's game time now, and the writer's clock
    Ev_RoundEnd = 13,   //!< the round ended
    // 14 to 16 are taken: a reader skips them as any type it does not know
    Ev_Text = 17,       //!< a public line for viewers (chat, console, centre). Live streams only, never in a file.
};

enum CycleKind
{
    Cycle_Sample = 0,
    Cycle_Turn = 1,
    Cycle_Brake = 2,
};

//! The full simulation state of a cycle at a game time. Exact floats: the reader gets the same bits as the writer.
//! In its event two reserved f32 follow brakeReservoir: written as -1, skipped when read.
struct CycleState
{
    uint16_t player = 0;    //!< the player's id (the room's net object id)
    uint8_t kind = 0;       //!< CycleKind
    int8_t turnDir = 0;     //!< Cycle_Turn: +1 or -1
    uint8_t braking = 0;
    uint16_t turns = 0;
    float t = 0;            //!< game time of this state
    float x = 0, y = 0;
    float dx = 0, dy = 0;
    float distance = 0;
    float speed = 0;
    float rubber = 0;
    float rubberMalus = 0;
    float brakeReservoir = 0;
    // Ev_Spawn only
    float spawnTime = 0;
    uint32_t life = 0;      //!< the room's serial of this cycle
};

struct RoundBegin
{
    uint32_t serial = 0;    //!< counts up over the room's life
    int32_t rounds = 0;     //!< the room's rounds counter in this match
    uint8_t singlePlayer = 0;
    int64_t unixTime = 0;
    std::string map;
};

struct Team
{
    uint16_t id = 0;
    uint8_t r = 0, g = 0, b = 0;
    int32_t score = 0;
    std::string name;
};

struct Player
{
    uint16_t id = 0;
    uint16_t team = 0;      //!< 0: no team
    uint8_t r = 0, g = 0, b = 0;
    int32_t score = 0;
    float ping = 0;
    std::string name;       //!< with colours
};

enum DeathCause
{
    Death_Other = 0,
    Death_Suicide = 1,
    Death_Frag = 2,
    Death_Teamkill = 3,
    Death_Zone = 4,
};

struct Death
{
    uint16_t player = 0;
    uint16_t killer = 0;    //!< 0: none or unknown
    uint8_t cause = 0;      //!< DeathCause
    float t = 0;
    float x = 0, y = 0;
    float distance = 0;
    std::string reason;     //!< the room's reason text
};

struct Zone
{
    uint16_t id = 0;
    float t = 0;
    float r = 0, g = 0, b = 0;
    float referenceTime = 0;
    float posOffset[2] = { 0, 0 }, posSlope[2] = { 0, 0 };
    float radiusOffset = 0, radiusSlope = 0;
    float rotationOffset = 0, rotationSlope = 0;
    float createTime = 0;
    std::string effect;     //!< its type name, for the clients
};

struct Clock
{
    float t = 0;            //!< the game time now
    double wall = 0;        //!< the room's own clock, seconds
};

struct RoundEnd
{
    float t = 0;
    uint16_t winnerTeam = 0;
};

enum TextKind
{
    Text_Console = 0,
    Text_Center = 1,
    Text_Chat = 2,      //!< a public chat line of a player: player and text
};

struct Text
{
    uint8_t kind = 0;
    uint16_t player = 0;    //!< Text_Chat: who said it
    float t = 0;
    std::string text;
};

//! One decoded event. Only the part named by type is filled.
struct Event
{
    int type = 0;
    std::string settings;
    RoundBegin round;
    Team team;
    Player player;
    uint16_t id = 0;        //!< Ev_PlayerGone, Ev_ZoneGone
    CycleState cycle;
    Death death;
    Zone zone;
    Clock clock;
    RoundEnd roundEnd;
    Text text;
    float t = 0;            //!< Ev_ZoneGone, Ev_PlayerGone, Ev_SetupDone: when
};

// *** encoding: appends one event to out; returns false if it does not fit in an event (nothing is appended)

bool Write( std::vector< uint8_t > & out, CycleState const & c, bool spawn = false );
bool WriteSettings( std::vector< uint8_t > & out, std::string const & lines );
bool Write( std::vector< uint8_t > & out, RoundBegin const & r );
bool Write( std::vector< uint8_t > & out, Team const & t );
bool Write( std::vector< uint8_t > & out, Player const & p );
bool WriteGone( std::vector< uint8_t > & out, int type, uint16_t id, float t );
bool WriteSetupDone( std::vector< uint8_t > & out, float t );
bool Write( std::vector< uint8_t > & out, Death const & d );
bool Write( std::vector< uint8_t > & out, Zone const & z );
bool Write( std::vector< uint8_t > & out, Clock const & c );
bool Write( std::vector< uint8_t > & out, RoundEnd const & e );
bool Write( std::vector< uint8_t > & out, Text const & t );

// *** decoding

//! Reads events from a byte range. The range stays with the caller.
class EventReader
{
public:
    EventReader( uint8_t const * data, size_t size ): data_( data ), size_( size ), pos_( 0 ), bad_( false ), skipped_( 0 ) {}

    //! Decodes the next event. False at the end of complete events, or for bad input (Bad() then says so).
    //! An incomplete last event is not bad: Consumed() stays before it.
    bool Next( Event & e );

    size_t Consumed() const { return pos_; }
    bool Bad() const { return bad_; }
    int Skipped() const { return skipped_; }    //!< events of unknown types

private:
    uint8_t const * data_;
    size_t size_, pos_;
    bool bad_;
    int skipped_;
};

//! Finds the event frames in a raw stream without decoding them; used by a writer.
//! Returns the size of the complete frame at data (0: incomplete), and its type.
size_t FrameAt( uint8_t const * data, size_t size, int & type );

// *** the file

enum { kFileHeaderSize = 8 };
void WriteFileHeader( std::vector< uint8_t > & out );
bool ReadFileHeader( uint8_t const * data, size_t size );   //!< false: not a record file of a version we read
int FileVersion( uint8_t const * data, size_t size );       //!< 1, 2 (compact) or 0: not a record file we read

//! The events as a compact record file (version 2), appended to out. False if an event cannot be written.
bool WriteCompactFile( std::vector< uint8_t > & out, std::vector< Event > const & events );

//! Compresses raw bytes into one block and appends it to out. raw must be at most kMaxBlockRaw. False: zlib failed.
bool WriteBlock( std::vector< uint8_t > & out, uint8_t const * raw, size_t size );

enum BlockResult { Block_Ok, Block_Incomplete, Block_Bad };

//! Reads one block at data. Ok: raw holds the data and consumed the block's whole size. Incomplete: a truncated file.
BlockResult ReadBlock( uint8_t const * data, size_t size, std::vector< uint8_t > & raw, size_t & consumed );

//! Decodes a whole file. Stops at the first bad or truncated place and says what it did.
struct FileResult
{
    bool headerOk = false;
    bool truncated = false;
    bool bad = false;
    bool tooLarge = false;  //!< with bad: more events or inflated bytes than Limits allows
    size_t blocks = 0;
};
FileResult ReadFile( uint8_t const * data, size_t size, std::vector< Event > & events );

//! The time an event is due; true if it has one. Others come in stream order.
bool EventTime( Event const & e, float & t );

//! The player whose cycle this event is about; -1 if none.
int CyclePlayer( Event const & e );

//! A player's events by time. The stream comes nearly in order: the room simulates a cycle lazily, so a state of one cycle can
//! come up to a lag after a later state of another. Events with no time of their own stay after what came before them. One
//! cycle stays in the order of the stream: the room turns back a cycle to the time of a late command, so its states may step
//! back in time, and the later state in the stream is the true one. The setup of a round keeps the stream's order, and a
//! round end stays last.
//!
//! The rule of a push: a timed event goes back from the end past each event that is due later, and stops after the first one
//! that is due at its time or before, a round's start, a setup's end, or an event of its own cycle. A push and a pop take
//! O(log n): the events are a tree in queue order that knows the earliest time in each part.
class EventQueue
{
public:
    struct Due
    {
        float at = 0;
        Event e;
    };

    EventQueue() = default;
    ~EventQueue() { Clear(); }
    EventQueue( EventQueue const & ) = delete;
    EventQueue & operator=( EventQueue const & ) = delete;

    void Push( Event && e );
    bool Empty() const { return !root_; }
    size_t Size() const;
    Due & Front();
    void Pop();
    void Clear();
    std::vector< Due > Items() const;   //!< a copy in queue order, for the tests

    //! Whether the front event is due at game time now. Once the round's end is due, all before it is due too: a turn
    //! comes at its client's time, which can be later than the room's clock when the round ends.
    bool FrontDue( float now ) const;

private:
    struct Node;
    Node * root_ = nullptr;
    Node * lastBarrier_ = nullptr;          //!< the last round start or setup end in the queue
    std::map< int, Node * > lastOf_;        //!< each cycle's last event in the queue
    uint32_t seed_ = 0x9E3779B9u;
    //! the round starts and ends in the queue, in order: the time of an end, +infinity for a start
    std::deque< float > bounds_;
    float lastDue_ = -1e9f;
    bool inSetup_ = false;

    Node * Leftmost() const;
};

//! The event as one line of text, for the dump tool.
std::string ToText( Event const & e );
}

#endif
