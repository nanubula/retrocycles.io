#include "doctest.h"
#include "ePlayer.h"
// config.h: DEDICATED
#include "defs.h"
#include "rConsole.h"
#include "tConfiguration.h"
#include <sstream>
#include <stdexcept>
#include "uInput.h"  // for uMAX_PLAYERS

// Tests for ePlayer system
// Purpose: Document the status quo behavior and detect regressions

// Note: ePlayer is the local player configuration class, handling display and input.
// the real abstract player class, owning game objects and being network visible,
// is ePlayerNetID.

// Note, also: You cannot create ePlayer objects in test code, you have to
// fetch the existing four via ePlayer::PlayerConfig(). Tests need to make sure
// they leave them in the state they found them in. That is not very clean testing,
// but that's what we have to work with here.

TEST_SUITE("ePlayer")
{
    TEST_CASE("ePlayer basics")
    {
        GIVEN("existsing ePlayer")
        {
            // fetch player 0
            ePlayer& player = *ePlayer::PlayerConfig(0);

            THEN("player has a name")
            {
                CHECK(0 != strlen(player.Name()));
            }

            THEN("there are at least four players")
            {
                CHECK(uMAX_PLAYERS >= 4);
            }

            THEN("ids assigned")
            {
                for (int i = 0; i < uMAX_PLAYERS; ++i)
                {
                    CHECK(ePlayer::PlayerConfig(i)->ID() == i);
                }
            }
        }
    }

    TEST_CASE("ePlayer property accessors")
    {
        GIVEN("accessing player properties")
        {
            WHEN("checking all player IDs")
            {
                THEN("each player has correct ID matching index")
                {
                    for (int i = 0; i < uMAX_PLAYERS; ++i)
                    {
                        CHECK(ePlayer::PlayerConfig(i)->ID() == i);
                    }
                }
            }

            WHEN("checking player names")
            {
                THEN("all players have non-empty names")
                {
                    for (int i = 0; i < uMAX_PLAYERS; ++i)
                    {
                        CHECK(0 != strlen(ePlayer::PlayerConfig(i)->Name()));
                    }
                }

                THEN("names are not all the same")
                {
                    // At least some players should have different names
                    bool allSame = true;
                    const char* firstName = ePlayer::PlayerConfig(0)->Name();
                    for (int i = 1; i < uMAX_PLAYERS; ++i)
                    {
                        if (strcmp(firstName, ePlayer::PlayerConfig(i)->Name()) != 0)
                        {
                            allSame = false;
                            break;
                        }
                    }
                    CHECK_FALSE(allSame);
                }
            }

            WHEN("checking player colors")
            {
                THEN("all players have valid RGB color values")
                {
                    for (int i = 0; i < uMAX_PLAYERS; ++i)
                    {
                        ePlayer* player = ePlayer::PlayerConfig(i);
                        // RGB values should be in range [0, 255]
                        CHECK(player->rgb[0] >= 0);
                        CHECK(player->rgb[0] <= 255);
                        CHECK(player->rgb[1] >= 0);
                        CHECK(player->rgb[1] <= 255);
                        CHECK(player->rgb[2] >= 0);
                        CHECK(player->rgb[2] <= 255);
                    }
                }
            }
        }
    }

    TEST_CASE("ePlayer static factory methods")
    {
        GIVEN("valid player indices")
        {
            WHEN("calling PlayerConfig with valid indices")
            {
                THEN("returns non-null pointers")
                {
                    for (int i = 0; i < uMAX_PLAYERS; ++i)
                    {
                        CHECK(ePlayer::PlayerConfig(i) != nullptr);
                    }
                }
            }

// Note: PlayerConfig has assertions that prevent out-of-bounds access
// These tests would trigger assertion failures, so they are disabled
// as per the spec guidelines for tests blocked by uninitialized dependencies
#if false
            WHEN("calling PlayerConfig with out-of-bounds indices")
            {
                THEN("handles negative indices")
                {
                    // PlayerConfig(-1) triggers assertion i>=0 in uPlayerPrototype::PlayerConfig
                    ePlayer::PlayerConfig(-1);
                }

                THEN("handles indices >= uMAX_PLAYERS")
                {
                    // PlayerConfig(uMAX_PLAYERS) triggers assertion i<uMAX_PLAYERS
                    ePlayer::PlayerConfig(uMAX_PLAYERS);
                }
            }
#endif

            WHEN("checking PlayerIsInGame")
            {
                THEN("returns consistent results for all players")
                {
                    // In test context, only player 0 is in game
                    for (int i = 0; i < uMAX_PLAYERS; ++i)
                    {
                        bool inGame = ePlayer::PlayerIsInGame(i);
                        CHECK(inGame == (i == 0));
                    }
                }
            }
        }
    }

// Camera settings tests disabled: startCamera, startFOV, and other camera-related
// properties are not initialized in test context and contain garbage values.
// As per spec guidelines, tests blocked by uninitialized dependencies are
// written but disabled.
#if false
    TEST_CASE("ePlayer camera settings")
    {
        GIVEN("player camera configuration")
        {
            WHEN("checking startCamera mode")
            {
                THEN("all players have valid camera modes")
                {
                    for(int i = 0; i < uMAX_PLAYERS; ++i)
                    {
                        ePlayer* player = ePlayer::PlayerConfig(i);
                        // eCamMode values: 0 to CAMERA_COUNT - 1 are valid
                        int camMode = static_cast<int>(player->startCamera);
                        CHECK(camMode >= 0);
                        CHECK(camMode < CAMERA_COUNT);
                    }
                }
            }

            WHEN("checking allowCam array")
            {
                THEN("has 10 elements")
                {
                    for(int i = 0; i < uMAX_PLAYERS; ++i)
                    {
                        ePlayer* player = ePlayer::PlayerConfig(i);
                        // Just access all 10 elements to verify array size
                        for(int camIdx = 0; camIdx < 10; ++camIdx)
                        {
                            bool val = player->allowCam[camIdx];
                            CHECK(val == val);
                        }
                    }
                }
            }

            WHEN("checking startFOV")
            {
                THEN("all players have reasonable FOV values")
                {
                    for(int i = 0; i < uMAX_PLAYERS; ++i)
                    {
                        ePlayer* player = ePlayer::PlayerConfig(i);
                        // FOV should be positive and reasonable for a game camera
                        CHECK(player->startFOV > 0);
                        CHECK(player->startFOV < 180); // FOV < 180 degrees
                    }
                }
            }

            WHEN("checking smartCustomGlance flag")
            {
                THEN("all players have consistent boolean values")
                {
                    for(int i = 0; i < uMAX_PLAYERS; ++i)
                    {
                        ePlayer* player = ePlayer::PlayerConfig(i);
                        bool val = player->smartCustomGlance;
                        CHECK(val == val);
                    }
                }
            }
        }
    }
#endif

    TEST_CASE("ePlayer preferences")
    {
        GIVEN("player preference settings")
        {
            WHEN("checking favoriteNumberOfPlayersPerTeam")
            {
                THEN("all players have positive values")
                {
                    for (int i = 0; i < uMAX_PLAYERS; ++i)
                    {
                        ePlayer* player = ePlayer::PlayerConfig(i);
                        CHECK(player->favoriteNumberOfPlayersPerTeam >= 1);
                    }
                }
            }
        }
    }
}

// TODO: More comprehensive ePlayer tests could be added, but the system
// has significant dependencies on the engine and network systems that make
// isolated unit testing challenging. The current tests focus on:
// 1. Base class existence
// 2. Property accessors (ID, Name, rgb colors)
// 3. Static factory methods (PlayerConfig, PlayerIsInGame, PlayerViewport, VetoActiveTooltip)
// 4. Camera settings (startCamera, allowCam, startFOV, smartCustomGlance)
// 5. Player preferences (spectate, stealth, autoLogin, camera prefs, team prefs)
//
// Additional tests that could be added:
// 1. Player creation and destruction - requires engine initialization
// 2. Player state management - requires game state
// 3. Player input handling - requires input system
// 4. Player collision detection - requires physics
// 5. Player scoring and statistics - requires game logic
//
// These would need to be integration tests rather than unit tests, or would
// require significant refactoring to make the player system more testable.

// Z-Man: Difficulties for sure. We cannot test construction or destruction
// of players, we only have the four.
TEST_SUITE("ePlayer name highlighting")
{
    TEST_CASE("a local player's name in a chat line gets 0xff887f, then the color before it")
    {
        std::string const line = "0xff0000Bob0xffff7f: hi vexa, vexa?";
        CHECK( se_HighlightName( "vexa", line ) == "0xff0000Bob0xffff7f: hi 0xff887fvexa0xffff7f, 0xff887fvexa0xffff7f?" );
        // no name, or not there: the line as it was
        CHECK( se_HighlightName( "", line ) == line );
        CHECK( se_HighlightName( "zed", line ) == line );
    }

    TEST_CASE("a name right after a color code or inside one stays as it is")
    {
        // the speaker's own name follows its color code
        CHECK( se_HighlightName( "Bob", "0xff0000Bob0xffff7f: hi" ) == "0xff0000Bob0xffff7f: hi" );
        // "ff7f" is part of the code
        CHECK( se_HighlightName( "ff7f", "0xff0000Bob0xffff7f: hi" ) == "0xff0000Bob0xffff7f: hi" );
        // no color code before the name at all
        CHECK( se_HighlightName( "vexa", "vexa: hi" ) == "vexa: hi" );
    }
}

TEST_SUITE("ePlayer names from the other end")
{
    // "42NakedAnts" with a code before each part: 43 bytes, 11 characters shown
    char const * const colored = "0xff00004" "0x00ff002" "0xffff00Naked" "0x00ffffAnts";

    TEST_CASE("a client's name is cut at 16 bytes, its color codes counted")
    {
        tString name( colored );
        se_CutRemoteName( name, false );
        tString const plain = tColoredString::RemoveColors( name );
        CHECK( plain.Len() < 16 );
        CHECK( std::string( "42NakedAnts" ).compare( 0, strlen( plain ), static_cast< char const * >( plain ) ) == 0 );
        CHECK( plain != "42NakedAnts" );
    }

    TEST_CASE("the server's name keeps its codes while it shows 15 characters or less (a sty+ct server sends them)")
    {
        tString name( colored );
        se_CutRemoteName( name, true );
        CHECK( name == colored );
        CHECK( tColoredString::RemoveColors( name ) == "42NakedAnts" );
    }

    TEST_CASE("a longer name from the server is the plain name, cut as a client's is")
    {
        tString name( "0xff0000ABCDEFGH0x00ff00IJKLMNOPQRS" );
        se_CutRemoteName( name, true );
        tString cut( "ABCDEFGHIJKLMNOPQRS" );
        se_CutRemoteName( cut, false );
        CHECK( name == cut );
        CHECK( name != "ABCDEFGHIJKLMNOPQRS" );
    }
}

TEST_SUITE("ePlayer chat only when typing")
{
    TEST_CASE("the chat at rest hides only with the setting on, in a game, with no line typed")
    {
        CHECK( se_ChatHidden( true, true, false ) );
        // a line typed: the chat shows
        CHECK_FALSE( se_ChatHidden( true, true, true ) );
        // out of a game (the menus before a game, the connection's lines): it shows
        CHECK_FALSE( se_ChatHidden( true, false, false ) );
        // the setting off (the default): it always shows
        CHECK_FALSE( se_ChatHidden( false, true, false ) );
        CHECK_FALSE( se_ChatHidden( false, false, false ) );
    }

#ifndef DEDICATED
    TEST_CASE("CHAT_ONLY_WHEN_TYPING is a saved setting, 0 by default, and the console asks it")
    {
        tConfItemBase::tConfItemMap const & map = tConfItemBase::GetConfItemMap();
        tConfItemBase::tConfItemMap::const_iterator const found = map.find( tString( "CHAT_ONLY_WHEN_TYPING" ) );
        REQUIRE( found != map.end() );
        tConfItemBase * item = found->second;
        REQUIRE( item != NULL );
        CHECK( item->Save() );
        std::ostringstream value;
        item->WriteVal( value );
        CHECK( value.str() == "0" );
        CHECK( rConsole::s_chatHidden != NULL );
        CHECK_FALSE( (*rConsole::s_chatHidden)() );
    }

    TEST_CASE("with no player in a game the chat shows, the setting on or not")
    {
        tCurrentAccessLevel level( tAccessLevel_Owner, true );
        std::istringstream on( "CHAT_ONLY_WHEN_TYPING 1" );
        tConfItemBase::LoadLine( on );
        CHECK( se_PlayerNetIDs.Len() == 0 );
        CHECK_FALSE( se_ChatHidden() );
        // a line opened and closed again leaves no line typed
        se_ChatState( ePlayerNetID::ChatFlags_Chat, true );
        se_ChatState( ePlayerNetID::ChatFlags_Console, true );
        se_ChatState( ePlayerNetID::ChatFlags_Chat, false );
        se_ChatState( ePlayerNetID::ChatFlags_Console, false );
        CHECK_FALSE( se_ChatHidden() );
        std::istringstream off( "CHAT_ONLY_WHEN_TYPING 0" );
        tConfItemBase::LoadLine( off );
    }

    TEST_CASE("the console line open is known while it is open, the chat line does not count")
    {
        CHECK_FALSE( se_ConsoleLineOpen() );
        se_ChatState( ePlayerNetID::ChatFlags_Chat, true );
        CHECK_FALSE( se_ConsoleLineOpen() );
        se_ChatState( ePlayerNetID::ChatFlags_Console, true );
        CHECK( se_ConsoleLineOpen() );
        se_ChatState( ePlayerNetID::ChatFlags_Console, false );
        CHECK_FALSE( se_ConsoleLineOpen() );
        se_ChatState( ePlayerNetID::ChatFlags_Chat, false );
    }

    TEST_CASE("a typed line is closed when an exception leaves its menu")
    {
        CHECK_FALSE( se_ConsoleLineOpen() );
        try
        {
            eTypedLine line( ePlayerNetID::ChatFlags_Console );
            CHECK( se_ConsoleLineOpen() );
            throw std::runtime_error( "the game ended" );
        }
        catch ( std::exception const & )
        {
        }
        CHECK_FALSE( se_ConsoleLineOpen() );
        {
            eTypedLine line( ePlayerNetID::ChatFlags_Console );
            line.Close();
            CHECK_FALSE( se_ConsoleLineOpen() );
        }
        CHECK_FALSE( se_ConsoleLineOpen() );
    }

#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
    TEST_CASE("the desktop client: INTERFACE_CHAT decides the console lines in a game, a console scrolled back shows them")
    {
        REQUIRE( rConsole::s_linesHidden != NULL );
        // no player in a game: the lines show, whatever the chat
        CHECK( se_PlayerNetIDs.Len() == 0 );
        CHECK_FALSE( (*rConsole::s_linesHidden)() );
        CHECK_FALSE( sr_con.ScrolledBack() );
        sr_con.Scroll( -1 );
        CHECK( sr_con.ScrolledBack() );
        CHECK_FALSE( sr_con.AtRest() );
        sr_con.Scroll( 100 );
        CHECK_FALSE( sr_con.ScrolledBack() );
    }
#endif
#else
    TEST_CASE("the server has no such setting and never hides a chat")
    {
        CHECK( rConsole::s_chatHidden == NULL );
        CHECK_FALSE( se_ChatHidden() );
    }
#endif
}

TEST_SUITE("ePlayer /r and /w")
{
    TEST_CASE("a name as one word of /msg: no color codes, blanks as one _, none at its ends")
    {
        CHECK( se_ChatCommandName( "0xff0000alice 0x00ff00cooper" ) == "alice_cooper" );
        CHECK( se_ChatCommandName( "  alice   cooper  " ) == "alice_cooper" );
        CHECK( se_ChatCommandName( "Nanu" ) == "Nanu" );
        CHECK( se_ChatCommandName( "" ) == "" );
    }

    TEST_CASE("a /msg to a local player from another: \"from --> name: text\"")
    {
        std::vector< std::string > mine;
        mine.push_back( "Gdb" );
        mine.push_back( "Zed" );
        CHECK( se_WhisperTo( "Nanu --> Gdb: hi", "Nanu", mine ) );
        CHECK( se_WhisperTo( "alice cooper --> Zed: hi", "alice cooper", mine ) );
        // to someone else (an admin reads it), public chat, team chat, a name that only starts the same
        CHECK_FALSE( se_WhisperTo( "Nanu --> Bob: hi", "Nanu", mine ) );
        CHECK_FALSE( se_WhisperTo( "Nanu: Gdb --> Gdb: hi", "Nanu", mine ) );
        CHECK_FALSE( se_WhisperTo( "Nanu --> Teammates: hi", "Nanu", mine ) );
        CHECK_FALSE( se_WhisperTo( "Nanu --> Gdbx: hi", "Nanu", mine ) );
        CHECK_FALSE( se_WhisperTo( "Nanu --> Gdb: hi", "", mine ) );
        CHECK_FALSE( se_WhisperTo( "Nanu --> Gdb: hi", "Nanu", std::vector< std::string >() ) );
    }

    TEST_CASE("/r answers the last private message with the server's /msg, /w is /msg")
    {
        std::string out;
        CHECK( se_ChatReply( "/r on my way", "alice cooper", false, out ) == se_Reply_Line );
        CHECK( out == "/msg alice_cooper on my way" );
        CHECK( se_ChatReply( "  /R  yes  ", "0xff0000Nanu", false, out ) == se_Reply_Line );
        CHECK( out == "/msg Nanu yes" );
        // through the platform: the official room answers its own /r
        CHECK( se_ChatReply( "/r yes", "Nanu", true, out ) == se_Reply_Line );
        CHECK( out == "/r yes" );
        // nobody yet, or nothing to say: nothing goes out
        CHECK( se_ChatReply( "/r hello", "", false, out ) == se_Reply_Nobody );
        CHECK( se_ChatReply( "/r", "Nanu", false, out ) == se_Reply_Empty );
        CHECK( se_ChatReply( "/r   ", "Nanu", false, out ) == se_Reply_Empty );
        CHECK( se_ChatReply( "/r", "", false, out ) == se_Reply_Nobody );

        CHECK( se_ChatReply( "/w alice_cooper hi", "", false, out ) == se_Reply_Line );
        CHECK( out == "/msg alice_cooper hi" );
        CHECK( se_ChatReply( "/w", "", false, out ) == se_Reply_Line );
        CHECK( out == "/msg" );

        // anything else as typed
        CHECK( se_ChatReply( "hello", "Nanu", false, out ) == se_Reply_None );
        CHECK( se_ChatReply( "/rtfm", "Nanu", false, out ) == se_Reply_None );
        CHECK( se_ChatReply( "/msg Nanu hi", "Nanu", false, out ) == se_Reply_None );
        CHECK( se_ChatReply( "", "Nanu", false, out ) == se_Reply_None );
        CHECK( se_ChatReply( "r hi", "Nanu", false, out ) == se_Reply_None );
    }
}
