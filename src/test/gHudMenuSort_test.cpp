#include "doctest.h"
#include "gHudMenuSort.h"
#include "gHudScoresSort.h"

#include <cmath>

// Tests for the Esc menu's lanes and layout (src/tron/gHudMenuSort.h), the C++ copy of the page's in-game menu on its home
// view (web/page/src/components/GameMenu.tsx, styles/first-minute.css): the lanes and their order, the arrows, and where
// the browser puts the panels, the lanes and the rows (measured on the desktop client's page menu at 1600 x 900).

namespace
{
gMenuPlayer Player( int id, std::string const & name, int score, bool bot = false, bool local = false )
{
    gMenuPlayer p;
    p.id = id;
    p.name = name;
    p.score = score;
    p.bot = bot;
    p.local = local;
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

    TEST_CASE( "a room with nothing more: RESUME, SETTINGS, LEAVE THE GAME" )
    {
        gMenuState state;
        std::vector< gMenuLane > const lanes = gMenuLanes( state );
        REQUIRE( lanes.size() == 3 );
        CHECK( lanes[0].act == gMenuAct_Resume );
        CHECK( lanes[1].act == gMenuAct_Settings );
        CHECK( lanes[2].act == gMenuAct_Leave );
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
        // .gm at 40u, 26.5vh; the actions' box 388u wide
        gMenuRect const * box = RectOf( layout, 0x080b10, .9f );
        REQUIRE( box );
        CHECK( box->x == doctest::Approx( 40 * u ) );
        CHECK( box->y == doctest::Approx( 238.5f ) );
        CHECK( box->w == doctest::Approx( 388 * u ) );
        // three 86u lanes in 26u + 12u of padding (captured: 239 to 548)
        CHECK( box->h == doctest::Approx( 2 + 38 * u + 3 * 86 * u ) );
        // RESUME focused: the near-black ground over the lane, 32u in, and the 4u ink bar at its left
        gMenuRect const * focus = RectOf( layout, 0x040609, .96f );
        REQUIRE( focus );
        CHECK( focus->x == doctest::Approx( 40 * u + 1 + 32 * u ) );
        CHECK( focus->y == doctest::Approx( 238.5f + 1 + 26 * u ) );
        CHECK( focus->w == doctest::Approx( 388 * u - 2 - 60 * u ) );
        CHECK( focus->h == doctest::Approx( 86 * u ) );
        gMenuText const * resume = Find( layout, "RESUME" );
        REQUIRE( resume );
        CHECK( resume->face == gMenuFace_LabelBold );
        CHECK( resume->rgb == 0xf2f4f7 );
        CHECK( resume->x == doctest::Approx( focus->x + 34 * u ) );
        CHECK( resume->size == doctest::Approx( 40 * u ) );
        gMenuText const * settings = Find( layout, "SETTINGS" );
        REQUIRE( settings );
        CHECK( settings->face == gMenuFace_Label );
        CHECK( settings->rgb == 0xb3bfcf );
        CHECK( settings->baseline - resume->baseline == doctest::Approx( 86 * u ) );
        // the players' box 8u after it, 441u wide, then the way out 8u after that (captured: 454, 913, 922)
        gMenuRect const * players = RectOf( layout, 0x080b10, .9f, 1 );
        REQUIRE( players );
        CHECK( players->x == doctest::Approx( 40 * u + 396 * u ) );
        CHECK( players->w == doctest::Approx( 441 * u ) );
        gMenuRect const * close = RectOf( layout, 0x080b10, .6f );
        REQUIRE( close );
        CHECK( close->x == doctest::Approx( 40 * u + 396 * u + 449 * u ) );
        CHECK( close->h == doctest::Approx( 50 * u ) );
        CHECK( layout.strokes.size() == 2 );
        CHECK( Find( layout, "ESC" ) );
        // the head and the rows: people by name, then bots; the marks after the names
        CHECK( Find( layout, "PLAYERS (3)" ) );
        CHECK( Find( layout, "training" ) );
        gMenuText const * you = Find( layout, "Player 1" );
        gMenuText const * bot = Find( layout, "Armagetron" );
        gMenuText const * last = Find( layout, "Outlook" );
        REQUIRE( you );
        REQUIRE( bot );
        REQUIRE( last );
        CHECK( bot->baseline - you->baseline == doctest::Approx( 62 * u ) );
        CHECK( last->baseline - bot->baseline == doctest::Approx( 62 * u ) );
        CHECK( Find( layout, "YOU" ) );
        CHECK( Find( layout, "-2" ) );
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
        CHECK( focus->h == doctest::Approx( 62 * 1600 * .000651f ) );
    }

    TEST_CASE( "a long room scrolls its list to the focused row" )
    {
        gMenuState state;
        for ( int i = 0; i < 30; ++i )
            state.players.push_back( Player( i + 1, std::string( "p" ) + char( 'a' + i % 26 ) + char( 'a' + i / 26 ), i ) );
        gMenuWords const words;
        gMenuLayout const top = gMenuLay( state, words, 0, 0, 1600, 900, FONT, &Measure );
        CHECK( top.scroll == 0 );
        // the last player
        gMenuLayout const end = gMenuLay( state, words, 3 + 29, 0, 1600, 900, FONT, &Measure );
        CHECK( end.scroll > 0 );
        // the box never reaches past 68vh
        gMenuRect const * players = RectOf( end, 0x080b10, .9f, 1 );
        REQUIRE( players );
        CHECK( players->h <= .68f * 900 + .5f );
        // and back to RESUME: the list keeps where it was
        gMenuLayout const back = gMenuLay( state, words, 0, end.scroll, 1600, 900, FONT, &Measure );
        CHECK( back.scroll == doctest::Approx( end.scroll ) );
    }

    TEST_CASE( "the mouse finds the lanes, the rows, the way out and the panels; off the menu is nothing" )
    {
        gMenuWords const words;
        gMenuLayout const layout = gMenuLay( Training(), words, 0, 0, 1600, 900, FONT, &Measure );
        float const u = 1600 * .000651f;
        float const laneX = 40 * u + 1 + 32 * u, laneY = 238.5f + 1 + 26 * u;
        CHECK( gMenuHitAt( layout, laneX + 10, laneY + 10 ) == 0 );
        CHECK( gMenuHitAt( layout, laneX + 10, laneY + 86 * u + 10 ) == 1 );
        CHECK( gMenuHitAt( layout, laneX + 10, laneY + 2 * 86 * u + 10 ) == 2 );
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

    TEST_CASE( "the wheel scrolls a long list 100 px a notch, and the focus does not pull it back" )
    {
        gMenuState state;
        for ( int i = 0; i < 30; ++i )
            state.players.push_back( Player( i + 1, std::string( "p" ) + char( 'a' + i % 26 ) + char( 'a' + i / 26 ), i ) );
        gMenuWords const words;
        gMenuLayout const top = gMenuLay( state, words, 0, 0, 1600, 900, FONT, &Measure );
        float const scroll = gMenuWheel( top, 0, 2 );
        CHECK( scroll == doctest::Approx( 200 ) );
        CHECK( gMenuWheel( top, scroll, -5 ) == 0 );
        CHECK( gMenuWheel( top, 0, 1000 ) == doctest::Approx( top.scrollMost ) );
        // the first row focused, out of sight after the wheel: it stays out of sight when the keys did not move it
        gMenuLayout const wheeled = gMenuLay( state, words, 3, scroll, 1600, 900, FONT, &Measure, false );
        CHECK( wheeled.scroll == doctest::Approx( 200 ) );
        gMenuLayout const keys = gMenuLay( state, words, 3, scroll, 1600, 900, FONT, &Measure, true );
        CHECK( keys.scroll == 0 );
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

    TEST_CASE( "a small window: one column, the way out above the panels" )
    {
        gMenuWords const words;
        gMenuLayout const layout = gMenuLay( Training(), words, 0, 0, 640, 480, FONT, &Measure );
        gMenuRect const * close = RectOf( layout, 0x080b10, .6f );
        gMenuRect const * box = RectOf( layout, 0x080b10, .9f );
        gMenuRect const * players = RectOf( layout, 0x080b10, .9f, 1 );
        REQUIRE( close );
        REQUIRE( box );
        REQUIRE( players );
        CHECK( close->y < box->y );
        CHECK( box->y + box->h < players->y );
        CHECK( box->x == doctest::Approx( .04f * 640 ) );
        CHECK( players->y + players->h <= .96f * 480 + .5f );
    }
}
