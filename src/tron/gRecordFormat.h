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
//
// Ev_Auths (18) pairs players with their public logins (auths, "name@forums"): u16 count, then per entry u16 player id
// and the auth as a string (u16 length, bytes; empty: the player has none known any more). A writer puts one table in
// the setup and then one event for each change. A reader keeps the last auth of each player; a player gone (Ev_PlayerGone)
// loses its auth. Only auths the server shows to everyone are written: never a hidden login, never a real name. A reader
// that does not know the type skips it as any other.
//
// Ev_View (19) is what a player's own client says of its camera: u16 player id, f32 game time (the client's,
// the time base of its turns), u8 kind (ViewKind), then by kind: a key: u8 key (ViewKey), u8 flags (1: down, 2: the time
// is the key event's own, else the frame's); a mode: u8 view mode (eCamMode); a setting: u8 setting (ViewSetting), f32
// value; a pose: f32 x, y, z of the eye, f32 yaw and pitch of the view (radians), f32 field of view (degrees). A kind a
// reader does not know keeps its kind only. A client sends all its camera settings (ViewSetting) with its first views,
// then each change: with the keys and modes, a replay rebuilds the player's view with the game's own camera. Poses
// come only when the room asks for them (CAMERA_REPORT_POSES), to check that rebuild. It never goes into a public
// file: the room puts it into the round's own view file (the compact form with the round's start and these events).
// Two more kinds come only when the room asks for them (CAMERA_REPORT_INPUT), and only into the full record: never into
// the view file (other players may see it) nor any compact file. An input: u8 action (ViewAction: a turn, brake or
// glance command), u8 flags (1: down, 2: the key event's own time, 4: taken: the cycle took a turn or brake; a glance is
// always taken), u8 slot (which of the action's bindings, 255: none, e.g. the page's aa.turn()), u8 device (ViewDevice),
// u8 trust (ViewTrust). A glance key keeps its key view (ViewKind_Key) as before; its input view comes beside it. A
// binding: u8 action, u8 slot, u8 slots (the action's bindings; 0: none, then slot 255), u8 device, u8 row, u8 col (a
// key's place, ViewRow; a button: row = its number, col 0). A client sends all its bindings with its first views of a
// life, then all again at each change.
//
// Ev_PingCharity (20) is a ping charity as the room has it: u8 of (0: a player's PING_CHARITY, as the
// player's client sends it; 1: the room's PING_CHARITY_SERVER), u16 player id (0 for the room's), f32 game time, i32
// the value (ms). A room writes a player's when it is first known and at each change, and the room's at each change.
// Like the pings, it is for the full record only: never in a public file nor a view file (the compact writer leaves it
// out).
//
// Ev_MapFile (21) is a part of the map file the writer's game loaded for the round (the bytes it parsed): u16 part (from 0),
// u16 parts, then the part's bytes as a string (u16 length, at most Limits::kMaxMapPart). A writer puts all parts in the
// setup, after Ev_RoundBegin and in order; the round's map is their bytes joined (JoinMapParts). A replay builds the
// arena from them, not from the path in Ev_RoundBegin: the map of a server's own repository may not be found later. A
// file without them (an older writer, or a map past Limits::kMaxMap) names the map by its path only.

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
        kMaxAuth = 255,             //!< an auth (Ev_Auths)
        kMaxMapPart = 60000,        //!< the bytes of one Ev_MapFile
        kMaxMap = 512 << 10,        //!< a map file in a record (Ev_MapFile parts together)
        kMaxMapParts = ( kMaxMap + kMaxMapPart - 1 ) / kMaxMapPart,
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
    Ev_Auths = 18,      //!< players' public auths, by player id (see above)
    Ev_View = 19,       //!< a player's own view: a camera key, mode, setting or pose (see above). Never public.
    Ev_PingCharity = 20,    //!< a player's PING_CHARITY or the room's PING_CHARITY_SERVER changed (see above). Never public.
    Ev_MapFile = 21,        //!< a part of the round's map file (see above)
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

//! a player's public auth (Ev_Auths)
struct Auth
{
    uint16_t player = 0;
    std::string auth;       //!< "name@authority"; empty: none known any more
};

enum ViewKind
{
    ViewKind_Key = 0,
    ViewKind_Mode = 1,
    ViewKind_Setting = 2,
    ViewKind_Pose = 3,
    ViewKind_Input = 4,     //!< a turn, brake or glance command: the full record only
    ViewKind_Binding = 5,   //!< the bindings of the turns, brakes and glances: the full record only
};

//! the camera's own kinds: these go into a round's view file; the others stay in the full record
inline bool CameraViewKind( int kind )
{
    return kind >= ViewKind_Key && kind <= ViewKind_Pose;
}

//! the commands of ViewKind_Input and ViewKind_Binding
enum ViewAction
{
    ViewAction_TurnLeft = 0,
    ViewAction_TurnRight = 1,
    ViewAction_Brake = 2,
    ViewAction_BrakeToggle = 3,
    ViewAction_GlanceForward = 4,   //!< the glances: 4 + their ViewKey
    ViewAction_GlanceBack = 5,
    ViewAction_GlanceRight = 6,
    ViewAction_GlanceLeft = 7,
    ViewAction_Count = 8,
};

enum ViewDevice
{
    ViewDevice_None = 0,        //!< no key: a call (the page's aa.turn()), or a command of the game itself
    ViewDevice_Keyboard = 1,
    ViewDevice_Mouse = 2,
    ViewDevice_Gamepad = 3,
    ViewDevice_Touch = 4,
    ViewDevice_Count = 5,
};

//! where the system says a key came from (desktop: rKeyOrigin.h; page: KeyboardEvent.isTrusted)
enum ViewTrust
{
    ViewTrust_Unknown = 0,
    ViewTrust_Hardware = 1,     //!< Windows: a keyboard device; the page: KeyboardEvent.isTrusted true
    ViewTrust_Injected = 2,     //!< Windows: SendInput; the page: KeyboardEvent.isTrusted false
    ViewTrust_Other = 3,        //!< the system, or the game's own page host
    ViewTrust_Count = 4,
};

//! the place of a bound key, from its physical position (scancode, KeyboardEvent.code); col 0 is the row's leftmost key
enum ViewRow
{
    ViewRow_Number = 0,         //!< ` 1 .. 0 - = Backspace
    ViewRow_Top = 1,            //!< Tab Q .. ] and the backslash key
    ViewRow_Home = 2,           //!< CapsLock A .. ' (ISO #) Enter
    ViewRow_Bottom = 3,         //!< LShift (the ISO backslash key) Z .. / RShift: Z is col 2 on every board
    ViewRow_Space = 4,          //!< LCtrl LGui LAlt Space RAlt RGui Menu RCtrl
    ViewRow_Function = 5,       //!< Esc F1 .. F12
    ViewRow_Navigation = 6,     //!< PrintScreen ScrollLock Pause Insert Home PageUp Delete End PageDown
    ViewRow_Arrows = 7,         //!< Left Up Down Right
    ViewRow_Numpad = 8,         //!< in USB order: NumLock / * - + Enter 1 .. 9 0 . (then = as 17)
    ViewRow_Count = 9,
    ViewRow_Unknown = 255,      //!< a key with no place here (col 255 too)
};

uint8_t const kNoSlot = 255;    //!< ViewKind_Input: no binding behind it; ViewKind_Binding: the action has none

//! the keys of the camera; the four glances in the order of eCamera's glance keys
enum ViewKey
{
    ViewKey_GlanceForward = 0,
    ViewKey_GlanceBack = 1,
    ViewKey_GlanceRight = 2,
    ViewKey_GlanceLeft = 3,
    ViewKey_SwitchView = 4,
    ViewKey_ZoomIn = 5,
    ViewKey_ZoomOut = 6,
    ViewKey_LookLeft = 7,
    ViewKey_LookRight = 8,
    ViewKey_LookUp = 9,
    ViewKey_LookDown = 10,
    ViewKey_MoveLeft = 11,
    ViewKey_MoveRight = 12,
    ViewKey_MoveForward = 13,
    ViewKey_MoveBack = 14,
    ViewKey_MoveUp = 15,
    ViewKey_MoveDown = 16,
    ViewKey_Count = 17,
};

//! the camera settings a view event can name
enum ViewSetting
{
    ViewSetting_Fov = 0,            //!< the player's field of view setting
    ViewSetting_CustomBack = 1,     //!< CAMERA_CUSTOM_BACK
    ViewSetting_CustomRise = 2,     //!< CAMERA_CUSTOM_RISE
    ViewSetting_CustomPitch = 3,    //!< CAMERA_CUSTOM_PITCH
    ViewSetting_GlanceMode = 4,     //!< CAMERA_GLANCE_MODE (-1: this game's glance, 0 and up: the glance of 0.4)
    ViewSetting_CustomBackSpeed = 5,        //!< CAMERA_CUSTOM_BACK_FROMSPEED
    ViewSetting_CustomRiseSpeed = 6,        //!< CAMERA_CUSTOM_RISE_FROMSPEED
    ViewSetting_CustomZoom = 7,             //!< CAMERA_CUSTOM_ZOOM
    ViewSetting_CustomTurnSpeed = 8,        //!< CAMERA_CUSTOM_TURN_SPEED
    ViewSetting_CustomTurnSpeed180 = 9,     //!< CAMERA_CUSTOM_TURN_SPEED_180
    ViewSetting_GlanceBack = 10,            //!< CAMERA_GLANCE_BACK
    ViewSetting_GlanceRise = 11,            //!< CAMERA_GLANCE_RISE
    ViewSetting_GlanceBackSpeed = 12,       //!< CAMERA_GLANCE_BACK_FROMSPEED
    ViewSetting_GlanceRiseSpeed = 13,       //!< CAMERA_GLANCE_RISE_FROMSPEED
    ViewSetting_GlancePitch = 14,           //!< CAMERA_GLANCE_PITCH
    ViewSetting_InTurnSpeed = 15,           //!< CAMERA_IN_TURN_SPEED
    ViewSetting_GlanceSpeed = 16,           //!< CAMERA_GLANCE_ANGULAR_VELOCITY
    ViewSetting_GlanceSpeedBonus = 17,      //!< CAMERA_GLANCE_ANGULAR_VELOCITY_BONUS
    ViewSetting_GlanceReturn = 18,          //!< CAMERA_GLANCE_RETURN (0 or 1)
    ViewSetting_GlanceReturnStop = 19,      //!< CAMERA_GLANCE_RETURN_STOP
    ViewSetting_GlanceReturnStopSmart = 20, //!< CAMERA_GLANCE_RETURN_STOP_SMART
    ViewSetting_GlanceStacking = 21,        //!< CAMERA_GLANCE_STACKING (0 or 1)
    ViewSetting_GlanceTakeover = 22,        //!< CAMERA_GLANCE_TAKEOVER (0 or 1)
    ViewSetting_GlanceSnap = 23,            //!< CAMERA_GLANCE_SNAP (0 or 1)
    ViewSetting_GlanceForwardSnap = 24,     //!< CAMERA_GLANCE_FORWARD_SNAP (0 or 1)
    ViewSetting_GlanceHold = 25,            //!< CAMERA_GLANCE_HOLD (0 or 1)
    ViewSetting_FollowModelTurn = 26,       //!< CAMERA_FOLLOW_MODEL_TURN (0 or 1)
    ViewSetting_StartCamera = 27,           //!< the player's start camera (eCamMode)
    ViewSetting_SmartGlanceBack = 28,       //!< CAMERA_SMART_GLANCING_BACK
    ViewSetting_SmartGlanceHeight = 29,     //!< CAMERA_SMART_GLANCING_HEIGHT
    ViewSetting_PredictObjects = 30,       //!< PREDICT_OBJECTS: how the client drew the other cycles (0 or 1)
    ViewSetting_LagOMeter = 31,            //!< LAG_O_METER (0 or 1)
    ViewSetting_Count = 32,
};

//! a ping charity of a player or of the room (Ev_PingCharity)
struct PingCharity
{
    uint8_t of = 0;         //!< 0: a player's PING_CHARITY, 1: the room's PING_CHARITY_SERVER
    uint16_t player = 0;    //!< of 0: the player; else 0
    float t = 0;
    int32_t value = 0;      //!< ms
};

//! a part of the round's map file (Ev_MapFile)
struct MapPart
{
    uint16_t part = 0;      //!< from 0
    uint16_t parts = 0;     //!< all parts of the file
    std::string bytes;
};

//! The map file's bytes as Ev_MapFile parts, in order. None if it is empty or larger than Limits::kMaxMap.
std::vector< MapPart > SplitMap( std::string const & bytes );
//! The map file from its parts (any order). False unless each part of one count is there once and the bytes fit
//! Limits::kMaxMap.
bool JoinMapParts( std::vector< MapPart > const & parts, std::string & bytes );

//! one thing a player's own camera did (Ev_View). Only the part named by kind is used.
struct View
{
    uint16_t player = 0;
    float t = 0;            //!< the client's game time
    uint8_t kind = 0;       //!< ViewKind
    uint8_t key = 0;        //!< ViewKind_Key: ViewKey
    uint8_t down = 0;       //!< ViewKind_Key, ViewKind_Input: 1 down, 0 up
    uint8_t eventClock = 0; //!< ViewKind_Key, ViewKind_Input: 1 if t is the key event's own time, 0 if the frame's
    uint8_t mode = 0;       //!< ViewKind_Mode: the view mode now (eCamMode)
    uint8_t setting = 0;    //!< ViewKind_Setting: ViewSetting
    float value = 0;        //!< ViewKind_Setting: the setting's value now
    float x = 0, y = 0, z = 0;  //!< ViewKind_Pose: the eye
    float yaw = 0, pitch = 0;   //!< ViewKind_Pose: where it looks, radians (yaw from the x axis, pitch up from the floor)
    float fov = 0;              //!< ViewKind_Pose: degrees
    uint8_t action = 0;     //!< ViewKind_Input, ViewKind_Binding: ViewAction
    uint8_t slot = 0;       //!< ViewKind_Input, ViewKind_Binding: which of the action's bindings (in keymap order); kNoSlot: none
    uint8_t slots = 0;      //!< ViewKind_Binding: how many bindings the action has
    uint8_t device = 0;     //!< ViewKind_Input, ViewKind_Binding: ViewDevice
    uint8_t trust = 0;      //!< ViewKind_Input: ViewTrust
    uint8_t taken = 0;      //!< ViewKind_Input: 1 if the cycle took the command (a glance: always 1)
    uint8_t row = 0, col = 0;   //!< ViewKind_Binding: a key's place (ViewRow); a button: row = its number, col 0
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
    View view;              //!< Ev_View
    PingCharity pingCharity;    //!< Ev_PingCharity
    MapPart mapPart;            //!< Ev_MapFile
    std::vector< Auth > auths;  //!< Ev_Auths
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
bool Write( std::vector< uint8_t > & out, View const & v );
bool Write( std::vector< uint8_t > & out, PingCharity const & p );
bool Write( std::vector< uint8_t > & out, MapPart const & m );
bool WriteAuths( std::vector< uint8_t > & out, std::vector< Auth > const & auths );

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
