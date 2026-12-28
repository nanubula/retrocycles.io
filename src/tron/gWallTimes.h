#ifndef ArmageTron_WALLTIMES_H
#define ArmageTron_WALLTIMES_H

#include <cmath>
#include <deque>

//! When the newest part of a cycle's wall was built.
//!
//! A wall knows the time at its two ends and works out the time of a point between them as if
//! its cycle had driven at one speed. When the cycle speeds up, a point just behind it then looks
//! older than it is. A client that simulates another cycle again from an update (some 100 ms back)
//! stopped that cycle at a wall which was not there yet at that time.
//! These marks hold the true distance and time along the way, one each time the speed changed.
//! Only the newest are kept: nothing asks for the exact time of an old part.
class gWallTimes
{
public:
    struct Mark
    {
        float pos;    //!< distance the cycle had driven
        float time;   //!< game time it was there
        float speed;  //!< its speed there
    };

    enum { MAX_MARKS = 64 };

    //! the cycle is at pos at this time; keeps a mark if its speed changed enough since the last one
    void Add( float pos, float time, float speed, float minSpeedChange = .3f )
    {
        // the cycle was put back: what lay ahead of it is no longer true
        while ( !marks_.empty() && ( marks_.back().pos >= pos || marks_.back().time >= time ) )
            marks_.pop_back();

        if ( !marks_.empty() && std::fabs( marks_.back().speed - speed ) < minSpeedChange )
            return;

        Mark const mark = { pos, time, speed };
        marks_.push_back( mark );
        if ( marks_.size() > MAX_MARKS )
            marks_.pop_front();
    }

    //! narrows the stretch around pos (from begin to end, distances and times) to the marks next to it
    void Narrow( float pos, float & beginPos, float & beginTime, float & endPos, float & endTime ) const
    {
        for ( std::deque< Mark >::const_reverse_iterator i = marks_.rbegin(); i != marks_.rend(); ++i )
        {
            // only marks that fit between both ends count
            if ( i->pos <= beginPos || i->pos >= endPos || i->time < beginTime || i->time > endTime )
                continue;

            if ( i->pos > pos )
            {
                endPos = i->pos;
                endTime = i->time;
            }
            else
            {
                beginPos = i->pos;
                beginTime = i->time;
                return;
            }
        }
    }

    size_t Count() const { return marks_.size(); }

private:
    std::deque< Mark > marks_;
};

#endif
