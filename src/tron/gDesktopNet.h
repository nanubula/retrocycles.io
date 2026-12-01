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

#ifndef ArmageTron_GDESKTOPNET_H
#define ArmageTron_GDESKTOPNET_H

/* Does this computer have a network connection at all? The desktop client asks before the check at the start (gDesktopUpdate.cpp) and
   from time to time while it runs, for the page's offline state (gBrowserDesktop.cpp) and for the updater.

   The answer comes from the OS's routing table: a UDP socket is "connected" to an address of the documentation ranges (192.0.2.1,
   2001:db8::1). A UDP connect sends no packet: the OS only looks up a route and a source address, and answers at once. No route for
   IPv4 and none for IPv6 (cable out, Wi-Fi off, airplane mode, a container with no network): offline. Any route: online, and the
   updater's own time limits apply as before. So the answer is "offline" only when no packet could leave the computer at all.

   It does not see: a LAN with no internet, a captive portal, a dead VPN, or a firewall that blocks only this program. All of these
   have a route, so they count as online, and the time limits apply as before: nothing gets worse. A proxy that is set (the
   https_proxy or all_proxy variables, the Windows proxy or PAC address) makes "no route" count as "unknown", which acts as online:
   such a proxy can be on the LAN, with no default route. */

#include <functional>
#include <string>

namespace gDesktopNet
{

//! one route lookup: no route, a route, or an answer that says neither
enum class Route
{
    None,
    Some,
    Unknown
};

enum class State
{
    Offline,
    Online,
    Unknown //!< acts as online
};

//! how a route lookup failed, without the OS's error numbers
enum class Failure
{
    NoRoute,  //!< ENETUNREACH, EHOSTUNREACH (WSAE... on Windows)
    NoFamily, //!< the OS has no IPv6 (or no IPv4) at all
    Other
};

//! the decision: offline only when both families have no route and no proxy is set
State Decide( Route v4, Route v6, bool proxy );
Route FromFailure( Failure failure );
//! the OS's error number of socket() or connect(), as a Failure
Failure Classify( int error, bool fromSocket );
char const * Name( State state );
//! a test's override, from its file: "offline" or "online" as the first word; anything else: no override (Unknown)
State ParseOverride( std::string const & text );
//! how long the watcher waits before it looks again: offline, every 2 s in the first minute, every 10 s up to 5 minutes, then once a
//! minute; online, every 10 s
int NextCheckMs( State state, double secondsInState );

//! one route lookup for AF_INET or AF_INET6: a few microseconds, no packet
Route LookUp( bool ipv6 );
//! a proxy is set for this user
bool ProxySet();
//! a host name's IPv4 address as text ("192.0.2.1"), empty when there is none. The OS's lookup, which can take seconds: for a
//! worker thread (it is thread-safe), not the frame (nServerInfo's master list)
std::string LookUpIPv4( std::string const & host );
//! all of it now. A test build reads the override file that RETROCYCLES_NET_TEST names first.
State Now();

// ---- the watcher: one background thread of the game ----

//! the first answer at once, then the thread. Again: nothing.
void StartWatch();
//! the last answer (Online before StartWatch)
State Current();
//! changes whenever Current() changed
unsigned Version();
//! a network game runs: no lookups then (there is none while offline)
void SetInGame( bool inGame );
//! look again now, off the frame thread (the page asks when the player chooses something that needs the network)
void CheckSoon();
//! changes after each lookup that CheckSoon asked for, also when the answer is the same (the page then ends its "Checking...")
unsigned Answered();
//! called on the watcher's thread after each change, with the new state. Set before StartWatch.
void OnChange( std::function< void( State ) > const & listener );

} // namespace gDesktopNet

#endif
