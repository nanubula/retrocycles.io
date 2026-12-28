#include <cstdio>
#include <fstream>
#include <string>
#include "doctest.h"
#include "tDirectories.h"
#include "tString.h"
#include "tArray.h"

#include "MockConsole.h"

// Tests for tDirectories system
// Purpose: Document the status quo behavior and detect regressions

TEST_SUITE("tDirectories")
{
    TEST_CASE("tPath basic functionality")
    {
        MockConsole con;

        GIVEN("tPath objects")
        {
            THEN("tPathResource can be constructed")
            {
                tPathResource resource;
                tString included = resource.GetIncluded();
                // We can't predict the exact path, but it should be a valid non-empty tString
                CHECK(included.Len() >= 5);
            }
        }
    }

    TEST_CASE("tPathResource basic functionality")
    {
        MockConsole con;

        GIVEN("a tPathResource")
        {
            tPathResource resource;

            THEN("GetIncluded returns a path string")
            {
                tString included = resource.GetIncluded();
                // We can't predict the exact path, but it should be a valid non-empty tString
                CHECK(included.Len() >= 5);
            }
        }
    }

    TEST_CASE("MoveInPlace puts a new file over the old one, or changes nothing")
    {
        auto const write = []( tString const & path, char const * text ) { std::ofstream( static_cast< char const * >( path ) ) << text; };
        auto const read = []( tString const & path ) {
            std::ifstream f( static_cast< char const * >( path ) );
            std::string text;
            std::getline( f, text );
            return text;
        };
        std::ofstream made; // makes the folder
        REQUIRE( tDirectories::Var().Open( made, "move_test.cfg" ) );
        made.close();
        tString const to = tDirectories::Var().GetWritePath( "move_test.cfg" );
        tString const from = tDirectories::Var().GetWritePath( "move_test.cfg.new" );
        write( to, "old" );
        write( from, "new" );

        CHECK( tPath::MoveInPlace( from, to ) );
        CHECK( read( to ) == "new" );
        CHECK( !std::ifstream( static_cast< char const * >( from ) ).good() );

        // no new file: the old one stays
        CHECK( !tPath::MoveInPlace( from, to ) );
        CHECK( read( to ) == "new" );
        remove( to );
    }

    TEST_CASE("tDirectories static methods")
    {
        GIVEN("tDirectories static methods")
        {
            tArray<tString> pathElements;

            auto const testPaths = [](tPath const& path)
            {
                auto paths = path.GetPaths();
                CHECK(paths.Len() >= 5);
            };

            THEN("data path exists")
            {
                testPaths(tDirectories::Data());
            }

            THEN("config path exists")
            {
                testPaths(tDirectories::Config());
            }

            THEN("var path exists")
            {
                testPaths(tDirectories::Var());
            }

            THEN("screenshot path exists")
            {
                testPaths(tDirectories::Screenshot());
            }

            THEN("resource path exists")
            {
                testPaths(tDirectories::Resource());
            }
        }
    }

    // Note: FileMatchesWildcard and GetFiles tests are skipped because they
    // may trigger initialization of global systems (like console/language) which
    // are not available in the test environment.
    // Z-Man: NO, FileMatchesWildcard DOES NOT. GetFiles could be tested on a known data directory.
}

// TODO: More comprehensive tDirectories tests could be added, but many functions
// depend on the actual filesystem state and configuration, which makes them
// difficult to test in a predictable way. The current tests focus on functions
// that can be tested without external dependencies.
//
// Additional tests that could be added:
// 1. Tests for path resolution (GetReadPath, GetWritePath)
// 2. Tests for file opening functionality
// 3. Tests for directory setting functions
// 4. Tests for path string formatting
// These would require more complex setup or mocking of the filesystem.