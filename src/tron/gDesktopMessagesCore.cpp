// See gDesktopMessagesCore.h.

#include "gDesktopMessagesCore.h"

#include <nlohmann/json.hpp>

#include <cctype>

namespace gDesktopMessages
{
void SseParser::Feed( char const * text, size_t size, std::vector< SseEvent > & out )
{
    rest_.append( text, size );
    // a byte order mark at the very start is not part of the first line
    if ( !started_ && rest_.size() >= 3 )
    {
        started_ = true;
        if ( rest_.compare( 0, 3, "\xEF\xBB\xBF" ) == 0 )
            rest_.erase( 0, 3 );
    }
    size_t from = 0;
    while ( true )
    {
        size_t const end = rest_.find_first_of( "\r\n", from );
        if ( end == std::string::npos )
            break;
        // a lone CR at the end may be the first half of CRLF: wait for the next piece
        if ( rest_[end] == '\r' && end + 1 == rest_.size() )
            break;
        Line( rest_.substr( from, end - from ), out );
        from = end + ( rest_[end] == '\r' && rest_[end + 1] == '\n' ? 2 : 1 );
    }
    rest_.erase( 0, from );
}

void SseParser::Line( std::string const & line, std::vector< SseEvent > & out )
{
    if ( line.empty() )
    {
        if ( hasData_ )
        {
            SseEvent e;
            e.event = event_.empty() ? "message" : event_;
            e.data = data_;
            e.id = hasId_ ? id_ : std::string();
            if ( hasId_ )
                lastId_ = id_;
            out.push_back( e );
        }
        event_.clear();
        data_.clear();
        id_.clear();
        hasData_ = hasId_ = false;
        return;
    }
    if ( line[0] == ':' )
        return;
    size_t const colon = line.find( ':' );
    std::string const field = colon == std::string::npos ? line : line.substr( 0, colon );
    std::string value = colon == std::string::npos ? std::string() : line.substr( colon + 1 );
    if ( !value.empty() && value[0] == ' ' )
        value.erase( 0, 1 );
    if ( field == "event" )
        event_ = value;
    else if ( field == "data" )
    {
        if ( hasData_ )
            data_ += "\n";
        data_ += value;
        hasData_ = true;
    }
    else if ( field == "id" && value.find( '\0' ) == std::string::npos )
    {
        id_ = value;
        hasId_ = true;
    }
}

namespace
{
// no colour codes (0xRRGGBB, 0xRESETT) and no line breaks: the console line is the game's own
std::string Plain( std::string const & s, size_t most )
{
    std::string out;
    for ( size_t i = 0; i < s.size() && out.size() < most; )
    {
        if ( s.compare( i, 2, "0x" ) == 0 && i + 8 <= s.size() )
        {
            bool hex = true;
            for ( size_t j = i + 2; j < i + 8; ++j )
                hex = hex && std::isxdigit( static_cast< unsigned char >( s[j] ) );
            if ( hex || s.compare( i, 8, "0xRESETT" ) == 0 )
            {
                i += 8;
                continue;
            }
        }
        char const c = s[i++];
        out += ( c == '\n' || c == '\r' || c == '\t' ) ? ' ' : c;
    }
    return out;
}
}

bool FromOther( std::string const & message, std::string const & conversations, std::string & name, std::string & text )
{
    nlohmann::json const m = nlohmann::json::parse( message, nullptr, false );
    nlohmann::json const c = nlohmann::json::parse( conversations, nullptr, false );
    if ( !m.is_object() || !c.is_object() || !m.contains( "from" ) || !m["from"].is_string() || !m.contains( "text" ) || !m["text"].is_string() )
        return false;
    std::string const from = m["from"].get< std::string >();
    auto const list = c.find( "conversations" );
    if ( list == c.end() || !list->is_array() )
        return false;
    // the conversation with the sender: they are its other one (the player's own message names someone else there)
    for ( auto const & one : *list )
    {
        if ( !one.is_object() || !one.contains( "user" ) || !one["user"].is_object() )
            continue;
        nlohmann::json const & user = one["user"];
        if ( user.value( "userId", std::string() ) != from )
            continue;
        std::string shown = user.value( "name", std::string() );
        if ( shown.empty() )
            shown = user.value( "handle", std::string() );
        name = Plain( shown, 40 );
        text = Plain( m["text"].get< std::string >(), 400 );
        return !name.empty();
    }
    return false;
}
}
