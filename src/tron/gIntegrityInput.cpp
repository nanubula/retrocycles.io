// See gIntegrityInput.h.

#include "gIntegrityInput.h"

#include "tSysTime.h"
#include "uInput.h"

#include <map>

namespace
{
bool sg_on = false;
double sg_since = 0;
gIntegrityInputReport sg_counts;
std::map< int, double > sg_down; //!< a counted key that is down: when it went down

bool Counted( int sym )
{
    if ( sym < 0 || sym >= SDLK_NEWLAST || !keymap[ sym ] || !keymap[ sym ]->act )
        return false;
    tString const & name = keymap[ sym ]->act->internalName;
    return name == "CYCLE_TURN_LEFT" || name == "CYCLE_TURN_RIGHT" || name == "CYCLE_BRAKE" || name == "CYCLE_BRAKE_TOGGLE";
}

void Add( uint16_t & count )
{
    if ( count < 65535 )
        ++count;
}

void OnKey( int sym, bool down, int origin )
{
    if ( !sg_on || !Counted( sym ) )
        return;
    double const now = tSysTimeFloat();
    if ( down )
    {
        Add( sg_counts.presses[ origin >= 0 && origin < gIntegrityInputOrigins ? origin : gIntegrityInputUnknown ] );
        sg_down[ sym ] = now;
        return;
    }
    auto const found = sg_down.find( sym );
    if ( found == sg_down.end() )
        return;
    Add( sg_counts.holds[ gIntegrityHoldBin( ( now - found->second ) * 1000 ) ] );
    sg_down.erase( found );
}
}

void gIntegrityInputStart()
{
    su_keyObserver = &OnKey;
}

void gIntegrityInputCollect( bool on )
{
    if ( on && !sg_on )
        sg_since = tSysTimeFloat();
    sg_on = on;
    sg_counts = gIntegrityInputReport();
    sg_down.clear();
}

void gIntegrityInputTake( gIntegrityInputReport & report, double now )
{
    report = sg_counts;
    double const seconds = now - sg_since;
    report.seconds = uint16_t( seconds < 0 ? 0 : seconds > 65535 ? 65535 : seconds + .5 );
#ifdef WIN32
    report.system = 1; // GetCurrentInputMessageSource (rKeyOrigin.cpp)
#else
    report.system = 0;
#endif
    sg_counts = gIntegrityInputReport();
    sg_since = now;
}
