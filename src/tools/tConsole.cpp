/*

*************************************************************************

ArmageTron -- Just another Tron Lightcycle Game in 3D.
Copyright (C) 2000  Manuel Moos (manuel@moosnet.de)

**************************************************************************

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
  
***************************************************************************

*/

#include "tConsole.h"
#include "tLocale.h"
#include <iostream>
#include <chrono>
#include <ctype.h>
#ifdef AA_PAGE_HOST
#include "tConfiguration.h"
#endif

// anchor for the linked list of filters; filters are added automatically from the constructor.
static tConsoleFilter* st_filterAnchor=0;

class tConsoleFilterComparator
{
public:
    static int Compare( const tConsoleFilter* A, const tConsoleFilter*B )
    {
        tASSERT( A && B );
        return B->GetPriority() - A->GetPriority();
    }
};

// *******************************************************************************************
// *
// *	tConsoleFilter
// *
// *******************************************************************************************
//!
//!
// *******************************************************************************************

tConsoleFilter::tConsoleFilter( void )
        : tListItem< tConsoleFilter >( st_filterAnchor )
{
}

// *******************************************************************************************
// *
// *	~tConsoleFilter
// *
// *******************************************************************************************
//!
//!
// *******************************************************************************************

tConsoleFilter::~tConsoleFilter( void )
{
}

// *******************************************************************************************
// *
// *	DoFilterOutput
// *
// *******************************************************************************************
//!
//!		@param	line	the line to filter
//!		@return			the filtered line
//!
// *******************************************************************************************

void tConsoleFilter::DoFilterLine( tString & line )
{
    // no filtering
}

// *******************************************************************************************
// *
// *	DoFilterElement
// *
// *******************************************************************************************
//!
//!		@param	element	the output item parameter ( i.e. player name ) to filter
//!		@return			the filtered parameter
//!
// *******************************************************************************************

void tConsoleFilter::DoFilterElement( tString & element )
{
    // no filtering
}

// *******************************************************************************************
// *
// *	DoGetPriority
// *
// *******************************************************************************************
//!
//!		@return
//!
// *******************************************************************************************

int tConsoleFilter::DoGetPriority( void ) const
{
    return 0;
}

static void FilterLine( tString& line )
{
    // no filtering to do
    if ( !st_filterAnchor )
        return;

    // sort static filters according to priority
    static bool sorted = false;
    if ( !sorted )
    {
        tConsoleFilter::Sort<tConsoleFilterComparator>(st_filterAnchor);
        sorted = true;
    }

    // remove end of line
    bool hasEOL = false;
    int eol = line.Len()-1;
    while ( eol >= 0 && line[eol] == 0 )
        eol--;
    if ( eol >= 0 && line[eol] == '\n' )
    {
        hasEOL = true;
        line = line.SubStr( 0, eol );
    }

    // filter string
    tConsoleFilter* filter = st_filterAnchor;
    while ( filter )
    {
        filter->FilterLine( line );
        filter = filter->Next();
    }

    // add end of line
    if ( hasEOL )
        line += '\n';
}

tConsole *tConsole::s_betterConsole=NULL;

#ifdef AA_PAGE_HOST
static tConsole::LineCallback *s_lineCallback = NULL;
void tConsole::RegisterLineCallback(LineCallback *callback)
{
    s_lineCallback = callback;
}

// players see only the game's own text; diagnostics on the canvas are opt-in
static bool st_browserConsoleLog = false;
static tSettingItem< bool > st_browserConsoleLogConf( "BROWSER_CONSOLE_LOG", st_browserConsoleLog );

void tConsole::BrowserLog(std::string const & line)
{
    std::cout << "BROWSER: " << line << "\n";
    std::cout.flush();
    tRecentLines::Engine().Add( "BROWSER: " + line );
    if ( st_browserConsoleLog )
        con << "BROWSER: " << line.c_str() << "\n";
}
#endif

void tConsole::DiagnosticLine(char const * prefix, std::string const & line)
{
    std::string const text = std::string( prefix ) + ": " + line;
    std::cout << text << "\n";
    std::cout.flush();
    tRecentLines::Engine().Add( text );
}

// *******************************************************************************************
// the engine's recent lines for a bug report (tRecentLines)
// *******************************************************************************************

static double st_WallMs()
{
    return double( std::chrono::duration_cast< std::chrono::milliseconds >( std::chrono::system_clock::now().time_since_epoch() ).count() );
}

void tRecentLines::Trim( double now )
{
    while ( lines_.size() > MAX_LINES || ( !lines_.empty() && lines_.front().at < now - MAX_AGE_MS ) )
        lines_.pop_front();
}

// the page's scrubber, by hand (web/page/src/bugs/recorder.ts scrubSecrets): one pass, no regular expression, whose
// recursion per character a very long line (a room's text joined until a line end) could turn into a stack overflow
static bool st_NameChar( char c )
{
    return isalnum( static_cast< unsigned char >( c ) ) || c == '_' || c == '.' || c == '-';
}

static bool st_Blank( char c )
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

// "%" and two hex digits, one of the given ones (upper case)
static bool st_Encoded( std::string const & text, size_t i, char const * const * hex, int count )
{
    if ( i + 2 >= text.size() || text[ i ] != '%' )
        return false;
    char const h[ 3 ] = { char( toupper( static_cast< unsigned char >( text[ i + 1 ] ) ) ), char( toupper( static_cast< unsigned char >( text[ i + 2 ] ) ) ), 0 };
    for ( int k = 0; k < count; ++k )
        if ( h[ 0 ] == hex[ k ][ 0 ] && h[ 1 ] == hex[ k ][ 1 ] )
            return true;
    return false;
}

static char const * const st_ampHash[] = { "26", "23" };
static char const * const st_queryAmpHash[] = { "3F", "26", "23" };
static char const * const st_equals[] = { "3D" };

bool tRecentLines::IsSecretName( std::string const & name, bool bare )
{
    if ( name.empty() )
        return false;
    // lower case, with camelCase parts split too (apiKey -> api_key): a part ends where a lower case letter meets an upper
    // case one
    std::string n;
    n.reserve( name.size() + 4 );
    for ( size_t i = 0; i < name.size(); ++i )
    {
        unsigned char const c = static_cast< unsigned char >( name[ i ] );
        if ( i > 0 && isupper( c ) && islower( static_cast< unsigned char >( name[ i - 1 ] ) ) )
            n += '_';
        n += char( tolower( c ) );
    }
    if ( n.size() >= 5 && n.compare( n.size() - 5, 5, "token" ) == 0 )
        return true;
    if ( bare && ( n == "key" || n == "code" ) )
        return false;
    static char const * const words[] = { "key", "secret", "session", "signature", "sig", "pass", "password", "auth", "otp", "ticket", "code" };
    size_t start = 0;
    while ( start <= n.size() )
    {
        size_t end = n.find_first_of( "_.-", start );
        if ( end == std::string::npos )
            end = n.size();
        std::string const part = n.substr( start, end - start );
        for ( char const * word : words )
            if ( part == word )
                return true;
        start = end + 1;
    }
    return false;
}

std::string tRecentLines::Scrub( std::string const & text )
{
    static std::string const removed( "[removed]" );
    size_t const n = text.size();
    std::string out;
    out.reserve( n );
    size_t i = 0;
    while ( i < n )
    {
        char const c = text[ i ];
        // a JSON member: "name": "value"
        if ( c == '"' )
        {
            size_t k = i + 1;
            while ( k < n && st_NameChar( text[ k ] ) )
                ++k;
            if ( k > i + 1 && k < n && text[ k ] == '"' )
            {
                size_t m = k + 1;
                while ( m < n && st_Blank( text[ m ] ) )
                    ++m;
                if ( m < n && text[ m ] == ':' )
                {
                    ++m;
                    while ( m < n && st_Blank( text[ m ] ) )
                        ++m;
                    if ( m < n && text[ m ] == '"' && IsSecretName( text.substr( i + 1, k - i - 1 ), false ) )
                    {
                        size_t e = m + 1;
                        while ( e < n && text[ e ] != '"' )
                            ++e;
                        out.append( text, i, m + 1 - i );
                        out += removed;
                        i = e;
                        continue;
                    }
                }
            }
        }
        // a URL's parameter after ? & ; # (or encoded ? & #), or name=value at the start or after a blank
        size_t start = std::string::npos;
        bool bare = false;
        if ( c == '?' || c == '&' || c == ';' || c == '#' )
            start = i + 1;
        else if ( st_Encoded( text, i, st_queryAmpHash, 3 ) )
            start = i + 3;
        else if ( ( i == 0 || st_Blank( text[ i - 1 ] ) ) && st_NameChar( c ) )
        {
            start = i;
            bare = true;
        }
        if ( start != std::string::npos )
        {
            size_t k = start;
            while ( k < n && st_NameChar( text[ k ] ) )
                ++k;
            size_t const sep = ( k < n && text[ k ] == '=' ) ? 1 : ( !bare && st_Encoded( text, k, st_equals, 1 ) ) ? 3 : 0;
            if ( k > start && sep && IsSecretName( text.substr( start, k - start ), bare ) )
            {
                size_t const v = k + sep;
                out.append( text, i, v - i );
                out += removed;
                size_t e = v;
                while ( e < n )
                {
                    char const x = text[ e ];
                    if ( x == '&' || x == '#' || x == ';' || x == '"' || x == '\'' || x == ')' || st_Blank( x ) || st_Encoded( text, e, st_ampHash, 2 ) )
                        break;
                    ++e;
                }
                i = e;
                continue;
            }
        }
        out += c;
        ++i;
    }
    return out;
}

void tRecentLines::Add( std::string const & text, bool chat, double at )
{
    if ( !on_ )
        return;
    if ( at < 0 )
        at = st_WallMs();
    Line line;
    line.at = at;
    if ( chat )
        line.text = "[chat line]";
    else
    {
        // cut first: a line can be very long (a room's text joined until a line end), and nothing past MAX_TEXT is kept
        line.text = Scrub( text.size() > MAX_TEXT + 64 ? text.substr( 0, MAX_TEXT + 64 ) : text );
        while ( !line.text.empty() && ( line.text[ line.text.size() - 1 ] == '\n' || line.text[ line.text.size() - 1 ] == '\r' ) )
            line.text.erase( line.text.size() - 1 );
        if ( line.text.size() > MAX_TEXT )
        {
            // not inside a UTF-8 sequence
            size_t end = MAX_TEXT;
            while ( end > 0 && ( static_cast< unsigned char >( line.text[ end ] ) & 0xC0 ) == 0x80 )
                --end;
            line.text.erase( end );
        }
    }
    std::lock_guard< std::mutex > lock( mutex_ );
    lines_.push_back( line );
    Trim( at );
}

// a line without its colour codes, its line end and the blanks at its ends
static std::string st_PlainLine( tString const & line )
{
    std::string plain( static_cast< char const * >( tColoredString::RemoveColors( line ) ) );
    size_t const first = plain.find_first_not_of( " \r\n" );
    if ( first == std::string::npos )
        return std::string();
    size_t const last = plain.find_last_not_of( " \r\n" );
    return plain.substr( first, last - first + 1 );
}

void tRecentLines::NoteChat( std::string const & line )
{
    if ( !on_ )
        return;
    std::string const text = st_PlainLine( tString( line.c_str() ) );
    if ( text.empty() )
        return;
    std::lock_guard< std::mutex > lock( mutex_ );
    // a repeat moves to the end: the line the console holds back stays among the kept ones (any other line printed ends
    // the hold), however long the room is quiet
    for ( std::deque< std::string >::iterator i = chats_.begin(); i != chats_.end(); ++i )
        if ( *i == text )
        {
            chats_.erase( i );
            break;
        }
    while ( chats_.size() >= CHATS_KEPT )
        chats_.pop_front();
    chats_.push_back( text );
}

void tRecentLines::SetOwnNames( NamesSource * names )
{
    ownNames_ = names;
}

void tRecentLines::AddConsole( tString const & line, double at )
{
    if ( !on_ )
        return;
    if ( at < 0 )
        at = st_WallMs();
    std::string const raw( static_cast< char const * >( line ) );
    std::string const plain = st_PlainLine( line );
    if ( plain.empty() )
        return;
    bool chat = false;
    {
        // a chat line the hook named: every copy of it (a debug build prints each twice), and one the console held back
        // and prints later with " (N times)" after it. Never used up, so no other line takes its place
        std::lock_guard< std::mutex > lock( mutex_ );
        for ( std::string const & c : chats_ )
            if ( plain == c || ( plain.size() > c.size() && plain.compare( 0, c.size(), c ) == 0 && plain[ c.size() ] == ' ' ) )
                chat = true;
    }
    // the room's direct message in the whisper's colour (src/tron/gPlatformSocial.cpp), as the page's chat/sort.ts
    // sortRoomDirect knows it: "[from name] text", "[to name] text"
    size_t const start = raw.find_first_not_of( ' ' );
    if ( !chat && start != std::string::npos && raw.size() > start + 8 )
    {
        std::string code = raw.substr( start, 8 );
        for ( size_t i = 0; i < code.size(); ++i )
            code[ i ] = char( tolower( static_cast< unsigned char >( code[ i ] ) ) );
        if ( code == "0xff8cff" && ( plain.compare( 0, 6, "[from " ) == 0 || plain.compare( 0, 4, "[to " ) == 0 ) )
            chat = true;
    }
    // the copy of the player's own private message a sty+ct room prints, "<own name> --> other: text" (the page's
    // sortEcho, src/tron/gHudChatSort.cpp gChatSortEcho): only with a name of a player on this computer at its start
    if ( !chat && ownNames_ )
        for ( std::string const & name : ( *ownNames_ )() )
            if ( !name.empty() && plain.compare( 0, name.size(), name ) == 0 && plain.compare( name.size(), 5, " --> " ) == 0 &&
                 plain.find( ": ", name.size() + 5 ) != std::string::npos )
                chat = true;
    Add( plain, chat, at );
}

std::vector< tRecentLines::Line > tRecentLines::Lines( double now ) const
{
    if ( now < 0 )
        now = st_WallMs();
    std::lock_guard< std::mutex > lock( mutex_ );
    std::vector< Line > out;
    for ( Line const & l : lines_ )
        if ( l.at >= now - MAX_AGE_MS )
            out.push_back( l );
    return out;
}

void tRecentLines::Clear()
{
    std::lock_guard< std::mutex > lock( mutex_ );
    lines_.clear();
    chats_.clear();
}

tRecentLines & tRecentLines::Engine()
{
    // only the desktop client keeps them: the browser build's page records the lines itself, and a server or the
    // classic client sends no report. Never destroyed: a line printed while the program ends must find its mutex
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
    static tRecentLines & lines = *new tRecentLines( true );
#else
    static tRecentLines & lines = *new tRecentLines( false );
#endif
    return lines;
}

tConsole::~tConsole(){
    if (s_betterConsole == this)
        s_betterConsole = NULL;
}

// stored line
static tString line_("");

void tConsole::PrintLine(tString const & line, int repetitions)
{
    if( repetitions > 1 )
    {
        // find the true line end. Sometimes, there are trailing color codes.
        char const * lineEnd = strstr( line, "\n" );
        int length = line.Len()-2;
        if( lineEnd )
        {
            length = lineEnd - (char const *)line;
        }
        PrintLine( line.SubStr(0, length) + " 0xffffff" + tOutput("$console_repetition", repetitions ), 1 );
    }
    else
    {
#ifdef AA_PAGE_HOST
        if (s_lineCallback)
        {
            int end = line.Len()-1;
            while ( end >= 0 && ( line[end] == 0 || line[end] == '\n' ) )
                --end;
            (*s_lineCallback)( line.SubStr( 0, end+1 ) );
        }
#endif
        tRecentLines::Engine().AddConsole( line );
        // print
        if (s_betterConsole)
            s_betterConsole->DoPrint( line );
        else
            DoPrint( line );
    }
}

tConsole & tConsole::Print(tString const & s)
{
    // append to line
    line_ += s;

    // determine if a newline was received
    bool newline = false;
    for ( int i = s.Len()-1; i>=0; --i )
        if ( s(i) == '\n' )
            newline = true;

    if ( newline )
    {
        // filter
        FilterLine( line_ );

        // check for repetitions
        static tString lastLine("not the last line");
        static int repetitions = 0;
        static int threshold = 1;
        if( lastLine != line_ )
        {
            if( repetitions > 0 )
            {
                PrintLine( lastLine, repetitions );
            }

            repetitions = 0;
            threshold = 1;
            lastLine = line_;
        }
        else
        {
            repetitions++;
            if( threshold < 10 || repetitions >= threshold )
            {
                PrintLine( line_, repetitions );
 
                if( threshold < 10 )
                {
                    threshold++;
                }
                else
                {
                    threshold*=10;
                }
                repetitions = 0;
            }

            line_ = "";
            return *this;
        }

        PrintLine( line_, 1 );

        line_ = "";
    }

    return *this;
}

void tConsole::CenterDisplay(tString s,REAL timeout,REAL r,REAL g,REAL b)
{
    FilterLine(s);

    if (s_betterConsole)
        s_betterConsole->DoCenterDisplay(s,timeout,r,g,b);
    else
        DoCenterDisplay(s,timeout,r,g,b);
}

/// @brief Prints a line to the console.
/// @param s the line to print
/// @return self-reference for chaining
tConsole & tConsole::DoPrint(const tString& s){
    std::cout << tColoredString::RemoveColors(s);
    std::cout.flush();
    return *this;
}

void tConsole::DoCenterDisplay(const tString& s,REAL timeout,REAL r,REAL g,REAL b){
    std::cout << s;
    std::cout.flush();
}

void tConsole::RegisterBetterConsole(tConsole *better){
    s_betterConsole = better;
}

tString tConsole::ColorString(REAL r, REAL g, REAL b) const{
    if (s_betterConsole)
        return s_betterConsole->ColorString(r,g,b);
    else
        return tString("");
}


static tConsole::MessageCallback *s_messageCallback = NULL;
void tConsole::RegisterMessageCallback(MessageCallback *a_callback)
{
    s_messageCallback = a_callback;
}

bool tConsole::Message(const tOutput& message, const tOutput& interpretation, REAL timeout){
    if (s_messageCallback)
        return (*s_messageCallback)(message, interpretation, timeout);
    else
    {
        con << tString(message) << ":\n";
        con << tString(interpretation) << '\n';
        return true;
    }
}

static tConsole::IdleCallback *s_idleCallback = NULL;
void tConsole::RegisterIdleCallback(IdleCallback *a_callback)
{
    s_idleCallback = a_callback;
}

bool tConsole::Idle( bool processInput ){
    if (s_idleCallback)
    {
        return (*s_idleCallback)( processInput );
    }
    else
    {
        return false;
    }
}

tConsole con;


