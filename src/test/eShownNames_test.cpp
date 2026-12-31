#include "doctest.h"
#include "eShownNames.h"

// Tests for the names a viewer sees instead of the players' own (src/engine/eShownNames.h): the setting's entries, the
// lines the servers print (their shapes from real matches), chat, and team names.

namespace
{
// two who use each other's nicknames, one who uses a third's, two names that start the same, a player without a nickname
eShownNamesTable Names()
{
    eShownNamesTable names;
    names[ "wolf" ] = "falconer13";
    names[ "falconer" ] = "wolf";
    names[ "Northman" ] = "";
    names[ "Northman13" ] = "Rice";
    names[ "for" ] = "Four";
    names[ "ct|hall" ] = "Hall";
    return names;
}

std::string Line( std::string const & line )
{
    return eShownNamesLine( line, Names() );
}
}

TEST_CASE( "SHOWN_NAMES: the entries, the bad ones left out" )
{
    std::map< unsigned short, std::string > const names = eShownNamesParse( "477=Hall;480=a b c;0=nobody;70000=far;5=;x;481=a=b" );
    CHECK( names.size() == 3 );
    CHECK( names.at( 477 ) == "Hall" );
    CHECK( names.at( 480 ) == "a b c" );
    CHECK( names.at( 481 ) == "a=b" );
    CHECK( eShownNamesParse( "" ).empty() );
}

TEST_CASE( "a server line: every name at once, in its first colour" )
{
    // swapped names: one after the other would give both the same
    CHECK( Line( "0xff0000wolf0xRESETT core dumped 0x00ff00falconer0xffffff for 3 points.\n" ) == "0xff0000falconer130xRESETT core dumped 0x00ff00wolf0xffffff for 3 points.\n" );
    CHECK( Line( "0xffffff0xff0000wolf0xRESETT was awarded 5 points for conquering 0x00ff00falconer0xRESETT's base.\n" ) == "0xffffff0xff0000falconer130xRESETT was awarded 5 points for conquering 0x00ff00wolf0xRESETT's base.\n" );
    // a name in more colours than one
    CHECK( Line( "0x112233ct|0xff0000hall0x7fff7f 0x7fff7fleft the game.\n" ) == "0x112233Hall0x7fff7f 0x7fff7fleft the game.\n" );
    CHECK( Line( "Winner: 0xff0000wolf" ) == "Winner: 0xff0000falconer13" );
}

TEST_CASE( "a name is the whole name, and only where the game writes one" )
{
    CHECK( Line( "0xff0000Northman0xffffff committed suicide.\n" ) == "0xff0000Northman0xffffff committed suicide.\n" );
    CHECK( Line( "0xff0000Northman130xffffff committed suicide.\n" ) == "0xff0000Rice0xffffff committed suicide.\n" );
    CHECK( Line( "0xff0000Northman80xffffff committed suicide.\n" ) == "0xff0000Northman80xffffff committed suicide.\n" );
    // words of a line that read like a name
    CHECK( Line( "0xff0000Northman0xffffff waits for wolf and falconer.\n" ) == "0xff0000Northman0xffffff waits for wolf and falconer.\n" );
    CHECK( Line( "0xffff7fwolf pack event tonight\n" ) == "0xffff7fwolf pack event tonight\n" );
}

TEST_CASE( "the server lines that write a name without colours" )
{
    CHECK( Line( "wolf has been logged in as Falconer13@rcl at access level \"Remote User\".\n" ) == "falconer13 has been logged in as Falconer13@rcl at access level \"Remote User\".\n" );
    CHECK( Line( "falconer wants to play for Team gold on the next respawn.\n" ) == "wolf wants to play for Team gold on the next respawn.\n" );
    CHECK( Line( "Waiting up to 4.5 seconds for wolf to finish chatting.\n" ) == "Waiting up to 4.5 seconds for falconer13 to finish chatting.\n" );
    CHECK( Line( "Waiting up to 4.5 seconds for for to finish chatting.\n" ) == "Waiting up to 4.5 seconds for Four to finish chatting.\n" );
}

TEST_CASE( "chat: the speaker and the one spoken to, never the words" )
{
    CHECK( Line( "0xff0000wolf0xffff7f: hi 0x00ff00falconer0xffff7f, wolf here\n" ) == "0xff0000falconer130xffff7f: hi 0x00ff00falconer0xffff7f, wolf here\n" );
    CHECK( Line( "0xff0000wolf0xffff7f --> 0x00ff00falconer0xffff7f: tell 0x00ff00falconer0xffff7f\n" ) == "0xff0000falconer130xffff7f --> 0x00ff00wolf0xffff7f: tell 0x00ff00falconer0xffff7f\n" );
    CHECK( Line( "0xff0000wolf0xffff7f --> 0xffff7fTeammates0xffff7f: go\n" ) == "0xff0000falconer130xffff7f --> 0xffff7fTeammates0xffff7f: go\n" );
    CHECK( Line( "* 0xff0000wolf0xffff7f waves at 0x00ff00falconer0xffff7f *\n" ) == "* 0xff0000falconer130xffff7f waves at 0x00ff00falconer0xffff7f *\n" );
    // a speaker with no nickname: their words stay too
    CHECK( Line( "0xff0000Northman0xffff7f: 0x00ff00wolf0xffff7f!\n" ) == "0xff0000Northman0xffff7f: 0x00ff00wolf0xffff7f!\n" );
}

TEST_CASE( "no names, an empty line, a cut colour code" )
{
    CHECK( eShownNamesLine( "0xff0000wolf0xffffff", eShownNamesTable() ) == "0xff0000wolf0xffffff" );
    CHECK( Line( "" ) == "" );
    CHECK( Line( "0xff0000" ) == "0xff0000" );
    CHECK( Line( "0xff0000wolf0xff" ) == "0xff0000wolf0xff" );
}

TEST_CASE( "a team named after its player" )
{
    CHECK( eShownNamesTeam( "wolf", Names() ) == "falconer13" );
    CHECK( eShownNamesTeam( "0xff0000wolf", Names() ) == "falconer13" );
    CHECK( eShownNamesTeam( "wolf's team", Names() ) == "falconer13's team" );
    CHECK( eShownNamesTeam( "wolfpack", Names() ) == "wolfpack" );
    CHECK( eShownNamesTeam( "0xff0000Team gold", Names() ) == "0xff0000Team gold" );
}

namespace
{
std::string Key( std::string const & name )
{
    std::string key = name;
    for ( size_t i = 0; i < key.size(); ++i )
        key[i] = key[i] == ' ' ? '_' : static_cast< char >( tolower( static_cast< unsigned char >( key[i] ) ) );
    return key;
}

// as seen live: wolf shows as Falconer13, falconer as wolf, dino as Maggie; Four Two and wolfram have no nickname
std::vector< eShownNamesPlayer > Room()
{
    return { { "wolf", "Falconer13" }, { "falconer", "wolf" }, { "dino", "Maggie" }, { "Four Two", "" }, { "wolfram", "" } };
}

std::string Sent( std::string const & typed, std::vector< eShownNamesPlayer > const & players = Room() )
{
    std::string out;
    switch ( eShownNamesCommand( typed, players, &Key, out ) )
    {
    case eShownNames_One: return out;
    case eShownNames_Many: return "many: " + out;
    default: return "as typed";
    }
}
}

TEST_CASE( "/msg: the name on the screen, sent as the room's name" )
{
    // swapped: the one who shows as wolf, not the one the room calls so
    CHECK( Sent( "/msg wolf hi there" ) == "/msg falconer hi there" );
    CHECK( Sent( "/msg FALCONER13 hi" ) == "/msg wolf hi" );
    CHECK( Sent( "/w Maggie  two blanks" ) == "/w dino  two blanks" );
    CHECK( Sent( "  /MSG maggie x" ) == "  /MSG dino x" );
    // the room's own name works too
    CHECK( Sent( "/msg dino hi" ) == "/msg dino hi" );
    CHECK( Sent( "/msg four_two hi" ) == "/msg Four_Two hi" );
    // a part of a name
    CHECK( Sent( "/msg ma hi" ) == "/msg dino hi" );
    CHECK( Sent( "/msg din hi" ) == "/msg dino hi" );
}

TEST_CASE( "/msg: never to a guess" )
{
    CHECK( Sent( "/msg wol hi" ) == "many: wolf, wolfram" );
    // one's name in the room, a part of another's on the screen
    CHECK( Sent( "/msg falconer hi" ) == "many: wolf, Falconer13" );
    CHECK( Sent( "/msg nobody hi" ) == "as typed" );
    CHECK( Sent( "/msg" ) == "as typed" );
    CHECK( Sent( "/msg " ) == "as typed" );
    CHECK( Sent( "" ) == "as typed" );
    CHECK( Sent( "wolf hi" ) == "as typed" );
    CHECK( Sent( "/team wolf hi" ) == "as typed" );
    CHECK( Sent( "/r wolf hi" ) == "as typed" );
}

TEST_CASE( "/msg: two players who show the same name" )
{
    std::vector< eShownNamesPlayer > const twins = { { "wolf", "" }, { "dino", "Wolf" }, { "x", "Same" }, { "y", "Same" } };
    CHECK( Sent( "/msg wolf hi", twins ) == "/msg wolf hi" );
    CHECK( Sent( "/msg dino hi", twins ) == "/msg dino hi" );
    CHECK( Sent( "/msg same hi", twins ) == "many: x, y" );
    // the name to type tells them apart, and finds its player
    CHECK( eShownNamesTyped( twins, 1, &Key ) == "dino" );
    CHECK( eShownNamesTyped( Room(), 1, &Key ) == "wolf" );
    CHECK( eShownNamesTyped( Room(), 3, &Key ) == "Four Two" );
    std::vector< size_t > found;
    for ( size_t i = 0; i < Room().size(); ++i )
    {
        CHECK( eShownNamesFind( Room(), eShownNamesTyped( Room(), i, &Key ), &Key, found ) == eShownNames_One );
        CHECK( found == std::vector< size_t >( 1, i ) );
    }
}

TEST_CASE( "the other commands that name a player" )
{
    CHECK( Sent( "/invite wolf" ) == "/invite falconer" );
    CHECK( Sent( "/UNINVITE maggie" ) == "/UNINVITE dino" );
    CHECK( Sent( "/op maggie 2" ) == "/op dino 2" );
    CHECK( Sent( "/report maggie spam all game" ) == "/report dino spam all game" );
    CHECK( Sent( "/f maggie" ) == "/f dino" );
    CHECK( Sent( "/invite wol" ) == "many: wolf, wolfram" );
    CHECK( Sent( "/invite nobody" ) == "as typed" );
    CHECK( Sent( "/invite" ) == "as typed" );
    // two names, both looked up in the line as typed; one unknown stays
    CHECK( Sent( "/sub wolf falconer13" ) == "/sub falconer wolf" );
    CHECK( Sent( "/substitute maggie nobody" ) == "/substitute dino nobody" );
    CHECK( Sent( "/sub maggie" ) == "/sub dino" );
    CHECK( Sent( "/sub maggie wol" ) == "many: wolf, wolfram" );
    // a vote: the rest of the line is the name
    CHECK( Sent( "/vote kick wolf" ) == "/vote kick falconer" );
    CHECK( Sent( "/callvote Suspend Four Two  " ) == "/callvote Suspend Four_Two  " );
    CHECK( Sent( "/vote include wolf" ) == "as typed" );
    CHECK( Sent( "/vote kick" ) == "as typed" );
    CHECK( Sent( "/vote kick " ) == "as typed" );
    // an admin's: a number is a player's id, and only the settings that act on a player
    CHECK( Sent( "/admin KICK wolf go away wolf" ) == "/admin KICK falconer go away wolf" );
    std::vector< eShownNamesPlayer > const numbers = { { "dino", "12" } };
    CHECK( Sent( "/admin kick 12", numbers ) == "as typed" );
    CHECK( Sent( "/invite 12", numbers ) == "/invite dino" );
    CHECK( Sent( "/admin SAY wolf" ) == "as typed" );
    CHECK( Sent( "/admin" ) == "as typed" );
    // a password, a talking line
    CHECK( Sent( "/login wolf" ) == "as typed" );
    CHECK( Sent( "/me wolf" ) == "as typed" );
    CHECK( Sent( "/teams wolf" ) == "as typed" );
}

TEST_CASE( "a vote: both names of the player it is about, the nickname of who started it" )
{
    // the lines, from the server in English and from this client in its own language
    CHECK( Line( "Poll \"Kick wolf\" submitted by falconer.\n" ) == "Poll \"Kick falconer13 (wolf)\" submitted by wolf.\n" );
    CHECK( Line( "New poll: \"Kick wolf\". Enter the main menu to vote on it.\n" ) == "New poll: \"Kick falconer13 (wolf)\". Enter the main menu to vote on it.\n" );
    CHECK( Line( "Neuer Abstimmungsvorschlag: \"Suspend falconer\". Gib deine Stimme im Hauptmenu ab.\n" ) == "Neuer Abstimmungsvorschlag: \"Suspend wolf (falconer)\". Gib deine Stimme im Hauptmenu ab.\n" );
    CHECK( Line( "Poll \"Silenced wolf\" has been accepted.\n" ) == "Poll \"Silenced falconer13 (wolf)\" has been accepted.\n" );
    CHECK( Line( "Poll \"Voice wolf (Already resolved)\" timed out.\n" ) == "Poll \"Voice falconer13 (wolf) (Already resolved)\" timed out.\n" );
    CHECK( Line( "wolf voted against Poll \"Kick falconer\".\n" ) == "falconer13 voted against Poll \"Kick wolf (falconer)\".\n" );
    // a player without a nickname, a longer name that starts the same, another kind of vote
    CHECK( Line( "Poll \"Kick Northman\" timed out.\n" ) == "Poll \"Kick Northman\" timed out.\n" );
    CHECK( Line( "Poll \"Kick Northman13\" timed out.\n" ) == "Poll \"Kick Rice (Northman13)\" timed out.\n" );
    CHECK( Line( "Poll \"Kick wolfgang\" timed out.\n" ) == "Poll \"Kick wolfgang\" timed out.\n" );
    CHECK( Line( "Poll \"Include wolf\" timed out.\n" ) == "Poll \"Include wolf\" timed out.\n" );
    // what a player writes stays
    CHECK( Line( "0xff0000wolf0xffff7f: say \"Kick wolf\"\n" ) == "0xff0000falconer130xffff7f: say \"Kick wolf\"\n" );
    CHECK( Line( "Kick wolf\n" ) == "Kick wolf\n" );

    // the voting menu
    CHECK( eShownNamesVote( "Kick wolf", Names() ) == "Kick falconer13 (wolf)" );
    CHECK( eShownNamesVote( "Kick wolf (Already resolved)", Names() ) == "Kick falconer13 (wolf) (Already resolved)" );
    CHECK( eShownNamesVote( "If accepted, wolf will be removed from the server.", Names() ) == "If accepted, falconer13 (wolf) will be removed from the server." );
    CHECK( eShownNamesVote( "This vote was submitted by falconer. If accepted, wolf will be silenced.", Names() ) == "This vote was submitted by wolf. If accepted, falconer13 (wolf) will be silenced." );
    CHECK( eShownNamesVote( "Command wolf", Names() ) == "Command wolf" );
    CHECK( eShownNamesVote( "Kick wolf", eShownNamesTable() ) == "Kick wolf" );
}
