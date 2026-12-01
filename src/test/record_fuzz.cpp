// A fuzz run of the game record's readers (tron/gRecordFormat): random and mutated files and event
// streams. Usage: record_fuzz <seconds> [seed] [sample.rcgr ...]. Build with ASan and UBSan to mean something
// (configure with -fsanitize=address,undefined in CXXFLAGS). A crash is the failure; it prints what it tried. Exits 0 when the time is up.

#include "../tron/gRecordFormat.h"
#include "../tron/gReplayRound.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

using namespace gRecord;

static std::mt19937 rng;

static uint32_t Rand( uint32_t n )
{
    return std::uniform_int_distribution< uint32_t >( 0, n - 1 )( rng );
}

static std::vector< uint8_t > ValidEvents()
{
    std::vector< uint8_t > b;
    WriteSettings( b, "CYCLE_SPEED 30\nMAP_FILE x.xml\n" );
    RoundBegin r;
    r.serial = 1;
    r.map = "map.xml";
    Write( b, r );
    for ( int i = 0; i < 40; ++i )
    {
        CycleState c;
        c.player = uint16_t( i % 7 );
        c.kind = uint8_t( i % 3 );
        c.t = i * .25f;
        c.x = i * 3.f;
        c.dx = 1;
        Write( b, c, i % 11 == 0 );
        Team t;
        t.name = "t";
        Write( b, t );
        Player p;
        p.name = "p";
        Write( b, p );
        Death d;
        d.reason = "r";
        Write( b, d );
        Zone z;
        z.effect = "fortress";
        Write( b, z );
        Clock k;
        Write( b, k );
        std::vector< Auth > auths( 1 + i % 3 );
        auths[0].player = uint16_t( i % 7 );
        auths[0].auth = "p@forums";
        WriteAuths( b, auths );
    }
    return b;
}

static void Mutate( std::vector< uint8_t > & d )
{
    int const count = 1 + Rand( 16 );
    for ( int i = 0; i < count && !d.empty(); ++i )
    {
        size_t at = Rand( uint32_t( d.size() ) );
        switch ( Rand( 6 ) )
        {
        case 0: d[ at ] ^= uint8_t( 1 << Rand( 8 ) ); break;
        case 1: d[ at ] = uint8_t( Rand( 256 ) ); break;
        case 2: d[ at ] = 0xff; break;
        case 3: d.erase( d.begin() + at, d.begin() + std::min( d.size(), at + Rand( 32 ) ) ); break;
        case 4: d.insert( d.begin() + at, uint8_t( Rand( 256 ) ) ); break;
        case 5: if ( Rand( 8 ) == 0 ) d.resize( at ); break;
        }
    }
}

//! a compact file's stream, its blocks inflated; empty if it is none
static std::vector< uint8_t > CompactStream( std::vector< uint8_t > const & file )
{
    std::vector< uint8_t > stream, raw;
    if ( FileVersion( file.data(), file.size() ) != kVersionCompact )
        return stream;
    for ( size_t pos = kFileHeaderSize; pos < file.size(); )
    {
        size_t consumed = 0;
        if ( ReadBlock( file.data() + pos, file.size() - pos, raw, consumed ) != Block_Ok )
            return std::vector< uint8_t >();
        stream.insert( stream.end(), raw.begin(), raw.end() );
        pos += consumed;
    }
    return stream;
}

//! a compact file of a stream, in good blocks
static std::vector< uint8_t > CompactFile( std::vector< uint8_t > const & stream )
{
    std::vector< uint8_t > f = { 'R', 'C', 'G', 'R', uint8_t( kVersionCompact ), 0, 0, 0 };
    for ( size_t at = 0; at < stream.size(); at += Limits::kMaxBlockRaw )
        WriteBlock( f, stream.data() + at, std::min< size_t >( stream.size() - at, Limits::kMaxBlockRaw ) );
    return f;
}

//! a varint in the stream made huge: counts, gaps, slots and deltas at the ends of their range
static void MutateVarint( std::vector< uint8_t > & d )
{
    if ( d.empty() )
        return;
    size_t const at = Rand( uint32_t( d.size() ) );
    // 0 to 9 bytes with the high bit, then the last one
    std::vector< uint8_t > v( Rand( 10 ), 0xff );
    v.push_back( uint8_t( Rand( 2 ) ? 0x7f : 0x01 ) );
    d.insert( d.begin() + at, v.begin(), v.end() );
}

static unsigned long long s_events = 0, s_runs = 0, s_rounds = 0;

static void TryEvents( std::vector< uint8_t > const & d )
{
    EventReader reader( d.data(), d.size() );
    Event e;
    while ( reader.Next( e ) )
    {
        ++s_events;
        ToText( e );
        e = Event();
    }
}

static void TryFile( std::vector< uint8_t > const & d )
{
    std::vector< Event > events;
    ReadFile( d.data(), d.size(), events );
    s_events += events.size();
}

static void TryRound( std::vector< uint8_t > const & d )
{
    gReplay::Round round;
    std::string error;
    if ( gReplay::ReadRound( d.data(), d.size(), round, error ) )
        s_rounds++;
}

int main( int argc, char ** argv )
{
    int const seconds = argc > 1 ? std::atoi( argv[1] ) : 10;
    unsigned const seed = argc > 2 ? unsigned( std::atoi( argv[2] ) ) : 1;
    rng.seed( seed );

    std::vector< uint8_t > const events = ValidEvents();
    std::vector< uint8_t > file;
    WriteFileHeader( file );
    WriteBlock( file, events.data(), events.size() / 2 );
    WriteBlock( file, events.data() + events.size() / 2, events.size() - events.size() / 2 );

    std::vector< std::vector< uint8_t > > files;
    files.push_back( file );
    // the compact form of the same events, and of each sample
    {
        std::vector< Event > decoded;
        ReadFile( file.data(), file.size(), decoded );
        std::vector< uint8_t > compact;
        if ( WriteCompactFile( compact, decoded ) )
            files.push_back( compact );
    }
    for ( int i = 3; i < argc; ++i )
    {
        std::ifstream in( argv[i], std::ios::binary );
        std::string bytes( ( std::istreambuf_iterator< char >( in ) ), std::istreambuf_iterator< char >() );
        if ( !bytes.empty() )
        {
            files.emplace_back( bytes.begin(), bytes.end() );
            std::vector< Event > decoded;
            ReadFile( files.back().data(), files.back().size(), decoded );
            std::vector< uint8_t > compact;
            if ( WriteCompactFile( compact, decoded ) )
                files.push_back( compact );
        }
    }

    std::vector< std::vector< uint8_t > > streams;
    for ( auto const & f : files )
    {
        std::vector< uint8_t > stream = CompactStream( f );
        if ( !stream.empty() )
            streams.push_back( stream );
    }

    auto const end = std::chrono::steady_clock::now() + std::chrono::seconds( seconds );
    while ( std::chrono::steady_clock::now() < end )
    {
        for ( int i = 0; i < 200; ++i )
        {
            ++s_runs;
            switch ( Rand( streams.empty() ? 4 : 5 ) )
            {
            case 0:
            {
                std::vector< uint8_t > d( events );
                Mutate( d );
                TryEvents( d );
                break;
            }
            case 1:
            {
                // a file, through the codec and through the replay player's checks
                std::vector< uint8_t > d( files[ Rand( uint32_t( files.size() ) ) ] );
                Mutate( d );
                TryFile( d );
                TryRound( d );
                break;
            }
            case 2:
            {
                // plain noise
                std::vector< uint8_t > d( Rand( 3000 ) );
                for ( auto & b : d )
                    b = uint8_t( Rand( 256 ) );
                TryEvents( d );
                TryFile( d );
                TryRound( d );
                break;
            }
            case 3:
            {
                // a good block holding mutated events: past the CRC, into the event reader and the player's checks
                std::vector< uint8_t > d( events );
                Mutate( d );
                std::vector< uint8_t > f;
                WriteFileHeader( f );
                WriteBlock( f, d.data(), d.size() );
                TryFile( f );
                TryRound( f );
                break;
            }
            case 4:
            {
                // a mutated compact stream in good blocks: past the CRC, into the counts, the columns and their sums
                std::vector< uint8_t > d( streams[ Rand( uint32_t( streams.size() ) ) ] );
                if ( Rand( 2 ) )
                    Mutate( d );
                for ( int k = int( Rand( 3 ) ); k >= 0; --k )
                    MutateVarint( d );
                std::vector< uint8_t > const f = CompactFile( d );
                TryFile( f );
                TryRound( f );
                break;
            }
            }
        }
    }
    std::printf( "record_fuzz: seed %u, %llu runs, %llu events decoded, %llu rounds accepted, no crash\n", seed, s_runs, s_events, s_rounds );
    return 0;
}
