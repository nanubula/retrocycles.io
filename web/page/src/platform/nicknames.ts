// The tronstats nicknames in the game (Settings > HUD & CHAT): a player may choose to see the nickname
// that tronstats ties to another player's login (name@forums) instead of the name that player typed: in all the game draws
// (SHOWN_NAMES, web/wasm/API.md: on the desktop client the score table, the feed and the chat too, classic or not), and in
// the page's own score table, game feed and chat. Off by default (`rc.tronstatsNames`:
// "1" while it is on). The room gets its own names: a nickname typed after /msg, /invite, /mute and the other
// commands that name a player (nameSlots) finds its player (playersTyped), and the real name is sent. The player card keeps the names the room uses. Players without a login or a
// nickname keep their own names, and so does the player.
// The nicknames come from the platform (GET /v1/servers/nicknames): the server's own info lists its players' names and the
// global ids of the logged-in ones (the server browser's query; a login made before this player joined is there too, a hidden
// one is not), and the platform looks the ids up in tronstats' directory. Matched by name. A board server's info is the
// platform's poll of it (every 20 s); a Direct Connect server, and one of the desktop client's own list (udp://host:port), is
// asked when the page asks (kept 15 s). Asked when the game
// starts, a little after new names come, and once a minute while a player has none (a login can come later); kept for the
// server, so the lines of a player who left keep their nickname. A server the platform cannot ask keeps the players' names.
// The same answer gives the players' logins to the game for the device's recordings (RECORD_AUTHS, web/wasm/API.md), while
// the player records their games (Settings, Recent games), with the nicknames on or off. The platform leaves out a name two
// players have (a server with ALLOW_IMPOSTERS 1), so a nickname or a login never goes to the wrong player; a name two players
// in the game have now is left out here too.
// In replays, a recording's logins (replayInfo players[].auth, paired with the player when it was recorded) give the
// nicknames (GET /v1/nicknames; nicksOfRound).
import { useEffect, useRef, useState, useSyncExternalStore } from "react";
import type { Aa, AaPlayer, ServerEntry } from "../aa/types";
import type { Run } from "../chat/sort";
import * as api from "./client";
import { commandName } from "./reports";
import { platformState } from "./session";

const KEY = "rc.tronstatsNames";
const NEW_PLAYER_MS = 6000; // a new name: asked this long after it came
const MIN_GAP_MS = 15000; // never asked more often
const AGAIN_MS = 60000; // asked again while a player has no nickname
// a name that came in the last minute and has no login yet (a player logs in a few seconds after joining): asked again
// at the shortest gap, so the recording gets the login soon
const YOUNG_MS = 60000;

// how long until the next ask: a new name soon after it came, a name still without its nickname or login once a minute
// (at the shortest gap while it is young), else no ask (0)
export function askWait(o: { fresh: boolean; missing: boolean; young: boolean; since: number }): number {
  if (o.fresh) return Math.max(NEW_PLAYER_MS, MIN_GAP_MS - o.since);
  if (o.missing) return Math.max((o.young ? MIN_GAP_MS : AGAIN_MS) - o.since, 1000);
  return 0;
}

function read(): boolean {
  try {
    return localStorage.getItem(KEY) === "1";
  } catch {
    return false;
  }
}

let on = read();
const onListeners = new Set<() => void>();

export function tronstatsNamesOn(): boolean {
  return on;
}

export function setTronstatsNames(next: boolean): void {
  if (next === on) return;
  on = next;
  try {
    if (next) localStorage.setItem(KEY, "1");
    else localStorage.removeItem(KEY);
  } catch {
    // blocked storage: the choice lasts for this page load
  }
  for (const fn of onListeners) fn();
}

export function useTronstatsNames(): boolean {
  return useSyncExternalStore(
    (fn) => {
      onListeners.add(fn);
      return () => onListeners.delete(fn);
    },
    () => on
  );
}

// the names shown now: a player's name in the room (no colour codes) -> the nickname shown for it
const NONE: ReadonlyMap<string, string> = new Map();
let shown: ReadonlyMap<string, string> = NONE;
const shownListeners = new Set<() => void>();

function setShown(next: ReadonlyMap<string, string>) {
  if (next.size === shown.size && [...next].every(([k, v]) => shown.get(k) === v)) return;
  shown = next.size ? next : NONE;
  for (const fn of shownListeners) fn();
}

export function useShownNames(): ReadonlyMap<string, string> {
  return useSyncExternalStore(
    (fn) => {
      shownListeners.add(fn);
      return () => shownListeners.delete(fn);
    },
    () => shown
  );
}

// a name as it shows (a nickname, else as it is)
export function shownText(name: string, names: ReadonlyMap<string, string>): string {
  return names.get(name) ?? name;
}

// a name in its colours as it shows: a nickname takes the name's first colour
export function shownRuns(runs: Run[], names: ReadonlyMap<string, string>): Run[] {
  if (!names.size) return runs;
  const nick = names.get(runs.map((r) => r.text).join(""));
  return nick ? [{ text: nick, color: runs.find((r) => r.color)?.color ?? null }] : runs;
}

type Named = { name: string };

// a name as a command compares it: case aside, blanks as underscores
const asWord = (s: string) => s.trim().toLowerCase().replace(/[\s_]+/g, "_");

// the players a typed name means (src/engine/eShownNames.cpp eShownNamesFind has the same rule for the game's own chat line):
// the name on the screen first, whole; then the room's name, whole (both when it is also a part of another player's name on
// the screen); then a part of a name on the screen; then a part of a room's name. Of two who show the same name, the one really called so. `inside`: a part from anywhere in the name, else from
// its start
export function playersTyped<P extends Named>(players: P[], typed: string, names: ReadonlyMap<string, string>, inside = false): P[] {
  const word = asWord(typed);
  if (!word) return [];
  const real = (p: P) => asWord(p.name);
  const seen = (p: P) => asWord(shownText(p.name, names));
  const part = (s: string) => (inside ? s.includes(word) : s.startsWith(word));
  const whole = players.filter((p) => seen(p) === word);
  if (whole.length > 1) {
    const called = whole.find((p) => real(p) === word);
    return called ? [called] : whole;
  }
  if (whole.length) return whole;
  const called = players.find((p) => real(p) === word);
  const seenPart = players.filter((p) => part(seen(p)));
  // "falconer" is this one's name in the room, and the screen has another player's "Falconer13": who is meant? (Not asked
  // when only the room's name tells this one apart)
  if (called) return nameToType(called, players, names) === called.name ? [called] : [called, ...seenPart.filter((p) => p !== called)];
  return seenPart.length ? seenPart : players.filter((p) => part(real(p)));
}

// the name to type for a player: the one on the screen, the room's when another player shows the same
export function nameToType<P extends Named>(p: P, players: P[], names: ReadonlyMap<string, string>): string {
  const mine = shownText(p.name, names);
  return players.some((o) => o !== p && asWord(shownText(o.name, names)) === asWord(mine)) ? p.name : mine;
}

const ONE_NAME = /^\/(?:msg|w|invite|uninvite|op|deop|rtfm|teach|report|f|friend|pass|kick|mute|unmute)[ \t]+/i;
const TWO_NAMES = /^\/(?:sub|substitute)[ \t]+/i;
const VOTE = /^\/(?:vote|callvote)[ \t]+(?:kick|suspend|silence|voice)[ \t]+/i;
const ADMIN =
  /^\/admin[ \t]+(?:kick|boot|ban|kick_to|move_to|move_here|kill|slap|suspend|unsuspend|silence|voice|unsilence|op|deop|rename|(?:dis)?allow_rename_player|(?:dis)?allow_team_change_player|points|give_points|take_points|shuffle_player|player_message|center_player_message|player_center_message|player_fullscreen_message|fullscreen_player_message)[ \t]+/i;

// where a line has a player's name, as [begin, end): the commands of src/engine/eShownNames.cpp eShownNamesSlots, and the
// page's own /mute and /unmute. Empty right after the blank where one starts
export function nameSlots(line: string): [number, number][] {
  const start = (ONE_NAME.exec(line) ?? TWO_NAMES.exec(line) ?? VOTE.exec(line) ?? ADMIN.exec(line))?.[0].length;
  if (start === undefined) return [];
  // a vote's name goes to the end of the line
  if (VOTE.test(line)) return [[start, Math.max(start, line.trimEnd().length)]];
  const wordEnd = (from: number) => from + /^[^ \t]*/.exec(line.slice(from))![0].length;
  const end = wordEnd(start);
  if (!TWO_NAMES.test(line) || end >= line.length) return [[start, end]];
  const second = end + /^[ \t]*/.exec(line.slice(end))![0].length;
  return [[start, end], [second, wordEnd(second)]];
}

// a typed command for the room, which knows its own names only: each name in it as the room has it (`others`: the players it
// can mean), or the word that fits more than one of them. A number after /admin is a player's id there
export function commandForRoom<P extends Named>(line: string, others: P[], names: ReadonlyMap<string, string>): { line: string } | { typed: string; fits: P[] } {
  if (!names.size) return { line };
  let out = line;
  for (const [begin, end] of nameSlots(line).reverse()) {
    const typed = line.slice(begin, end);
    if (ADMIN.test(line) && /^\d+$/.test(typed)) continue;
    const fits = playersTyped(others, typed, names, true);
    if (fits.length > 1) return { typed, fits };
    if (fits.length) out = out.slice(0, begin) + commandName(fits[0].name) + out.slice(end);
  }
  return { line: out };
}

// a server's line as it shows, the rules of the game's own (src/engine/eShownNames.cpp): a name stands between colour codes, or
// plain in the few lines that write it so (a login, a wish to join a team, a wait for a chatting player, a vote)
export function shownServerRuns(runs: Run[], names: ReadonlyMap<string, string>): Run[] {
  if (!names.size) return runs;
  return runs.map((r, i) => {
    if (r.color && names.has(r.text)) return { ...r, text: shownText(r.text, names) };
    let text = shownVote(r.text, names);
    if (i === 0) text = text.replace(/^(.+?)(?= has been logged | (?:still )?wants to play for )/, (who) => shownText(who, names));
    text = text.replace(/(?<=^Waiting .* for )(.+)(?= to finish chatting)/, (who) => shownText(who, names));
    return text === r.text ? r : { ...r, text };
  });
}

// a /me line ("* name text *") as it shows: the name after the star, in its first colour; the words stay
export function shownMeRuns(runs: Run[], name: string, names: ReadonlyMap<string, string>): Run[] {
  const nick = names.get(name);
  if (!nick) return runs;
  const from = 2;
  const to = from + name.length;
  const out: Run[] = [];
  let at = 0;
  let placed = false;
  for (const r of runs) {
    const end = at + r.text.length;
    if (at < from) out.push({ ...r, text: r.text.slice(0, from - at) });
    if (!placed && end > from) {
      out.push({ ...r, text: nick });
      placed = true;
    }
    if (end > to) out.push({ ...r, text: r.text.slice(Math.max(0, to - at)) });
    at = end;
  }
  return out;
}

// a server's line about a vote as it shows (src/engine/eShownNames.cpp has the same rule): both names of the player it is about,
// `Poll "Kick nickname (name)" submitted by nickname.`; any other line as it is
export function shownVote(text: string, names: ReadonlyMap<string, string>): string {
  if (!names.size) return text;
  const vote = /"(?:Kick|Suspend|Silenced?|Voice) (.+?)(?: \(Already resolved\))?"/.exec(text);
  if (!vote) return text;
  const at = text.indexOf(" ", vote.index) + 1;
  const name = vote[1];
  const nick = shownText(name, names);
  const before = text.slice(0, at).replace(/^(.+)(?= voted (?:for|against) Poll ")/, (who) => shownText(who, names));
  const after = text.slice(at + name.length).replace(/(?<=" submitted by )(.+)(?=\.\s*$)/, (who) => shownText(who, names));
  return before + (nick === name ? name : nick + " (" + name + ")") + after;
}

// SHOWN_NAMES's value: "netId=name" entries split by ";" (the separators left out of the names)
export function shownNamesConfig(byNetId: ReadonlyMap<number, string>): string {
  const clean = (s: string) => s.replace(/[;=]/g, " ").trim();
  return [...byNetId]
    .filter(([id, name]) => id > 0 && clean(name))
    .map(([id, name]) => id + "=" + clean(name))
    .join(";");
}

// the names two of these players have now
function namesTwice(names: string[]): Set<string> {
  const seen = new Set<string>();
  const twice = new Set<string>();
  for (const n of names) (seen.has(n) ? twice : seen).add(n);
  return twice;
}

// RECORD_AUTHS's value: "netId=auth" for each human player whose name the server's answer pairs with a login, the player
// too; a name two players have now gives none, and so does a login with a space or a separator in it
export function recordAuthsConfig(players: AaPlayer[], authByName: ReadonlyMap<string, string>): string {
  const humans = players.filter((p) => !p.bot);
  const twice = namesTwice(humans.map((p) => p.name));
  return humans
    .filter((p) => p.id > 0 && !twice.has(p.name) && /^[^\s;=]{1,255}$/.test(authByName.get(p.name) ?? ""))
    .map((p) => p.id + "=" + authByName.get(p.name))
    .join(";");
}

// a recorded round's nicknames by its players' names (colour codes left out), from the logins the recording pairs with
// them; a name two players of the round have gives none
export function nicksOfRound(players: { name: string; auth?: string | null }[], nickByAuth: ReadonlyMap<string, string>): Record<string, string> {
  const plain = (s: string) => s.replace(/0x(?:[0-9a-fA-F]{6}|RESETT)/g, "").trim();
  const twice = namesTwice(players.map((p) => plain(p.name)));
  const out: Record<string, string> = {};
  for (const p of players) {
    const nick = p.auth ? nickByAuth.get(p.auth) : undefined;
    if (nick && !twice.has(plain(p.name))) out[plain(p.name)] = nick;
  }
  return out;
}

// the players whose names may change: the others, not bots
function others(players: AaPlayer[]): AaPlayer[] {
  return players.filter((p) => !p.local && !p.bot);
}

// where the platform finds a server's info: a Direct Connect address or a udp:// one (the desktop client's own server list:
// host and game port), else its signalling URL. The platform knows no udp:// URL as a signalling one: it answers no players
export type NicknameWhere = { signal: string } | { host: string; port: number };

export function nicknameWhere(server: ServerEntry): NicknameWhere | null {
  const key = server.direct?.key;
  const at = key && !/^wss?:/i.test(key) ? key.lastIndexOf(":") : -1;
  if (server.direct && at > 0) {
    const port = Number(key!.slice(at + 1));
    if (Number.isInteger(port) && port > 0) return { host: server.direct.host, port };
  }
  const udp = /^udp:\/\/([^/?#:]+):(\d+)$/i.exec(server.url);
  if (udp) return { host: udp[1], port: Number(udp[2]) };
  return server.url ? { signal: server.url } : null;
}

// the server's nicknames and logins while `where` is set (a game with the nicknames on, or recorded): asked as the header
// says; with `show`, the nicknames shown in the page (useShownNames) and over the cycles (SHOWN_NAMES); the logins to the
// game's recording (RECORD_AUTHS); all cleared when it is null
export function useServerNicknames(aa: Aa | null, where: NicknameWhere | null, players: AaPlayer[], show = true): void {
  const key = where ? JSON.stringify(where) : null;
  const [byName, setByName] = useState<ReadonlyMap<string, string>>(() => new Map());
  const [authByName, setAuthByName] = useState<ReadonlyMap<string, string>>(() => new Map());
  const [answers, setAnswers] = useState(0); // the answers so far: each one sets the next ask
  const asked = useRef(new Map<string, number>()); // each name asked for, and when it first came
  const server = useRef<string | null>(null);
  const timer = useRef(0);
  const lastAsk = useRef(-Infinity);
  // names seen with a nickname on this server: a player who left or was renamed keeps it in the lines already there
  const sticky = useRef(new Map<string, string>());

  const ask = useRef(async (k: string) => {
    const p = platformState();
    if (p.mode !== "platform") return;
    lastAsk.current = performance.now();
    try {
      const list = await api.getServerNicknames(p.apiUrl, JSON.parse(k) as NicknameWhere);
      if (server.current !== k) return;
      setByName(new Map(list.map((x) => [x.name, (x.nickname ?? "").trim()] as const).filter(([, n]) => n)));
      setAuthByName(new Map(list.flatMap((x) => (x.auth ? [[x.name, x.auth] as const] : []))));
    } catch (e) {
      console.info("server nicknames not read: " + String(e));
    }
    setAnswers((n) => n + 1);
  });

  // a new server: nothing known, asked at once
  useEffect(() => {
    server.current = key;
    asked.current = new Map();
    sticky.current = new Map();
    setByName(new Map());
    setAuthByName(new Map());
    window.clearTimeout(timer.current);
    if (key) void ask.current(key);
    return () => window.clearTimeout(timer.current);
  }, [key]);

  // new names: asked again a little later; a player with no nickname (shown), or no login (recorded): once a minute. The
  // player's own name counts for the login (the recording takes it too), so a player alone in a room gets theirs
  const humans = players.filter((p) => !p.bot);
  const names = JSON.stringify(humans.map((p) => p.name).sort());
  const lacking = show ? others(players).filter((p) => !byName.has(p.name)) : humans.filter((p) => !authByName.has(p.name));
  const lackingNames = JSON.stringify(lacking.map((p) => p.name).sort());
  useEffect(() => {
    const all = JSON.parse(names) as string[];
    const wanting = JSON.parse(lackingNames) as string[];
    if (!key || !all.length) return;
    const now = performance.now();
    const fresh = all.some((n) => !asked.current.has(n));
    for (const n of all) if (!asked.current.has(n)) asked.current.set(n, now);
    const young = wanting.some((n) => now - (asked.current.get(n) ?? now) < YOUNG_MS);
    const wait = askWait({ fresh, missing: wanting.length > 0, young, since: now - lastAsk.current });
    if (!wait) return;
    window.clearTimeout(timer.current);
    timer.current = window.setTimeout(() => void ask.current(key), wait);
  }, [key, names, lackingNames, answers]);

  // what shows: by the players' names now, and the names seen before
  useEffect(() => {
    if (!key || !show) {
      setShown(NONE);
      return;
    }
    for (const p of others(players)) {
      const nick = byName.get(p.name);
      if (nick) sticky.current.set(p.name, nick);
    }
    // the player's own name and a bot's never change; a name a player without a nickname uses now is theirs
    const map = new Map(sticky.current);
    for (const p of players) if (p.local || p.bot || !byName.has(p.name)) map.delete(p.name);
    setShown(map);
  }, [key, show, players, byName]);
  useEffect(() => () => setShown(NONE), []);

  // over the cycles, by network id
  const config = key && show ? shownNamesConfig(new Map(others(players).flatMap((p) => (byName.has(p.name) ? [[p.id, byName.get(p.name)!] as const] : [])))) : "";
  useEffect(() => {
    if (!aa?.getConfig("SHOWN_NAMES")) return;
    if (aa.getConfig("SHOWN_NAMES")?.value !== config) aa.setConfig("SHOWN_NAMES", config);
  }, [aa, config]);

  // the logins, by network id, for the game's recording (an older game has no RECORD_AUTHS)
  const auths = key ? recordAuthsConfig(players, authByName) : "";
  useEffect(() => {
    if (!aa?.getConfig("RECORD_AUTHS")) return;
    if (aa.getConfig("RECORD_AUTHS")?.value !== auths) aa.setConfig("RECORD_AUTHS", auths);
  }, [aa, auths]);
}
