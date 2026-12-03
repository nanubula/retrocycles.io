// See gDesktopMessages.h.

#include "gDesktopMessages.h"
#include "gDesktopMessagesCore.h"
#include "gDesktopUpdateFetch.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace
{
// no byte of the stream for this long: it is opened again (the platform's heartbeat comes every 25 s)
int const sg_quietMs = 60000;

struct Reader
{
    std::atomic< bool > stop{ false };
    std::mutex lock;
    std::deque< std::pair< std::string, std::string > > came;
};

std::shared_ptr< Reader > sg_reader;
std::string sg_readerKey;

void Log( std::string const & line )
{
    std::printf( "NATIVE: messages: %s\n", line.c_str() );
    std::fflush( stdout );
}

std::vector< std::string > Headers( std::string const & token, std::string const & lastId, bool stream )
{
    std::vector< std::string > h;
    h.push_back( stream ? "Accept: text/event-stream" : "Accept: application/json" );
    h.push_back( "Authorization: Bearer " + token );
    if ( !lastId.empty() )
        h.push_back( "Last-Event-ID: " + lastId );
    return h;
}

void Run( std::shared_ptr< Reader > reader, std::string api, std::string token )
{
    std::string lastId;
    int fails = 0;
    while ( !reader->stop )
    {
        gDesktopMessages::SseParser parser;
        bool ready = false;
        gDesktopUpdate::HttpGetStream(
            api + "/v1/me/stream", Headers( token, lastId, true ),
            [&]( char const * data, size_t size )
            {
                if ( reader->stop )
                    return false;
                std::vector< gDesktopMessages::SseEvent > events;
                parser.Feed( data, size, events );
                for ( gDesktopMessages::SseEvent const & e : events )
                {
                    if ( e.event == "ready" )
                    {
                        ready = true;
                        fails = 0;
                    }
                    else if ( e.event == "message" )
                    {
                        // who sent it: the conversations name the other one of each
                        std::string conversations;
                        gDesktopUpdate::HttpGetStream(
                            api + "/v1/me/conversations", Headers( token, std::string(), false ),
                            [&]( char const * part, size_t n )
                            {
                                conversations.append( part, n );
                                return conversations.size() < 262144;
                            },
                            15000 );
                        std::string name, text;
                        if ( !reader->stop && gDesktopMessages::FromOther( e.data, conversations, name, text ) )
                        {
                            std::lock_guard< std::mutex > hold( reader->lock );
                            reader->came.emplace_back( name, text );
                        }
                    }
                }
                if ( !parser.LastId().empty() )
                    lastId = parser.LastId();
                return !reader->stop.load();
            },
            sg_quietMs );
        if ( reader->stop )
            break;
        if ( !ready )
            ++fails;
        Log( ready ? "stream ended, opened again" : "stream not opened, tried again later" );
        // again soon, then less often while it keeps failing (at most a minute)
        int const waitMs = std::min( 60000, 3000 * std::max( 1, fails ) );
        for ( int waited = 0; waited < waitMs && !reader->stop; waited += 250 )
            std::this_thread::sleep_for( std::chrono::milliseconds( 250 ) );
    }
}
}

void gDesktopMessages::Want( bool on, std::string const & api, std::string const & token )
{
    std::string const key = on && !api.empty() && !token.empty() ? api + "|" + token : std::string();
    if ( key == sg_readerKey )
        return;
    sg_readerKey = key;
    if ( sg_reader )
    {
        sg_reader->stop = true;
        sg_reader.reset();
        Log( "reader stopped" );
    }
    if ( key.empty() )
        return;
    sg_reader = std::make_shared< Reader >();
    Log( "reader started (the menus are closed in this game)" );
    std::thread( Run, sg_reader, api, token ).detach();
}

bool gDesktopMessages::Take( std::string & name, std::string & text )
{
    if ( !sg_reader )
        return false;
    std::lock_guard< std::mutex > hold( sg_reader->lock );
    if ( sg_reader->came.empty() )
        return false;
    name = sg_reader->came.front().first;
    text = sg_reader->came.front().second;
    sg_reader->came.pop_front();
    return true;
}
