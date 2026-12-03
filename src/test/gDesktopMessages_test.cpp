// gDesktopMessagesCore: the account's event stream read by the game while the menus are closed, and who a message came from.

#include "doctest.h"

#include "tron/gDesktopMessagesCore.h"

#include <string>
#include <vector>

using gDesktopMessages::SseEvent;
using gDesktopMessages::SseParser;

TEST_SUITE( "gDesktopMessages" )
{
    TEST_CASE( "the platform's stream: ready, a message with its id, the heartbeat left out" )
    {
        SseParser p;
        std::vector< SseEvent > out;
        std::string const text = "retry: 3000\nevent: ready\ndata: {\"after\":12}\n\n: ping\n\nid: 13\nevent: message\ndata: {\"id\":13}\n\n";
        p.Feed( text.data(), text.size(), out );
        REQUIRE( out.size() == 2 );
        CHECK( out[0].event == "ready" );
        CHECK( out[0].data == "{\"after\":12}" );
        CHECK( out[0].id.empty() );
        CHECK( out[1].event == "message" );
        CHECK( out[1].id == "13" );
        CHECK( p.LastId() == "13" );
    }

    TEST_CASE( "pieces split anywhere, CRLF too: the same events" )
    {
        std::string const text = "id: 7\r\nevent: message\r\ndata: a\r\ndata: b\r\n\r\nevent: friends\r\ndata: {}\r\n\r\n";
        for ( size_t cut = 1; cut < text.size(); ++cut )
        {
            SseParser p;
            std::vector< SseEvent > out;
            p.Feed( text.data(), cut, out );
            p.Feed( text.data() + cut, text.size() - cut, out );
            REQUIRE_MESSAGE( out.size() == 2, "cut at " << cut );
            CHECK( out[0].data == "a\nb" );
            CHECK( out[0].id == "7" );
            CHECK( out[1].event == "friends" );
        }
    }

    TEST_CASE( "who a message came from: the conversation's other one, plain" )
    {
        std::string const conversations =
            "{\"conversations\":[{\"user\":{\"userId\":\"u_tove\",\"handle\":\"tove\",\"name\":\"0xff8800Tove\"},\"last\":{\"id\":9},\"unread\":1},"
            "{\"user\":{\"userId\":\"u_sleet\",\"handle\":\"sleet\",\"name\":\"\"},\"last\":{\"id\":4},\"unread\":0}],\"unread\":1}";
        std::string name, text;
        REQUIRE( gDesktopMessages::FromOther( "{\"id\":9,\"from\":\"u_tove\",\"to\":\"u_me\",\"text\":\"gg\\nwp 0x00ff00green\"}", conversations, name, text ) );
        CHECK( name == "Tove" );
        CHECK( text == "gg wp green" );
        // no name: the handle
        REQUIRE( gDesktopMessages::FromOther( "{\"id\":10,\"from\":\"u_sleet\",\"to\":\"u_me\",\"text\":\"hi\"}", conversations, name, text ) );
        CHECK( name == "sleet" );
        // the player's own message: no conversation has them as its other one
        CHECK_FALSE( gDesktopMessages::FromOther( "{\"id\":11,\"from\":\"u_me\",\"to\":\"u_tove\",\"text\":\"hi\"}", conversations, name, text ) );
        CHECK_FALSE( gDesktopMessages::FromOther( "not json", conversations, name, text ) );
    }
}
