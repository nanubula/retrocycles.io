#ifndef ArmageTron_GDESKTOPMESSAGESCORE_H
#define ArmageTron_GDESKTOPMESSAGESCORE_H

// The desktop client's messages while the Retrocycles menus are closed in a classic game (gDesktopMessages.h): the
// account's event stream (GET /v1/me/stream, server-sent events) read by the game itself. The pure part: the stream's
// text into events, and who a message came from. The page's own reader is web/page/src/platform/sse.ts.

#include <string>
#include <vector>

namespace gDesktopMessages
{
struct SseEvent
{
    std::string event; // "message" when the event names none
    std::string data;  // the data lines joined with "\n"
    std::string id;    // empty: none
};

//! server-sent events from text in any pieces
class SseParser
{
public:
    //! the events the text completes
    void Feed( char const * text, size_t size, std::vector< SseEvent > & out );
    //! the last id an event carried (the Last-Event-ID of a reconnect), empty: none
    std::string const & LastId() const { return lastId_; }

private:
    void Line( std::string const & line, std::vector< SseEvent > & out );
    std::string rest_, event_, data_, id_, lastId_;
    bool hasData_ = false, hasId_ = false, started_ = false;
};

//! a message event's data and the account's conversations (GET /v1/me/conversations): true for a message from someone
//! else, with their name and the text, plain (no colour codes, one line)
bool FromOther( std::string const & message, std::string const & conversations, std::string & name, std::string & text );
}

#endif
