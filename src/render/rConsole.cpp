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

#include "rFont.h"
#include "tSysTime.h"
#include "tConfiguration.h"
#include "rConsole.h"
#include "rScreen.h"
#include "tDirectories.h"
#include "tRecorder.h"
#include <iostream>


rConsole::rConsole()
        :currentTop(0),currentIn(0),
        lastCustomTimeout(-20),holding(false),height(8),timeout(2),
        fullscreen(0),autoDisplayAtSwap(1),
autoDisplayAtNewline(0){
    RegisterBetterConsole(this);
}

static int sr_rows = 5;
static tConfItem<int> sr_rowsConf("CONSOLE_ROWS",sr_rows);

static int sr_maxRows = 19;
static tConfItem<int> sr_maxRowsConf("CONSOLE_ROWS_MAX",sr_maxRows);

int rConsole::MaxHeight(){
    int x=int(1.7/rCHEIGHT_CON)-1;;
    if (x>sr_maxRows)
        return sr_maxRows;
    else
        return x;
}

int rConsole::Height(){
    if (fullscreen)
        return MaxHeight();
    else if (rSmallConsoleCallback::SmallColsole())
        return sr_rows;
    else
        return height > sr_rows ? height : sr_rows;

}
REAL rConsole::Timeout(){
    if (fullscreen)
        return(100000000.0);
    else
        return timeout;
}


void rConsole::SetHeight(int h,bool stop_scroll){
    height=h;
    if (stop_scroll)
        lastCustomTimeout=tSysTimeFloat()-30;
}

void rConsole::SetTimeout(REAL to){timeout=to;}


//#ifdef DEBUG
//#define MAXBACK 10
//#define BACKEXTRA 5
//#else
#define MAXBACK 300
#define BACKEXTRA 100
//#endif

REAL rCWIDTH_CON=REAL(16/640.0);
REAL rCHEIGHT_CON=REAL(32/480.0);

static bool sr_consoleLog = false;
static tConfItem<bool> sr_consoleLogConf("CONSOLE_LOG", sr_consoleLog);

tConsole & rConsole::DoPrint(const tString &s){
    bool print_to_stdout=false;
#ifdef DEBUG
    print_to_stdout=true;
#endif
    bool swap = false;

    if (!sr_screen)
        print_to_stdout=true;
    if (print_to_stdout)
    {
        std::cout << tColoredString::RemoveColors(s);
        std::cout.flush();
    }

    if(!tRecorder::IsPlayingBack() && sr_consoleLog) {
            std::ofstream o;
            if ( tDirectories::Var().Open(o, "consolelog.txt", std::ios::app) ) {
                o << st_GetCurrentTime("[%Y/%m/%d-%H:%M:%S] ") << tColoredString::RemoveColors(s);
            }
    }

    if (sr_screen){
        const char *c=s;
        while (*c!=0){
            lines[currentIn] << *c;
            if (*c=='\n'){
                // a line something else shows (the game feed) is left out at rest
                bool const lineQuiet = s_quietLine && (*s_quietLine)(lines[currentIn]);
                bool const lineChat = s_printingChat || (s_chatLine && (*s_chatLine)(lines[currentIn]));
                char const flags = (lineQuiet ? quietLine : 0) | (lineChat ? chatLine : 0);
                if (flags || (currentIn < int(quiet.size()) && quiet[currentIn]))
                {
                    if (int(quiet.size()) <= currentIn)
                        quiet.resize(currentIn+1, 0);
                    quiet[currentIn] = flags;
                }
                if (s_shownLine)
                    lines[currentIn] = (*s_shownLine)(lines[currentIn]);
                if (currentIn<=currentTop+1 && !(lineQuiet && AtRest()))
                    lastTimeout=tSysTimeFloat()+4;
                currentIn++;
                if (autoDisplayAtNewline && !rNoAutoDisplayAtNewlineCallback::NoAutoDisplayAtNewline() && (sr_textOut ||
                        rForceTextCallback::ForceText()))
                    swap = true;

                if (currentIn >= MAXBACK+BACKEXTRA){
                    for(int i=0;i<MAXBACK;i++)
                        lines[i]=lines[i+BACKEXTRA];

                    for(int j=lines.Len()-1;j>=MAXBACK;j--)
                        lines[j].Clear();

                    if (!quiet.empty())
                    {
                        quiet.resize(MAXBACK+BACKEXTRA, 0);
                        quiet.erase(quiet.begin(), quiet.begin()+BACKEXTRA);
                        quiet.resize(MAXBACK+BACKEXTRA, 0);
                    }

                    currentIn-=BACKEXTRA;
                    currentTop-=BACKEXTRA;
                    if (currentTop<0)
                        currentTop=0;
                }
            }
            c++;
        }

        if (rSmallConsoleCallback::SmallColsole() || lastCustomTimeout<tSysTimeFloat()-15)
            while (Shown(currentTop, currentIn) > Height())
                currentTop++;
    }

    if (swap)
        DisplayAtNewline();

    return *this;
}

bool (*rConsole::s_quietLine)(tString const & line) = NULL;
tString (*rConsole::s_shownLine)(tString const & line) = NULL;
bool (*rConsole::s_chatHidden)() = NULL;
bool (*rConsole::s_linesHidden)() = NULL;
bool rConsole::s_printingChat = false;
bool (*rConsole::s_chatLine)(tString const & line) = NULL;

bool rConsole::Quiet(int i) const
{
    if (i < 0 || i >= int(quiet.size()) || !quiet[i])
        return false;
    return (quiet[i] & quietLine) || ((quiet[i] & chatLine) && s_chatHidden && (*s_chatHidden)());
}

void rConsole::Hold(bool hold)
{
    if (hold && !holding)
    {
        // back from the newest line until the lines that show at rest fill the console's height
        int const rows = Height();
        while (currentTop > 0 && Shown(currentTop - 1, currentIn) <= rows)
            currentTop--;
    }
    if (!hold && holding)
        lastTimeout = tSysTimeFloat();
    holding = hold;
}

bool rConsole::AtRest() const
{
    return !fullscreen && !ScrolledBack();
}

bool rConsole::ScrolledBack() const
{
    return lastCustomTimeout >= tSysTimeFloat() - 15;
}

int rConsole::Shown(int from, int to) const
{
    if (quiet.empty() || !AtRest())
        return to - from;
    int shown = 0;
    for (int i = from; i < to; ++i)
        if (!Quiet(i))
            ++shown;
    return shown;
}

// moves to the end, showing the last lines
void rConsole::End(int last)
{
    currentTop = currentIn - last;
    if ( currentTop < 0 )
    {
        currentTop = 0;
    }
}

bool rConsole::ScrollBackEnd()
{
    // paged back from the newest lines: Scroll keeps a scroll that ends near them (within its 10 lines) scrolled back for
    // a few seconds more, with the newest lines in view; that one is no page back to undo (the key would do nothing seen)
    if (!ScrolledBack() || currentTop > currentIn-10)
        return false;
    currentTop=currentIn;
    lastCustomTimeout=tSysTimeFloat()-20;
    return true;
}

void rConsole::Scroll(int dir){
    rCenterDisplayCallback::CenterDisplay();

    currentTop+=dir*10;
    lastCustomTimeout=tSysTimeFloat();
    if (currentTop<0)
        currentTop=0;

    if (currentTop>currentIn-10)
        lastCustomTimeout=tSysTimeFloat()-10;

    if (currentTop>currentIn){
        currentTop=currentIn;
        lastCustomTimeout=tSysTimeFloat()-20;
    }
}

tString rConsole::ColorString(REAL r, REAL g, REAL b) const{
    tColoredString ret;
    ret << tColoredString::ColorString(r,g,b);
    return ret;
}

rConsole sr_con;

// ---------------------------------------------------

static tCallbackOr *tCallbackOr_anchor;

rForceTextCallback::rForceTextCallback(BOOLRETFUNC *f)
        :tCallbackOr(tCallbackOr_anchor, f){}

bool rForceTextCallback::ForceText(){
    return Exec(tCallbackOr_anchor);
}

static tCallbackOr *SmallColsole_anchor;

rSmallConsoleCallback::rSmallConsoleCallback(BOOLRETFUNC *f)
        :tCallbackOr(SmallColsole_anchor, f){}

bool rSmallConsoleCallback::SmallColsole(){
    return Exec(SmallColsole_anchor);
}


static tCallback *CenterDisplay_anchor;

rCenterDisplayCallback::rCenterDisplayCallback(VOIDFUNC *f)
        :tCallback(CenterDisplay_anchor, f){}

void rCenterDisplayCallback::CenterDisplay(){
    Exec(CenterDisplay_anchor);
}

static tCallbackOr *NoAutoDisplayAtNewline_anchor;

rNoAutoDisplayAtNewlineCallback::rNoAutoDisplayAtNewlineCallback(BOOLRETFUNC *f)
        :tCallbackOr(NoAutoDisplayAtNewline_anchor, f){}

bool rNoAutoDisplayAtNewlineCallback::NoAutoDisplayAtNewline(){
    return Exec(NoAutoDisplayAtNewline_anchor);
}





