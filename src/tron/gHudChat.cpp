/*
SPDX-License-Identifier: GPL-2.0-or-later

This file is part of the browser and platform additions to Armagetron Advanced.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

/* The chat lines drawn by the game: see gHudChat.h. Every measure is the page's (styles/chat.css, the desktop window's
   rules) in its unit `u`. A line is sorted once, when it comes (gHudChatSort.cpp); the drawing is one display list,
   made again only when the lines shown change, one of them steps in its fade or the window changes. The chat line
   being typed (the classic chat or console line, se_typedLineHook) is the page's open line, its well, under the lines;
   its drawing is a second display list, made again when its text, cursor, caret blink or place change. */

#include "gHudChat.h"
// config.h: DEDICATED
#include "defs.h"

#ifndef DEDICATED

#include "gHudChatSort.h"
#include "gHudChatLine.h"
#include "gHudSuggest.h"
#include "gHudScoresSort.h"
#include "gHudDraw.h"
#include "gHudFeed.h"
#include "gHudScores.h"
#include "gHudMenu.h"
#include "rConsole.h"
#include "rDisplayList.h"
#include "rRender.h"
#include "rGL.h"
#include "rScreen.h"
#include "tSysTime.h"
#include "tLocale.h"
#include "tConsole.h"
#include "tConfiguration.h"
#include "ePlayer.h"
#include "eShownNames.h"
#include "nNetwork.h"
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
#include "gBrowser.h"
#endif

#include <algorithm>
#include <cmath>
#include <sstream>
#include <vector>

namespace
{
using namespace gHudDraw;

// ChatOverlay.tsx: LINE_MS, TEAM_LINE_MS, REST_LINES (a team line stays longer: it was gone before it
// was read in a fight)
double const LINE_SECONDS = 12, TEAM_LINE_SECONDS = 20;
size_t const REST_LINES = 8;
// the lines kept: as many as the classic console keeps (rConsole.cpp MAXBACK), so PageUp goes back as far as there
size_t const KEEP = 300;
// paged back the chat grows taller, as the classic console does: it shows up to CONSOLE_ROWS_MAX + 1 lines from its top
// line (19 + 1, rConsoleGraph.cpp Render) and a scroll key moves that line 10 (rConsole::Scroll)
size_t const PAGE_LINES = 20, PAGE_STEP = 10;
// the lines come in over 160 ms (chat.css chat-in), in these steps; the drawing is made again at each
double const FADE_SECONDS = .16;
int const FADE_STEPS = 4;

std::vector< gChatLine > sg_lines;
// the scroll keys' lines: held this long after the last key, as the classic console's (rConsole::ScrolledBack, 15 s;
// the page's ChatOverlay.tsx PAGED_MS is 6 s, short for 20 lines)
gChatPaging sg_paging;
double sg_pagedAt = -1;
double const PAGED_SECONDS = 15;

//! the game feed shows the events (gHudFeed.cpp)
bool FeedUp()
{
    return gHudFeedUp();
}

//! how a span is set (gHudChatSort.h gChatStyle) in the HUD's faces
Text RunOf( gChatSpan const & span, REAL size )
{
    Text run( span.text, size, span.spacing );
    switch ( span.style )
    {
    case gChatStyle_Words: run.face = UI; break;
    case gChatStyle_Strong:
    case gChatStyle_Name: run.face = UI_BOLD; break;
    case gChatStyle_Tag: run.size = size * .8f; break;
    case gChatStyle_EventWords: run.face = LABEL_REGULAR; break;
    case gChatStyle_EventName: run.narrow = MEDIUM; break;
    case gChatStyle_Points: run.tabular = true; break;
    case gChatStyle_Loss: run.tabular = true; run.narrow = MEDIUM; break;
    }
    return run;
}

//! what shows now: the lines and their fade steps, and the window. The drawing is made again when it changes
struct Shown
{
    int ids[PAGE_LINES], fades[PAGE_LINES];
    size_t count;
    int width, height;
    bool paged;
    int names; // se_ShownNamesRevision

    bool operator==( Shown const & o ) const
    {
        if ( count != o.count || width != o.width || height != o.height || paged != o.paged || names != o.names )
            return false;
        for ( size_t i = 0; i < count; ++i )
            if ( ids[i] != o.ids[i] || fades[i] != o.fades[i] )
                return false;
        return true;
    }
};

//! the page's --u (faces.css :root) in a window `W` pixels wide
REAL Unit( REAL W )
{
    return std::max( REAL( .8 ), std::min( REAL( 1.25 ), .000651f * W ) );
}

//! the left edge of the box's inside (chat.css .chat: its words end up where the feed's are at the right)
REAL InnerLeft( REAL W, REAL u )
{
    return std::max( REAL( 4 ), .05f * W - 46 * u - 1 ) + 1 + 16 * u;
}

//! the lines' top: the box's (chat.css .chat, top 3.4vh), its border and padding
REAL LinesTop( REAL H, REAL u )
{
    return .034f * H + 1 + 12 * u;
}

//! the lowest the lines go paged back, from the window's top: clear of the HUD's rail and gauges at the foot
REAL PagedFoot( REAL H )
{
    return .7f * H;
}

//! the lines paged back that fit above PagedFoot, a line of one row each (Draw stops at a line that goes past it)
size_t PagedLines( REAL W, REAL H )
{
    REAL const u = Unit( W );
    REAL const line = ( 1.32f * 20 + 2 + 1 + 3 ) * u;
    REAL const fit = ( PagedFoot( H ) - LinesTop( H, u ) ) / line;
    return std::max( size_t( 1 ), std::min( PAGE_LINES, size_t( fit > 1 ? fit : 1 ) ) );
}

//! draws the lines, up to the one that goes past `foot`; returns the foot of the last one drawn
REAL Draw( Shown const & shown, gChatLine const * const * lines, REAL foot )
{
    Canvas const canvas = { REAL( shown.width ), REAL( shown.height ) };
    REAL const W = canvas.width, H = canvas.height;
    // the page's --u (faces.css :root) and the box (chat.css .chat): its left edge, top, width, padding and line
    REAL const u = Unit( W );
    REAL const box = std::max( 440 * u, std::min( .3f * W, 640 * u ) );
    REAL const left = InnerLeft( W, u );
    REAL const inner = box - 2 * 16 * u - 2;
    // the strip's padding (.chat-strip), and the line's (.chat-line) and the gap between lines (.chat-lines)
    REAL const padX = 10 * u, padTop = 2 * u, padBottom = 1 * u;

    // no bar behind a line: the words carry the feed's outline; a label's caps stand on their block
    TextPass text, tags;
    text.outline = true;
    tags.shadow = false;
    REAL const edge = std::max( REAL( 1.25 ), 1.7f * u );
    glDisable( GL_TEXTURE_2D );
    glEnable( GL_BLEND );
    glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    BeginQuads();

    REAL y = LinesTop( H, u );
    for ( size_t l = 0; l < shown.count; ++l )
    {
        // the names as they show (eShownNames.h)
        gChatLine const line = gChatShown( *lines[l], []( std::string const & name, std::string & nick ) { return se_ShownNick( name, nick ); } );
        // chat-in: ease-out from 0 to 1
        REAL const t = shown.fades[l] / REAL( FADE_STEPS );
        REAL const alpha = 1 - ( 1 - t ) * ( 1 - t );
        REAL const size = gChatSize( line.kind ) * u;
        Face const face = line.kind == gChat_Event || line.kind == gChat_Presence ? LABEL_REGULAR : UI;
        // the browser's line box: the face's ascent and descent in whole pixels, the leading split above and below
        REAL const ascent = std::floor( Ascent( face ) * size + .5f ), descent = std::floor( Descent( face ) * size + .5f );
        REAL const lineHeight = 1.32f * size;

        std::vector< gChatSpan > const spans = gChatSpans( line );
        std::vector< Text > runs;
        for ( size_t s = 0; s < spans.size(); ++s )
            runs.push_back( RunOf( spans[s], size ) );
        std::vector< gChatRow > const rows = gChatWrap( spans, inner - 2 * padX, [&runs]( size_t s, unsigned char c ) { return float( runs[s].Advance( c ) ); }, 4 * u );
        if ( l > 0 && y + padTop + rows.size() * lineHeight + padBottom > foot )
            break;

        y += padTop;
        for ( size_t r = 0; r < rows.size(); ++r )
        {
            REAL const baseline = y + r * lineHeight + ( lineHeight - ascent - descent ) * .5f + ascent;
            for ( size_t p = 0; p < rows[r].pieces.size(); ++p )
            {
                gChatPlaced const & piece = rows[r].pieces[p];
                Text run = runs[piece.span];
                run.text = piece.text;
                if ( spans[piece.span].style == gChatStyle_Tag )
                {
                    // team chat's label: a block of the channel's colour round dark caps, as tall as the words
                    REAL const tagPad = 4 * u;
                    REAL const tx = left + padX + piece.x - tagPad, ty = baseline - ascent + 1 * u, tw = run.Width() + 2 * tagPad, th = ascent + descent - 2 * u;
                    canvas.Rect( tx - edge, ty - edge, tw + 2 * edge, th + 2 * edge, Rgb( 4, 6, 9, .92f * alpha ) );
                    canvas.Rect( tx, ty, tw, th, Hex( spans[piece.span].colour, alpha ) );
                    // its caps in the block's middle (Akshar's cap height about .68 em)
                    tags.Add( run, left + padX + piece.x, baseline + ( descent - ascent ) * .5f + .34f * run.size, Rgb( 5, 8, 12, alpha ) );
                    continue;
                }
                text.Add( run, left + padX + piece.x, baseline, Hex( spans[piece.span].colour, alpha ) );
            }
        }
        y += rows.size() * lineHeight + padBottom + 3 * u;
    }

    RenderEnd();
    text.Draw( canvas, u );
    tags.Draw( canvas, u );
    glColor4f( 1, 1, 1, 1 );
    // the gap after the last line is no part of the list
    return y - 3 * u;
}

Shown sg_shown;
// the foot of the lines sg_shown draws, and of the lines drawn this frame (-1: none)
REAL sg_shownFoot = -1, sg_linesFoot = -1;

// ---- the chat line being typed (ChatOverlay.tsx: the open panel's well; chat.css .chat-well) ----------------------

// the caret's blink (the browser's on Windows: the system's caret blink time, 530 ms by default)
double const BLINK_SECONDS = .53;

//! the classic line being typed, as se_typedLineHook gives it: its text and cursor live while it is open
struct Typed
{
    tString const * text;
    int const * cursor;
    // the selection's other end (-1: none)
    int const * selectFrom;
    bool console;
    // what was drawn last, and when the text or the cursor last changed (the caret then shows at once)
    std::string last;
    int lastCursor;
    double changedAt;
    // the text's scroll in its field, in pixels
    REAL scroll;
    // when the line opened, when the game last drew it (-1: not yet), and whether the bug report heard it was not
    double openedAt, drawnAt;
    bool missNoted;

    Typed(): text( NULL ), cursor( NULL ), selectFrom( NULL ), console( false ), lastCursor( -1 ), changedAt( 0 ), scroll( 0 ), openedAt( 0 ), drawnAt( -1 ), missNoted( false ) {}
};
Typed sg_typed;

// ---- the console line's setting suggestions (gHudSuggest.h) -------------------------------------------------------

// the names the console line can run, gathered as it opens
std::vector< std::string > sg_suggestNames;

std::vector< std::string > MatchSettings( std::string const & word )
{
    return gSuggestMatch( sg_suggestNames, word );
}

gSuggest sg_suggest( &MatchSettings );

//! the chat line's names after /msg, /invite and the like: the other players of the game, each as it shows (eShownNamesCommand sends the
//! room's name), in the one word a command takes
std::vector< std::string > MatchPlayers( std::string const & word )
{
    std::vector< std::string > names;
    std::vector< eShownNamesPlayer > players;
    if ( se_ShownPlayers( players ) )
    {
        for ( size_t i = 0; i < players.size(); ++i )
        {
            std::string const name = se_ChatCommandName( eShownNamesTyped( players, i, &se_ShownKey ) );
            if ( !name.empty() && std::find( names.begin(), names.end(), name ) == names.end() )
                names.push_back( name );
        }
        return gSuggestMatch( names, word );
    }
    for ( int i = se_PlayerNetIDs.Len() - 1; i >= 0; --i )
    {
        ePlayerNetID const * p = se_PlayerNetIDs( i );
        if ( !p || p->Owner() == sn_myNetID )
            continue;
        std::string const name = se_ChatCommandName( std::string( static_cast< char const * >( p->GetName() ) ) );
        if ( !name.empty() && std::find( names.begin(), names.end(), name ) == names.end() )
            names.push_back( name );
    }
    return gSuggestMatch( names, word );
}

#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
//! every setting and command the console line can run: the console runs its lines at the owner's level
//! (gMenus.cpp gMemuItemConsole); passwords and secrets are left out
void GatherSettings()
{
    sg_suggestNames.clear();
    tConfItemBase::tConfItemMap const & map = tConfItemBase::GetConfItemMap();
    for ( tConfItemBase::tConfItemMap::const_iterator i = map.begin(); i != map.end(); ++i )
    {
        std::string const name( static_cast< char const * >( i->first ) );
        if ( name.empty() || gSuggestHidden( name ) || i->second->GetRequiredLevel() < tAccessLevel_Owner )
            continue;
        sg_suggestNames.push_back( name );
    }
}
#endif

tConfItemBase * Setting( std::string const & name )
{
    tConfItemBase::tConfItemMap const & map = tConfItemBase::GetConfItemMap();
    tConfItemBase::tConfItemMap::const_iterator const found = map.find( tString( name.c_str() ) );
    return found == map.end() ? NULL : found->second;
}

//! a setting's current value as the console would save it, on one line
std::string SettingValue( std::string const & name )
{
    tConfItemBase * item = Setting( name );
    if ( !item )
        return std::string();
    std::ostringstream value;
    item->WriteVal( value );
    std::string text = value.str();
    std::replace( text.begin(), text.end(), '\n', ' ' );
    std::replace( text.begin(), text.end(), '\r', ' ' );
    std::replace( text.begin(), text.end(), '\t', ' ' );
    return text;
}

//! a setting's help text, colours removed, on one line; empty when it has none (the locale then gives back its id)
std::string SettingHelp( std::string const & name )
{
    tConfItemBase * item = Setting( name );
    if ( !item )
        return std::string();
    tString const help( item->GetHelp() );
    std::string text( static_cast< char const * >( tColoredString::RemoveColors( help ) ) );
    std::replace( text.begin(), text.end(), '\n', ' ' );
    std::replace( text.begin(), text.end(), '\t', ' ' );
    std::string id = name + "_help";
    for ( size_t c = 0; c < id.size(); ++c )
        if ( id[c] >= 'A' && id[c] <= 'Z' )
            id[c] = static_cast< char >( id[c] - 'A' + 'a' );
    while ( !text.empty() && text[ text.size() - 1 ] == ' ' )
        text.erase( text.size() - 1 );
    if ( text == id || text == "UNDOCUMENTED" )
        return std::string();
    return text;
}

#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
bool TypedLine( tString const * text, int const * cursor, int const * selectFrom, bool console )
{
    sg_typed = Typed();
    sg_suggest = gSuggest( &MatchSettings );
    if ( !text || !cursor || !gHudChatActive() )
        return false;
    sg_typed.text = text;
    sg_typed.cursor = cursor;
    sg_typed.selectFrom = selectFrom;
    sg_typed.console = console;
    sg_typed.changedAt = tRealSysTimeFloat();
    sg_typed.openedAt = sg_typed.changedAt;
    if ( console )
        GatherSettings();
    else
        sg_suggest = gSuggest( &MatchPlayers, &gSuggestNameWordOf, false );
    return true;
}

// the line a menu item gave TypedLine (`text`) shows as the game draws it (gChatLineShown); the item draws the classic
// line when not. Also not when the line it gave is no longer the one here (another line's close took it away)
bool TypedLineShown( tString const * text )
{
    char const * reason = NULL;
    if ( !gHudChatActive() )
        reason = "off";
    else if ( !text || sg_typed.text != text )
        reason = "lineLost";
    else if ( !gChatLineShown( sg_typed.openedAt, sg_typed.drawnAt, tRealSysTimeFloat() ) )
        reason = "notDrawn";
    if ( !reason )
        return true;
    // once per line, for a bug report: "CHAT: line skipped reason=R, classic line shown"
    if ( sg_typed.text == text && !sg_typed.missNoted )
    {
        sg_typed.missNoted = true;
        tConsole::DiagnosticLine( "CHAT", std::string( "line skipped reason=" ) + reason + ", classic line shown" );
    }
    else if ( sg_typed.text != text )
    {
        static double noted = -1;
        double const now = tRealSysTimeFloat();
        if ( noted < 0 || now - noted > 10 || now < noted )
        {
            noted = now;
            tConsole::DiagnosticLine( "CHAT", std::string( "line skipped reason=" ) + reason + ", classic line shown" );
        }
    }
    return false;
}

struct TypedHook
{
    TypedHook()
    {
        se_typedLineHook = &TypedLine;
        se_typedLineShownHook = &TypedLineShown;
        se_typedKeyHook = &gHudChatSuggestKey;
    }
};
TypedHook const sg_typedHook;
#endif

//! the key's words (the page's social.chat.key.*), in the language files
std::string KeyWords( gLineKey const & key )
{
    char const * id = "$hud_modern_chat_key_say";
    switch ( key.kind )
    {
    case gLineKey_Say: break;
    case gLineKey_Team: id = "$hud_modern_chat_key_team"; break;
    case gLineKey_To: id = "$hud_modern_chat_key_to"; break;
    case gLineKey_Whisper: id = "$hud_modern_chat_key_whisper"; break;
    case gLineKey_Reply: id = "$hud_modern_chat_key_reply"; break;
    case gLineKey_Mute: id = "$hud_modern_chat_key_mute"; break;
    case gLineKey_Unmute: id = "$hud_modern_chat_key_unmute"; break;
    case gLineKey_Command: id = "$hud_modern_chat_key_command"; break;
    case gLineKey_Setting: id = "$hud_modern_chat_key_setting"; break;
    }
    tString line;
    if ( key.kind == gLineKey_To )
        line << tOutput( id, tString( key.to.c_str() ) );
    else
        line << tOutput( id );
    std::string words( line );
    while ( !words.empty() && ( words[ words.size() - 1 ] == '\n' || words[ words.size() - 1 ] == ' ' ) )
        words.erase( words.size() - 1 );
    return words;
}

//! what the line shows: the drawing is made again when it changes
struct LineShown
{
    std::string text;
    int cursor;
    // the selection's other end, -1: none (the selection runs between it and the cursor)
    int selectFrom;
    bool console, caret;
    int width, height;
    REAL top, scroll;
    // the console line's suggestions as they stand (gSuggest::Version), -1: none drawn
    int suggest;

    bool operator==( LineShown const & o ) const
    {
        return text == o.text && cursor == o.cursor && selectFrom == o.selectFrom && console == o.console && caret == o.caret &&
               width == o.width && height == o.height && top == o.top && scroll == o.scroll && suggest == o.suggest;
    }
};

//! the well's measures (chat.css .chat-well, .chat-key, .chat-input) in a window
struct Well
{
    REAL u, left, width, top, height;
    REAL contentLeft, contentRight;
    Text key, input;

    explicit Well( LineShown const & shown )
    : key( "", 0 ), input( "", 0 )
    {
        REAL const W = REAL( shown.width );
        u = Unit( W );
        // the box (.chat; the console's wider, .chat.is-open.is-console), its border and padding: the well fills it
        REAL const box = shown.console ? std::max( 620 * u, std::min( .44f * W, 820 * u ) ) : std::max( 440 * u, std::min( .3f * W, 640 * u ) );
        left = InnerLeft( W, u );
        width = box - 2 * 16 * u - 2;
        top = shown.top;
        height = 50 * u;
        // inside its border, its padding: 20 u left, 16 u right
        contentLeft = left + 1 + 20 * u;
        contentRight = left + width - 1 - 16 * u;
        // the key: Akshar 400, 16 u, .08 em, upper case; the text: Overpass 400, 20 u (the console's monospace, 18 u,
        // is no face of the atlas: Overpass at its size)
        key = Text( "", 16 * u, .08f );
        key.face = LABEL_REGULAR;
        input = Text( gLineShown( shown.text ), ( shown.console ? 18 : 20 ) * u );
        input.face = UI;
    }

    //! the baseline of a text of `face` in `size`, its line box in the well's middle (align-items: center)
    REAL Baseline( Face face, REAL size ) const
    {
        REAL const ascent = std::floor( Ascent( face ) * size + .5f ), descent = std::floor( Descent( face ) * size + .5f );
        return top + ( height - ascent - descent ) * .5f + ascent;
    }

    //! the key cut to its room (.chat-key max-width 40 %, ellipsis); returns the field's left end after it
    REAL Key( std::string const & words )
    {
        Text const & k = key;
        REAL const room = .4f * ( contentRight - contentLeft );
        key.text = gLineFit( gScoreUpper( words ), float( room ), [&k]( unsigned char c ) { return float( k.Advance( c ) ); } );
        return contentLeft + std::min( room, key.Width() ) + 16 * u;
    }

    //! where the caret can stand in the text, from its left end
    std::vector< float > Stops() const
    {
        Text const & t = input;
        return gLineStops( t.text, [&t]( unsigned char c ) { return float( t.Advance( c ) ); } );
    }
};

// the suggestions' rows: the most shown, and the help text's rows under the one setting
size_t const SUGGEST_ROWS = 8, HELP_ROWS = 3;

//! the console line's setting suggestions or the chat line's player names (sg_suggest), in a panel flush under the
//! well: its width, ground and border, the well's focus bar on the selected row. A name's matched part is ink, the rest
//! --ink-rest; a setting's value is quiet at the right, cut with "..."; the one setting being given its value shows its
//! help text under it
void DrawSuggestions( Canvas const & canvas, Well const & well )
{
    gSuggest::Show const show = sg_suggest.Showing();
    if ( show == gSuggest::Nothing )
        return;
    REAL const u = well.u;
    REAL const rowHeight = 30 * u, pad = 6 * u, gap = 24 * u;
    REAL const left = well.contentLeft, right = well.contentRight;
    std::vector< std::string > const & matches = sg_suggest.Matches();

    Text name( "", 17 * u );
    name.face = UI;
    Text value( "", 16 * u );
    value.face = UI;
    Text more( "", 14 * u, .1f );
    more.face = LABEL_REGULAR;
    Text help( "", 16 * u );
    help.face = UI;
    REAL const helpHeight = 22 * u;

    std::vector< std::string > rows;
    gSuggestRows place = { 0, 0, 0 };
    std::vector< gChatRow > helpRows;
    std::vector< gChatSpan > helpSpans;
    if ( show == gSuggest::List )
    {
        place = gSuggestRowsOf( matches.size(), sg_suggest.Selected(), SUGGEST_ROWS );
        for ( size_t i = 0; i < place.shown; ++i )
            rows.push_back( matches[ place.first + i ] );
    }
    else
    {
        rows.push_back( sg_suggest.Exact() );
        std::string const words = gLineShown( SettingHelp( sg_suggest.Exact() ) );
        if ( !words.empty() )
        {
            gChatSpan const span = { words, gChatInkRest, gChatStyle_Words, 0, false };
            helpSpans.push_back( span );
            Text const & h = help;
            helpRows = gChatWrap( helpSpans, float( right - left ), [&h]( size_t, unsigned char c ) { return float( h.Advance( c ) ); }, 0 );
            if ( helpRows.size() > HELP_ROWS )
            {
                // the last row shown takes the rest, cut with dots
                std::string rest;
                for ( size_t r = HELP_ROWS - 1; r < helpRows.size(); ++r )
                    for ( size_t p = 0; p < helpRows[r].pieces.size(); ++p )
                        rest += ( rest.empty() ? "" : " " ) + helpRows[r].pieces[p].text;
                helpRows.resize( HELP_ROWS );
                gChatPlaced cut = { 0, gLineFit( rest, float( right - left ), [&h]( unsigned char c ) { return float( h.Advance( c ) ); } ), 0 };
                helpRows.back().pieces.assign( 1, cut );
            }
        }
    }

    // the panel: under the well, sharing its foot border
    REAL const x = well.left, w = well.width, top = well.top + well.height - 1;
    REAL const h = 2 * pad + rows.size() * rowHeight + ( place.more ? rowHeight : 0 ) + helpRows.size() * helpHeight + ( helpRows.empty() ? 0 : 4 * u );
    Colour const border = Hex( gChatInkQuiet );
    BeginQuads();
    canvas.Rect( x, top, w, h, Rgb( 4, 6, 9, .96f ) );
    canvas.Rect( x, top + h - 1, w, 1, border );
    canvas.Rect( x, top + 1, 1, h - 2, border );
    canvas.Rect( x + w - 1, top + 1, 1, h - 2, border );
    if ( show == gSuggest::List )
    {
        REAL const at = top + pad + ( sg_suggest.Selected() - int( place.first ) ) * rowHeight;
        canvas.Rect( x + 1, at, w - 2, rowHeight, Hex( gChatInk, .07f ) );
        canvas.Rect( x + 1, at, 4 * u, rowHeight, Hex( gChatInk ) );
    }
    RenderEnd();

    TextPass text;
    text.shadow = false;
    std::string const & word = sg_suggest.Word();
    for ( size_t r = 0; r < rows.size(); ++r )
    {
        REAL const rowTop = top + pad + r * rowHeight;
        REAL const ascent = std::floor( Ascent( UI ) * name.size + .5f ), descent = std::floor( Descent( UI ) * name.size + .5f );
        REAL const baseline = rowTop + ( rowHeight - ascent - descent ) * .5f + ascent;
        // the name, cut when it would leave the value no room; the matched part in ink
        Text const & n = name;
        std::string const full = rows[r];
        std::string const shown = gLineFit( full, float( .7f * ( right - left ) ), [&n]( unsigned char c ) { return float( n.Advance( c ) ); } );
        size_t const found = show == gSuggest::List ? gSuggestFind( full, word ) : 0;
        size_t const from = std::min( found == std::string::npos ? shown.size() : found, shown.size() );
        size_t const to = std::min( show == gSuggest::List ? from + word.size() : shown.size(), shown.size() );
        REAL at = left;
        std::string const parts[3] = { shown.substr( 0, from ), shown.substr( from, to - from ), shown.substr( to ) };
        for ( int p = 0; p < 3; ++p )
        {
            Text part = name;
            part.text = parts[p];
            text.Add( part, at, baseline, Hex( p == 1 ? gChatInk : gChatInkRest ) );
            at += part.Width();
        }
        // the value, quiet, at the right
        Text v = value;
        Text const & vv = value;
        REAL const room = right - at - gap;
        if ( room > 0 && sg_typed.console )
        {
            v.text = gLineFit( gLineShown( SettingValue( full ) ), float( room ), [&vv]( unsigned char c ) { return float( vv.Advance( c ) ); } );
            if ( v.text != "..." )
                text.Add( v, right - v.Width(), baseline, Hex( gChatInkQuiet ) );
        }
    }
    if ( place.more )
    {
        REAL const rowTop = top + pad + rows.size() * rowHeight;
        REAL const ascent = std::floor( Ascent( LABEL_REGULAR ) * more.size + .5f ), descent = std::floor( Descent( LABEL_REGULAR ) * more.size + .5f );
        tString words;
        words << tOutput( "$hud_modern_console_more", int( place.more ) );
        std::string m( static_cast< char const * >( words ) );
        while ( !m.empty() && ( m[ m.size() - 1 ] == '\n' || m[ m.size() - 1 ] == ' ' ) )
            m.erase( m.size() - 1 );
        Text t = more;
        t.text = gScoreUpper( m );
        text.Add( t, left, rowTop + ( rowHeight - ascent - descent ) * .5f + ascent, Hex( gChatInkQuiet ) );
    }
    for ( size_t r = 0; r < helpRows.size(); ++r )
    {
        REAL const rowTop = top + pad + rows.size() * rowHeight + r * helpHeight;
        REAL const ascent = std::floor( Ascent( UI ) * help.size + .5f ), descent = std::floor( Descent( UI ) * help.size + .5f );
        REAL const baseline = rowTop + ( helpHeight - ascent - descent ) * .5f + ascent;
        for ( size_t p = 0; p < helpRows[r].pieces.size(); ++p )
        {
            Text t = help;
            t.text = helpRows[r].pieces[p].text;
            text.Add( t, left + helpRows[r].pieces[p].x, baseline, Hex( gChatInkRest ) );
        }
    }
    text.Draw( canvas, u );
}

void DrawLine( LineShown const & shown )
{
    Canvas const canvas = { REAL( shown.width ), REAL( shown.height ) };
    Well well( shown );
    gLineKey const key = gLineKeyOf( shown.text, shown.console );
    Colour const colour = Hex( gLineColour( key.kind ) );
    REAL const fieldLeft = well.Key( KeyWords( key ) ), fieldRight = well.contentRight;

    glDisable( GL_TEXTURE_2D );
    glEnable( GL_BLEND );
    glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    BeginQuads();
    // the well's ground, its border (--ink-quiet) and the focus bar inside it (::before, 4 u of --ink)
    REAL const x = well.left, y = well.top, w = well.width, h = well.height;
    canvas.Rect( x, y, w, h, Rgb( 4, 6, 9, .96f ) );
    Colour const border = Hex( gChatInkQuiet );
    canvas.Rect( x, y, w, 1, border );
    canvas.Rect( x, y + h - 1, w, 1, border );
    canvas.Rect( x, y + 1, 1, h - 2, border );
    canvas.Rect( x + w - 1, y + 1, 1, h - 2, border );
    canvas.Rect( x + 1, y + 1, 4 * well.u, h - 2, Hex( gChatInk ) );

    // the selection: the page's (page.css ::selection, --trail behind black text), the line box high, inside the field
    REAL const baseline = well.Baseline( UI, well.input.size );
    REAL selectLeft = 0, selectRight = 0;
    if ( shown.selectFrom >= 0 && shown.selectFrom != shown.cursor )
    {
        std::vector< float > const stops = well.Stops();
        int const from = std::min( shown.selectFrom, shown.cursor ), to = std::max( shown.selectFrom, shown.cursor );
        selectLeft = std::max( fieldLeft, REAL( std::floor( fieldLeft + stops[ from ] - shown.scroll ) ) );
        selectRight = std::min( fieldRight, REAL( std::floor( fieldLeft + stops[ to ] - shown.scroll ) ) );
        REAL const size = well.input.size;
        REAL const ascent = std::floor( Ascent( UI ) * size + .5f ), descent = std::floor( Descent( UI ) * size + .5f );
        if ( selectRight > selectLeft )
            canvas.Rect( selectLeft, baseline - ascent, selectRight - selectLeft, ascent + descent, Hex( gChatTrail ) );
    }

    RenderEnd();

    TextPass text;
    text.shadow = false;
    text.Add( well.key, well.contentLeft, well.Baseline( LABEL_REGULAR, well.key.size ), colour );
    Text input = well.input;
    input.cutLeft = fieldLeft;
    input.cutRight = fieldRight;
    text.Add( input, fieldLeft - shown.scroll, baseline, colour );
    text.Draw( canvas, well.u );
    // the selected letters again over it, in black
    if ( selectRight > selectLeft )
    {
        TextPass selected;
        selected.shadow = false;
        Text cut = well.input;
        cut.cutLeft = selectLeft;
        cut.cutRight = selectRight;
        selected.Add( cut, fieldLeft - shown.scroll, baseline, Hex( 0x000000 ) );
        selected.Draw( canvas, well.u );
    }

    // the caret over the text: a pixel wide, the text's line box high, in the channel's colour
    if ( shown.caret )
    {
        REAL const at = fieldLeft + well.Stops()[ shown.cursor ] - shown.scroll;
        REAL const size = well.input.size;
        REAL const ascent = std::floor( Ascent( UI ) * size + .5f ), descent = std::floor( Descent( UI ) * size + .5f );
        BeginQuads();
        canvas.Rect( std::floor( at ), baseline - ascent, 1, ascent + descent, colour );
        RenderEnd();
    }
    if ( shown.suggest >= 0 )
        DrawSuggestions( canvas, well );
    glColor4f( 1, 1, 1, 1 );
}

}

bool gHudChatActive()
{
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
    return gInterfaceChatModern();
#else
    return false;
#endif
}

void gHudChatSay( ePlayerNetID * sender, tString const & line )
{
    if ( !gHudChatActive() )
        return;
    std::string raw( static_cast< char const * >( line ) );
    while ( !raw.empty() && raw[ raw.size() - 1 ] == '\n' )
        raw.erase( raw.size() - 1 );
    std::string const name = sender ? std::string( static_cast< char const * >( sender->GetName() ) ) : std::string();
    bool const local = sender && sender->Owner() == sn_myNetID && sender->IsHuman();
    gChatLine sorted;
    gChatSortChat( raw, name, local, tRealSysTimeFloat(), sorted );
    gChatAppend( sg_lines, sorted, KEEP );
}

// the connection's own steps ("Login Succeeded. User Nr. 7", "Relabeling NetObjects...", the unknown setting's "YOU
// PROBABLY SHOULD UPGRADE"): the page's connect screen says what happens, and in these lines they stood over the first
// round. The classic console keeps them. Each step is the start of a line of its language text, up to its first parameter
static bool ConnectStep( std::string const & line )
{
    static std::vector< std::string > steps;
    if ( steps.empty() )
    {
        char const * const ids[] = { "network_connecting_to_server", "network_login_process", "network_login_success", "network_login_sync", "network_login_relabeling", "network_login_sync2", "network_login_done", "network_connecting_gamestate", "network_syncing_gamestate", "nconfig_error_unknown", "nconfig_error_nonet" };
        for ( char const * id : ids )
        {
            tString text;
            text << tLocale::Find( id );
            std::istringstream in( static_cast< char const * >( text ) );
            std::string part;
            while ( std::getline( in, part ) )
            {
                size_t const cut = part.find( char( 92 ) ); // a backslash: the language file's \1 placeholder
                if ( cut != std::string::npos )
                    part.erase( cut );
                while ( !part.empty() && ( part.back() == ' ' || part.back() == char( 9 ) ) )
                    part.pop_back();
                if ( part.size() >= 4 )
                    steps.push_back( part );
            }
        }
        steps.push_back( "Got address" ); // nNetwork.cpp, not in the language file
        // and the English texts as they are, should the first line come before the language is read
        char const * const english[] = { "Connecting to ", "Login information sent", "Login Succeeded. User Nr.", "Syncing with server", "Relabeling NetObjects", "Syncing again", "Waiting for gamestate", "Received! Syncing gamestate", "Got conf message for", "YOU PROBABLY SHOULD UPGRADE" };
        for ( char const * text : english )
            steps.push_back( text );
    }
    // (a line can come with the end of the line before it: blanks and line breaks first)
    std::string plain( static_cast< char const * >( tColoredString::RemoveColors( line.c_str() ) ) );
    std::string const blanks = { ' ', char( 9 ), char( 10 ), char( 13 ) };
    size_t const first = plain.find_first_not_of( blanks );
    if ( first == std::string::npos )
        return false;
    plain.erase( 0, first );
    for ( std::string const & step : steps )
        if ( plain.compare( 0, step.size(), step ) == 0 )
            return true;
    return false;
}

std::vector< std::string > gHudChatLocalNames()
{
    std::vector< std::string > names;
    for ( int i = 0; i < MAX_PLAYERS; ++i )
    {
        ePlayer * local = ePlayer::PlayerConfig( i );
        if ( local && ePlayer::PlayerIsInGame( i ) && local->netPlayer )
            names.push_back( std::string( static_cast< char const * >( local->netPlayer->GetName() ) ) );
    }
    return names;
}

void gHudChatConsole( std::string const & line, gFeedEvent const * event )
{
    if ( !gHudChatActive() )
        return;
    if ( !event && ConnectStep( line ) )
        return;
    double const now = tRealSysTimeFloat();
    gChatLine sorted;
    if ( event )
    {
        sorted = gChatOfEvent( *event );
        sorted.at = now;
    }
    // a sty+ct room's copy of the player's own /msg: a whisper, as the chat copy is
    else if ( !gChatSortEcho( line, gHudChatLocalNames(), now, sorted ) && !gChatSortConsole( line, now, sorted, false ) )
        return;
    // any other line the room printed has no names of its own (gChatShown): its words with the names as they show
    if ( !event && sorted.kind == gChat_Server )
    {
        gChatLine other;
        if ( gChatSortConsole( std::string( static_cast< char const * >( se_ShownLine( tString( line.c_str() ) ) ) ), now, other, false ) && other.kind == gChat_Server )
            sorted = other;
    }
    gChatAppend( sg_lines, sorted, KEEP );
}

namespace
{
// the lines at rest, oldest first: the newest of the last seconds, minus those a PageDown put away
std::vector< size_t > AtRest( double now, bool typing )
{
    std::vector< size_t > rest = gChatAtRest( sg_lines, now, typing ? 1e30 : LINE_SECONDS, REST_LINES, typing || !FeedUp(), typing ? 0 : TEAM_LINE_SECONDS, !se_ChatHidden() );
    if ( !typing )
        rest.erase( std::remove_if( rest.begin(), rest.end(), []( size_t i ) { return sg_lines[i].id <= sg_paging.putAway; } ), rest.end() );
    return rest;
}

// paged back, and still held
bool Paged( double now )
{
    if ( sg_paging.from != 0 && now - sg_pagedAt > PAGED_SECONDS )
        sg_paging.from = 0;
    return sg_paging.from != 0;
}

// for a bug report: "CHAT: drawn lines=N typing=0|1" or "CHAT: skipped reason=R typing=0|1" when that changes
// (gChatDrawNote; tConsole::DiagnosticLine). `reason` NULL: the lines were drawn
gChatDrawNote sg_drawNote;
void NoteDraw( char const * reason, size_t lines )
{
    std::string const line = sg_drawNote.Note( reason, lines, sg_typed.text != NULL, tRealSysTimeFloat() );
    if ( !line.empty() )
        tConsole::DiagnosticLine( "CHAT", line );
}
}

void gHudChatScroll( int dir )
{
    // the line being typed keeps the lines as they are (the page's open panel takes no page keys)
    if ( !gHudChatActive() || sg_typed.text != NULL )
        return;
    double const now = tRealSysTimeFloat();
    Paged( now );
    sg_pagedAt = now;
    gChatPage( sg_paging, sg_lines, gChatPageable( sg_lines, !FeedUp() ), AtRest( now, false ).size(), PAGE_STEP, dir );
}

bool gHudChatPagedBack()
{
    return gHudChatActive() && sg_typed.text == NULL && Paged( tRealSysTimeFloat() );
}

void gHudChatDraw( int width, int height )
{
    // TEXT_OUT is the classic console's: these lines stand for the page's, which show whatever it says
    sg_linesFoot = -1;
    if ( !sr_glOut )
        return;
    // the classic chat or the page's (INTERFACE_CHAT)
    if ( !gHudChatActive() )
        return NoteDraw( "off", 0 );
    if ( width <= 0 || height <= 0 )
        return NoteDraw( "noSize", 0 );
    // the console scrolled back shows every line itself (rConsole::s_linesHidden); a page sheet over the game hides
    // them, as the page's lines step aside for it
    if ( sr_con.ScrolledBack() )
        return NoteDraw( "scrolled", 0 );
    // the score table the game draws stands in the same corner: the lines make way while it is up (boards.css)
    if ( gHudScoresShown() )
        return NoteDraw( "scores", 0 );
#if defined( AA_PAGE_HOST ) && !defined( __EMSCRIPTEN__ )
    // the page's menu or sheet over the game, or the menu the game draws in its place
    if ( gDesktopPageHasInput() )
        return NoteDraw( "pageInput", 0 );
    if ( gHudMenuShown() )
        return NoteDraw( "menu", 0 );
#endif
    // the chat's letters (textures/hud_font_chat.png): without them the lines and the typed line show no text
    char const * const noText = FontReady( UI ) ? NULL : "noAtlas";
    double const now = tRealSysTimeFloat();
    // while a line is typed the lines stay and the events show, as in the page's open panel (it keeps every line)
    bool const typing = sg_typed.text != NULL;
    // the players' chat shows only while a line is typed (CHAT_ONLY_WHEN_TYPING); the other lines still show
    // paged back by the scroll keys: the lines held, at full strength, as many as fit
    bool const paged = !typing && Paged( now );
    std::vector< size_t > const rest = paged ? gChatHeld( sg_paging, sg_lines, gChatPageable( sg_lines, !FeedUp() ), PagedLines( REAL( width ), REAL( height ) ) ) : AtRest( now, typing );
    if ( rest.empty() )
        return NoteDraw( noText ? noText : "noLines", 0 );
    NoteDraw( noText, rest.size() );

    Shown shown;
    gChatLine const * lines[PAGE_LINES];
    shown.count = rest.size();
    shown.width = width;
    shown.height = height;
    shown.paged = paged;
    shown.names = se_ShownNamesRevision();
    for ( size_t i = 0; i < rest.size(); ++i )
    {
        gChatLine const & line = sg_lines[ rest[i] ];
        lines[i] = &line;
        shown.ids[i] = line.id;
        shown.fades[i] = paged ? FADE_STEPS : std::min( FADE_STEPS, 1 + int( ( now - line.at ) / FADE_SECONDS * FADE_STEPS ) );
    }
    static rDisplayList list;
    if ( !( shown == sg_shown ) )
    {
        sg_shown = shown;
        list.Clear();
    }
    if ( !list.Call() )
    {
        rDisplayListFiller filler( list );
        sg_shownFoot = Draw( shown, lines, shown.paged ? PagedFoot( REAL( height ) ) : REAL( 1e30 ) );
    }
    sg_linesFoot = sg_shownFoot;
}

bool gHudChatTyping()
{
    return sg_typed.text != NULL && gHudChatActive();
}

bool gHudChatSuggestKey( int key, bool browsing, tString & text, int & cursor, int maxLength )
{
    if ( !gHudChatTyping() || sg_typed.text != &text || key < gSuggest::Next || key > gSuggest::Down )
        return false;
    std::string line( static_cast< char const * >( text ) );
    if ( !sg_suggest.Press( gSuggest::Key( key ), browsing, line, cursor, size_t( maxLength > 0 ? maxLength : 0 ) ) )
        return false;
    // the classic line's text ends in its terminating zero (uMenuItemString)
    text = tString( line.c_str() );
    int const len = text.Len();
    if ( len == 0 || text( len - 1 ) != 0 )
        text[len] = 0;
    cursor = std::max( 0, std::min( cursor, text.Len() - 1 ) );
    return true;
}

void gHudChatLineDraw( int width, int height )
{
    if ( width <= 0 || height <= 0 || !sr_glOut || !gHudChatTyping() )
        return;
    double const now = tRealSysTimeFloat();
    Typed & typed = sg_typed;
    std::string const text( static_cast< char const * >( *typed.text ) );
    int const cursor = std::max( 0, std::min( int( text.size() ), *typed.cursor ) );
    int const selectFrom = typed.selectFrom && *typed.selectFrom >= 0 && *typed.selectFrom <= int( text.size() ) ? *typed.selectFrom : -1;
    if ( text != typed.last || cursor != typed.lastCursor )
    {
        typed.last = text;
        typed.lastCursor = cursor;
        typed.changedAt = now;
    }

    LineShown shown;
    shown.text = text;
    shown.cursor = cursor;
    shown.selectFrom = selectFrom;
    shown.console = typed.console;
    shown.caret = std::fmod( now - typed.changedAt, 2 * BLINK_SECONDS ) < BLINK_SECONDS;
    shown.width = width;
    shown.height = height;
    // under the lines drawn this frame (.chat-well margin-top 12 u), or under where they start
    REAL const u = Unit( REAL( width ) );
    shown.top = ( sg_linesFoot >= 0 ? sg_linesFoot : LinesTop( REAL( height ), u ) ) + 12 * u;
    shown.scroll = 0;
    // the field scrolls with the caret, measured as DrawLine measures
    {
        Well well( shown );
        REAL const fieldLeft = well.Key( KeyWords( gLineKeyOf( text, shown.console ) ) );
        std::vector< float > const stops = well.Stops();
        typed.scroll = gLineScroll( float( typed.scroll ), stops[ cursor ], 1, stops.back(), float( well.contentRight - fieldLeft ) );
    }
    shown.scroll = typed.scroll;
    // the suggestions: made again only when their word changes (gSuggest::Update)
    shown.suggest = -1;
    sg_suggest.Update( text, cursor );
    if ( sg_suggest.Showing() != gSuggest::Nothing )
        shown.suggest = sg_suggest.Version();

    // drawn as it is each frame, no display list: it changes every half second anyway (the caret), and a list is the one
    // thing on some setups (NATIVE_FRAME_DIRECT 1 has real lists) that the line went through
    DrawLine( shown );
    typed.drawnAt = now;
}

#else

bool gHudChatActive() { return false; }
std::vector< std::string > gHudChatLocalNames() { return std::vector< std::string >(); }
void gHudChatSay( ePlayerNetID *, tString const & ) {}
void gHudChatConsole( std::string const &, gFeedEvent const * ) {}
void gHudChatDraw( int, int ) {}
void gHudChatScroll( int ) {}
bool gHudChatPagedBack() { return false; }
bool gHudChatTyping() { return false; }
void gHudChatLineDraw( int, int ) {}
bool gHudChatSuggestKey( int, bool, tString &, int &, int ) { return false; }

#endif
