#ifndef ArmageTron_RKEYORIGINPAIRS_H
#define ArmageTron_RKEYORIGINPAIRS_H

// The pairs of rKeyOrigin.cpp: each keyboard message of the window with its origin, and each key event SDL makes with the
// message of the same key and direction. With SDL's raw keyboard (Windows) the event comes from raw input on SDL's own thread,
// before or after the message; without it, from the message. No system calls here: src/test/rKeyOrigin_test.cpp tests it.

#include <cstdint>

//! the key of a message: its scan code (bits 16..23 of lParam, the top bit cleared as SDL does) and its extended bit (24)
uint16_t sr_KeyOfMessage( unsigned scanCode, bool extended );
//! the key of SDL's event, from its raw code: the scan code, 0xE0.. extended. 0xE1.. (Pause in raw input) is not extended.
//! Two keys differ between the ways: NumLock (raw input: not extended) and Pause (messages, without raw input) stay unknown.
uint16_t sr_KeyOfEvent( uint16_t raw );

class rKeyOriginPairs
{
public:
    //! messages kept; the oldest goes first when they are all waiting
    static int const size = 64;
    //! a message pairs with an event at most this far apart in time (nanoseconds): a message no event took is gone after it
    static uint64_t const window = 200000000;

    //! a keyboard message: its key, down or up, origin (gIntegrityInputOrigin) and time (SDL_GetTicksNS's clock). repeat: a
    //! system repeat of a held key; SDL's repeat events take none, but a key that SDL let go of (focus, SDL_ResetKeyboard) while
    //! it is held comes back as a press with only repeats behind it
    void Message( uint16_t key, bool down, uint8_t origin, uint64_t time, bool repeat = false );
    //! a key event (no repeat): the origin of the oldest waiting message of its key and direction in the window, which it takes,
    //! a repeat only if there is no other; 3 (unknown) if none
    uint8_t Take( uint16_t key, bool down, uint64_t time );
    //! how many messages wait
    int Waiting() const;

private:
    struct Kept
    {
        uint64_t time;
        uint16_t key;
        bool down;
        bool repeat;
        bool waiting;
        uint8_t origin;
    };
    Kept kept_[ size ] = {};
    unsigned next_ = 0; // where the next message goes; the oldest is there too once all are used
};

#endif
