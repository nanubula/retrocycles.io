// What the client's own recording takes from the server's text; see gRecordLocalText.h.

#include "gRecordLocalText.h"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace gRecordLocal
{
namespace
{
//! the stock templates and what their parameters hold
struct Role
{
    char const * key;
    TextFacts::Kind kind;
    int killer, victim, winner, points, auth;   // auth: 0 when left out
};

Role const s_roles[] = {
    { "player_free_frag", TextFacts::Kind_Frag, 1, 2, 0, 0 },
    { "player_win_frag", TextFacts::Kind_Frag, 1, 3, 0, 2 },
    { "player_teamkill", TextFacts::Kind_Teamkill, 1, 2, 0, 0 },
    { "player_free_suicide", TextFacts::Kind_Suicide, 0, 1, 0, 0 },
    { "player_lose_suicide", TextFacts::Kind_Suicide, 0, 1, 0, 2 },
    { "player_kill_collapse", TextFacts::Kind_Zone, 0, 1, 0, 0 },
    { "player_admin_kill", TextFacts::Kind_Other, 0, 1, 0, 0 },
    { "player_win_survivor", TextFacts::Kind_Winner, 0, 0, 1, 2 },
    { "player_win_instant", TextFacts::Kind_Winner, 0, 0, 1, 2 },
    { "player_win_command", TextFacts::Kind_Winner, 0, 0, 1, 2 },
    { "player_win_conquest", TextFacts::Kind_Winner, 0, 0, 1, 2 },
    // the centre line "Winner: <team>": the name comes after the template's text
    { "gamestate_winner_winner", TextFacts::Kind_Winner, 0, 0, 1, 0 },
    // "\3\1 has been logged in as \2.": the order of an administrator (\3, mostly empty) is cut off the front
    { "login_message", TextFacts::Kind_Login, 0, 1, 0, 0, 2 },
    { "login_message_special", TextFacts::Kind_Login, 0, 1, 0, 0, 2 },
};

bool IsHex( char c )
{
    return std::isxdigit( static_cast< unsigned char >( c ) ) != 0;
}

std::string Trim( std::string const & s )
{
    size_t b = 0, e = s.size();
    while ( b < e && std::isspace( static_cast< unsigned char >( s[b] ) ) )
        ++b;
    while ( e > b && std::isspace( static_cast< unsigned char >( s[ e - 1 ] ) ) )
        --e;
    return s.substr( b, e - b );
}

bool Number( std::string const & s )
{
    std::string const t = Trim( s );
    size_t i = t.size() && t[0] == '-' ? 1 : 0;
    if ( i >= t.size() )
        return false;
    for ( ; i < t.size(); ++i )
        if ( !std::isdigit( static_cast< unsigned char >( t[i] ) ) )
            return false;
    return true;
}

bool Known( std::string const & name, std::vector< std::string > const & names )
{
    return !name.empty() && std::find( names.begin(), names.end(), name ) != names.end();
}

//! every way the literals and parameters can cover the line: the parameters' texts
void Readings( std::string const & line, std::vector< std::string > const & literals, size_t k, size_t pos, std::vector< std::string > & caps,
               std::vector< std::vector< std::string > > & out )
{
    if ( out.size() > 64 )
        return;
    std::string const & lit = literals[k];
    if ( k + 1 == literals.size() )
    {
        // the last literal ends the line
        if ( line.size() >= pos + lit.size() && line.size() - lit.size() >= pos && line.compare( line.size() - lit.size(), lit.size(), lit ) == 0 &&
             ( caps.empty() || line.size() - lit.size() > pos ) )
        {
            if ( !caps.empty() )
                caps.back() = line.substr( pos, line.size() - lit.size() - pos );
            else if ( line.size() != lit.size() )
                return;
            out.push_back( caps );
        }
        return;
    }
    // literal k starts somewhere at or after pos (exactly at pos for the first one); the parameter before it ends there
    for ( size_t at = pos; at + lit.size() <= line.size(); ++at )
    {
        if ( k == 0 && at != 0 )
            break;
        if ( k > 0 && at == pos )
            continue;   // a parameter is never empty
        if ( line.compare( at, lit.size(), lit ) != 0 )
            continue;
        if ( k > 0 )
            caps.back() = line.substr( pos, at - pos );
        caps.push_back( std::string() );
        Readings( line, literals, k + 1, at + lit.size(), caps, out );
        caps.pop_back();
    }
}
}

std::string StripColors( std::string const & text )
{
    std::string out;
    out.reserve( text.size() );
    for ( size_t i = 0; i < text.size(); )
    {
        if ( text[i] == '0' && i + 7 < text.size() + 1 && i + 1 < text.size() && text[ i + 1 ] == 'x' )
        {
            if ( i + 8 <= text.size() && text.compare( i + 2, 6, "RESETT" ) == 0 )
            {
                i += 8;
                continue;
            }
            if ( i + 8 <= text.size() && IsHex( text[ i + 2 ] ) && IsHex( text[ i + 3 ] ) && IsHex( text[ i + 4 ] ) && IsHex( text[ i + 5 ] ) &&
                 IsHex( text[ i + 6 ] ) && IsHex( text[ i + 7 ] ) )
            {
                i += 8;
                continue;
            }
        }
        out += text[i++];
    }
    return out;
}

void TextMatcher::AddLanguage( std::string const & fileText )
{
    size_t at = 0;
    while ( at < fileText.size() )
    {
        size_t end = fileText.find( '\n', at );
        if ( end == std::string::npos )
            end = fileText.size();
        std::string line = fileText.substr( at, end - at );
        at = end + 1;
        if ( !line.empty() && line[ line.size() - 1 ] == '\r' )
            line.erase( line.size() - 1 );
        size_t k = 0;
        while ( k < line.size() && !std::isspace( static_cast< unsigned char >( line[k] ) ) )
            ++k;
        std::string const key = line.substr( 0, k );
        Role const * role = 0;
        for ( Role const & r : s_roles )
            if ( key == r.key )
                role = &r;
        if ( !role )
            continue;
        std::string value = line.substr( k );
        // the file's escapes: \n is a line break (the end of the message), \N a parameter
        std::string text;
        for ( size_t i = 0; i < value.size(); ++i )
        {
            if ( value[i] == '\\' && i + 1 < value.size() && value[ i + 1 ] == 'n' )
            {
                ++i;
                text += '\n';
                continue;
            }
            text += value[i];
        }
        text = Trim( StripColors( text ) );
        if ( !std::strcmp( role->key, "gamestate_winner_winner" ) )
            text += "\\1";
        if ( role->kind == TextFacts::Kind_Login )
        {
            // the order's parameter (\3 or \4) first: a login an administrator ordered is not read
            if ( text.size() < 2 || text[0] != '\\' || ( text[1] != '3' && text[1] != '4' ) )
                continue;
            text = text.substr( 2 );
        }
        Template t;
        t.kind = role->kind;
        t.killer = role->killer;
        t.victim = role->victim;
        t.winner = role->winner;
        t.points = role->points;
        t.auth = role->auth;
        std::string lit;
        for ( size_t i = 0; i < text.size(); ++i )
        {
            if ( text[i] == '\\' && i + 1 < text.size() && text[ i + 1 ] >= '1' && text[ i + 1 ] <= '9' )
            {
                t.literals.push_back( lit );
                lit.clear();
                t.params.push_back( text[ i + 1 ] - '0' );
                ++i;
                continue;
            }
            lit += text[i];
        }
        t.literals.push_back( lit );
        // a template that is all parameter would fit any line
        bool any = false;
        for ( std::string const & l : t.literals )
            if ( !Trim( l ).empty() )
                any = true;
        if ( !any || t.params.empty() )
            continue;
        templates_.push_back( t );
    }
}

bool TextMatcher::Match( std::string const & rawLine, std::vector< std::string > const & players, std::vector< std::string > const & teams,
                         TextFacts & out ) const
{
    std::string const line = Trim( StripColors( rawLine ) );
    if ( line.empty() || line.size() > 1000 )
        return false;
    bool found = false;
    bool conflict = false;
    TextFacts facts;
    for ( Template const & t : templates_ )
    {
        std::vector< std::vector< std::string > > readings;
        std::vector< std::string > caps;
        Readings( line, t.literals, 0, 0, caps, readings );
        for ( std::vector< std::string > const & r : readings )
        {
            auto param = [&]( int n ) -> std::string {
                for ( size_t i = 0; i < t.params.size() && i < r.size(); ++i )
                    if ( t.params[i] == n )
                        return Trim( r[i] );
                return std::string();
            };
            if ( t.points && !Number( param( t.points ) ) )
                continue;
            TextFacts f;
            f.kind = t.kind;
            if ( t.killer )
            {
                f.killer = param( t.killer );
                if ( !Known( f.killer, players ) )
                    continue;
            }
            if ( t.victim )
            {
                f.victim = param( t.victim );
                if ( !Known( f.victim, players ) )
                    continue;
            }
            if ( t.winner )
            {
                f.winner = param( t.winner );
                if ( !Known( f.winner, teams ) && !Known( f.winner, players ) )
                    continue;
            }
            if ( t.auth )
            {
                f.auth = param( t.auth );
                if ( f.auth.empty() || std::any_of( f.auth.begin(), f.auth.end(), []( char c ) { return std::isspace( static_cast< unsigned char >( c ) ) != 0; } ) )
                    continue;
            }
            if ( !found )
            {
                facts = f;
                found = true;
            }
            else if ( facts.kind != f.kind || facts.killer != f.killer || facts.victim != f.victim || facts.winner != f.winner || facts.auth != f.auth )
                conflict = true;
        }
    }
    if ( !found || conflict )
        return false;
    out = facts;
    return true;
}
}
