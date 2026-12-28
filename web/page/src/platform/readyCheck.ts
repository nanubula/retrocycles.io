// The room's ready check: a tournament room holds before a match
// and after a pause until every player says /ready. The page reads the room's own lines (the client is
// English, so these stay English) and shows a small READY panel over the game (ReadyCheck.tsx; the
// button sends /ready as chat, the key R too). The room's centre line ("Ready 7/10  Waiting for a, b")
// does not reach the page's console today; when a line with it does, the panel names who it waits for.
// Pure (tests/readyCheck.test.ts).

export type ReadyState =
  | { phase: "off" }
  | { phase: "paused"; reason: string | null }
  | { phase: "check"; mine: boolean; ready: number | null; total: number | null; waiting: string[] | null; more: number };

export const READY_OFF: ReadyState = { phase: "off" };

// READY_CHECK_WARMUP: the check runs while the players play. "or /admin ready" is for 0.4 clients
const START = /^(?:Ready check: type|Warm-up: play, nothing counts\. Type) \/ready(?: or \/admin ready)? when you are ready (?:to play|for the match)\.?$/i;
const DONE = /^(Everybody is ready\.?(?: The match starts\.?)?|The organi[sz]er started (?:play|the match)\.?|No ready check is running\.?|Warm-up: play, nothing counts\. No match is set for this room yet\.?)$/i;
const PAUSED = /^The organi[sz]er paused the match(?::\s*(.*?))?\.?$/i;
const PAUSED_CENTRE = /^Match paused\b/i;
const COUNT = /(?:^|\s)Ready (\d+)\s*\/\s*(\d+)(?:\s|$)/i;
const WAITING = /Waiting for (.+?)(?:\s{2,}|$)/i;
const TYPE_READY = /^Type \/ready\b/i;

const norm = (s: string) => s.trim().toLowerCase();

// the state after one of the room's lines (colour codes already taken out); a line that says nothing of it keeps it
export function readyStep(s: ReadyState, raw: string, myName: string | null = null): ReadyState {
  const line = raw.trim();
  if (!line) return s;
  if (START.test(line)) return { phase: "check", mine: false, ready: null, total: null, waiting: null, more: 0 };
  if (DONE.test(line)) return READY_OFF;
  const p = PAUSED.exec(line);
  if (p) return { phase: "paused", reason: p[1]?.trim() || null };
  if (PAUSED_CENTRE.test(line)) return s.phase === "paused" ? s : { phase: "paused", reason: null };
  const c = COUNT.exec(line);
  if (c) {
    const base = s.phase === "check" ? s : { phase: "check" as const, mine: false, ready: null, total: null, waiting: null, more: 0 };
    const w = WAITING.exec(line);
    let waiting = base.waiting;
    let more = base.more;
    if (w) {
      const list = w[1].split(/,\s*/).map((x) => x.trim()).filter(Boolean);
      more = 0;
      const last = list.length ? /^(.*?)\s*and (\d+) more$/i.exec(list[list.length - 1]) : null;
      if (last) {
        more = Number(last[2]);
        if (last[1]) list[list.length - 1] = last[1];
        else list.pop();
      }
      waiting = list;
    }
    // the room puts "Type /ready" in front for a client whose player is not ready
    let mine = base.mine;
    if (TYPE_READY.test(line)) mine = false;
    else if (myName && waiting) mine = !waiting.some((n) => norm(n) === norm(myName));
    return { ...base, ready: Number(c[1]), total: Number(c[2]), waiting, more, mine };
  }
  return s;
}

// the player pressed READY (or R): the panel says so at once, before the room's next line
export function readyPressed(s: ReadyState): ReadyState {
  return s.phase === "check" ? { ...s, mine: true } : s;
}
