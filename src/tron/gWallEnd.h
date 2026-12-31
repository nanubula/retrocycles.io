#ifndef ARMAGETRONAD_GWALLEND_H
#define ARMAGETRONAD_GWALLEND_H

#include "eCoord.h"

//! Does the line of a path go through a point exactly, to the last bit? For a wall's corner that is a tie: neither
//! beside the wall nor into it. Rubber makes ties: it stops two cycles at the same distance from the same wall.
//! Exact only for paths along an axis, as in nearly all maps; on others the answer is just no.
inline bool gPathMeetsPoint( eCoord const & pos, eCoord const & dir, eCoord const & point )
{
    return ( point - pos ) * dir == 0;
}

//! Is a point exactly on the line of a wall between these ends? Never for a wall without a length, it has no line.
inline bool gStandsOnWall( eCoord const & beg, eCoord const & end, eCoord const & point )
{
    eCoord const along = end - beg;
    return along.NormSquared() > 0 && gPathMeetsPoint( beg, along, point );
}

#endif
