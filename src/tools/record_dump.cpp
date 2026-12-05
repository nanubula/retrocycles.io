// Prints game record files (tron/gRecordFormat.h) as text, one event a line. Usage: record_dump <file>...
// With -s it adds each settings line. Exits 1 if a file was bad or truncated (all it could read is printed).
// record_dump -c <in> <out> writes the compact public form (version 2) of a record file instead; -n <in> <out> the same
// without the round's map file (Ev_MapFile), as an older writer had it (the test runs compare the two replays).

#include "../tron/gRecordFormat.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

int main( int argc, char ** argv )
{
    bool const noMap = argc == 4 && std::strcmp( argv[1], "-n" ) == 0;
    if ( argc == 4 && ( std::strcmp( argv[1], "-c" ) == 0 || noMap ) )
    {
        std::ifstream in( argv[2], std::ios::binary );
        std::string bytes( ( std::istreambuf_iterator< char >( in ) ), std::istreambuf_iterator< char >() );
        std::vector< gRecord::Event > events;
        gRecord::FileResult r = gRecord::ReadFile( reinterpret_cast< uint8_t const * >( bytes.data() ), bytes.size(), events );
        if ( noMap )
        {
            std::vector< gRecord::Event > kept;
            for ( gRecord::Event & e : events )
                if ( e.type != gRecord::Ev_MapFile )
                    kept.push_back( std::move( e ) );
            events.swap( kept );
        }
        std::vector< uint8_t > out;
        if ( !r.headerOk || r.bad || r.truncated || !gRecord::WriteCompactFile( out, events ) )
            return 1;
        std::ofstream o( argv[3], std::ios::binary );
        o.write( reinterpret_cast< char const * >( out.data() ), std::streamsize( out.size() ) );
        return o ? 0 : 1;
    }

    bool settings = false;
    int result = 0;
    for ( int i = 1; i < argc; ++i )
    {
        if ( std::strcmp( argv[i], "-s" ) == 0 )
        {
            settings = true;
            continue;
        }
        std::ifstream in( argv[i], std::ios::binary );
        std::string bytes( ( std::istreambuf_iterator< char >( in ) ), std::istreambuf_iterator< char >() );
        std::vector< gRecord::Event > events;
        gRecord::FileResult r = gRecord::ReadFile( reinterpret_cast< uint8_t const * >( bytes.data() ), bytes.size(), events );
        std::printf( "FILE %s bytes=%d blocks=%d events=%d header=%d truncated=%d bad=%d\n", argv[i], int( bytes.size() ), int( r.blocks ), int( events.size() ),
                     r.headerOk, r.truncated, r.bad );
        if ( !r.headerOk || r.truncated || r.bad )
            result = 1;
        for ( size_t k = 0; k < events.size(); ++k )
        {
            std::printf( "%s\n", gRecord::ToText( events[k] ).c_str() );
            if ( settings && events[k].type == gRecord::Ev_Settings )
                std::printf( "%s", events[k].settings.c_str() );
        }
    }
    return result;
}
