#include "doctest.h"
#include "ProtoEncoder.h"
#include "nConfig.h"
#include "nProtoBridge.h"
#include "nProtoWire.h"
#include "nSocket.h"

#include <cmath>
#include <limits>
#include <random>
#include <sstream>

// The messages of 0.4 servers: network/nProtoWire (reading them) and network/nProtoBridge (handing them on)

namespace
{
//! the old format, readable
class TextSink: public nProtoSink
{
public:
    void Short( unsigned short value ) override { text << 's' << value << ' '; }
    void Int( int value ) override { text << 'i' << value << ' '; }
    void Real( float value ) override { text << 'f' << value << ' '; }
    void Bool( bool value ) override { text << 'b' << value << ' '; }
    void Raw( std::string const & bytes ) override { text << "raw\"" << bytes << "\" "; }
    void String( std::string const & utf8 ) override { text << '"' << utf8 << "\" "; }
    std::ostringstream text;
};

std::string Streamed( nProtoMessage const & message, nProtoMessage::Section section )
{
    TextSink sink;
    message.Stream( sink, section );
    return sink.text.str();
}

nProtoMessage Read( unsigned short descriptor, ProtoEncoder const & content )
{
    nProtoMessage message( nProto_FindDescriptor( descriptor )->type );
    CHECK( message.Parse( content.Begin(), content.End() ) );
    return message;
}

tJUST_CONTROLLED_PTR< nMessage > Receive( std::vector< unsigned char > const & bytes, size_t * used = NULL )
{
    unsigned char const * read = bytes.data();
    tJUST_CONTROLLED_PTR< nMessage > ret = sn_ReadProtoMessage( read, bytes.data() + bytes.size(), 0 );
    if ( used )
        *used = read - bytes.data();
    return ret;
}

bool testSwitch = false;
nSettingItem< bool > testSwitchConf( "PROTO_TEST_SWITCH", testSwitch );
REAL testReal = 1;
nSettingItem< REAL > testRealConf( "PROTO_TEST_REAL", testReal );
tString testText( "" );
nSettingItem< tString > testTextConf( "PROTO_TEST_TEXT", testText );
REAL testReceived = 3;
nReceivedSetting< REAL > testReceivedConf( "PROTO_TEST_RECEIVED", testReceived );
}

TEST_SUITE( "nProtoWire" )
{
    TEST_CASE( "a plain message streams like in the old format" )
    {
        // Chat: player_id, chat_line
        nProtoMessage const chat = Read( 203, ProtoEncoder().Int( 1, 77 ).Text( 2, "hi" ) );
        CHECK( chat.Number( "player_id" ) == 77 );
        CHECK( chat.String( "chat_line" ) == "hi" );
        CHECK( Streamed( chat, nProtoMessage::Section_First ) == "s77 \"hi\" " );

        // Sync: the order of the definition counts, not the one of the numbers
        nProtoMessage const sync = Read( 28, ProtoEncoder().Int( 1, 5 ).Float( 2, 1.5f ).Int( 3, 1 ) );
        CHECK( Streamed( sync, nProtoMessage::Section_First ) == "f1.5 b1 s5 " );

        // DestroyObjects: a list, without a length
        nProtoMessage const destroy = Read( 22, ProtoEncoder().Int( 1, 5 ).Int( 1, 6 ).Int( 1, 7 ) );
        CHECK( Streamed( destroy, nProtoMessage::Section_First ) == "s5 s6 s7 " );
    }

    TEST_CASE( "a field that is not there has its default" )
    {
        nProtoMessage const request = Read( 40, ProtoEncoder().Text( 2, "me" ) );
        CHECK( !request.Has( "fail_last" ) );
        CHECK( request.Number( "fail_last" ) == 1 );
        CHECK( request.String( "method" ) == "bmd5" );
    }

    TEST_CASE( "an object's message has what creates it and what syncs it" )
    {
        ProtoEncoder base, color;
        base.Int( 1, 300 ).Int( 2, 0 );
        color.Int( 1, 15 ).Int( 2, 3 ).Int( 3, 1 );
        nProtoMessage const team = Read( 220, ProtoEncoder().Sub( 1, base ).Sub( 2, color ).Text( 3, "team" ).Int( 4, 6 ).Int( 5, 2 ).SInt( 6, -4 ) );
        CHECK( Streamed( team, nProtoMessage::Section_First ) == "s300 s0 " );
        CHECK( Streamed( team, nProtoMessage::Section_Second ) == "s15 s3 s1 \"team\" i6 i2 i-4 " );
    }

    TEST_CASE( "the segments of a wall come last one first" )
    {
        ProtoEncoder a, b;
        a.Int( 1, 1 ).Float( 2, 10 ).Float( 3, 1 );
        b.Int( 1, 0 ).Float( 2, 20 ).Float( 3, 2 );
        nProtoMessage const wall = Read( 300, ProtoEncoder().Float( 9, 4 ).Int( 10, 1 ).Sub( 11, a ).Sub( 11, b ) );
        CHECK( Streamed( wall, nProtoMessage::Section_Second ) == "f0 f0 f4 b1 s2 b0 f20 f2 b1 f10 f1 " );
    }

    TEST_CASE( "unknown fields are skipped, numbers that are none are 0" )
    {
        nProtoMessage const chat = Read( 203, ProtoEncoder().Int( 90, 5 ).Float( 91, 1 ).Text( 92, "x" ).Int( 1, 3 ).Text( 1, "wrong type" ) );
        CHECK( chat.Number( "player_id" ) == 3 );
        nProtoMessage const lag = Read( 240, ProtoEncoder().Float( 1, std::numeric_limits< float >::infinity() ).Float( 2, NAN ) );
        CHECK( lag.Real( "lag" ) == 0 );
        CHECK( lag.Real( "weight" ) == 0 );
    }

    TEST_CASE( "negative whole numbers, packed lists" )
    {
        CHECK( Read( 10, ProtoEncoder().Sub( 1, ProtoEncoder().Int( 1, -1 ).Int( 2, 22 ) ) ).Sub( "version" )->Number( "min" ) == -1 );
        nProtoMessage const player = Read( 201, ProtoEncoder().Text( 22, std::string( "\x05\x96\x01", 3 ) ) );
        CHECK( player.Size( "invitation_team_ids" ) == 2 );
        CHECK( player.Number( "invitation_team_ids", 1 ) == 150 );
    }

    TEST_CASE( "damaged messages" )
    {
        ProtoEncoder good;
        good.Sub( 1, ProtoEncoder().Int( 1, 300 ).Int( 2, 0 ) ).Sub( 2, ProtoEncoder().Int( 1, 15 ) ).Text( 3, "team" ).Int( 4, 600 );
        int const type = nProto_FindDescriptor( 220 )->type;
        // cut anywhere, it reads what is whole and says so
        for ( size_t cut = 0; cut < good.bytes.size(); ++cut )
        {
            std::vector< unsigned char > part( good.bytes.begin(), good.bytes.begin() + cut );
            nProtoMessage message( type );
            message.Parse( part.data(), part.data() + part.size() );
            Streamed( message, nProtoMessage::Section_Second );
        }
        std::mt19937 random( 4 );
        for ( int run = 0; run < 20000; ++run )
        {
            nProtoDescriptor const * const descriptor = nProto_FindDescriptor( static_cast< unsigned short >( random() % 361 ) );
            if ( !descriptor )
                continue;
            std::vector< unsigned char > noise( random() % 60 );
            for ( unsigned char & c : noise )
                c = static_cast< unsigned char >( random() % 3 ? random() % 32 : random() );
            nProtoMessage message( descriptor->type );
            message.Parse( noise.data(), noise.data() + noise.size() );
            Streamed( message, nProtoMessage::Section_First );
            Streamed( message, nProtoMessage::Section_Second );
        }
    }

    TEST_CASE( "UTF-8 to Latin-1" )
    {
        CHECK( nProto_Latin1( "plain" ) == "plain" );
        CHECK( nProto_Latin1( "\xc3\xbc" ) == "\xfc" );
        CHECK( nProto_Latin1( "a\xe2\x82\xac" "b" ) == "a_b" );
        CHECK( nProto_Latin1( "\xfc is Latin-1" ) == "\xfc is Latin-1" );
        CHECK( nProto_Latin1( "cut \xe2\x82" ) == "cut \xe2\x82" );
    }
}

TEST_SUITE( "nProtoBridge" )
{
    TEST_CASE( "messages in a packet, one after the other" )
    {
        std::vector< unsigned char > packet = ProtoEncoder().Text( 1, "a" ).Framed( 8, 1000 );
        size_t const first = packet.size();
        CHECK( first % 2 == 1 );
        std::vector< unsigned char > const second = ProtoEncoder().Text( 1, "b" ).Framed( 8, 0 );
        packet.insert( packet.end(), second.begin(), second.end() );

        size_t used = 0;
        tJUST_CONTROLLED_PTR< nMessage > message = Receive( packet, &used );
        REQUIRE( message );
        CHECK( used == first );
        CHECK( message->Descriptor() == 8 );
        CHECK( message->MessageID() == 1000 );
        CHECK( sn_TranslateProtoMessage( *message ) );
        tString text;
        *message >> text;
        CHECK( ( text == "a" ) );
    }

    TEST_CASE( "a message as the difference to an earlier one" )
    {
        Receive( ProtoEncoder().Int( 1, 7 ).Text( 2, "first" ).Framed( 203, 2000 ) );
        tJUST_CONTROLLED_PTR< nMessage > const second = Receive( ProtoEncoder().Text( 2, "second" ).Framed( 203, 2010, 10 ) );
        REQUIRE( second );
        CHECK( second->Proto()->Number( "player_id" ) == 7 );
        CHECK( second->Proto()->String( "chat_line" ) == "second" );

        // lists do not come from the earlier message
        Receive( ProtoEncoder().Int( 1, 5 ).Framed( 22, 2020 ) );
        tJUST_CONTROLLED_PTR< nMessage > const list = Receive( ProtoEncoder().Int( 1, 6 ).Framed( 22, 2021, 1 ) );
        REQUIRE( list );
        CHECK( list->Proto()->Size( "ids" ) == 1 );

        // the earlier message is not there: this one is not read, and not acknowledged
        CHECK( !Receive( ProtoEncoder().Text( 2, "lost" ).Framed( 203, 2030, 3 ) ) );
    }

    TEST_CASE( "messages nobody knows, and damaged packets" )
    {
        tJUST_CONTROLLED_PTR< nMessage > const unknown = Receive( ProtoEncoder().Int( 1, 7 ).Framed( 199, 3000 ) );
        REQUIRE( unknown );
        CHECK( unknown->MessageID() == 3000 );
        CHECK( !sn_TranslateProtoMessage( *unknown ) );

        std::vector< unsigned char > cut = ProtoEncoder().Text( 1, "long enough" ).Framed( 8, 3001 );
        cut.resize( cut.size() - 1 );
        CHECK_THROWS_AS( Receive( cut ), nKillHim );
    }

    TEST_CASE( "a message nobody knows does not reach the old format's handler with its number" )
    {
        // 54 is big_server_master here: it would read from nothing and end the connection
        tJUST_CONTROLLED_PTR< nMessage > const unknown = Receive( ProtoEncoder().Int( 1, 7 ).Framed( 54, 3010 ) );
        REQUIRE( unknown );
        CHECK( unknown->Descriptor() >= 400 );
        CHECK_NOTHROW( nDescriptor::HandleMessage( *unknown ) );
    }

    TEST_CASE( "the strings of a password request keep their bytes" )
    {
        nProtoMessage const request = Read( 40, ProtoEncoder().Text( 2, "bmd5" ).Text( 6, "\xc3\xbc" ) );
        std::string const text = Streamed( request, nProtoMessage::Section_First );
        CHECK( text.find( "raw\"\xc3\xbc\"" ) != std::string::npos );
    }

    TEST_CASE( "an older message does not undo a setting that only 0.4 has" )
    {
        nReceivedSettingBase::ResetAll();
        auto const send = []( float value, unsigned short id )
        {
            tJUST_CONTROLLED_PTR< nMessage > m = Receive( ProtoEncoder().Text( 1, "PROTO_TEST_RECEIVED" ).Float( 4, value ).Framed( 60, id ) );
            REQUIRE( m );
            REQUIRE( sn_TranslateProtoMessage( *m ) );
            nConfItemBase::s_GetConfigMessage( *m );
        };
        send( 5, 4510 );
        CHECK( testReceived == doctest::Approx( 5 ) );
        send( 7, 4505 );
        CHECK( testReceived == doctest::Approx( 5 ) );
        send( 8, 4511 );
        CHECK( testReceived == doctest::Approx( 8 ) );
        nReceivedSettingBase::ResetAll();
    }

    TEST_CASE( "settings" )
    {
        auto const send = []( char const * name, ProtoEncoder value )
        {
            static unsigned short id = 4000;
            tJUST_CONTROLLED_PTR< nMessage > message = Receive( value.Text( 1, name ).Framed( 60, ++id ) );
            REQUIRE( message );
            if ( !sn_TranslateProtoMessage( *message ) )
                return false;
            nConfItemBase::s_GetConfigMessage( *message );
            CHECK( message->End() );
            return true;
        };
        CHECK( send( "PROTO_TEST_SWITCH", ProtoEncoder().SInt( 2, 1 ) ) );
        CHECK( testSwitch );
        CHECK( send( "PROTO_TEST_REAL", ProtoEncoder().Float( 4, 2.5f ) ) );
        CHECK( testReal == doctest::Approx( 2.5 ) );
        CHECK( send( "PROTO_TEST_REAL", ProtoEncoder().SInt( 2, 4 ) ) );
        CHECK( testReal == doctest::Approx( 4 ) );
        CHECK( send( "PROTO_TEST_TEXT", ProtoEncoder().Text( 3, "M\xc3\xbcll" ) ) );
        CHECK( ( testText == "M\xfcll" ) );
        CHECK( !send( "PROTO_TEST_NOT_OURS", ProtoEncoder().SInt( 2, 1 ) ) );

        CHECK( send( "PROTO_TEST_RECEIVED", ProtoEncoder().Float( 4, 9 ) ) );
        CHECK( testReceived == doctest::Approx( 9 ) );
        nReceivedSettingBase::ResetAll();
        CHECK( testReceived == doctest::Approx( 3 ) );
    }

    TEST_CASE( "the protocol of a login" )
    {
        nAddress a, b, c;
        a.FromString( "10.1.1.1:4534" );
        b.FromString( "10.1.1.2:4534" );
        c.FromString( "10.1.1.3:4534" );
        sn_NoteServerVersion( a, nVersion( 20, 22 ) );
        sn_NoteServerVersion( b, nVersion( 0, 18 ) );
        CHECK( sn_LoginVersion( a ).Max() == 22 );
        CHECK( sn_LoginVersion( b ).Max() == sn_MyVersion().Max() );
        CHECK( !sn_KnowsServerVersion( c ) );
        CHECK( sn_LoginVersion( c ).Max() == sn_MyVersion().Max() );
        CHECK( sn_MyVersion().Max() == 17 );
    }
}
