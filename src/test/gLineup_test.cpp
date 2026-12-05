// The lineup: the message's words and the rules of a move (gLineup.h), both sides.

#include "doctest.h"

#include "gLineup.h"

#include "MockConsole.h"

#include <string>
#include <vector>

namespace
{
gLineup::Plan TwoTeams( std::vector< unsigned short > gold, std::vector< unsigned short > blue, std::vector< unsigned short > spec, unsigned short max = 3 )
{
    gLineup::Plan plan;
    gLineup::Team a, b;
    a.id = 100;
    a.max = max;
    a.players = gold;
    b.id = 101;
    b.max = max;
    b.players = blue;
    plan.teams.push_back( a );
    plan.teams.push_back( b );
    plan.spectators = spec;
    return plan;
}

gLineup::Move Place( unsigned short player, int team, int place = -1 )
{
    gLineup::Move m;
    m.kind = gLineup::Move::Place;
    m.player = player;
    m.team = team;
    m.place = place;
    return m;
}

gLineup::Move Swap( unsigned short a, unsigned short b )
{
    gLineup::Move m;
    m.kind = gLineup::Move::Swap;
    m.player = a;
    m.other = b;
    return m;
}
}

TEST_SUITE( "gLineup" )
{
    TEST_CASE( "the state goes through its words whole, and a damaged message does not decode" )
    {
        gLineup::State state;
        state.on = true;
        state.canManage = true;
        state.revision = 70000;
        state.plan = TwoTeams( { 1, 2, 3 }, { 4, 5 }, { 6, 7 } );
        state.leaders = { 1, 4 };
        std::vector< unsigned short > words;
        gLineup::Encode( state, words );

        gLineup::State back;
        REQUIRE( gLineup::Decode( words.data(), words.size(), back ) );
        CHECK( back.on );
        CHECK( back.canManage );
        CHECK( 70000 == back.revision );
        CHECK( back.plan == state.plan );
        CHECK( back.leaders == state.leaders );
        CHECK( std::string( "{\"on\":true,\"canManage\":true,\"revision\":70000,\"teams\":[{\"id\":100,\"max\":3,\"players\":[1,2,3]},"
                            "{\"id\":101,\"max\":3,\"players\":[4,5]}],\"spectators\":[6,7],\"leaders\":[1,4]}" ) == gLineup::Json( state ) );

        // one word short, one too many, another version, a count past the end
        CHECK( !gLineup::Decode( words.data(), words.size() - 1, back ) );
        std::vector< unsigned short > longer = words;
        longer.push_back( 9 );
        CHECK( !gLineup::Decode( longer.data(), longer.size(), back ) );
        std::vector< unsigned short > other = words;
        other[ 0 ] = 2;
        CHECK( !gLineup::Decode( other.data(), other.size(), back ) );
        std::vector< unsigned short > counted = words;
        counted[ 7 ] = 60;
        CHECK( !gLineup::Decode( counted.data(), counted.size(), back ) );
        // too many teams
        std::vector< unsigned short > teams = words;
        teams[ 4 ] = 17;
        CHECK( !gLineup::Decode( teams.data(), teams.size(), back ) );

        // a room with LINEUP 0: no lineup
        gLineup::State off;
        gLineup::Encode( off, words );
        REQUIRE( gLineup::Decode( words.data(), words.size(), back ) );
        CHECK( !back.on );
        CHECK( back.plan.teams.empty() );
    }

    TEST_CASE( "a player below the leaders' level moves only themselves: to a place, to the spectators, or in a swap" )
    {
        gLineup::Plan const plan = TwoTeams( { 1, 2 }, { 4, 5 }, { 7 } );
        // player 2 moves player 1: no
        CHECK( gLineup::Result_SelfOnly == gLineup::Check( plan, Place( 1, 1 ), 2, false ) );
        CHECK( gLineup::Result_SelfOnly == gLineup::Check( plan, Swap( 1, 4 ), 2, false ) );
        // themselves: yes
        CHECK( gLineup::Result_Ok == gLineup::Check( plan, Place( 2, 1, 0 ), 2, false ) );
        CHECK( gLineup::Result_Ok == gLineup::Check( plan, Place( 2, -1 ), 2, false ) );
        CHECK( gLineup::Result_Ok == gLineup::Check( plan, Swap( 2, 5 ), 2, false ) );
        CHECK( gLineup::Result_Ok == gLineup::Check( plan, Swap( 5, 2 ), 2, false ) );
        // a leader moves anyone
        CHECK( gLineup::Result_Ok == gLineup::Check( plan, Place( 1, 1 ), 2, true ) );
        CHECK( gLineup::Result_Ok == gLineup::Check( plan, Swap( 1, 7 ), 2, true ) );
        // who is not in the lineup, a team it does not have
        CHECK( gLineup::Result_NoPlayer == gLineup::Check( plan, Place( 9, 0 ), 9, true ) );
        CHECK( gLineup::Result_NoPlayer == gLineup::Check( plan, Swap( 1, 9 ), 1, true ) );
        CHECK( gLineup::Result_NoTeam == gLineup::Check( plan, Place( 1, 2 ), 1, true ) );
    }

    TEST_CASE( "below the leaders' level a swap is team player for team player: never with a spectator" )
    {
        gLineup::Plan const plan = TwoTeams( { 1, 2, 3 }, { 4, 5 }, { 7 } );
        // a spectator into a full team, or into a team with room, by a swap: no; nor a team player with a spectator
        CHECK( gLineup::Result_SpectatorSwap == gLineup::Check( plan, Swap( 7, 2 ), 7, false ) );
        CHECK( gLineup::Result_SpectatorSwap == gLineup::Check( plan, Swap( 7, 4 ), 7, false ) );
        CHECK( gLineup::Result_SpectatorSwap == gLineup::Check( plan, Swap( 2, 7 ), 2, false ) );
        // team for team, and inside a team: yes
        CHECK( gLineup::Result_Ok == gLineup::Check( plan, Swap( 2, 4 ), 2, false ) );
        CHECK( gLineup::Result_Ok == gLineup::Check( plan, Swap( 2, 3 ), 2, false ) );
        // a spectator puts themselves on an open place, a team player goes to the spectators: yes
        CHECK( gLineup::Result_Ok == gLineup::Check( plan, Place( 7, 1 ), 7, false ) );
        CHECK( gLineup::Result_Ok == gLineup::Check( plan, Place( 2, -1 ), 2, false ) );
        // a leader swaps anyone
        CHECK( gLineup::Result_Ok == gLineup::Check( plan, Swap( 7, 2 ), 1, true ) );
    }

    TEST_CASE( "a full team takes a player only in a swap; inside it the places still change" )
    {
        gLineup::Plan const plan = TwoTeams( { 1, 2, 3 }, { 4, 5 }, { 7 } );
        // gold is full (3 of 3)
        CHECK( gLineup::Result_Full == gLineup::Check( plan, Place( 4, 0, 1 ), 4, true ) );
        CHECK( gLineup::Result_Full == gLineup::Check( plan, Place( 7, 0 ), 7, true ) );
        CHECK( gLineup::Result_Ok == gLineup::Check( plan, Swap( 7, 2 ), 7, true ) );
        CHECK( gLineup::Result_Ok == gLineup::Check( plan, Place( 3, 0, 0 ), 3, true ) );
        // blue has room
        CHECK( gLineup::Result_Ok == gLineup::Check( plan, Place( 7, 1, 0 ), 7, true ) );

        gLineup::Plan swapped = gLineup::Apply( plan, Swap( 7, 2 ) );
        CHECK( ( std::vector< unsigned short >{ 1, 7, 3 } ) == swapped.teams[ 0 ].players );
        CHECK( ( std::vector< unsigned short >{ 2 } ) == swapped.spectators );
        swapped = gLineup::Apply( plan, Swap( 1, 5 ) );
        CHECK( ( std::vector< unsigned short >{ 5, 2, 3 } ) == swapped.teams[ 0 ].players );
        CHECK( ( std::vector< unsigned short >{ 4, 1 } ) == swapped.teams[ 1 ].players );
    }

    TEST_CASE( "a place pushes the players after it down; a move that changes nothing is said so" )
    {
        gLineup::Plan const plan = TwoTeams( { 1, 2, 3 }, { 4 }, { 7, 8 }, 6 );
        CHECK( ( std::vector< unsigned short >{ 4, 7 } ) == gLineup::Apply( plan, Place( 7, 1 ) ).teams[ 1 ].players );
        CHECK( ( std::vector< unsigned short >{ 7, 4 } ) == gLineup::Apply( plan, Place( 7, 1, 0 ) ).teams[ 1 ].players );
        CHECK( ( std::vector< unsigned short >{ 3, 1, 2 } ) == gLineup::Apply( plan, Place( 3, 0, 0 ) ).teams[ 0 ].players );
        CHECK( ( std::vector< unsigned short >{ 2, 3, 1 } ) == gLineup::Apply( plan, Place( 1, 0, 9 ) ).teams[ 0 ].players );
        gLineup::Plan const out = gLineup::Apply( plan, Place( 2, -1 ) );
        CHECK( ( std::vector< unsigned short >{ 1, 3 } ) == out.teams[ 0 ].players );
        CHECK( ( std::vector< unsigned short >{ 7, 8, 2 } ) == out.spectators );

        CHECK( gLineup::Result_NoChange == gLineup::Check( plan, Place( 2, 0, 1 ), 2, false ) );
        CHECK( gLineup::Result_NoChange == gLineup::Check( plan, Place( 3, 0 ), 3, false ) );
        CHECK( gLineup::Result_NoChange == gLineup::Check( plan, Place( 7, -1 ), 7, false ) );
        CHECK( gLineup::Result_NoChange == gLineup::Check( plan, Swap( 7, 8 ), 7, false ) );
        CHECK( gLineup::Result_NoChange == gLineup::Check( plan, Swap( 1, 1 ), 1, false ) );
    }
}
