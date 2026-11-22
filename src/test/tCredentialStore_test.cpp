#include "doctest.h"
#include "tCredentialStore.h"

#include <string>

// Uses a clearly named test entry only, and removes it again. On a system without a store the calls must say no.
TEST_SUITE("tCredentialStore")
{
    TEST_CASE("a dummy entry goes in, comes out and is gone")
    {
        std::string const key = "RetrocyclesTest/dummy-delete-me";
        std::string value;
        if ( !tCredentialStore::Available() )
        {
            CHECK_FALSE( tCredentialStore::Save( key, "dummy", "not-a-secret" ) );
            CHECK_FALSE( tCredentialStore::Load( key, value ) );
            CHECK( tCredentialStore::Remove( key ) );
            return;
        }
        REQUIRE( tCredentialStore::Save( key, "dummy", "not-a-secret-1" ) );
        REQUIRE( tCredentialStore::Save( key, "dummy", "not-a-secret-2" ) );
        REQUIRE( tCredentialStore::Load( key, value ) );
        CHECK( value == "not-a-secret-2" );
        CHECK( tCredentialStore::Remove( key ) );
        CHECK_FALSE( tCredentialStore::Load( key, value ) );
        CHECK( tCredentialStore::Remove( key ) );
    }
}
