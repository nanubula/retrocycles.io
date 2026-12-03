#ifndef ArmageTron_GDESKTOPMESSAGES_H
#define ArmageTron_GDESKTOPMESSAGES_H

// The desktop client's messages while the Retrocycles menus are closed in a classic game (DESKTOP_CLOSE_PAGE_IN_GAME):
// the page, which shows them otherwise (messages.ts), is not there, so the game reads the account's event stream itself
// on a thread of its own and says each message from someone else in the console. The session token is never logged.

#include <string>

namespace gDesktopMessages
{
//! each frame: whether the game reads the stream now, the platform's address and the session token. A change stops the
//! reader there is (at its next byte, at most a heartbeat later) and starts another
void Want( bool on, std::string const & api, std::string const & token );
//! a message that came, from the main thread: false when none waits
bool Take( std::string & name, std::string & text );
}

#endif
