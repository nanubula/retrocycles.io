// The operating system's password store: Windows Credential Manager, the Secret Service (libsecret,
// loaded at run time) on Linux, the login keychain on macOS. No store: Available() is false and nothing is saved anywhere. Only entries under this
// module's own names are touched; it never lists or reads anything else.
#ifndef ArmageTron_tCredentialStore_H
#define ArmageTron_tCredentialStore_H

#include <string>

namespace tCredentialStore
{

//! is there a store to use on this system right now?
bool Available();

//! keeps secret under key, replacing an old value. Text is the game's Latin-1. Returns success.
bool Save( std::string const & key, std::string const & user, std::string const & secret );

//! false if there is no such entry
bool Load( std::string const & key, std::string & secret );

//! removes an entry; true if it is gone (also if it never was there)
bool Remove( std::string const & key );

}

#endif
