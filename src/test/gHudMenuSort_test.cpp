#include "doctest.h"
#include "gHudMenuSort.h"
#include "gHudScoresSort.h"

#include <algorithm>
#include <cmath>

// Tests for the Esc menu's lanes and layout (src/tron/gHudMenuSort.h), the C++ copy of the page's in-game menu on its home
// view (web/page/src/components/GameMenu.tsx, MenuRoom.tsx, src/menuRoom.ts, styles/first-minute.css): the lanes and their
// order, the room's groups, the arrows, and where the browser puts the panels, the lanes, the teams and the rows; a room
// of 8 teams and 32 players on one 1280 x 720 screen.

namespace
{
gMenuPlayer Player( int id, std::string const & name, int score, bool bot = false, bool local = false, int team = -1 )
{
    gMenuPlayer p;
    p.id = id;
    p.name = name;
    p.score = score;
    p.bot = bot;
    p.local = local;
    p.team = team;
    if ( team >= 0 )
    {
        p.teamName = "Team " + std::string( 1, char( 'a' + team ) );
        p.tr = 4 + team;
        p.tg = 8;
        p.tb = 15 - team;
        p.teamScore = 10 * team;
    }
    return p;
}

// Akshar's and Overpass' metrics as the browser takes them
gMenuFontMetrics const FONT = { .99f, .39f, .9f, .3f };

//! every letter half an em wide, and its letter spacing
float Measure( gMenuText const & t )
{
    return t.text.size() * ( .5f + t.spacing ) * t.size;
}

gMenuText const * Find( gMenuLayout const & layout, std::string const & text )
{
    for ( size_t i = 0; i < layout.texts.size(); ++i )
        if ( layout.texts[i].text == text )
            return &layout.texts[i];
    return NULL;
}

//! the first rect of this colour and alpha
gMenuRect const * RectOf( gMenuLayout const & layout, int rgb, float alpha, size_t skip = 0 )
{
    for ( size_t i = 0; i < layout.rects.size(); ++i )
        if ( layout.rects[i].rgb == rgb && std::abs( layout.rects[i].alpha - alpha ) < .001f && skip-- == 0 )
            return &layout.rects[i];
    return NULL;
}

//! the hit of a lane, NULL when it is not in sight
gMenuHit const * HitOf( gMenuLayout const & layout, int lane )
{
    for ( size_t i = 0; i < layout.hits.size(); ++i )
        if ( layout.hits[i].lane == lane )
            return &layout.hits[i];
    return NULL;
}

//! Training at the desktop client's start: the player and two bots
gMenuState Training()
{
    gMenuState state;
    state.local = true;
    state.players.push_back( Player( 3, "Outlook", 3, true ) );
    state.players.push_back( Player( 1, "Player 1", -2, false, true ) );
    state.players.push_back( Player( 2, "Armagetron", 0, true ) );
    return state;
}

//! a room of `teams` teams of four, the local player on team 1; TEAMS, INVITE and FRIENDS lanes too
gMenuState Room( int teams, int size = 4 )
{
    gMenuState state;
    state.room = "The Grid";
    state.teams = state.invite = state.friends = true;
    for ( int i = 0; i < teams * size; ++i )
        state.players.push_back( Player( 100 + i, std::string( "p" ) + char( 'a' + i % 26 ) + char( 'a' + i / 26 ), i, i % 4 == 3, i == 1, i % teams ) );
    return state;
}
}

TEST_SUITE( "gHudMenuSort" )
{
    TEST_CASE( "the lanes in the page's order, the players after them: people by name, then bots" )
    {
        gMenuState state = Training();
        state.players.push_back( Player( 4, "zed", 1 ) );
        state.teams = state.invite = state.friends = state.eventPage = true;
        std::vector< gMenuLane > const lanes = gMenuLanes( state );
        REQUIRE( lanes.size() == 11 );
        gMenuAct const want[7] = { gMenuAct_Resume, gMenuAct_Teams, gMenuAct_EventPage, gMenuAct_Invite, gMenuAct_Friends, gMenuAct_Settings, gMenuAct_Leave };
        for ( int i = 0; i < 7; ++i )
            CHECK( lanes[i].act == want[i] );
        CHECK( lanes[7].player == 1 );
        CHECK( lanes[8].player == 4 );
        CHECK( lanes[9].player == 2 );
        CHECK( lanes[10].player == 3 );
    }

    TEST_CASE( "a room with the lineup: LINEUP under TEAMS" )
    {
        gMenuState state;
        state.teams = state.lineup = true;
        std::vector< gMenuLane > const lanes = gMenuLanes( state );
        REQUIRE( lanes.size() == 5 );
        CHECK( lanes[1].act == gMenuAct_Teams );
        CHECK( lanes[2].act == gMenuAct_Lineup );
        CHECK( lanes[3].act == gMenuAct_Settings );
    }

    TEST_CASE( "CLIPS comes after TEAMS, before EVENT PAGE, and says the page's word" )
    {
        gMenuState state;
        state.teams = state.eventPage = state.clips = true;
        std::vector< gMenuLane > const lanes = gMenuLanes( state );
        REQUIRE( lanes.size() == 6 );
        gMenuAct const want[6] = { gMenuAct_Resume, gMenuAct_Teams, gMenuAct_Clips, gMenuAct_EventPage, gMenuAct_Settings, gMenuAct_Leave };
        for ( int i = 0; i < 6; ++i )
            CHECK( lanes[i].act == want[i] );
        state.clips = false;
        CHECK( gMenuLanes( state ).size() == 5 );
        gMenuWords words;
        CHECK( words.clips == "clips" );
        gMenuWords other = words;
        other.clips = "clips!";
        CHECK_FALSE( other == words );
    }

    TEST_CASE( "LINEUP and CLIPS both: TEAMS, LINEUP, CLIPS" )
    {
        gMenuState state;
        state.teams = state.lineup = state.clips = true;
        std::vector< gMenuLane > const lanes = gMenuLanes( state );
        REQUIRE( lanes.size() == 6 );
        CHECK( lanes[1].act == gMenuAct_Teams );
        CHECK( lanes[2].act == gMenuAct_Lineup );
        CHECK( lanes[3].act == gMenuAct_Clips );
    }

    TEST_CASE( "a room with nothing more: RESUME, SETTINGS, LEAVE THE GAME" )
    {
        gMenuState state;
        std::vector< gMenuLane > const lanes = gMenuLanes( state );
        REQUIRE( lanes.size() == 3 );
        CHECK( lanes[0].act == gMenuAct_Resume );
        CHECK( lanes[1].act == gMenuAct_Settings );
        CHECK( lanes[2].act == gMenuAct_Leave );
    }

    TEST_CASE( "a team game: groups by team, the own team first, the players on no team last" )
    {
        gMenuState state = Room( 3 );
        state.players.push_back( Player( 300, "watcher", 0 ) );
        std::vector< gMenuGroup > const groups = gMenuGroups( state.players );
        REQUIRE( groups.size() == 4 );
        CHECK( groups[0].team == 1 );
        CHECK( groups[0].own );
        CHECK( groups[1].team == 0 );
        CHECK( groups[2].team == 2 );
        CHECK( groups[3].team == -1 );
        CHECK( groups[3].head );
        // the lanes follow the groups: the own team's players first
        std::vector< gMenuLane > const lanes = gMenuLanes( state );
        CHECK( lanes[6].player == state.players[ groups[0].players[0] ].id );
        // teams of one: no team game, one group with no head
        std::vector< gMenuGroup > const ffa = gMenuGroups( Room( 6, 1 ).players );
        REQUIRE( ffa.size() == 1 );
        CHECK( !ffa[0].head );
    }

    TEST_CASE( "the arrows go round at the ends" )
    {
        CHECK( gMenuMove( 0, 5, false ) == 1 );
        CHECK( gMenuMove( 4, 5, false ) == 0 );
        CHECK( gMenuMove( 0, 5, true ) == 4 );
        CHECK( gMenuMove( -1, 5, true ) == 4 );
        CHECK( gMenuMove( 0, 0, true ) == 0 );
    }

    TEST_CASE( "1600 x 900: the panels, the lanes and the way out where the page puts them" )
    {
        gMenuWords const words;
        gMenuLayout const layout = gMenuLay( Training(), words, 0, 0, 1600, 900, FONT, &Measure );
        float const u = 1600 * .000651f;
        // .gm at 40u; a small menu starts at 26.5vh; the actions' box 340u wide
        gMenuRect const * box = RectOf( layout, 0x080b10, .9f );
        REQUIRE( box );
        CHECK( box->x == doctest::Approx( 40 * u ) );
        CHECK( box->y == doctest::Approx( 238.5f ) );
        CHECK( box->w == doctest::Approx( 340 * u ) );
        // three 64u lanes in 20u + 10u of padding
        CHECK( box->h == doctest::Approx( 2 + 30 * u + 3 * 64 * u ) );
        // RESUME focused: the near-black ground over the lane, 22u in, and the 4u ink bar at its left
        gMenuRect const * focus = RectOf( layout, 0x040609, .96f );
        REQUIRE( focus );
        CHECK( focus->x == doctest::Approx( 40 * u + 1 + 22 * u ) );
        CHECK( focus->y == doctest::Approx( 238.5f + 1 + 20 * u ) );
        CHECK( focus->w == doctest::Approx( 340 * u - 2 - 44 * u ) );
        CHECK( focus->h == doctest::Approx( 64 * u ) );
        gMenuText const * resume = Find( layout, "RESUME" );
        REQUIRE( resume );
        CHECK( resume->face == gMenuFace_LabelBold );
        CHECK( resume->rgb == 0xf2f4f7 );
        CHECK( resume->x == doctest::Approx( focus->x + 30 * u ) );
        gMenuText const * settings = Find( layout, "SETTINGS" );
        REQUIRE( settings );
        CHECK( settings->face == gMenuFace_Label );
        CHECK( settings->rgb == 0xb3bfcf );
        CHECK( settings->baseline - resume->baseline == doctest::Approx( 64 * u ) );
        // the room's box 8u after it, one 300u column, then the way out 8u after that
        gMenuRect const * players = RectOf( layout, 0x080b10, .9f, 1 );
        REQUIRE( players );
        CHECK( players->x == doctest::Approx( 40 * u + 348 * u ) );
        CHECK( players->w == doctest::Approx( 300 * u + 2 + 48 * u ) );
        CHECK( layout.columns == 1 );
        gMenuRect const * close = RectOf( layout, 0x080b10, .6f );
        REQUIRE( close );
        CHECK( close->x == doctest::Approx( players->x + players->w + 8 * u ) );
        CHECK( close->h == doctest::Approx( 50 * u ) );
        CHECK( layout.strokes.size() == 2 );
        CHECK( Find( layout, "ESC" ) );
        // the head and the rows: people by name, then bots; 32u apart, no heads (Training has no team game)
        CHECK( Find( layout, "PLAYERS (3)" ) );
        CHECK( Find( layout, "training" ) );
        gMenuText const * you = Find( layout, "Player 1" );
        gMenuText const * bot = Find( layout, "Armagetron" );
        gMenuText const * last = Find( layout, "Outlook" );
        REQUIRE( you );
        REQUIRE( bot );
        REQUIRE( last );
        CHECK( bot->baseline - you->baseline == doctest::Approx( 32 * u ) );
        CHECK( last->baseline - bot->baseline == doctest::Approx( 32 * u ) );
        CHECK( you->face == gMenuFace_LabelBold );
        CHECK( Find( layout, "YOU" ) );
        CHECK( Find( layout, "-2" ) );
        CHECK( !Find( layout, "YOUR TEAM" ) );
    }

    TEST_CASE( "the lanes' words fit in bold, all at one size: LEAVE THE GAME focused is not cut" )
    {
        gMenuWords const words;
        // bold letters wider than the regular ones, as Akshar's are
        gMenuMeasure const wide = []( gMenuText const & t ) { return t.text.size() * ( ( t.face == gMenuFace_LabelBold ? .62f : .5f ) + t.spacing ) * t.size; };
        float const u = 1600 * .000651f;
        float const right = 40 * u + 1 + 22 * u + 340 * u - 2 - 44 * u - 16 * u;
        for ( int focus = 0; focus < 3; ++focus )
        {
            gMenuLayout const layout = gMenuLay( Training(), words, focus, 0, 1600, 900, FONT, wide );
            gMenuText const * resume = Find( layout, "RESUME" );
            gMenuText const * settings = Find( layout, "SETTINGS" );
            gMenuText const * leave = Find( layout, "LEAVE THE GAME" );
            REQUIRE( resume );
            REQUIRE( settings );
            REQUIRE( leave );
            CHECK( leave->size < 32 * u );
            CHECK( resume->size == leave->size );
            CHECK( settings->size == leave->size );
            gMenuText bold = *leave;
            bold.face = gMenuFace_LabelBold;
            CHECK( leave->x + wide( bold ) <= right + .01f );
        }
    }

    TEST_CASE( "a focused player: their row is the lane with the ground, in SemiBold" )
    {
        gMenuWords const words;
        gMenuLayout const layout = gMenuLay( Training(), words, 4, 0, 1600, 900, FONT, &Measure );
        gMenuText const * bot = Find( layout, "Armagetron" );
        REQUIRE( bot );
        CHECK( bot->face == gMenuFace_LabelBold );
        CHECK( Find( layout, "RESUME" )->face == gMenuFace_Label );
        gMenuRect const * focus = RectOf( layout, 0x040609, .96f );
        REQUIRE( focus );
        CHECK( focus->h == doctest::Approx( 32 * 1600 * .000651f ) );
    }

    TEST_CASE( "8 teams of 4 at 1280 x 720: every lane and every player in sight, no scroll, teams in columns" )
    {
        gMenuWords const words;
        gMenuState const state = Room( 8 );
        gMenuLayout const layout = gMenuLay( state, words, 0, 0, 1280, 720, FONT, &Measure );
        std::vector< gMenuLane > const lanes = gMenuLanes( state );
        REQUIRE( lanes.size() == 6 + 32 );
        CHECK( layout.columns >= 2 );
        CHECK( layout.columns <= 3 );
        CHECK( layout.scrollMost == 0 );
        for ( size_t i = 0; i < lanes.size(); ++i )
        {
            gMenuHit const * hit = HitOf( layout, int( i ) );
            REQUIRE( hit );
            CHECK( hit->y >= 0 );
            CHECK( hit->y + hit->h <= 720 );
            CHECK( hit->x + hit->w <= 1280 );
        }
        // every panel inside the window less its 40u margins
        float const u = gScoreUnit( 1280 );
        for ( size_t i = 0; i < layout.hits.size(); ++i )
        {
            CHECK( layout.hits[i].y >= 40 * u - .5f );
            CHECK( layout.hits[i].y + layout.hits[i].h <= 720 - 40 * u + .5f );
        }
        // the heads: the own team first with YOUR TEAM, every team's name, its count and score
        CHECK( Find( layout, "YOUR TEAM" ) );
        for ( int t = 0; t < 8; ++t )
            CHECK( Find( layout, gScoreUpper( "Team " + std::string( 1, char( 'a' + t ) ) ) ) );
        gMenuText const * own = Find( layout, "TEAM B" );
        gMenuText const * other = Find( layout, "TEAM A" );
        REQUIRE( own );
        REQUIRE( other );
        CHECK( own->baseline < other->baseline + .01f );
        CHECK( Find( layout, "70" ) );
    }

    TEST_CASE( "16 teams of 4 at 1280 x 720: three columns, the list scrolls, the lanes stay" )
    {
        gMenuWords const words;
        gMenuState const state = Room( 16 );
        gMenuLayout const top = gMenuLay( state, words, 0, 0, 1280, 720, FONT, &Measure );
        CHECK( top.columns == 3 );
        CHECK( top.scrollMost > 0 );
        for ( int i = 0; i < 6; ++i )
        {
            gMenuHit const * hit = HitOf( top, i );
            REQUIRE( hit );
            CHECK( hit->y + hit->h <= 720 );
        }
        // the last player focused: the list scrolls to them; back to RESUME, it keeps where it was
        int const last = int( gMenuLanes( state ).size() ) - 1;
        gMenuLayout const end = gMenuLay( state, words, last, 0, 1280, 720, FONT, &Measure );
        CHECK( end.scroll > 0 );
        REQUIRE( HitOf( end, last ) );
        gMenuLayout const back = gMenuLay( state, words, 0, end.scroll, 1280, 720, FONT, &Measure );
        CHECK( back.scroll == doctest::Approx( end.scroll ) );
        // the wheel: 100 px a notch, and the focus does not pull it back when the keys did not move it
        float const scroll = gMenuWheel( top, 0, 1 );
        CHECK( scroll == doctest::Approx( std::min( 100.f, top.scrollMost ) ) );
        CHECK( gMenuWheel( top, scroll, -5 ) == 0 );
        CHECK( gMenuWheel( top, 0, 1000 ) == doctest::Approx( top.scrollMost ) );
        gMenuLayout const wheeled = gMenuLay( state, words, 6, scroll, 1280, 720, FONT, &Measure, false );
        CHECK( wheeled.scroll == doctest::Approx( scroll ) );
        gMenuLayout const keys = gMenuLay( state, words, 6, scroll, 1280, 720, FONT, &Measure, true );
        CHECK( keys.scroll == 0 );
    }

    TEST_CASE( "Left and Right: the next column or panel at the same height" )
    {
        gMenuWords const words;
        gMenuState const state = Room( 8 );
        gMenuLayout const layout = gMenuLay( state, words, 0, 0, 1280, 720, FONT, &Measure );
        // from RESUME right: a player in the first column; on to the second column; back left to the first, to the lanes
        int const a = gMenuAcross( layout, 0, false );
        CHECK( a >= 6 );
        int const b = gMenuAcross( layout, a, false );
        CHECK( b != a );
        CHECK( HitOf( layout, b )->x > HitOf( layout, a )->x );
        CHECK( HitOf( layout, gMenuAcross( layout, b, true ) )->x == doctest::Approx( HitOf( layout, a )->x ) );
        CHECK( gMenuAcross( layout, a, true ) < 6 );
        // nothing further left
        CHECK( gMenuAcross( layout, 0, true ) == 0 );
    }

    TEST_CASE( "the mouse finds the lanes, the rows, the way out and the panels; off the menu is nothing" )
    {
        gMenuWords const words;
        gMenuLayout const layout = gMenuLay( Training(), words, 0, 0, 1600, 900, FONT, &Measure );
        float const u = 1600 * .000651f;
        float const laneX = 40 * u + 1 + 22 * u, laneY = 238.5f + 1 + 20 * u;
        CHECK( gMenuHitAt( layout, laneX + 10, laneY + 10 ) == 0 );
        CHECK( gMenuHitAt( layout, laneX + 10, laneY + 64 * u + 10 ) == 1 );
        CHECK( gMenuHitAt( layout, laneX + 10, laneY + 2 * 64 * u + 10 ) == 2 );
        // the panel's padding above the lanes: the panel, inert
        CHECK( gMenuHitAt( layout, laneX + 10, 238.5f + 5 ) == gMenuHit_Panel );
        // the first row: Player 1, after RESUME, SETTINGS, LEAVE THE GAME
        gMenuText const * you = Find( layout, "Player 1" );
        REQUIRE( you );
        CHECK( gMenuHitAt( layout, you->x, you->baseline - 5 ) == 3 );
        gMenuRect const * close = RectOf( layout, 0x080b10, .6f );
        REQUIRE( close );
        CHECK( gMenuHitAt( layout, close->x + 5, close->y + 5 ) == gMenuHit_Close );
        CHECK( gMenuHitAt( layout, 1500, 800 ) == gMenuHit_None );
        // three rows fit: nothing to scroll
        CHECK( gMenuWheel( layout, 0, 3 ) == 0 );
    }

    TEST_CASE( "the invite's answer wraps under the lanes; the link breaks anywhere" )
    {
        gMenuState state = Training();
        state.invite = true;
        state.notice = "Link copied. Anyone with it can join this room:";
        state.link = "https://retrocycles.io/?join=abcdefghijklmnopqrstuvwxyz0123456789";
        gMenuWords const words;
        gMenuLayout const layout = gMenuLay( state, words, 2, 0, 1600, 900, FONT, &Measure );
        int lines = 0;
        for ( size_t i = 0; i < layout.texts.size(); ++i )
            if ( layout.texts[i].face == gMenuFace_Ui )
                ++lines;
        CHECK( lines >= 4 );
        CHECK( Find( layout, "INVITE" ) );
    }

    TEST_CASE( "the page's Polish words keep their letters: bytes 0x80..0x8F, capitals with gScoreUpper" )
    {
        // "OPUŚĆ GRĘ", "opuść grę" in UTF-8
        CHECK( gMenuWord( "OPU\xc5\x9a\xc4\x86 GR\xc4\x98" ) == "OPU\x8a\x82 GR\x84" );
        CHECK( gScoreUpper( gMenuWord( "opu\xc5\x9b\xc4\x87 gr\xc4\x99" ) ) == "OPU\x8a\x82 GR\x84" );
        // Latin-1 stays; another letter is "?"; a broken sequence too
        CHECK( gMenuWord( "Men\xc3\xbc" ) == "Men\xfc" );
        CHECK( gMenuWord( "\xc5\x90" ) == "?" );
        CHECK( gMenuWord( "a\xc5" ) == "a?" );
        CHECK( gScoreUpper( "\x8f\x8e\x87" ) == "\x8e\x8e\x86" );
    }

    TEST_CASE( "a small window: one column, the way out above the panels, the room ends above the window's edge" )
    {
        gMenuWords const words;
        for ( int big = 0; big < 2; ++big )
        {
            gMenuLayout const layout = gMenuLay( big ? Room( 8 ) : Training(), words, 0, 0, 640, 480, FONT, &Measure );
            gMenuRect const * close = RectOf( layout, 0x080b10, .6f );
            gMenuRect const * box = RectOf( layout, 0x080b10, .9f );
            gMenuRect const * players = RectOf( layout, 0x080b10, .9f, 1 );
            REQUIRE( close );
            REQUIRE( box );
            REQUIRE( players );
            CHECK( close->y < box->y );
            CHECK( box->y + box->h < players->y );
            CHECK( box->x == doctest::Approx( .04f * 640 ) );
            CHECK( players->y + players->h <= .97f * 480 + .5f );
            CHECK( layout.columns == 1 );
        }
    }
}
