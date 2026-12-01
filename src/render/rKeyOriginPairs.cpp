// See rKeyOriginPairs.h.

#include "rKeyOriginPairs.h"

int const rKeyOriginPairs::size;
uint64_t const rKeyOriginPairs::window;

uint16_t sr_KeyOfMessage( unsigned scanCode, bool extended )
{
    return static_cast< uint16_t >( ( scanCode & 0x7F ) | ( extended ? 0x80 : 0 ) );
}

uint16_t sr_KeyOfEvent( uint16_t raw )
{
    return static_cast< uint16_t >( ( raw & 0x7F ) | ( ( raw >> 8 ) == 0xE0 ? 0x80 : 0 ) );
}

void rKeyOriginPairs::Message( uint16_t key, bool down, uint8_t origin, uint64_t time, bool repeat )
{
    Kept & kept = kept_[ next_++ % size ];
    kept.time = time;
    kept.key = key;
    kept.down = down;
    kept.repeat = repeat;
    kept.origin = origin;
    kept.waiting = true;
}

uint8_t rKeyOriginPairs::Take( uint16_t key, bool down, uint64_t time )
{
    // the messages of a press first, then repeats; oldest first: from next_ round the ring
    for ( int repeats = 0; repeats < 2; ++repeats )
        for ( unsigned i = 0; i < static_cast< unsigned >( size ); ++i )
        {
            Kept & kept = kept_[ ( next_ + i ) % size ];
            if ( !kept.waiting || kept.key != key || kept.down != down || kept.repeat != ( repeats == 1 ) )
                continue;
            uint64_t const apart = kept.time > time ? kept.time - time : time - kept.time;
            if ( apart > window )
            {
                // too old for this event, and for every later one if it lies before it
                if ( kept.time < time )
                    kept.waiting = false;
                continue;
            }
            kept.waiting = false;
            return kept.origin;
        }
    return 3;
}

int rKeyOriginPairs::Waiting() const
{
    int waiting = 0;
    for ( Kept const & kept : kept_ )
        waiting += kept.waiting ? 1 : 0;
    return waiting;
}
