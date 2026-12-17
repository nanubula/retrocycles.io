#include "doctest.h"
#include "gHudScoresSort.h"
#include "gHudFeedSort.h"

// Tests for the score table's order and layout (src/tron/gHudScoresSort.h), the C++ copy of the page's scoreboard on its
// MATCH tab (web/page/src/components/Scoreboard.tsx MatchView, styles/boards.css): the groups and their order, the
// words, and where the browser puts the box, the columns and the rows (measured in the page at 1280 x 720).

namespace
{
gScoreEntry Player( int id, std::string const & name, int score, int team = -1, int teamScore = 0 )
{
    gScoreEntry p;
    p.id = id;
    p.name = name;
    p.score = score;
    p.hasTeam = team >= 0;
    p.teamId = team;
    p.teamName = team >= 0 ? "Team " + std::to_string( team ) : std::string();
    p.teamScore = teamScore;
    p.ping = 50;
    return p;
}

std::vector< std::string > Names( std::vector< gScoreEntry > const & players, gScoreGroup const & group )
{
    std::vector< std::string > names;
    for ( size_t i = 0; i < group.players.size(); ++i )
        names.push_back( players[ group.players[i] ].name );
    return names;
}

// Akshar's metrics as the browser takes them
gScoreFontMetrics const FONT = { .99f, .39f, .5f };

//! every letter half an em wide, and its letter spacing
float Measure( gScoreText const & t )
{
    return t.text.size() * ( .5f + t.spacing ) * t.size;
}

gScoreText const * Find( gScoreLayout const & layout, std::string const & text )
{
    for ( size_t i = 0; i < layout.texts.size(); ++i )
        if ( layout.texts[i].text == text )
            return &layout.texts[i];
    return NULL;
}

//! a rect at y (within a few tenths of a pixel: the page's sizes add up in 1/64 px) of this colour and alpha
gScoreRect const * RectAt( gScoreLayout const & layout, float y, int rgb, float alpha )
{
    for ( size_t i = 0; i < layout.rects.size(); ++i )
        if ( std::abs( layout.rects[i].y - y ) < .2f && layout.rects[i].rgb == rgb && std::abs( layout.rects[i].alpha - alpha ) < .001f )
            return &layout.rects[i];
    return NULL;
}

//! a room of two teams, as the page's score table shows it
gScoreTable TeamsRoom()
{
    char const * names[8] = { "NeonCat", "Browser", "Vex", "moth", "Lumen", "delta_7", "Ruby", "sparrow" };
    int const scores[8] = { 24, 21, 19, 17, 15, 12, 9, 6 };
    gScoreTable table;
    table.room = "Quick Play EU 2";
    for ( int i = 0; i < 8; ++i )
    {
        gScoreEntry p = Player( 950 + i, names[i], scores[i], i % 2 + 1, i % 2 ? 56 : 67 );
        p.teamName = i % 2 ? "Team gold" : "Team blue";
        // the teams' own colours; the players keep their own (white)
        p.teamR = i % 2 ? 15 : 4;
        p.teamG = i % 2 ? 12 : 7;
        p.teamB = i % 2 ? 0 : 15;
        p.local = i == 1;
        p.alive = i != 2 && i != 5;
        table.players.push_back( p );
    }
    return table;
}
}

TEST_SUITE("gHudScoresSort")
{
    TEST_CASE("no team with two players: one group by score, then by name; spectators left out")
    {
        std::vector< gScoreEntry > players;
        players.push_back( Player( 1, "bravo", 3, 1 ) );
        players.push_back( Player( 2, "Alpha", 3, 2 ) );
        players.push_back( Player( 3, "zulu", 9, 3 ) );
        players.push_back( Player( 4, "watcher", 99, -1 ) );
        players.back().spectating = true;
        players.push_back( Player( 5, "solo", 1 ) );
        std::vector< gScoreGroup > const groups = gScoreGroups( players );
        REQUIRE( groups.size() == 1 );
        CHECK_FALSE( groups[0].team );
        std::vector< std::string > const expected = { "zulu", "Alpha", "bravo", "solo" };
        CHECK( Names( players, groups[0] ) == expected );
    }

    TEST_CASE("teams: split when one has two players, by the team's own score; its name from its first player, its swatch the team's own colour")
    {
        std::vector< gScoreEntry > players;
        players.push_back( Player( 1, "a", 1, 7, 10 ) );
        players.back().teamR = 3;
        players.back().r = 11;
        players.push_back( Player( 2, "b", 5, 8, 30 ) );
        players.push_back( Player( 3, "c", 8, 7, 10 ) );
        players.back().teamR = 3;
        players.back().r = 9;
        players.push_back( Player( 4, "d", 2 ) );
        players.push_back( Player( 5, "e", 4 ) );
        players.push_back( Player( 6, "f", 0, 8, 30 ) );
        std::vector< gScoreGroup > const groups = gScoreGroups( players );
        REQUIRE( groups.size() == 4 );
        // team 8 (30), team 7 (10), then the players with no team as their own groups with no head (their sum)
        CHECK( groups[0].team );
        CHECK( groups[0].name == "Team 8" );
        CHECK( groups[0].score == 30 );
        CHECK( groups[1].name == "Team 7" );
        CHECK( groups[1].r == 3 );
        std::vector< std::string > const seven = { "c", "a" };
        CHECK( Names( players, groups[1] ) == seven );
        CHECK_FALSE( groups[2].team );
        CHECK( groups[2].score == 4 );
        CHECK( Names( players, groups[2] ) == std::vector< std::string >( 1, "e" ) );
        CHECK( groups[3].score == 2 );
    }

    TEST_CASE("a local game: every team's id is 0, so a team is its id and its name")
    {
        // a free for all: each rider on a team of one named after them; one group, no heads
        std::vector< gScoreEntry > players;
        players.push_back( Player( 0, "Armagetron", 3, 0, 3 ) );
        players.back().teamName = "Armagetron";
        players.push_back( Player( 0, "Outlook", 1, 0, 1 ) );
        players.back().teamName = "Outlook";
        players.push_back( Player( 0, "Nanu4", 2, 0, 2 ) );
        players.back().teamName = "Nanu4";
        std::vector< gScoreGroup > groups = gScoreGroups( players );
        REQUIRE( groups.size() == 1 );
        CHECK_FALSE( groups[0].team );
        std::vector< std::string > const all = { "Armagetron", "Nanu4", "Outlook" };
        CHECK( Names( players, groups[0] ) == all );

        // two teams of two: the names part them
        players.clear();
        char const * const names[] = { "a", "b", "c", "d" };
        for ( int i = 0; i < 4; ++i )
        {
            players.push_back( Player( 0, names[i], i, 0, i % 2 ? 7 : 5 ) );
            players.back().teamName = i % 2 ? "Team gold" : "Team blue";
        }
        groups = gScoreGroups( players );
        REQUIRE( groups.size() == 2 );
        CHECK( groups[0].name == "Team gold" );
        CHECK( groups[0].score == 7 );
        CHECK( groups[1].name == "Team blue" );
        std::vector< std::string > const gold = { "d", "b" };
        CHECK( Names( players, groups[0] ) == gold );
    }

    TEST_CASE("split: a player alone on a team has no head, placed by their own score among the teams")
    {
        // the local Training game: an AI team of two (3), Armagetron alone (team score 9, own 4), the player alone (-2)
        std::vector< gScoreEntry > players;
        players.push_back( Player( 0, "Player 1", -2, 0, -2 ) );
        players.back().teamName = "Player 1";
        players.back().g = 0;
        players.back().b = 0;
        players.push_back( Player( 0, "Excel", 3, 0, 3 ) );
        players.back().teamName = "AI team";
        players.back().teamB = 0;
        players.push_back( Player( 0, "Armagetron", 4, 0, 9 ) );
        players.back().teamName = "Armagetron";
        players.back().teamR = 3;
        players.push_back( Player( 0, "Outlook", 0, 0, 3 ) );
        players.back().teamName = "AI team";
        players.back().teamB = 0;
        std::vector< gScoreGroup > const groups = gScoreGroups( players );
        REQUIRE( groups.size() == 3 );
        CHECK_FALSE( groups[0].team );
        CHECK( groups[0].score == 4 );
        CHECK( groups[0].r == 15 ); // its own colour, not the team's (3)
        CHECK( Names( players, groups[0] ) == std::vector< std::string >( 1, "Armagetron" ) );
        CHECK( groups[1].team );
        CHECK( groups[1].name == "AI team" );
        std::vector< std::string > const ai = { "Excel", "Outlook" };
        CHECK( Names( players, groups[1] ) == ai );
        CHECK_FALSE( groups[2].team );
        CHECK( Names( players, groups[2] ) == std::vector< std::string >( 1, "Player 1" ) );

        // laid out: one head, the AI team's; 18u above it after Armagetron's row
        gScoreTable table;
        table.players = players;
        gScoreLayout const layout = gScoreLay( table, gScoreWords(), 1280, 720, FONT, &Measure );
        gScoreText const * head = Find( layout, "AI TEAM" );
        gScoreText const * alone = Find( layout, "Armagetron" );
        gScoreText const * outlook = Find( layout, "Outlook" );
        gScoreText const * you = Find( layout, "Player 1" );
        REQUIRE( head );
        REQUIRE( alone );
        REQUIRE( outlook );
        REQUIRE( you );
        CHECK_FALSE( Find( layout, "ARMAGETRON" ) );
        CHECK_FALSE( Find( layout, "PLAYER 1" ) );
        CHECK_FALSE( Find( layout, "1 PLAYER" ) );
        // after Armagetron's row the head has its 18u more above (its line 9u lower: 49.83 px apart at 1280)
        CHECK( head->baseline - alone->baseline == doctest::Approx( 49.83 ).epsilon( .002 ) );
        CHECK( outlook->baseline < you->baseline );
        // the name of a player alone in their own colour, as the swatch; in the AI team the team's
        CHECK( you->rgb == gFeedReadable( 0xff0000 ) );
        CHECK( outlook->rgb == 0xffff00 );
    }

    TEST_CASE("a replay: the teams take the players they have (gScoreTeamMax), so a free-for-all has no heads")
    {
        // live: the server's limit, a team game before its teams fill
        CHECK( gScoreTeamMax( 4, 1, false ) == 4 );
        // a replay: the record's teams as they are, not the local TEAM_MAX_PLAYERS
        CHECK( gScoreTeamMax( 3, 1, true ) == 1 );
        CHECK( gScoreTeamMax( 3, 2, true ) == 2 );

        std::vector< gScoreEntry > players;
        players.push_back( Player( 1, "a", 4, 7 ) );
        players.back().teamMax = gScoreTeamMax( 3, 1, true );
        players.push_back( Player( 2, "b", 6, 8 ) );
        players.back().teamMax = gScoreTeamMax( 3, 1, true );
        std::vector< gScoreGroup > const groups = gScoreGroups( players );
        REQUIRE( groups.size() == 1 );
        CHECK_FALSE( groups[0].team );
    }

    TEST_CASE("a team game (a team takes more than one player): split while every team has one player, each with a head")
    {
        std::vector< gScoreEntry > players;
        players.push_back( Player( 1, "a", 4, 7, 4 ) );
        players.back().teamMax = 4;
        players.back().teamB = 0;
        players.push_back( Player( 2, "b", 6, 8, 6 ) );
        players.back().teamMax = 4;
        players.push_back( Player( 3, "c", 5 ) );
        std::vector< gScoreGroup > const groups = gScoreGroups( players );
        REQUIRE( groups.size() == 3 );
        CHECK( groups[0].team );
        CHECK( groups[0].name == "Team 8" );
        CHECK_FALSE( groups[1].team ); // no team: no head
        CHECK( groups[2].team );
        CHECK( groups[2].name == "Team 7" );
        CHECK( groups[2].b == 0 ); // the team's own colour

        // laid out: both heads; one player says PLAYER
        gScoreTable table;
        table.players = players;
        gScoreLayout const layout = gScoreLay( table, gScoreWords(), 1280, 720, FONT, &Measure );
        CHECK( Find( layout, "TEAM 7" ) );
        CHECK( Find( layout, "TEAM 8" ) );
        CHECK( Find( layout, "1 PLAYER" ) );
    }

    TEST_CASE("the swatch and the name take the colour the cycle is drawn in")
    {
        std::vector< gScoreEntry > players;
        players.push_back( Player( 1, "a", 4, 7, 4 ) );
        players.back().drawRgb = 0x285ad2;
        players.back().teamB = 0;
        players.push_back( Player( 2, "b", 2, 7, 4 ) );
        players.back().teamB = 0;
        gScoreTable table;
        table.players = players;
        gScoreLayout const layout = gScoreLay( table, gScoreWords(), 1280, 720, FONT, &Measure );
        gScoreText const * a = Find( layout, "a" );
        gScoreText const * b = Find( layout, "b" );
        REQUIRE( a );
        REQUIRE( b );
        CHECK( a->rgb == gFeedReadable( 0x285ad2 ) );
        CHECK( b->rgb == 0xffff00 ); // without one, the team's
        bool swatch = false;
        for ( size_t i = 0; i < layout.rects.size(); ++i )
            swatch = swatch || layout.rects[i].rgb == 0x285ad2;
        CHECK( swatch );
    }

    TEST_CASE("names in the page's order: letters without case first, then lower case first")
    {
        CHECK( gScoreNameBefore( "alpha", "Bravo" ) );
        CHECK( gScoreNameBefore( "Alpha", "bravo" ) );
        CHECK( gScoreNameBefore( "ab", "abc" ) );
        CHECK( gScoreNameBefore( "abc", "ABC" ) );
        CHECK_FALSE( gScoreNameBefore( "ABC", "abc" ) );
        CHECK_FALSE( gScoreNameBefore( "same", "same" ) );
    }

    TEST_CASE("words: upper case in Latin-1, colour codes out, UTF-8 to Latin-1")
    {
        CHECK( gScoreUpper( "team blue \xe9t\xe9 \xf7" ) == "TEAM BLUE \xc9T\xc9 \xf7" );
        CHECK( gScoreStripColours( "0xff0000Red0xRESETT team 0x12" ) == "Red team 0x12" );
        CHECK( gScoreLatin1( "Caf\xc3\xa9 \xe2\x88\x92 x" ) == "Caf\xe9 ? x" );
    }

    TEST_CASE("the box, the tabs, the heads and the rows where the page puts them at 1280 x 720")
    {
        gScoreTable table = TeamsRoom();
        // Vex in their own colour, the others white
        table.players[2].r = 12;
        table.players[2].g = 6;
        table.players[2].b = 15;
        gScoreWords const words;
        gScoreLayout const layout = gScoreLay( table, words, 1280, 720, FONT, &Measure );
        float const u = 1280 * .000651f;
        // .gameframe > .sc: 40u from the left, 3.4vh down, 760u wide
        CHECK( layout.x == doctest::Approx( 33.33 ).epsilon( .001 ) );
        CHECK( layout.y == doctest::Approx( 24.47 ).epsilon( .001 ) );
        CHECK( layout.w == doctest::Approx( 633.28 ).epsilon( .001 ) );

        gScoreText const * match = Find( layout, "MATCH" );
        REQUIRE( match );
        CHECK( match->x == doctest::Approx( 60.98 ).epsilon( .001 ) );
        CHECK( match->bold );

        gScoreText const * room = Find( layout, "QUICK PLAY EU 2" );
        gScoreText const * count = Find( layout, "8 PLAYERS" );
        REQUIRE( room );
        REQUIRE( count );
        // the sub line's top at 81.44, its baseline its ascent (13) under it; the count on the right
        CHECK( room->baseline == doctest::Approx( 81.44 + 13 ).epsilon( .001 ) );
        CHECK( count->x + Measure( *count ) == doctest::Approx( 60.98 + 581.3 ).epsilon( .001 ) );

        // the heads' top at 111.09, their ascent 12; the rows from 136.42
        gScoreText const * player = Find( layout, "PLAYER" );
        REQUIRE( player );
        CHECK( player->baseline == doctest::Approx( 111.09 + 12 ).epsilon( .001 ) );
        gScoreText const * blue = Find( layout, "TEAM BLUE" );
        gScoreText const * gold = Find( layout, "TEAM GOLD" );
        REQUIRE( blue );
        REQUIRE( gold );
        // the first team head 52u high, its line box (17 + 7) in its middle; the name after the 20u swatch and 12u
        CHECK( blue->baseline == doctest::Approx( 136.42 + ( 52 * u - 24 ) / 2 + 17 ).epsilon( .002 ) );
        CHECK( blue->x == doctest::Approx( 134.28 ).epsilon( .001 ) );
        // four rows of 44u; the second head has 18u more over its 35 px line box (the 30u score)
        CHECK( gold->baseline == doctest::Approx( 136.42 + 52 * u + 4 * 44 * u + 18 * u + ( 35 - 24 ) / 2.f + 17 ).epsilon( .002 ) );

        // the rows: every one a hairline over it; the player's own a lighter ground; a dead player's swatch faded
        float const firstRow = 136.42f + 52 * u;
        CHECK( RectAt( layout, firstRow, 0x8e9cb0, .3f ) );
        gScoreText const * neon = Find( layout, "NeonCat" );
        REQUIRE( neon );
        CHECK( neon->baseline == doctest::Approx( firstRow + ( 44 * u - 26 ) / 2 + 19 ).epsilon( .002 ) );
        CHECK_FALSE( neon->bold );
        float const youRow = 136.42f + 52 * u + 4 * 44 * u + 18 * u + 35;
        CHECK( RectAt( layout, youRow, 0xf2f4f7, .06f ) );
        gScoreText const * you = Find( layout, "Browser" );
        REQUIRE( you );
        CHECK( you->bold );
        CHECK( Find( layout, "YOU" ) );
        gScoreText const * vex = Find( layout, "Vex" );
        REQUIRE( vex );
        // the names in their team's colour (a team of two or more), the swatches the player's own; waiting to respawn,
        // both faded
        CHECK( vex->rgb == 0x4477ff );
        CHECK( vex->alpha == doctest::Approx( .5f ) );
        bool vexSwatch = false;
        for ( size_t i = 0; i < layout.rects.size(); ++i )
            vexSwatch = vexSwatch || ( layout.rects[i].rgb == 0xcc66ff && std::abs( layout.rects[i].alpha - .3f ) < .001f );
        CHECK( vexSwatch );
        CHECK( neon->rgb == 0x4477ff );
        CHECK( neon->alpha == doctest::Approx( 1.f ) );
        CHECK( you->rgb == 0xffcc00 );
        // the team heads: the swatch and the name in the team's own colour
        CHECK( Find( layout, "TEAM GOLD" )->rgb == 0xffcc00 );

        // the columns: PING ends at the right; each as wide as its widest text, 16u apart
        gScoreText const * ping = Find( layout, "PING" );
        REQUIRE( ping );
        CHECK( ping->x + Measure( *ping ) == doctest::Approx( 642.28 ).epsilon( .001 ) );
        gScoreText const * deaths = Find( layout, "DEATHS" );
        REQUIRE( deaths );
        CHECK( deaths->x + Measure( *deaths ) == doctest::Approx( 642.28 - Measure( *ping ) - 16 * u ).epsilon( .001 ) );

        // as tall as its rows: the last row's foot, 18u and the border
        CHECK( layout.h == doctest::Approx( youRow + 4 * 44 * u + 18 * u + 1 - layout.y ).epsilon( .002 ) );
    }

    TEST_CASE("no teams: no heads; one player says PLAYER; a bot is marked")
    {
        gScoreTable table;
        table.players.push_back( Player( 1, "solo", 3 ) );
        table.players.push_back( Player( 2, "bot", 1 ) );
        table.players.back().bot = true;
        table.players.push_back( Player( 3, "eye", 0 ) );
        table.players.back().spectating = true;
        gScoreWords const words;
        gScoreLayout const layout = gScoreLay( table, words, 1920, 1080, FONT, &Measure );
        CHECK( Find( layout, "2 PLAYERS" ) );
        CHECK( Find( layout, "BOT" ) );
        CHECK_FALSE( Find( layout, "YOU" ) );
        CHECK_FALSE( Find( layout, "eye" ) );
        // u is 0.0651vw, at most 1.25: 40u from the left
        CHECK( layout.x == doctest::Approx( 40 * 1920 * .000651f ) );
    }

    TEST_CASE("more rows than the window holds: the box stops 3.4vh over the foot, the rows past it are left out")
    {
        gScoreTable table;
        for ( int i = 0; i < 40; ++i )
            table.players.push_back( Player( i, "p" + std::to_string( i ), 40 - i ) );
        gScoreWords const words;
        gScoreLayout const layout = gScoreLay( table, words, 1280, 720, FONT, &Measure );
        CHECK( layout.y + layout.h == doctest::Approx( 720 - .034f * 720 ).epsilon( .001 ) );
        CHECK( Find( layout, "p0" ) );
        CHECK_FALSE( Find( layout, "p39" ) );
        for ( size_t i = 0; i < layout.texts.size(); ++i )
            CHECK( layout.texts[i].baseline <= layout.clipBottom );
        for ( size_t i = 0; i < layout.rects.size(); ++i )
            CHECK( layout.rects[i].y + layout.rects[i].h <= layout.y + layout.h + .001f );
    }
}
