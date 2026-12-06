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

/* What the game and its page helper share on Linux (gPageHostLinux.h): the message framing and the install
   command per distribution. Plain C++, so the helper and the unit tests build it as it is. */

#include "gPageHostLinux.h"

#include <cstring>
#include <sstream>

// a page message is never this long; a length above it means the stream is broken
static uint32_t const sg_wireMaxMessage = 64u << 20;

void gPageWireAppend( std::string & out, char type, void const * bytes, uint32_t length )
{
    size_t const at = out.size();
    out.resize( at + 5 + length );
    out[at] = type;
    memcpy( &out[at + 1], &length, 4 );
    if ( length )
        memcpy( &out[at + 5], bytes, length );
}

void gPageWireReader::Add( char const * bytes, size_t length )
{
    // what was read already goes before the buffer grows
    if ( at_ > 0 && at_ * 2 > buffer_.size() )
    {
        buffer_.erase( 0, at_ );
        at_ = 0;
    }
    buffer_.append( bytes, length );
}

bool gPageWireReader::Next( char & type, std::string & bytes )
{
    if ( broken_ || buffer_.size() - at_ < 5 )
        return false;
    uint32_t length = 0;
    memcpy( &length, &buffer_[at_ + 1], 4 );
    if ( length > sg_wireMaxMessage )
    {
        broken_ = true;
        return false;
    }
    if ( buffer_.size() - at_ < 5 + size_t( length ) )
        return false;
    type = buffer_[at_];
    bytes.assign( buffer_, at_ + 5, length );
    at_ += 5 + length;
    return true;
}

namespace
{
struct gFamily
{
    char const * name;
    char const * ids;     // words of ID and ID_LIKE that mean this family
    char const * command;
    char const * olderName;    // the family's systems whose packages have only WebKitGTK 4.0, or NULL
    char const * olderCommand; // the package that holds libwebkit2gtk-4.0.so.37 there
};

// the package that holds libwebkit2gtk-4.1.so.0 (and pulls in GTK 3) in each family
gFamily const sg_families[] = {
    { "Debian, Ubuntu, Linux Mint, Pop!_OS", " debian ubuntu ", "sudo apt install libwebkit2gtk-4.1-0", "Ubuntu 20.04, Debian 11, Linux Mint 20",
      "sudo apt install libwebkit2gtk-4.0-37" },
    { "Fedora", " fedora rhel centos ", "sudo dnf install webkit2gtk4.1", NULL, NULL },
    { "Arch, Manjaro, EndeavourOS", " arch archlinux ", "sudo pacman -S webkit2gtk-4.1", NULL, NULL },
    { "openSUSE", " suse opensuse opensuse-tumbleweed opensuse-leap ", "sudo zypper install libwebkit2gtk-4_1-0", NULL, NULL },
};

// the code names of the releases whose packages have WebKitGTK 4.0 and no 4.1: Ubuntu 20.04 (whose derivatives say it in
// UBUNTU_CODENAME: Linux Mint 20, Pop!_OS 20.04, elementary OS 6, Zorin OS 16) and Debian 11 (DEBIAN_CODENAME in LMDE 5)
char const * const sg_olderReleases = " focal bullseye ";

std::string Value( std::string const & osRelease, std::string const & key )
{
    std::istringstream in( osRelease );
    std::string line;
    while ( std::getline( in, line ) )
    {
        if ( !line.empty() && line.back() == '\r' )
            line.pop_back();
        if ( line.compare( 0, key.size() + 1, key + "=" ) != 0 )
            continue;
        std::string value = line.substr( key.size() + 1 );
        if ( value.size() >= 2 && ( value[0] == '"' || value[0] == '\'' ) && value.back() == value[0] )
            value = value.substr( 1, value.size() - 2 );
        return value;
    }
    return std::string();
}
}

bool gPageWireOlderWebKit( std::string const & osRelease )
{
    for ( char const * key : { "UBUNTU_CODENAME", "DEBIAN_CODENAME", "VERSION_CODENAME" } )
    {
        std::string const name = Value( osRelease, key );
        if ( !name.empty() && std::string( sg_olderReleases ).find( " " + name + " " ) != std::string::npos )
            return true;
    }
    // Debian 11 without a code name
    return Value( osRelease, "ID" ) == "debian" && Value( osRelease, "VERSION_ID" ) == "11";
}

std::string gPageWireInstallCommand( std::string const & osRelease )
{
    // the system's own ID first: Ubuntu says ID_LIKE=debian, and a Fedora remix may say rhel
    std::string const id = Value( osRelease, "ID" );
    std::istringstream like( Value( osRelease, "ID_LIKE" ) );
    std::string words = " " + id + " ", word;
    while ( like >> word )
        words += word + " ";
    for ( size_t first = 0; first + 2 < words.size(); )
    {
        size_t const end = words.find( ' ', first + 1 );
        std::string const one = words.substr( first, end - first + 1 );
        for ( gFamily const & family : sg_families )
            if ( std::string( family.ids ).find( one ) != std::string::npos )
                return family.olderCommand && gPageWireOlderWebKit( osRelease ) ? family.olderCommand : family.command;
        first = end;
    }
    return std::string();
}

std::string gPageWireInstallCommands()
{
    std::string out;
    for ( gFamily const & family : sg_families )
    {
        out += std::string( family.name ) + ": " + family.command + "\n";
        if ( family.olderCommand )
            out += std::string( family.olderName ) + ": " + family.olderCommand + "\n";
    }
    return out;
}

bool gPageWireSandboxUnshareNet( bool x11, char const * display )
{
    return !( x11 && display && display[0] && display[0] != ':' );
}

std::vector< std::string > gPageWireSandboxProbe( std::string const & run, bool unshareNet )
{
    // the namespaces WebKit asks bubblewrap for (BubblewrapLauncher.cpp): UTS and PID for every sandboxed process, IPC
    // for the D-Bus proxy and on Wayland, the network for the web process. No user namespace is asked for: bubblewrap
    // makes one itself where it is not privileged, as it does for WebKit
    std::vector< std::string > args = { gPageWireBwrap, "--die-with-parent", "--unshare-uts", "--unshare-pid", "--unshare-ipc" };
    if ( unshareNet )
        args.push_back( "--unshare-net" );
    // the system read-only, then the mounts of WebKit's that have no "-try"
    for ( char const * path : { "/", "/etc", "/sys/block", "/sys/bus", "/sys/class", "/sys/dev", "/sys/devices" } )
        args.insert( args.end(), { "--ro-bind", path, path } );
    args.insert( args.end(), { "--dev", "/dev", "--proc", "/proc", "--tmpfs", "/tmp", "--", run } );
    return args;
}
