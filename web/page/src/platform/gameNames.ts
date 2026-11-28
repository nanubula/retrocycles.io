// Global IDs as the game writes them and as people read them (ePlayer.cpp se_EscapeName / se_UnEscapeName; the platform's
// GameNames.cs). A room reports the forums user "Blue Comet" as `Blue\_Comet@forums`: a blank is `\_`, `\ % :` and the x of
// `0x` get a backslash, bytes outside printable ASCII are `%XX`. That escaped form is the ID (the platform keeps it, admins
// grant rights to it). Two other forms come from it:
// - the readable one, for the screen: `Blue Comet@forums`;
// - the one /login takes: also the plain name. A server splits `/login name@authority` and asks the authority for the name
//   as typed (ePlayer.cpp se_RequestLogin, nKrawallPrivate.cpp `&user=`); the authority knows "Blue Comet", and the
//   server escapes the name only when the login went through (ePlayerNetID::Authenticate). `/login Blue\_Comet@forums`
//   asks the authority for a user "Blue\_Comet", who does not exist.

// The readable ID, also the one /login takes: se_UnEscapeName of the part before the last "@"; the authority stays as it is. A name that does not decode (a "%" without
// two hex digits, bytes that are not UTF-8) is given back unchanged
export function plainGid(gid: string): string {
  const at = gid.lastIndexOf("@");
  if (at <= 0) return unescapeName(gid) ?? gid;
  const name = unescapeName(gid.slice(0, at));
  return name === null ? gid : name + gid.slice(at);
}

export function unescapeName(escaped: string): string | null {
  const raw = new TextEncoder().encode(escaped);
  const out: number[] = [];
  let last = 0x78; // 'x'
  for (let i = 0; i < raw.length; i++) {
    let c = raw[i];
    if (last === 0x5c) {
      out.push(c === 0x5f ? 0x20 : c);
      c = 0x78; // no chained escapes
    } else if (c === 0x25) {
      const hex = String.fromCharCode(raw[i + 1] ?? 0, raw[i + 2] ?? 0);
      if (!/^[0-9a-fA-F]{2}$/.test(hex)) return null;
      out.push(parseInt(hex, 16));
      i += 2;
    } else if (c !== 0x5c) out.push(c);
    last = c;
  }
  try {
    return new TextDecoder("utf-8", { fatal: true }).decode(new Uint8Array(out));
  } catch {
    return null;
  }
}

// se_EscapeName with the @ kept (UTF-8 bytes, as the platform sends the authority): the form rooms report
export function escapeName(name: string): string {
  let s = "";
  let last = 0x78;
  for (const c of new TextEncoder().encode(name)) {
    if (c === 0x20) s += "\\_";
    else if (c === 0x5c || c === 0x25 || c === 0x3a) s += "\\" + String.fromCharCode(c);
    else if (c === 0x78 && last === 0x30) s += "\\x";
    else if (c > 0x20 && c <= 0x7f) s += String.fromCharCode(c);
    else s += "%" + c.toString(16).toUpperCase().padStart(2, "0");
    last = c;
  }
  return s;
}
