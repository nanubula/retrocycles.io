// What the client's own recording (gRecordLocal.h) takes from the server's text: who killed whom and who won the round,
// as the server says it in its console and centre lines. The client gets these lines already translated into the
// server's language, so the matchers are made from the stock message templates of every bundled language file
// (language/*.txt): player_free_frag "\1 core dumped \2.", player_teamkill, the suicide, collapse and admin lines, and
// the round-win lines (player_win_survivor, _instant, _command, _conquest, gamestate_winner_winner), and the login lines
// (login_message, login_message_special; without an administrator's order before them). A line matches a
// template when its text with the colour codes removed is the template's text with each \N replaced by some text, and
// each name in it is exactly one of the names given (players, teams). A line that more than one reading fits with
// different names, or that no template fits (a custom server message), gives nothing. No game code here, so the unit
// test (src/test/record_local_test.cpp) links it alone. The text itself is never kept.

#ifndef ArmageTron_gRecordLocalText_H
#define ArmageTron_gRecordLocalText_H

#include <string>
#include <vector>

namespace gRecordLocal
{
//! the text without colour codes (0xRRGGBB, 0xRESETT)
std::string StripColors( std::string const & text );

//! what a line says
struct TextFacts
{
    enum Kind
    {
        Kind_None,
        Kind_Frag,          //!< killer killed victim
        Kind_Teamkill,      //!< killer killed victim, a teammate
        Kind_Suicide,       //!< victim killed itself (also the death zone's line)
        Kind_Zone,          //!< victim died by a zone (its collapsing base)
        Kind_Other,         //!< victim died for another reason (an administrator)
        Kind_Winner,        //!< winner won the round (a team's or a one-player team's player's name)
        Kind_Login,         //!< victim (the player) logged in as auth
    };
    Kind kind = Kind_None;
    std::string killer, victim, winner;     //!< names as given to Match
    std::string auth;                       //!< Kind_Login: the auth, one word
};

class TextMatcher
{
public:
    //! the templates of one language file's text ("key value" lines; # comments, include and language lines skipped)
    void AddLanguage( std::string const & fileText );
    int Templates() const { return int( templates_.size() ); }

    //! What a console or centre line says, with players' and teams' names without colour codes. False: nothing (no
    //! template fits, or the readings that fit disagree).
    bool Match( std::string const & line, std::vector< std::string > const & players, std::vector< std::string > const & teams,
                TextFacts & out ) const;

private:
    struct Template
    {
        TextFacts::Kind kind = TextFacts::Kind_None;
        int killer = 0, victim = 0, winner = 0, points = 0, auth = 0;   //!< which \N holds what (0: none)
        std::vector< std::string > literals;                    //!< text around the parameters: one more than params
        std::vector< int > params;                              //!< the \N of each parameter in order
    };
    std::vector< Template > templates_;
};
}

#endif
