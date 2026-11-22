// See gIntegrityState.h.

#include "gIntegrityState.h"

#include "ePlayer.h"
#include "gCycle.h"
#include "tConfiguration.h"
#include "tString.h"

#include <cmath>
#include <cstdlib>
#include <sstream>

static int32_t sg_Scaled( double value, double scale )
{
    double const scaled = value * scale;
    if ( !( scaled > -2.0e9 && scaled < 2.0e9 ) )
        return 0;
    return int32_t( std::lround( scaled ) );
}

// the value of a setting by its name, through the one list of all settings: this file needs no access to each setting's own file
static int32_t sg_Setting( char const * name )
{
    tConfItemBase::tConfItemMap const & map = tConfItemBase::GetConfItemMap();
    tConfItemBase::tConfItemMap::const_iterator const found = map.find( tString( name ) );
    if ( found == map.end() )
        return 0;
    std::ostringstream text;
    found->second->WriteVal( text );
    return sg_Scaled( atof( text.str().c_str() ), 1024 );
}

void gIntegrityFillSlots( int owner, int32_t slots[ gINTEGRITY_SLOTS ] )
{
    for ( size_t i = 0; i < gINTEGRITY_SLOTS; ++i )
        slots[ i ] = 0;
    slots[ gSLOT_VERSION ] = 1;

    ePlayerNetID * player = nullptr;
    if ( owner < 0 )
    {
        ePlayer * const local = ePlayer::PlayerConfig( 0 );
        player = local ? local->netPlayer : nullptr;
    }
    else
    {
        for ( int i = se_PlayerNetIDs.Len() - 1; i >= 0; --i )
            if ( se_PlayerNetIDs( i )->Owner() == owner )
                player = se_PlayerNetIDs( i );
    }
    gCycle const * const cycle = player ? dynamic_cast< gCycle const * >( player->Object() ) : nullptr;
    if ( cycle && cycle->Alive() )
    {
        slots[ gSLOT_HAS_CYCLE ] = 1;
        slots[ gSLOT_X ] = sg_Scaled( cycle->Position().x, 16 );
        slots[ gSLOT_Y ] = sg_Scaled( cycle->Position().y, 16 );
        slots[ gSLOT_DIR_X ] = sg_Scaled( cycle->Direction().x, 1024 );
        slots[ gSLOT_DIR_Y ] = sg_Scaled( cycle->Direction().y, 1024 );
        slots[ gSLOT_SPEED ] = sg_Scaled( cycle->Speed(), 16 );
        slots[ gSLOT_RUBBER ] = sg_Scaled( cycle->GetRubber(), 16 );
        slots[ gSLOT_BRAKING ] = cycle->GetBraking() ? 1 : 0;
    }
    slots[ gSLOT_CYCLE_SPEED ] = sg_Setting( "CYCLE_SPEED" );
    slots[ gSLOT_CYCLE_RUBBER ] = sg_Setting( "CYCLE_RUBBER" );
    slots[ gSLOT_CYCLE_WALLS_LENGTH ] = sg_Setting( "CYCLE_WALLS_LENGTH" );
    slots[ gSLOT_CAMERA_FORBID_SMART ] = sg_Setting( "CAMERA_FORBID_SMART" );
    slots[ gSLOT_CAMERA_FORBID_FREE ] = sg_Setting( "CAMERA_FORBID_FREE" );
    slots[ gSLOT_CAMERA_FORBID_IN ] = sg_Setting( "CAMERA_FORBID_IN" );
    slots[ gSLOT_CAMERA_FORBID_CUSTOM ] = sg_Setting( "CAMERA_FORBID_CUSTOM" );
}
