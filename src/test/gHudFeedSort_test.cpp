#include "doctest.h"
#include "gHudFeedSort.h"

// Tests for the game feed's sorter (src/tron/gHudFeedSort.h), the C++ copy of the page's event lines
// (web/page/src/chat/sort.ts EVENTS, appendEntry; tests/gameFeed.test.ts): which console lines are events, the words
// they become, the names in their colours, the points and who went down.

namespace
{
gFeedEvent Sort( std::string const & line, double at = 0 )
{
    gFeedEvent event;
    REQUIRE_MESSAGE( gFeedSort( line, at, event ), line );
    return event;
}

bool IsEvent( std::string const & line )
{
    gFeedEvent event;
    return gFeedSort( line, 0, event );
}

//! the parts as one text, each name in brackets
std::string Said( gFeedEvent const & event )
{
    std::string said;
    for ( size_t i = 0; i < event.parts.size(); ++i )
        said += event.parts[i].name ? "[" + event.parts[i].text + "]" : event.parts[i].text;
    return said;
}
}

TEST_SUITE("gHudFeedSort")
{
    TEST_CASE("colour codes: stripped, cut into runs, and a plain range found in the raw line")
    {
        CHECK( gFeedStripCodes( "0xff0000Red0xRESETT text" ) == "Red text" );
        CHECK( gFeedStripCodes( "0xzz0000 stays" ) == "0xzz0000 stays" );

        std::vector< gFeedRun > runs = gFeedRuns( "lead0x00ff00green0xRESETTplain" );
        REQUIRE( runs.size() == 3 );
        CHECK( runs[0].text == "lead" );
        CHECK( runs[0].colour == -1 );
        CHECK( runs[1].text == "green" );
        CHECK( runs[1].colour == 0x00ff00 );
        CHECK( runs[2].text == "plain" );
        CHECK( runs[2].colour == -1 );

        // the codes right at the start and the end come along, the ones that coloured what came before do not (the
        // page's rawRange gives the same)
        std::string const raw = "0xff0000Gdb0xffffff core dumped 0x00ff00Vexa0xffffff.";
        CHECK( gFeedRawRange( raw, 0, 3 ) == "0xff0000Gdb0xffffff" );
        CHECK( gFeedRawRange( raw, 4, 15 ) == "core dumped" );
        CHECK( gFeedRawRange( raw, 16, 20 ) == "0x00ff00Vexa0xffffff" );
        CHECK( gFeedRawRange( raw, 16 ) == "0x00ff00Vexa0xffffff." );
    }

    TEST_CASE("kills: the killer and the victim as names, the points, the victim")
    {
        gFeedEvent const kill = Sort( "Foe core dumped Pal for 1 point." );
        CHECK( Said( kill ) == "[Foe] core dumped [Pal]" );
        CHECK( kill.hasPoints );
        CHECK( kill.points == 1 );
        CHECK( kill.victim == "Pal" );
        CHECK( kill.Victim() == "Pal" );

        gFeedEvent const plain = Sort( "Foe core dumped Pal." );
        CHECK( Said( plain ) == "[Foe] core dumped [Pal]" );
        CHECK_FALSE( plain.hasPoints );

        gFeedEvent const team = Sort( "Foe core dumped teammate Pal! Boo! No points for that!" );
        CHECK( Said( team ) == "[Foe] core dumped teammate [Pal]" );
        CHECK( team.victim == "Pal" );

        CHECK( Said( Sort( "Foe shot Pal for 2 points." ) ) == "[Foe] shot [Pal]" );
        CHECK( Said( Sort( "Foe got Pal with a death shot for 3 points." ) ) == "[Foe] got [Pal] with a death shot" );
        gFeedEvent const blast = Sort( "Foe self destructed and blasted Pal for 4 points." );
        CHECK( Said( blast ) == "[Foe] blasted [Pal]" );
        CHECK( blast.points == 4 );

        gFeedEvent const bot = Sort( "Gdb got 1 point for core dumping an AI player." );
        CHECK( Said( bot ) == "[Gdb] core dumped a bot" );
        CHECK( bot.points == 1 );
        CHECK( bot.Victim().empty() );
    }

    TEST_CASE("deaths on their own: the rider, the points lost")
    {
        gFeedEvent const suicide = Sort( "Foe committed suicide." );
        CHECK( Said( suicide ) == "[Foe] crashed" );
        CHECK( suicide.death == "Foe" );
        CHECK_FALSE( suicide.hasPoints );

        gFeedEvent const lost = Sort( "Foe committed suicide and lost 1 point." );
        CHECK( lost.points == -1 );
        CHECK( lost.death == "Foe" );

        gFeedEvent const rim = Sort( "Pal lost 1 point for trying to escape from the game grid." );
        CHECK( Said( rim ) == "[Pal] hit the rim" );
        CHECK( rim.points == -1 );
        CHECK( rim.Victim() == "Pal" );

        gFeedEvent const foot = Sort( "Pal shot itself in the foot and lost 2 points." );
        CHECK( Said( foot ) == "[Pal] shot itself" );
        CHECK( foot.points == -2 );

        CHECK( Said( Sort( "Me exploded on a deathzone and lost 1 point." ) ) == "[Me] hit a death zone" );
        CHECK( Said( Sort( "Me exploded on a team deathzone and lost 1 point." ) ) == "[Me] hit a team death zone" );
        CHECK( Said( Sort( "Me exploded on a rubberzone and lost 1 point." ) ) == "[Me] hit a rubber zone" );
        gFeedEvent const zone = Sort( "Me exploded on a blastzone and lost 3 points." );
        CHECK( Said( zone ) == "[Me] hit a blast zone" );
        CHECK( zone.points == -3 );
        CHECK( zone.death == "Me" );

        gFeedEvent const smitten = Sort( "Foe was smitten by an administrator." );
        CHECK( Said( smitten ) == "[Foe] was taken out by an admin" );
        CHECK( smitten.death == "Foe" );
    }

    TEST_CASE("the victim's side of a kill names who lost the points")
    {
        gFeedEvent const fault = Sort( "Vexa lost 2 points since it caused a general protection fault." );
        CHECK( Said( fault ) == "[Vexa] was core dumped" );
        CHECK( fault.points == -2 );
        CHECK( fault.fault == "Vexa" );
        CHECK( fault.Victim() == "Vexa" );
    }

    TEST_CASE("admins, bases, zones, wins and other scores")
    {
        CHECK( Sort( "Foe has been hugged by an administrator and got 5 points." ).points == 5 );
        CHECK( Sort( "Foe has been slapped by an administrator and lost 5 points." ).points == -5 );
        CHECK( Said( Sort( "Foe has been slapped by an administrator and lost 5 points." ) ) == "[Foe] lost points to an admin" );

        gFeedEvent const conquered = Sort( "Team blue were awarded 3 points for conquering Team red's base." );
        CHECK( Said( conquered ) == "[Team blue] conquered [Team red]'s base" );
        CHECK( conquered.points == 3 );
        CHECK( Said( Sort( "Foe was awarded 3 points for conquering the enemy base." ) ) == "[Foe] conquered the base" );
        CHECK( Said( Sort( "Foe was awarded 1 point for holding the base." ) ) == "[Foe] held the base" );
        CHECK( Sort( "Foe lost 1 point for being too defensive." ).points == -1 );
        CHECK( Said( Sort( "Foe lost 1 point for being too defensive." ) ) == "[Foe] was too defensive" );
        CHECK( Said( Sort( "Foe was awarded 2 points for capturing the enemies flag." ) ) == "[Foe] captured the flag" );
        CHECK( Said( Sort( "Foe was eradicated by its collapsing zone." ) ) == "[Foe] went down with its zone" );
        CHECK( Said( Sort( "Foe's zone collapses harmlessly." ) ) == "[Foe]'s zone collapsed" );
        CHECK( Said( Sort( "Foe was awarded 5 points for hitting the instant win zone." ) ) == "[Foe] reached the win zone" );
        CHECK( Said( Sort( "Foe was awarded 5 points for winning the race." ) ) == "[Foe] won the race" );
        CHECK( Said( Sort( "Team blue was awarded 1 point for being last active team." ) ) == "[Team blue] won the round" );
        CHECK( Said( Sort( "Foe was awarded 1 point for winning the round." ) ) == "[Foe] won the round" );
        CHECK( Said( Sort( "Foe got 1 point for surviving." ) ) == "[Foe] survived" );
        CHECK( Said( Sort( "Foe Wins 2 points for being The King of the Hill!" ) ) == "[Foe] held the hill" );

        gFeedEvent const other = Sort( "Foe got 4 points for something the room made up." );
        CHECK( Said( other ) == "[Foe] something the room made up" );
        CHECK( other.points == 4 );
        gFeedEvent const otherLoss = Sort( "Foe lost 4 points for standing still" );
        CHECK( Said( otherLoss ) == "[Foe] standing still" );
        CHECK( otherLoss.points == -4 );
    }

    TEST_CASE("rounds, the match and the time left: lines with no name")
    {
        gFeedEvent const round = Sort( "Go (round 02 of 10)!" );
        CHECK( Said( round ) == "Round 2 of 10" );
        CHECK_FALSE( round.hasPoints );
        CHECK( round.Victim().empty() );
        CHECK( Said( Sort( "Go (extra round, whoever leads wins)!" ) ) == "Extra round: whoever takes the lead wins" );

        gFeedEvent const match = Sort( "Overall Winner: Team blue with 10 points." );
        CHECK( Said( match ) == "[Team blue] won the match" );
        CHECK_FALSE( match.hasPoints );
        CHECK( Said( Sort( "Overall Winner: Foe after 5 rounds" ) ) == "[Foe] won the match" );
        CHECK( Said( Sort( "Resetting scores..." ) ) == "New match" );
        CHECK( Said( Sort( "Ten seconds left!" ) ) == "Ten seconds left" );
        CHECK( Said( Sort( "Five minutes left!" ) ) == "Five minutes left" );
    }

    TEST_CASE("a line longer than the patterns read is no event; one at the limit is read")
    {
        // a name of 400 characters: read
        std::string const name( 400, 'n' );
        gFeedEvent const kill = Sort( name + " core dumped Pal for 1 point." );
        CHECK( kill.victim == "Pal" );
        CHECK( kill.points == 1 );
        // colour codes and blanks at the start do not count
        std::string const coloured = "   0xff0000" + std::string( gFeedSortMaxText - 17, 'n' ) + "0xffffff core dumped Pal.";
        CHECK( gFeedStripCodes( coloured ).size() == gFeedSortMaxText + 3 );
        CHECK( IsEvent( coloured ) );
        // past the limit: no event, at once (before, each pattern ran on it, and a line of thousands of characters used
        // up the stack)
        CHECK_FALSE( IsEvent( std::string( gFeedSortMaxText, 'n' ) + " core dumped Pal." ) );
        CHECK_FALSE( IsEvent( std::string( 20000, 'x' ) + " entered the game." ) );
    }

    TEST_CASE("lines that are no events")
    {
        CHECK_FALSE( IsEvent( "" ) );
        CHECK_FALSE( IsEvent( "   " ) );
        CHECK_FALSE( IsEvent( "Foe entered the game." ) );
        CHECK_FALSE( IsEvent( "Foe left the game." ) );
        CHECK_FALSE( IsEvent( "Resetting scores and starting new match after this round." ) );
        CHECK_FALSE( IsEvent( "CYCLE_RUBBER changed from 5 to 3." ) );
        CHECK_FALSE( IsEvent( "Welcome to the room" ) );
        CHECK_FALSE( IsEvent( "Three seconds left!" ) );
    }

    TEST_CASE("names keep their colours; the line is read without its codes and its blanks")
    {
        gFeedEvent const kill = Sort( "  0xff0000Gdb0xffff7f core dumped 0x00ff00Vexa0xffff7f for 1 point.  \n" );
        CHECK( Said( kill ) == "[Gdb] core dumped [Vexa]" );
        REQUIRE( kill.parts.size() == 3 );
        REQUIRE( kill.parts[0].runs.size() == 1 );
        CHECK( kill.parts[0].runs[0].text == "Gdb" );
        CHECK( kill.parts[0].runs[0].colour == 0xff0000 );
        REQUIRE( kill.parts[2].runs.size() == 1 );
        CHECK( kill.parts[2].runs[0].text == "Vexa" );
        CHECK( kill.parts[2].runs[0].colour == 0x00ff00 );
        CHECK( kill.victim == "Vexa" );

        // a name in two colours is two runs
        gFeedEvent const two = Sort( "0xff0000Re0x0000ffBlue committed suicide." );
        REQUIRE( two.parts[0].runs.size() == 2 );
        CHECK( two.parts[0].runs[1].text == "Blue" );
        CHECK( two.parts[0].runs[1].colour == 0x0000ff );
        CHECK( two.death == "ReBlue" );
    }

    TEST_CASE("a name with the pattern's words in it: the longest first name, as the page's regexp takes it")
    {
        gFeedEvent const kill = Sort( "a core dumped b core dumped c." );
        CHECK( Said( kill ) == "[a core dumped b] core dumped [c]" );
    }

    TEST_CASE("the victim's line folds into the kill just before it")
    {
        std::vector< gFeedEvent > list;
        gFeedAppend( list, Sort( "Gdb core dumped Vexa for 3 points.", 10 ), 8 );
        int const before = list.back().id;
        gFeedAppend( list, Sort( "Vexa lost 2 points since it caused a general protection fault.", 10.1 ), 8 );
        REQUIRE( list.size() == 1 );
        CHECK( list[0].hasVictimPoints );
        CHECK( list[0].victimPoints == -2 );
        CHECK( list[0].points == 3 );
        // the line changed: a new id, so the feed draws it again
        CHECK( list[0].id != before );

        // too late, or another rider: a line of its own
        gFeedAppend( list, Sort( "Vexa lost 2 points since it caused a general protection fault.", 13 ), 8 );
        gFeedAppend( list, Sort( "Foe lost 1 point since it caused a general protection fault.", 13 ), 8 );
        CHECK( list.size() == 3 );

        // at most `keep` lines, the oldest go
        for ( int i = 0; i < 10; ++i )
            gFeedAppend( list, Sort( "Foe committed suicide.", 20 + i ), 8 );
        CHECK( list.size() == 8 );
        CHECK( list.front().at == 22 );
    }

    TEST_CASE("points, colours")
    {
        CHECK( gFeedPointsText( 3 ) == "+3" );
        CHECK( gFeedPointsText( -2 ) == "-2" );
        CHECK( gFeedPointsText( 0 ) == "+0" );
        CHECK( gFeedChannel15( 15 ) == 255 );
        CHECK( gFeedChannel15( 8 ) == 136 );
        CHECK( gFeedChannel15( 20 ) == 255 );
        CHECK( gFeedChannel15( -1 ) == 0 );
        // bright colours stay; black is lifted to the page's figure (ChatOverlay.tsx readable)
        CHECK( gFeedReadable( 0xffff00 ) == 0xffff00 );
        CHECK( gFeedReadable( 0x000000 ) == 0x5f6061 );
        CHECK( gFeedReadable( 0x0000ff ) == 0x5354fc );
    }
}
