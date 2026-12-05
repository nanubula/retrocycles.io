// Unit tests of the client's own recording's round builder (tron/gRecordLocalRound): from syncs and wall starts to the
// states of a game record, read back with the replay's round reader; and of its reading of the server's text
// (tron/gRecordLocalText). No game code: `record_local_test` exits 0 when all pass.

#include "../tron/gRecordLocalRound.h"
#include "../tron/gRecordLocalText.h"
#include "../tron/gReplayRound.h"

#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

using namespace gRecord;
using namespace gRecordLocal;

static int checks = 0, failures = 0;

#define CHECK( x ) \
    do { \
        ++checks; \
        if ( !( x ) ) \
        { \
            ++failures; \
            std::printf( "FAILED line %d: %s\n", __LINE__, #x ); \
        } \
    } while ( 0 )

static bool Near( float a, float b, float e = 1e-3f )
{
    return std::fabs( a - b ) <= e;
}

static Sync MakeSync( float t, float x, float y, float dx, float dy, float distance, uint16_t turns, Vec lastTurn, bool alive = true )
{
    Sync s;
    s.t = t;
    s.pos = Vec( x, y );
    s.dir = Vec( dx, dy );
    s.speed = 10;
    s.distance = distance;
    s.rubber = .5f;
    s.malus = 0;
    s.reservoir = 1;
    s.turns = turns;
    s.lastTurn = lastTurn;
    s.alive = alive;
    return s;
}

static RoundBuilder MakeRound( BuildStats & stats, std::vector< uint8_t > & file, bool & ok, std::string & why )
{
    RoundBuilder r( 7, 1763500000 );
    Team gold;
    gold.id = 3;
    gold.name = "Team gold";
    gold.r = 15;
    gold.g = 15;
    r.Team( -2, gold );
    Player a;
    a.id = 11;
    a.team = 3;
    a.name = "alpha";
    a.ping = .2f;   // never written
    r.Player( -2, a );
    Player b = a;
    b.id = 12;
    b.name = "bravo";
    r.Player( -2, b );

    // alpha: spawns at the origin going east, turns north at (10, 0): the server's wall gives the corner
    int const la = r.NewLife( 11 );
    r.LifeSync( la, MakeSync( -1, 0, 0, 1, 0, 0, 0, Vec( 0, 0 ) ) );
    WallStart first;
    first.t = -1;
    first.dir = Vec( 1, 0 );
    r.LifeWall( la, first );
    // bravo: spawns at (0, 50) going west, turns south at (-5, 50): only its syncs say so
    int const lb = r.NewLife( 12 );
    r.LifeSync( lb, MakeSync( -1, 0, 50, -1, 0, 0, 0, Vec( 0, 50 ) ) );

    r.SetInfo( "Anonymous/polygon/regular/square-1.0.1.aamap.xml", "CYCLE_SPEED 10\n" );
    r.SetupDone( -1 );

    // the setup's players again, unchanged: nothing new written
    r.Player( 0, a );
    r.LifeSync( la, MakeSync( .5f, 5, 0, 1, 0, 5, 0, Vec( 0, 0 ) ) );
    WallStart corner;
    corner.t = 1;
    corner.pos = Vec( 10, 0 );
    corner.dir = Vec( 0, 1 );
    corner.distance = 10;
    r.LifeWall( la, corner );
    // the server's state from before it put the turn in (a late command): past the corner on the old line, dropped
    r.LifeSync( la, MakeSync( 1.1f, 11, 0, 1, 0, 11, 0, Vec( 0, 0 ) ) );
    r.LifeSync( la, MakeSync( 1.2f, 10, 2, 0, 1, 12, 1, Vec( 10, 0 ) ) );
    // a late message from before the last one: dropped
    r.LifeSync( la, MakeSync( .8f, 8, 0, 1, 0, 8, 0, Vec( 0, 0 ) ) );
    r.LifeSync( la, MakeSync( 2, 10, 10, 0, 1, 20, 1, Vec( 10, 0 ) ) );

    r.LifeSync( lb, MakeSync( 0, -1, 50, -1, 0, 1, 0, Vec( 0, 50 ) ) );
    r.LifeSync( lb, MakeSync( 1, -5, 45, 0, -1, 10, 1, Vec( -5, 50 ) ) );
    // bravo crashes
    r.LifeSync( lb, MakeSync( 1.5f, -5, 40, 0, -1, 15, 1, Vec( -5, 50 ), false ) );
    // a score for alpha
    a.score = 3;
    r.Player( 1.5f, a );

    // the world after its setup: a zone
    Zone z;
    z.id = 40;
    z.t = .7f;
    z.r = 1;
    z.radiusOffset = 5;
    z.effect = "death";
    r.Zone( z );
    r.Zone( z );    // unchanged: once

    // what the server's text said: bravo killed by alpha, a line 0.4 s after the death sync; a line about alpha, who
    // did not die, goes nowhere
    r.Credit( 1.9f, 12, 11, Death_Frag );
    r.Credit( 1.6f, 11, 12, Death_Frag );
    ok = r.Finish( 2.5f, 3, file, why, 0, 0, &stats );
    return r;
}

static void Build()
{
    BuildStats stats;
    std::vector< uint8_t > file;
    bool ok = false;
    std::string why;
    RoundBuilder r = MakeRound( stats, file, ok, why );
    CHECK( ok );
    if ( !ok )
        std::printf( "why: %s\n", why.c_str() );
    CHECK( stats.lives == 2 );
    CHECK( stats.cornersFromWalls == 1 );
    CHECK( stats.cornersFromSyncs == 1 );
    CHECK( stats.lostCorners == 0 );
    CHECK( stats.deaths == 1 );
    CHECK( stats.credited == 1 );
    CHECK( FileVersion( file.data(), file.size() ) == kVersionCompact );

    // the stream: settings, round begin, team, players, spawns, setup done, then by time
    std::vector< Event > const & ev = r.Events();
    CHECK( ev.size() > 6 );
    CHECK( ev[0].type == Ev_Settings );
    CHECK( ev[1].type == Ev_RoundBegin && ev[1].round.serial == 7 );
    CHECK( ev[2].type == Ev_Team );
    CHECK( ev[3].type == Ev_Player && ev[4].type == Ev_Player );
    CHECK( ev[5].type == Ev_Spawn && ev[6].type == Ev_Spawn );
    CHECK( ev[7].type == Ev_SetupDone );
    CHECK( ev.back().type == Ev_RoundEnd && ev.back().roundEnd.winnerTeam == 3 );
    int players = 0, zones = 0;
    float last = -1e9f;
    bool inOrder = true;
    for ( size_t i = 8; i < ev.size(); ++i )
    {
        float t = 0;
        if ( EventTime( ev[i], t ) )
        {
            if ( t < last )
                inOrder = false;
            last = t;
        }
        players += ev[i].type == Ev_Player;
        zones += ev[i].type == Ev_Zone;
    }
    CHECK( inOrder );
    CHECK( players == 1 );  // the score change only
    CHECK( zones == 1 );

    // alpha's states: sample at 5, the wall's corner at (10, 0), samples on north; never the late one
    std::vector< CycleState > alpha, bravo;
    Death death;
    for ( Event const & e : ev )
    {
        if ( e.type == Ev_Cycle && e.cycle.player == 11 )
            alpha.push_back( e.cycle );
        if ( e.type == Ev_Cycle && e.cycle.player == 12 )
            bravo.push_back( e.cycle );
        if ( e.type == Ev_Death )
            death = e.death;
    }
    CHECK( alpha.size() == 4 );
    if ( alpha.size() == 4 )
    {
        CHECK( alpha[0].kind == Cycle_Sample && Near( alpha[0].x, 5 ) );
        CHECK( alpha[1].kind == Cycle_Turn && Near( alpha[1].x, 10 ) && Near( alpha[1].y, 0 ) && Near( alpha[1].t, 1 ) );
        // east to north is anticlockwise: -1 (eAxis' windings go clockwise)
        CHECK( alpha[1].turnDir == -1 && Near( alpha[1].dy, 1 ) && alpha[1].turns == 1 );
        CHECK( Near( alpha[2].distance, 12 ) && Near( alpha[3].distance, 20 ) );
    }
    // bravo's corner from its sync: (-5, 50) at distance 5, half way in time between the syncs at distance 1 and 10
    CHECK( bravo.size() == 3 );
    if ( bravo.size() == 3 )
    {
        CHECK( bravo[1].kind == Cycle_Turn && Near( bravo[1].x, -5 ) && Near( bravo[1].y, 50 ) && Near( bravo[1].distance, 5 ) );
        CHECK( Near( bravo[1].t, 4.f / 9.f ) );
        // west to south is anticlockwise too
        CHECK( bravo[1].turnDir == -1 );
    }
    CHECK( death.player == 12 && Near( death.t, 1.5f ) && Near( death.y, 40 ) && death.killer == 11 && death.cause == Death_Frag );

    // the file reads back with the replay's own checks
    gReplay::Round round;
    std::string error;
    CHECK( gReplay::ReadRound( file.data(), file.size(), round, error ) );
    CHECK( round.ended && !round.partial );
    CHECK( round.players == 2 );
    CHECK( Near( round.start, -1 ) && Near( round.end, 2.5f ) );
    CHECK( round.begin.map == "Anonymous/polygon/regular/square-1.0.1.aamap.xml" );
    CHECK( round.settings == "CYCLE_SPEED 10\n" );
    bool pingless = true;
    for ( Event const & e : round.events )
        if ( e.type == Ev_Player && e.player.ping != 0 )
            pingless = false;
    CHECK( pingless );
}

static void Refusals()
{
    // a round with no setup is not written
    RoundBuilder r( 1, 0 );
    int const l = r.NewLife( 1 );
    r.LifeSync( l, MakeSync( 0, 0, 0, 1, 0, 0, 0, Vec() ) );
    std::vector< uint8_t > file;
    std::string why;
    CHECK( !r.Finish( 1, 0, file, why ) );
    CHECK( file.empty() && !why.empty() );

    // numbers that are not numbers are left out
    RoundBuilder n( 2, 0 );
    int const m = n.NewLife( 1 );
    n.LifeSync( m, MakeSync( 0, 0, 0, 1, 0, 0, 0, Vec() ) );
    n.LifeSync( m, MakeSync( NAN, 0, 0, 1, 0, 0, 0, Vec() ) );
    n.SetupDone( 0 );
    CHECK( n.Finish( 1, 0, file, why ) );

    // a round that never ends is dropped once it is past its limit
    RoundBuilder big( 3, 0 );
    int const b = big.NewLife( 1 );
    for ( size_t i = 0; i <= RoundLimits::kMaxItems && big.Ok(); ++i )
        big.LifeSync( b, MakeSync( float( i ), float( i ), 0, 1, 0, float( i ), 0, Vec() ) );
    CHECK( !big.Ok() );
}

// the stock lines as the bundled language files have them (Latin-1 bytes as in deutsch.txt)
static char const * const s_english =
    "# a comment\n"
    "include english_base_notranslate.txt\n"
    "gamestate_winner_winner\t\tWinner: \n"
    "player_admin_kill\t\t\t\\1 0xRESETTwas smitten by an administrator.\\n\n"
    "player_kill_collapse        \\1 was eradicated by its collapsing zone.\\n\n"
    "player_lose_suicide\t\t\\1 committed suicide and lost \\2 points.\\n\n"
    "player_free_suicide\t\t\\1 committed suicide.\\n\n"
    "player_win_frag\t\t\t\\1 core dumped \\3 for \\2 points.\\n\n"
    "player_free_frag\t\t\\1 core dumped \\2.\\n\n"
    "player_teamkill\t\t\t\\1 core dumped teammate \\2! Boo! No points for that!\\n\n"
    "player_win_survivor\t\t\\1 was awarded \\2 points for being last active team.\\n\n"
    "player_win_frag_ai\t\t\\1 got \\2 points for core dumping an AI player.\\n\n";
static char const * const s_german =
    "language                      Deutsch\n"
    "gamestate_winner_winner       Sieger: \n"
    "player_lose_suicide           \\1 verliert \\2 Punkte wegen Selbstmord.\\n\n"
    "player_win_frag               \\1 liess \\3 f\xfcr \\2 Punkte in die Falle laufen.\\n\n"
    "player_free_frag              \\1 liess \\2 in die Falle laufen.\\n\n"
    "player_teamkill               \\1 hat den Teampartner \\2 beseitigt! Buh! Daf\xfcr gibt es keinen einzigen Punkt!\\n\n"
    "player_win_survivor           \\1 erh\xe4lt als letztes aktives Team \\2 Punkte.\\n\n";

static void ServerLines()
{
    TextMatcher m;
    m.AddLanguage( s_english );
    m.AddLanguage( s_german );
    CHECK( m.Templates() == 15 );
    CHECK( StripColors( "0xff0000Red0xRESETT Cat0xffffff" ) == "Red Cat" );

    std::vector< std::string > const players = { "Red Cat", "Bob", "core dumped", "Gr\xfcn Zwei", "Bob the Second" };
    std::vector< std::string > const teams = { "Team blue", "Team gold" };
    TextFacts f;

    // English, names with spaces and colours as the server writes them
    CHECK( m.Match( "0xff0000Red Cat0xffffff core dumped 0x00ff00Bob0xffffff for 3 points.\n", players, teams, f ) );
    CHECK( f.kind == TextFacts::Kind_Frag && f.killer == "Red Cat" && f.victim == "Bob" );
    CHECK( m.Match( "Bob0xffffff core dumped Red Cat0xffffff.", players, teams, f ) );
    CHECK( f.kind == TextFacts::Kind_Frag && f.killer == "Bob" && f.victim == "Red Cat" );
    CHECK( m.Match( "Bob core dumped teammate Bob the Second! Boo! No points for that!", players, teams, f ) );
    CHECK( f.kind == TextFacts::Kind_Teamkill && f.killer == "Bob" && f.victim == "Bob the Second" );
    CHECK( m.Match( "Red Cat0xRESETT committed suicide and lost 4 points.", players, teams, f ) );
    CHECK( f.kind == TextFacts::Kind_Suicide && f.victim == "Red Cat" && f.killer.empty() );
    CHECK( m.Match( "Bob was eradicated by its collapsing zone.", players, teams, f ) && f.kind == TextFacts::Kind_Zone );
    CHECK( m.Match( "Bob 0xRESETTwas smitten by an administrator.", players, teams, f ) && f.kind == TextFacts::Kind_Other );
    // a name that is itself the words of a template: only the reading with known names counts
    CHECK( m.Match( "core dumped core dumped Bob.", players, teams, f ) && f.killer == "core dumped" && f.victim == "Bob" );
    // the winner: a team, or the player of a one-player team; and the centre line
    CHECK( m.Match( "0x4488ffTeam blue0xffffff was awarded 10 points for being last active team.", players, teams, f ) );
    CHECK( f.kind == TextFacts::Kind_Winner && f.winner == "Team blue" );
    CHECK( m.Match( "Winner: Team gold", players, teams, f ) && f.kind == TextFacts::Kind_Winner && f.winner == "Team gold" );
    CHECK( m.Match( "Red Cat was awarded 10 points for being last active team.", players, teams, f ) && f.winner == "Red Cat" );

    // German, a name with a Latin-1 letter
    CHECK( m.Match( "Gr\xfcn Zwei liess Bob f\xfcr 3 Punkte in die Falle laufen.", players, teams, f ) );
    CHECK( f.kind == TextFacts::Kind_Frag && f.killer == "Gr\xfcn Zwei" && f.victim == "Bob" );
    CHECK( m.Match( "Bob liess Red Cat in die Falle laufen.", players, teams, f ) && f.killer == "Bob" && f.victim == "Red Cat" );
    CHECK( m.Match( "Bob hat den Teampartner Gr\xfcn Zwei beseitigt! Buh! Daf\xfcr gibt es keinen einzigen Punkt!", players, teams, f ) );
    CHECK( f.kind == TextFacts::Kind_Teamkill && f.victim == "Gr\xfcn Zwei" );
    CHECK( m.Match( "Bob verliert 4 Punkte wegen Selbstmord.", players, teams, f ) && f.kind == TextFacts::Kind_Suicide );
    CHECK( m.Match( "Team gold erh\xe4lt als letztes aktives Team 10 Punkte.", players, teams, f ) && f.winner == "Team gold" );
    CHECK( m.Match( "Sieger: Team blue", players, teams, f ) && f.winner == "Team blue" );

    // nothing: unknown names, custom server lines, the AI line, a points field that is no number
    CHECK( !m.Match( "Somebody core dumped Bob.", players, teams, f ) );
    CHECK( !m.Match( "Bob core dumped Nobody for 3 points.", players, teams, f ) );
    CHECK( !m.Match( "0xff8800Bob 0xffffffpwned Red Cat!", players, teams, f ) );
    CHECK( !m.Match( "Bob got 3 points for core dumping an AI player.", players, teams, f ) );
    CHECK( !m.Match( "Red Cat committed suicide and lost many points.", players, teams, f ) );
    CHECK( !m.Match( "Winner: AI", players, teams, f ) );

    // two names that both read: "A B core dumped C." with players "A" "B core dumped C"... conflicting readings give nothing
    std::vector< std::string > const tricky = { "A", "B core dumped C", "A core dumped B", "C" };
    CHECK( !m.Match( "A core dumped B core dumped C.", tricky, teams, f ) );
}

// the settings the recording writes: the arena's size and speed as the client knows them, never a secret
static void Settings()
{
    CHECK( SettingAllowed( "REAL_ARENA_SIZE_FACTOR" ) );
    CHECK( SettingAllowed( "REAL_CYCLE_SPEED_FACTOR" ) );
    CHECK( SettingAllowed( "MAP_FILE" ) );
    CHECK( SettingAllowed( "CYCLE_SPEED" ) );
    CHECK( SettingAllowed( "ARENA_AXES" ) );
    CHECK( !SettingAllowed( "CYCLE_PASSWORD" ) );
    CHECK( !SettingAllowed( "MAP_URI" ) );
    CHECK( !SettingAllowed( "SERVER_NAME" ) );
    CHECK( !SettingAllowed( "RESOURCE_REPOSITORY_SERVER" ) );
    CHECK( !SettingAllowed( "TEXTURE_FLOOR" ) );
}

// a cycle that is gone leaves no life behind: a new cycle at its address (the allocator gives it again) is a new life,
// not the old one's syncs or another player's path
static void Lives()
{
    LifeIndex index;
    int cycleA = 0, cycleB = 0;
    CHECK( index.Find( &cycleA ) == -1 );
    index.Add( &cycleA, 0 );
    index.Add( &cycleB, 1 );
    CHECK( index.Find( &cycleA ) == 0 && index.Find( &cycleB ) == 1 );
    index.Gone( &cycleA );
    CHECK( index.Find( &cycleA ) == -1 && index.Find( &cycleB ) == 1 && index.Size() == 1 );
    // the address again, for another player's cycle: its own life
    RoundBuilder r( 1, 1763500000 );
    Player a;
    a.id = 11;
    a.name = "alpha";
    r.Player( -2, a );
    Player b = a;
    b.id = 12;
    b.name = "bravo";
    r.Player( -2, b );
    int const first = r.NewLife( 11 );
    index.Add( &cycleA, first );
    index.Gone( &cycleA );
    CHECK( index.Find( &cycleA ) == -1 );
    int const second = r.NewLife( 12 );
    index.Add( &cycleA, second );
    CHECK( second != first && index.Find( &cycleA ) == second );
    index.Gone( &cycleA );
    index.Gone( &cycleA );  // twice: nothing
    index.Clear();
    CHECK( index.Size() == 0 && index.Find( &cycleB ) == -1 );
}

// a player's name goes into the record with its colours (gRecord::Player::name), as a room's record has it, and comes
// back from the replay's reader the same
static void ColouredNames()
{
    RoundBuilder r( 3, 1763500000 );
    Player a;
    a.id = 21;
    a.r = 15;
    a.g = 8;
    a.name = "0xff8000Vexa0xffffff!";
    r.Player( -2, a );
    int const life = r.NewLife( 21 );
    r.LifeSync( life, MakeSync( -1, 0, 0, 1, 0, 0, 0, Vec( 0, 0 ) ) );
    r.SetInfo( "Anonymous/polygon/regular/square-1.0.1.aamap.xml", "CYCLE_SPEED 10\n" );
    r.SetupDone( -1 );
    r.LifeSync( life, MakeSync( 1, 10, 0, 1, 0, 10, 0, Vec( 0, 0 ) ) );
    std::vector< uint8_t > file;
    std::string why;
    CHECK( r.Finish( 2, 0, file, why ) );
    gReplay::Round round;
    std::string error;
    CHECK( gReplay::ReadRound( file.data(), file.size(), round, error ) );
    int named = 0;
    for ( Event const & e : round.events )
        if ( e.type == Ev_Player && e.player.id == 21 )
            named += e.player.name == "0xff8000Vexa0xffffff!";
    CHECK( named == 1 );
}

// a round joined in its middle: a cycle that rode before has its trail from its walls, and the round starts at the join;
// the file of a round that goes on leaves the builder as it was
static void Joined()
{
    RoundBuilder r( 9, 1763500000 );
    Player a;
    a.id = 11;
    a.name = "alpha";
    r.Player( 30, a );
    int const la = r.NewLife( 11, true );
    // walls: a piece that does not reach the next one (left out), then (0, 0) east, (40, 0) north, with a wall on it that
    // only goes on (no turn)
    WallStart w;
    w.t = 10;
    w.pos = Vec( -100, -100 );
    w.dir = Vec( 1, 0 );
    w.distance = 50;
    r.LifeWall( la, w );
    w.t = 20;
    w.pos = Vec( 0, 0 );
    w.distance = 100;
    r.LifeWall( la, w );
    w.t = 24;
    w.pos = Vec( 40, 0 );
    w.dir = Vec( 0, 1 );
    w.distance = 140;
    r.LifeWall( la, w );
    w.t = 26;
    w.pos = Vec( 40, 20 );
    w.dir = Vec( 0, 1 );
    w.distance = 160;
    r.LifeWall( la, w );
    r.LifeSync( la, MakeSync( 30, 40, 60, 0, 1, 200, 7, Vec( 40, 0 ) ) );
    r.SetupDone( 30.5f, true );
    // its walls go on, and a late wall from before the first sync comes after it
    w.t = 31;
    w.pos = Vec( 40, 70 );
    w.dir = Vec( -1, 0 );
    w.distance = 210;
    r.LifeWall( la, w );
    r.LifeSync( la, MakeSync( 32, 30, 70, -1, 0, 220, 8, Vec( 40, 70 ) ) );

    std::vector< uint8_t > file, again;
    std::string why;
    BuildStats stats;
    CHECK( r.Finish( 33, 0, file, why, 0, 0, &stats ) );
    CHECK( stats.lostCorners == 0 && stats.corners == 2 );
    gReplay::Round round;
    std::string error;
    CHECK( gReplay::ReadRound( file.data(), file.size(), round, error ) );
    CHECK( Near( round.start, 30.5f ) && Near( round.end, 33 ) && round.ended );
    bool setup = true;
    std::vector< CycleState > states;
    for ( Event const & e : round.events )
    {
        if ( e.type == Ev_SetupDone )
            setup = false;
        if ( e.type == Ev_Spawn )
        {
            CHECK( setup );
            CHECK( Near( e.cycle.x, 0 ) && Near( e.cycle.y, 0 ) && Near( e.cycle.t, 20 ) && Near( e.cycle.distance, 100 ) );
            CHECK( e.cycle.turns == 6 );
        }
        if ( e.type == Ev_Cycle )
            states.push_back( e.cycle );
    }
    CHECK( states.size() == 4 );
    if ( states.size() == 4 )
    {
        CHECK( states[0].kind == Cycle_Turn && Near( states[0].x, 40 ) && Near( states[0].y, 0 ) && Near( states[0].t, 24 ) && states[0].turns == 7 );
        CHECK( states[1].kind == Cycle_Sample && Near( states[1].distance, 200 ) && states[1].turns == 7 );
        CHECK( states[2].kind == Cycle_Turn && Near( states[2].y, 70 ) && states[2].turns == 8 );
        CHECK( states[3].kind == Cycle_Sample && Near( states[3].distance, 220 ) );
    }
    // the same once more, then with what came after it
    CHECK( r.Finish( 33, 0, again, why ) && again == file );
    r.LifeSync( la, MakeSync( 34, 10, 70, -1, 0, 240, 8, Vec( 40, 70 ), false ) );
    r.Credit( 34, 11, 0, Death_Suicide );
    CHECK( r.Finish( 35, 0, again, why, 0, 0, &stats ) && stats.credited == 1 );
    CHECK( r.Finish( 35, 0, file, why, 0, 0, &stats ) && stats.credited == 1 && file == again );

    // a cycle without walls before its first sync starts there; a life that is dropped is not written
    RoundBuilder n( 10, 0 );
    n.Player( 0, a );
    int const lost = n.NewLife( 11, true );
    n.LifeSync( lost, MakeSync( 1, 0, 0, 1, 0, 0, 0, Vec() ) );
    n.DropLife( lost );
    int const bare = n.NewLife( 11, true );
    n.LifeSync( bare, MakeSync( 5, 50, 0, 1, 0, 80, 2, Vec( 30, 0 ) ) );
    n.SetupDone( 5, true );
    CHECK( n.Finish( 8, 0, file, why, 0, 0, &stats ) && stats.lives == 1 );
}

// the players' auths: one table in the setup, then only what changed; and the server's login lines
static void AuthTable()
{
    RoundBuilder r( 5, 1763500000 );
    Player a;
    a.id = 11;
    a.name = "alpha";
    r.Player( -2, a );
    Player b = a;
    b.id = 12;
    b.name = "bravo";
    r.Player( -2, b );
    std::map< uint16_t, std::string > auths;
    auths[ 11 ] = "alpha@forums";
    r.Auths( -2, auths );
    auths[ 12 ] = "bravo@forums";
    auths[ 13 ] = "";                                       // left out
    auths[ 14 ] = std::string( Limits::kMaxAuth + 1, 'x' ); // left out
    r.Auths( -1.5f, auths );
    int const la = r.NewLife( 11 );
    r.LifeSync( la, MakeSync( -1, 0, 0, 1, 0, 0, 0, Vec() ) );
    r.SetupDone( -1 );
    r.Auths( 0, auths );                                    // unchanged: nothing
    r.LifeSync( la, MakeSync( 1, 10, 0, 1, 0, 10, 0, Vec() ) );
    auths.clear();
    auths[ 12 ] = "bravo2@forums";
    r.Auths( 1, auths );                                    // a new login: one entry
    r.PlayerGone( 1.2f, 12 );
    b.name = "charlie";
    r.Player( 1.3f, b );                                    // a new player with id 12
    r.Auths( 1.3f, auths );                                 // written again: the player gone lost it
    std::vector< uint8_t > file;
    std::string why;
    CHECK( r.Finish( 2, 0, file, why ) );
    std::vector< std::vector< Auth > > tables;
    int setupDone = -1, table = -1;
    std::vector< Event > const & ev = r.Events();
    for ( size_t i = 0; i < ev.size(); ++i )
    {
        if ( ev[i].type == Ev_SetupDone )
            setupDone = int( i );
        if ( ev[i].type == Ev_Auths )
        {
            if ( table < 0 )
                table = int( i );
            tables.push_back( ev[i].auths );
        }
    }
    CHECK( tables.size() == 3 && table < setupDone );
    if ( tables.size() == 3 )
    {
        CHECK( tables[0].size() == 2 && tables[0][0].player == 11 && tables[0][0].auth == "alpha@forums" && tables[0][1].player == 12 &&
               tables[0][1].auth == "bravo@forums" );
        CHECK( tables[1].size() == 1 && tables[1][0].player == 12 && tables[1][0].auth == "bravo2@forums" );
        CHECK( tables[2].size() == 1 && tables[2][0].player == 12 );
    }
    std::vector< Event > back;
    CHECK( !ReadFile( file.data(), file.size(), back ).bad );
    int read = 0;
    for ( Event const & e : back )
        read += e.type == Ev_Auths;
    CHECK( read == 3 );

    // the login lines, in English and German; the order of an administrator and a line with no one word give nothing
    TextMatcher m;
    m.AddLanguage( "login_message               \\3\\1 has been logged in as \\2.\\n\n"
                   "login_message_special       \\4\\1 has been logged in as \\2 at access level \"\\3\".\\n\n"
                   "logout_message              \\1 has been logged out as \\2.\\n\n" );
    m.AddLanguage( "login_message                 \\3\\1 wurde als \\2 Authentifiziert.\\n\n" );
    CHECK( m.Templates() == 3 );
    std::vector< std::string > const players = { "Red Cat", "Bob" };
    std::vector< std::string > const teams;
    TextFacts f;
    CHECK( m.Match( "0xff0000Red Cat0xffffff has been logged in as redcat@forums.", players, teams, f ) );
    CHECK( f.kind == TextFacts::Kind_Login && f.victim == "Red Cat" && f.auth == "redcat@forums" );
    CHECK( m.Match( "Bob has been logged in as bob@forums at access level \"Moderator\".", players, teams, f ) );
    CHECK( f.kind == TextFacts::Kind_Login && f.victim == "Bob" && f.auth == "bob@forums" );
    CHECK( m.Match( "Bob wurde als bob@forums Authentifiziert.", players, teams, f ) && f.auth == "bob@forums" );
    CHECK( !m.Match( "Order of Bob: Red Cat has been logged in as redcat@forums.", players, teams, f ) );
    CHECK( !m.Match( "Bob has been logged in as bob at home.", players, teams, f ) );
    CHECK( !m.Match( "Somebody has been logged in as x@forums.", players, teams, f ) );
    CHECK( !m.Match( "Bob has been logged out as bob@forums.", players, teams, f ) );
}

// the local players' own views: in the round's view file only, by time, never in its record
static void Views()
{
    BuildStats stats;
    std::vector< uint8_t > file;
    bool ok = false;
    std::string why;
    RoundBuilder r = MakeRound( stats, file, ok, why );
    std::vector< uint8_t > none;
    CHECK( r.FinishView( none ) && none.empty() );

    gRecord::View pose;
    pose.player = 11;
    pose.t = 1.5f;
    pose.kind = ViewKind_Pose;
    pose.x = 5;
    pose.y = -2;
    pose.z = 3;
    pose.fov = 75;
    r.View( pose );
    gRecord::View key;
    key.player = 11;
    key.kind = ViewKind_Key;
    key.key = ViewKey_GlanceRight;
    key.t = 1.25f;
    key.down = 1;
    key.eventClock = 1;
    r.View( key );
    key.t = 1.75f;
    key.down = 0;
    r.View( key );

    std::vector< uint8_t > record;
    CHECK( r.Finish( 3, 0, record, why ) );
    for ( Event const & e : r.Events() )
        CHECK( e.type != Ev_View );

    std::vector< uint8_t > view;
    CHECK( r.FinishView( view ) && !view.empty() );
    std::vector< Event > ev;
    FileResult const res = ReadFile( view.data(), view.size(), ev );
    CHECK( res.headerOk && !res.bad && !res.truncated );
    CHECK( ev.size() == 4 );
    if ( ev.size() == 4 )
    {
        CHECK( ev[0].type == Ev_RoundBegin && ev[0].round.serial == 7 && ev[0].round.unixTime == 1763500000 );
        CHECK( ev[1].type == Ev_View && ev[1].view.kind == ViewKind_Key && ev[1].view.down == 1 && ev[1].view.t == 1.25f );
        CHECK( ev[2].view.kind == ViewKind_Pose && ev[2].view.fov == 75 && ev[2].view.x == 5 );
        CHECK( ev[3].view.down == 0 && Near( ev[3].view.t - ev[1].view.t, .5f ) );
    }
}

// the map file the client loaded goes into the round's setup, right after its start; none past the limit; zones of a
// zone setup (a death zone and a win zone at the start, a zone that moves) all come back, with their colours and kinds
static void MapFileAndZones()
{
    BuildStats stats;
    std::vector< uint8_t > file;
    bool ok = false;
    std::string why;
    std::string const xml = "<?xml version=\"1.0\" encoding=\"ISO-8859-1\" standalone=\"no\"?>\n<Resource type=\"aamap\"/>\n";
    std::string big;
    while ( big.size() < 150000 )
        big += xml;

    for ( int pass = 0; pass < 3; ++pass )
    {
        RoundBuilder r( 9, 1763500000 );
        Player a;
        a.id = 11;
        a.name = "alpha";
        r.Player( -2, a );
        int const la = r.NewLife( 11 );
        r.LifeSync( la, MakeSync( -1, 0, 0, 1, 0, 0, 0, Vec( 0, 0 ) ) );
        r.SetInfo( "Someone/race/track-1.0.aamap.xml", "CYCLE_SPEED 10\n" );
        r.SetMapFile( pass == 0 ? big : pass == 1 ? std::string() : std::string( Limits::kMaxMap + 1, 'x' ) );
        // the zones the server made with the round: they come in the setup
        Zone death;
        death.id = 40;
        death.t = -1;
        death.r = 1;
        death.radiusOffset = 8;
        death.effect = "death";
        r.Zone( death );
        Zone win;
        win.id = 41;
        win.t = -1;
        win.g = 1;
        win.posOffset[0] = 100;
        win.radiusOffset = 0;    // it grows from nothing
        win.radiusSlope = 2;
        win.effect = "win";
        r.Zone( win );
        r.SetupDone( -1 );
        r.LifeSync( la, MakeSync( 1, 10, 0, 1, 0, 10, 0, Vec( 0, 0 ) ) );
        // a zone that moves, made in play, then moved on
        Zone moving;
        moving.id = 42;
        moving.t = .5f;
        moving.r = 1;
        moving.g = 10.5f / 15;
        moving.b = 3.f / 15;
        moving.posSlope[0] = 3;
        moving.radiusOffset = 4;
        moving.effect = "rubber";
        r.Zone( moving );
        moving.t = 1.5f;
        moving.posOffset[0] = 4.5f;
        moving.posSlope[0] = -3;
        r.Zone( moving );
        ok = r.Finish( 2, 0, file, why, 0, 0, &stats );
        CHECK( ok );

        // the map file right after the round's start, in the setup
        std::vector< Event > const & ev = r.Events();
        size_t begin = ev.size(), firstPart = ev.size(), setupDone = ev.size();
        int parts = 0;
        for ( size_t i = 0; i < ev.size(); ++i )
        {
            if ( ev[i].type == Ev_RoundBegin )
                begin = i;
            if ( ev[i].type == Ev_MapFile && !parts++ )
                firstPart = i;
            if ( ev[i].type == Ev_SetupDone )
                setupDone = i;
        }
        if ( pass == 0 )
            CHECK( parts == 3 && firstPart == begin + 1 && firstPart + 3 < setupDone );
        else
            CHECK( parts == 0 );

        gReplay::Round round;
        std::string error;
        CHECK( gReplay::ReadRound( file.data(), file.size(), round, error ) );
        CHECK( round.mapFile == ( pass == 0 ? big : std::string() ) && round.begin.map == "Someone/race/track-1.0.aamap.xml" );
        // every zone: two in the setup, the moving one in play with both states
        std::map< int, int > states;
        bool setup = true, inSetup40 = false, inSetup41 = false;
        for ( Event const & e : round.events )
        {
            if ( e.type == Ev_SetupDone )
                setup = false;
            if ( e.type != Ev_Zone )
                continue;
            ++states[ e.zone.id ];
            inSetup40 = inSetup40 || ( setup && e.zone.id == 40 && e.zone.r == 1 && e.zone.effect == "death" );
            inSetup41 = inSetup41 || ( setup && e.zone.id == 41 && e.zone.g == 1 && e.zone.radiusSlope == 2 && e.zone.effect == "win" );
            if ( e.zone.id == 42 )
                CHECK( !setup && e.zone.effect == "rubber" && Near( e.zone.g, .7f ) );
        }
        CHECK( inSetup40 && inSetup41 && states[40] == 1 && states[41] == 1 && states[42] == 2 && round.zones == 3 );
    }

    // the kinds a zone's colour tells (gRecordLocal.cpp): only our types with a colour of their own
    CHECK( std::string( ZoneKindOfColor( 1, 10.5f / 15, 3.f / 15 ) ) == "rubber" );
    CHECK( std::string( ZoneKindOfColor( 0, .5f, 1 ) ) == "blast" );
    CHECK( std::string( ZoneKindOfColor( 0, 1.5f, 1 ) ) == "speed" );
    CHECK( std::string( ZoneKindOfColor( 1, .5f, .5f ) ) == "soccer" );
    CHECK( !ZoneKindOfColor( 0, 1, 0 ) && !ZoneKindOfColor( 1, 0, 0 ) && !ZoneKindOfColor( 1, 0, .5f ) && !ZoneKindOfColor( .5f, .5f, .5f ) );
}

int main()
{
    MapFileAndZones();
    Views();
    AuthTable();
    Joined();
    Settings();
    ServerLines();
    Build();
    Refusals();
    Lives();
    ColouredNames();
    std::printf( "%d checks, %d failures\n", checks, failures );
    return failures ? 1 : 0;
}
