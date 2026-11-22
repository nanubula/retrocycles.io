// Can the desktop client play this address? It speaks UDP only (gBrowser.cpp BrowserUdpTarget): a wss:// URL or a private room's ticket says
// nothing about UDP.
export function desktopCanPlay(url: string): boolean {
  if (/^udp:\/\//.test(url)) return !/[/?#]/.test(url.slice(6));
  if (/^ws:\/\//.test(url)) return !/[?#]/.test(url);
  return /^[^/?#:]+:\d+$/.test(url);
}

// The ways one server is named in the desktop client's Server Browser, so a classic master list entry that is a board room
// is shown once: its URL, its UDP address (for a master list entry, the IP address the game reached), and its name with
// its game port (a board room and its master list line that name the host differently, a host name against an IP address)
export function desktopKeys(entry: { name: string; url: string; udpAddress?: string; lobby?: { udpAddress?: string } }): string[] {
  const keys = [entry.url];
  const udp = entry.lobby?.udpAddress ?? entry.udpAddress ?? (/^udp:\/\//.test(entry.url) ? entry.url.slice(6) : undefined);
  if (udp) {
    keys.push("udp://" + udp);
    const port = /:(\d+)$/.exec(udp)?.[1];
    const name = entry.name.replace(/0x(?:[0-9a-fA-F]{6}|RESETT)/g, "").trim().toLowerCase();
    if (port && name) keys.push("name:" + name + "|" + port);
  }
  return keys;
}
