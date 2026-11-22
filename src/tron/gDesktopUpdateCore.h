/*
SPDX-License-Identifier: GPL-2.0-or-later

This file is part of the browser and platform additions to Armagetron Advanced.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#ifndef ArmageTron_GDESKTOPUPDATECORE_H
#define ArmageTron_GDESKTOPUPDATECORE_H

/* The desktop client's updater without the game: the signed manifest and every refusal, the download with
   its limits, and the unpacking into versions/desktop.N beside the running game. No thread and no OS network code here: the caller
   gives it a fetch function (gDesktopUpdate.cpp in the game, the tests in src/test/gDesktopUpdate_test.cpp).

   On disk, under the root of the install (desktop/release/README.md):
       app/                 the release that runs, always this path: firewall rules and driver profiles go by path
       versions/desktop.N/  the one before it, and the next one once it is verified
       update/state.txt     gDesktopUpdateState.h
   The launcher (desktop/launcher/launcher.c) does the swap at the next start. Nothing here touches a running game's files, or the
   player's settings and credentials, which are not under app/ or versions/. */

#include <array>
#include <atomic>
#include <cstdint>
#include <ctime>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "gDesktopUpdateState.h"

namespace gDesktopUpdate
{

enum class Refusal
{
    None,
    NoKeys,        //!< this build holds no update key: a build from source, not a release
    BadSignature,  //!< the signature does not verify, or is not a minisign signature at all
    UnknownKey,    //!< signed by a key this client does not hold
    RetiredKey,    //!< signed by a key this client has seen replaced
    Malformed,     //!< signed, but not a manifest this client understands
    WrongProduct,
    WrongChannel,  //!< a valid manifest of the other channel
    Rollback,      //!< a lower release than one already seen
    Expired,       //!< stale: somebody may be hiding newer releases
    NoPackage,     //!< no package for this install
    BadPath,       //!< a file name that could leave the install folder
    BadUrl,        //!< not https (http on 127.0.0.1 only)
    TooLarge,      //!< the manifest's own numbers are over the limits
    Network,       //!< no answer; try again at the next check
    Oversized,     //!< the download went past what the manifest said
    Truncated,     //!< the download stopped short
    WrongHash,     //!< the package's SHA-256 is not the manifest's
    NotAZip,
    MissingFile,   //!< a file of the manifest is not in the package
    ExtraFile,     //!< the package holds a file the manifest does not list
    WrongFileHash, //!< a file's size or SHA-256 is not the manifest's
    WrongRelease,  //!< release.txt in the package names another release or package
    Disk,          //!< the install folder cannot be written
    Aborted        //!< the game is closing
};

char const * RefusalName( Refusal refusal );

// ---- SHA-256 ---------------------------------------------------------------------------------

class Sha256
{
public:
    Sha256();
    void Update( void const * data, size_t size );
    std::string Hex(); //!< ends the hash
    static std::string Of( std::string const & data );
private:
    void Block( unsigned char const * block );
    uint32_t state_[8];
    uint64_t total_;
    unsigned char buffer_[64];
    size_t used_;
};

// ---- the signature ---------------------------------------------------------------------------

struct Key
{
    std::array< unsigned char, 8 > id;
    std::array< unsigned char, 32 > pub;
    std::string IdHex() const;
};

//! a minisign public key: its base64 line
bool ParsePublicKey( std::string const & base64, Key & key );

//! the keys built into this client, oldest first: current, then next. Rotation: gDesktopUpdateKeys.inc
std::vector< Key > BuiltInKeys();

//! a minisign signature over message, by one of keys. retiredBelow: keys before this index are refused. used gets the key's index.
Refusal VerifySignature( std::string const & message, std::string const & minisig, std::vector< Key > const & keys, int retiredBelow, int & used );

// ---- the manifest ----------------------------------------------------------------------------

//! the limits: what a client will read and download at all
size_t const MaxManifestBytes = 4 * 1024 * 1024;
size_t const MaxSignatureBytes = 4 * 1024;
uint64_t const MaxPackageBytes = uint64_t( 1 ) << 30;
size_t const MaxFiles = 20000;

struct FileEntry
{
    std::string path; //!< relative to app/, with /
    uint64_t size = 0;
    std::string sha256;
    bool exec = false;
};

struct Package
{
    std::string url;
    uint64_t size = 0;
    std::string sha256;
    std::string prefix; //!< where app/ is inside the zip, ending in /
    std::vector< FileEntry > files;
};

struct Manifest
{
    int release = 0;
    std::string channel;
    time_t issued = 0;
    time_t expires = 0;
    std::map< std::string, Package > packages;
};

//! a relative path with / that stays inside the folder it is unpacked into, on Windows and on Linux alike
bool SafePath( std::string const & path );
//! https anywhere, http on 127.0.0.1 only (the signature is what counts; this is the second lock)
bool SafeUrl( std::string const & url );
//! "2026-11-05T12:00:00Z" and nothing else; false otherwise
bool ParseUtc( std::string const & text, time_t & out );
//! the JSON alone, with every field checked. Run this on signed bytes only.
Refusal ParseManifest( std::string const & json, Manifest & manifest );

struct CheckInput
{
    std::string manifest, signature;
    std::vector< Key > keys;
    std::string keySeen; //!< hex id from the state, or empty
    std::string channel;
    std::string package;
    int installed = 0;
    int highest = 0;
    time_t now = 0;
};

struct CheckResult
{
    Refusal refusal = Refusal::None;
    Manifest manifest;
    std::string keyUsed; //!< hex id of the key that signed it
};

//! every refusal in one place. A manifest that names the installed release passes: there is just nothing to do then.
CheckResult Check( CheckInput const & in );

// ---- the download and the install ------------------------------------------------------------

//! gets url, hands the bytes to sink, stops when sink says no. False: no complete answer.
typedef std::function< bool( std::string const & url, std::function< bool( char const *, size_t ) > const & sink ) > Fetch;

//! the small answers (manifest, signature) with a limit
Refusal FetchText( Fetch const & fetch, std::string const & url, size_t limit, std::string & out );
//! the package to a file: never more than it says, then its size and hash
Refusal DownloadPackage( Fetch const & fetch, Package const & package, std::string const & path, std::atomic< bool > const * abort );
//! unpacks every file of the manifest from the zip into folder (made here), each checked; anything else under the prefix refuses it all
Refusal Unpack( std::string const & zipPath, Package const & package, std::string const & folder, std::atomic< bool > const * abort );

// ---- one whole check ---------------------------------------------------------------------------

struct Install
{
    std::string root;      //!< the folder that holds app/, versions/ and update/
    std::string package;   //!< from app/release.txt
    int installed = 0;     //!< from app/release.txt
    std::string channel;
    std::vector< Key > keys;
    std::string baseUrl;   //!< <baseUrl>/<channel>.json and <channel>.json.minisig
    time_t now = 0;
    std::atomic< bool > const * abort = nullptr;
    //! called once before the package download starts, with the release and the package's size (the check at the start shows them)
    std::function< void( int release, uint64_t size ) > onDownload;
};

enum class Outcome
{
    UpToDate,   //!< nothing newer
    Ready,      //!< release is verified and waits for the next start
    Refused     //!< see refusal; nothing changed but the state's floor
};

struct Result
{
    Outcome outcome = Outcome::UpToDate;
    Refusal refusal = Refusal::None;
    int release = 0;
};

//! fetches, checks, downloads, verifies, unpacks, and writes state.txt. Blocks: for the updater's thread.
Result CheckAndStage( Install const & install, Fetch const & fetch );

//! app/release.txt of root; false when there is none
bool ReadInstalled( std::string const & root, int & release, std::string & package );

//! the state file of root: reads it (empty when there is none), writes it with a temporary file of its own, on the disk before the rename
struct StateFile
{
    static std::string Path( std::string const & root );
    static std::string Read( std::string const & root );
    static bool Write( std::string const & root, std::string const & text );
    //! one read, change and write at a time: the game's threads (a mutex) and the launcher (update/state.lock). change gets the state as
    //! it is on the disk now and says whether to write it. False: the write failed.
    static bool Change( std::string const & root, std::function< bool( gUpdState & ) > const & change );
};

//! update/pending.files (gDesktopUpdateDisk.h): the files of the staged release from its signed manifest. CheckAndStage writes it, on
//! the disk, before "pending N"; the launcher checks versions/desktop.N against it before the swap.
std::string FileListPath( std::string const & root );
std::string FormatFileList( int release, Package const & package );

//! A room's refusal or removal text says that it needs a newer release than the one that runs ("This room needs the newest Retrocycles
//! release.", or the version gate's "release older than this room admits"). The game then offers the update at once. Case and colour codes do not matter.
bool TooOldReason( std::string const & reason );

// ---- the check at the start, and the way back into a room ----------------------------------------------

//! update/settings.txt: the game writes its update channel there for the check at the start ("channel 0\n"). The file of an earlier test
//! build also has a line "on 0" or "on 1": it is accepted and changes nothing. False: no valid file (the check at the start then uses
//! the stable channel), and channel is not changed.
bool ParseStartSettings( std::string const & text, int & channel );
std::string FormatStartSettings( int channel );
std::string StartSettingsPath( std::string const & root );

//! "Update and restart" leaves update/rejoin.txt: the room to go back to, for one release, once. Only two kinds of target exist, each with
//! a strict format, so no other program can put a command into the game through this file.
struct Rejoin
{
    int release = 0;        //!< the release that may use it: any other one removes it unused (a rollback)
    long long written = 0;  //!< seconds since 1970
    std::string kind;       //!< "udp": target is host:port; "room": a room id of the platform (Quick Play); "match": a tournament
                            //!< match's room, "<event slug>/<match id>/<active|main|backup>" (the page asks the platform for a new ticket)
    std::string target;
};
//! host: a name or IPv4 address of [A-Za-z0-9.-], at most 253 characters, or an IPv6 address in brackets; port 1 to 65535
bool ValidRejoinAddress( std::string const & target );
//! letters, digits, '-' and '_', 1 to 64 characters
bool ValidRejoinRoom( std::string const & target );
//! "<slug>/<match id>/<active|main|backup>", slug and id as a room id
bool ValidRejoinMatch( std::string const & target );
bool ValidRejoin( Rejoin const & rejoin );
//! empty when the rejoin is not valid
std::string FormatRejoin( Rejoin const & rejoin );
//! strict: exactly the four lines that FormatRejoin writes, at most 512 bytes
bool ParseRejoin( std::string const & text, Rejoin & rejoin );
//! the age a rejoin may have, in seconds: the restart, the swap and the new game's start
long long const RejoinMaxAge = 300;
std::string RejoinPath( std::string const & root );
bool WriteRejoin( std::string const & root, Rejoin const & rejoin );
//! reads update/rejoin.txt and removes it, whatever it holds. True: a valid rejoin for release installed, not older than RejoinMaxAge.
//! why: what happened, for the log (empty when there was no file).
bool TakeRejoin( std::string const & root, int installed, long long now, Rejoin & rejoin, std::string & why );

} // namespace gDesktopUpdate

#endif
