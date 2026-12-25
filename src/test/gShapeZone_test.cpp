#include "doctest.h"
#include "ProtoEncoder.h"
#include "eGrid.h"
#include "gShapeZone.h"
#include "nProtoBridge.h"
#include "nProtoWire.h"

// The zones of 0.4 servers (tron/gShapeZone), from the message to the outline

namespace
{
void Handle( ProtoEncoder const & content, unsigned short descriptor )
{
    static unsigned short id = 6000;
    std::vector< unsigned char > const bytes = content.Framed( descriptor, ++id );
    unsigned char const * read = bytes.data();
    tJUST_CONTROLLED_PTR< nMessage > message = sn_ReadProtoMessage( read, bytes.data() + bytes.size(), 0 );
    REQUIRE( message );
    nDescriptor::HandleMessage( *message );
}

ProtoEncoder Polynomial( float reference, std::vector< float > const & coefficients )
{
    ProtoEncoder ret;
    ret.Float( 1, reference );
    for ( float c : coefficients )
        ret.Float( 2, c );
    return ret;
}

//! the message of a shape; the first one has the owner
ProtoEncoder Shape( int id, bool first, ProtoEncoder more, float alpha, float scale )
{
    ProtoEncoder object, color;
    object.Int( 1, id );
    if ( first )
        object.Int( 2, 0 );
    color.Float( 1, 1 ).Float( 2, .5f ).Float( 3, 0 ).Float( 4, alpha );
    more.Sub( 1, ProtoEncoder().Sub( 1, object ) ).Float( 2, 10 ).Float( 4, 10 );
    more.Sub( 5, ProtoEncoder::Function( 100, 1 ) ).Sub( 6, ProtoEncoder::Function( 50, 0 ) );
    more.Sub( 7, ProtoEncoder::Function( scale, 0 ) ).Sub( 9, color );
    return more;
}

gShapeZone * Find( int id )
{
    return dynamic_cast< gShapeZone * >( nNetObject::ObjectDangerous( id ) );
}

struct Client
{
    tRefPtr< eGrid > grid = tRefPtr< eGrid >::Make();
    Client()
    {
        grid->Create();
        sn_SetNetState( nCLIENT );
    }
    ~Client()
    {
        nNetObject::ClearAll();
        grid->Clear();
        sn_SetNetState( nSTANDALONE );
    }
};
}

TEST_SUITE( "gShapeZone" )
{
    TEST_CASE( "a polynomial of 0.4" )
    {
        nProtoMessage message( nProto_FindDescriptor( 350 )->type );
        ProtoEncoder const content = ProtoEncoder().Sub( 1, ProtoEncoder().Sub( 8, Polynomial( 2, { 1, 3, 4 } ) ) );
        REQUIRE( message.Parse( content.Begin(), content.End() ) );
        gShapePolynomial p;
        CHECK( !p.Set() );
        p.Read( message.Sub( "base" )->Sub( "rotation2" ) );
        CHECK( p.Set() );
        CHECK( p( 2 ) == doctest::Approx( 1 ) );
        CHECK( p( 4 ) == doctest::Approx( 1 + 3 * 2 + 4 / 2. * 4 ) );
    }

    TEST_CASE( "a polygon that moves and turns" )
    {
        Client client;
        ProtoEncoder polygon;
        polygon.Sub( 1, Shape( 700, true, ProtoEncoder().Sub( 8, Polynomial( 10, { 0, float( M_PI / 2 ) } ) ), .5f, 10 ) );
        float const corners[4][2] = { { 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 } };
        for ( auto const & corner : corners )
            polygon.Sub( 2, ProtoEncoder().Sub( 1, ProtoEncoder::Function( corner[0], 0 ) ).Sub( 2, ProtoEncoder::Function( corner[1], 0 ) ) );
        Handle( polygon, 360 );

        gShapeZone * zone = Find( 700 );
        REQUIRE( zone );
        CHECK( zone->Visible() );
        CHECK( !zone->Round() );
        CHECK( zone->GetRadius() == doctest::Approx( 10 * sqrt( 2. ) ).epsilon( .001 ) );

        // one second on: 1 to the right, a quarter turn
        static_cast< eGameObject * >( zone )->Timestep( 11 );
        std::vector< gShapeEdge > edges;
        zone->Outline( edges );
        REQUIRE( edges.size() == 4 );
        CHECK( edges[0].from.x == doctest::Approx( 111 ).epsilon( .001 ) );   // corner (1,-1) is at (1,1) now
        CHECK( edges[0].from.y == doctest::Approx( 60 ).epsilon( .001 ) );
        CHECK( edges[0].to.x == doctest::Approx( 91 ).epsilon( .001 ) );      // corner (1,1) is at (-1,1)
        CHECK( edges[0].to.y == doctest::Approx( 60 ).epsilon( .001 ) );

        // a sync has no corners: they stay
        Handle( ProtoEncoder().Sub( 1, Shape( 700, false, ProtoEncoder(), 0, 5 ) ), 360 );
        CHECK( Find( 700 ) == zone );
        edges.clear();
        zone->Outline( edges );
        CHECK( edges.size() == 4 );
        CHECK( !zone->Visible() );
        CHECK( zone->GetRadius() == 0 );
    }

    TEST_CASE( "a circle" )
    {
        Client client;
        // 4 pieces of the whole length, 2 steps each
        ProtoEncoder look;
        look.Sub( 10, Polynomial( 0, { 4 } ) ).Sub( 11, Polynomial( 0, { 1 } ) ).Sub( 14, Polynomial( 0, { 2 } ) );
        Handle( ProtoEncoder().Sub( 1, Shape( 701, true, look, .7f, 2 ) ).Sub( 2, ProtoEncoder::Function( 15, 0 ) ), 350 );
        gShapeZone * zone = Find( 701 );
        REQUIRE( zone );
        CHECK( zone->Round() );
        CHECK( zone->GetRadius() == doctest::Approx( 30 ) );
        std::vector< gShapeEdge > edges;
        zone->Outline( edges );
        CHECK( edges.size() == 8 );
        for ( gShapeEdge const & edge : edges )
            CHECK( sqrt( ( edge.from - zone->Position() ).NormSquared() ) == doctest::Approx( 30 ).epsilon( .001 ) );

        // absurd numbers do not make absurd work
        Handle( ProtoEncoder().Sub( 1, Shape( 701, false, ProtoEncoder().Sub( 10, Polynomial( 0, { 1e30f } ) ).Sub( 14, Polynomial( 0, { 1e30f } ) ), .7f, 2 ) ), 350 );
        edges.clear();
        zone->Outline( edges );
        CHECK( edges.size() <= 4000 );
    }

    TEST_CASE( "the server uses the id of an object that is gone again" )
    {
        Client client;
        ProtoEncoder const circle = ProtoEncoder().Sub( 1, Shape( 703, true, ProtoEncoder(), 1, 1 ) ).Sub( 2, ProtoEncoder::Function( 15, 0 ) );
        Handle( circle, 350 );
        REQUIRE( Find( 703 ) );
        tJUST_CONTROLLED_PTR< nMessage > destroy = tNEW( nMessage )( 22, 6500, 0, std::shared_ptr< nProtoMessage const >() );
        destroy->Write( 703 );
        nDescriptor::HandleMessage( *destroy );
        nCallbackReceivedComplete::ReceivedComplete();
        // it can still be found, and a late sync does not bring it back
        gShapeZone * const old = Find( 703 );
        CHECK( ( !old || old->TimeSinceDeletion() >= 0 ) );
        Handle( circle, 350 );
        CHECK( Find( 703 ) == old );

        // another type is a new object at once
        Handle( ProtoEncoder().Sub( 1, Shape( 703, true, ProtoEncoder(), 1, 1 ) ), 360 );
        REQUIRE( Find( 703 ) );
        CHECK( !Find( 703 )->Round() );
        CHECK( Find( 703 )->TimeSinceDeletion() < 0 );
    }

    TEST_CASE( "a sync of an object that is not there creates nothing" )
    {
        Client client;
        Handle( ProtoEncoder().Sub( 1, Shape( 702, false, ProtoEncoder(), 1, 1 ) ), 360 );
        CHECK( !Find( 702 ) );
    }
}
