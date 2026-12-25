// The year review's drawn rounds: a chart that the game itself drives. The page writes a round of its own as a game record (
// src/tron/gRecordFormat.h, version 1: event frames in zlib blocks), so real cycles with real walls draw the
// numbers on the arena's floor: a score that climbs, a race whose lengths are the values. The client plays it as any
// replay. Nothing here is a match that was played, and the page never says so.
//
// Pure but for the zlib stream (CompressionStream, in browsers and node).

export type Pt = [number, number]; // a place on the floor
export interface DrawnCycle {
  name: string;
  color: [number, number, number]; // 0..15 each, as the game keeps a cycle's color
  start: number; // the second it starts to drive
  way: Pt[]; // its corners; each stretch along x or along y
  speed: number | number[]; // units a second: one for the whole way, or one a stretch
  gone?: number; // the second its wall goes (none: it stays to the end)
  dies?: number; // it crashes at its last corner into the wall of this cycle (its place in the list); its own wall stays
}
// serial: the client tells two rounds of one length apart by it
export interface DrawnRound { serial?: number; cycles: DrawnCycle[]; length: number; zones?: { x: number; y: number; r: number; color: [number, number, number] }[] }

const MAP = "Z-Man/fortress/for_old_clients-0.1.0.aamap.xml";
// endless walls that stay up as long as their cycle does, and nothing that slows or holds a cycle beside a wall
const settingsOf = (r: DrawnRound) => [
  "MAP_FILE " + MAP, "REAL_ARENA_SIZE_FACTOR 1", "REAL_CYCLE_SPEED_FACTOR 1", "ARENA_AXES 4", "WIN_ZONE_INITIAL_SIZE 0", "CYCLE_SPEED 30", "CYCLE_SPEED_MAX 0", "CYCLE_SPEED_MIN 0.01",
  "CYCLE_SPEED_DECAY_ABOVE 0", "CYCLE_SPEED_DECAY_BELOW 0", "CYCLE_ACCEL 0", "CYCLE_DELAY 0.01", "CYCLE_WALLS_LENGTH -1", "CYCLE_WALLS_STAY_UP_DELAY " + (r.cycles.some((c) => c.dies !== undefined) ? -1 : 0),
  "CYCLE_EXPLOSION_RADIUS 0", "CYCLE_RUBBER 1000", "CYCLE_TURN_SPEED_FACTOR 1"
].join("\n") + "\n";

class Bytes {
  private b: number[] = [];
  private v = new DataView(new ArrayBuffer(8));
  u8(n: number) { this.b.push(n & 255); return this; }
  u16(n: number) { return this.u8(n).u8(n >> 8); }
  u32(n: number) { return this.u16(n & 65535).u16(n >>> 16); }
  i64(n: number) { return this.u32(n >>> 0).u32(Math.floor(n / 4294967296)); }
  f32(n: number) { this.v.setFloat32(0, n, true); for (let i = 0; i < 4; i++) this.b.push(this.v.getUint8(i)); return this; }
  // a text as the game holds it: Latin-1, or its UTF-8 bytes when it has a character beyond Latin-1
  str(s: string) {
    const wide = [...s].some((c) => c.codePointAt(0)! > 255);
    const t = wide ? [...new TextEncoder().encode(s)] : [...s].map((c) => c.charCodeAt(0));
    this.u16(t.length); this.b.push(...t); return this;
  }
  add(type: number, p: Bytes) { this.u8(type).u16(p.b.length); for (const x of p.b) this.b.push(x); return this; }
  done() { return Uint8Array.from(this.b); }
}

const EV = { settings: 1, round: 2, team: 3, player: 4, gone: 5, spawn: 6, cycle: 7, death: 8, zone: 9, setup: 11, end: 13 } as const;
const STEP = 0.2; // a state this often between two corners: the client drives straight from one to the next

export interface State { t: number; x: number; y: number; dx: number; dy: number; dist: number; v: number; turns: number; turn: -1 | 0 | 1 }
// a cycle's states: its spawn, each corner, and one every STEP seconds between them
export function statesOf(c: DrawnCycle): State[] {
  const out: State[] = [];
  let t = c.start, dist = 0, turns = 0, px = 0, py = 0;
  c.way.slice(1).forEach((to, i) => {
    const from = c.way[i]!, len = Math.hypot(to[0] - from[0], to[1] - from[1]);
    if (len < 1e-6) return;
    const dx = Math.abs(to[0] - from[0]) > Math.abs(to[1] - from[1]) ? Math.sign(to[0] - from[0]) : 0, dy = dx ? 0 : Math.sign(to[1] - from[1]);
    const v = Array.isArray(c.speed) ? c.speed[i] ?? c.speed[c.speed.length - 1]! : c.speed;
    const side = out.length ? px * dy - py * dx : 0;
    if (side) turns++;
    out.push({ t, x: from[0], y: from[1], dx, dy, dist, v, turns, turn: side > 0 ? -1 : side < 0 ? 1 : 0 });
    const secs = len / v;
    for (let s = STEP; s < secs - STEP / 2; s += STEP) out.push({ t: t + s, x: from[0] + dx * v * s, y: from[1] + dy * v * s, dx, dy, dist: dist + v * s, v, turns, turn: 0 });
    t += secs; dist += len; px = dx; py = dy;
  });
  // it stands at its last corner (as good as: a cycle cannot stop)
  const last = c.way[c.way.length - 1]!;
  if (out.length) out.push({ t, x: last[0], y: last[1], dx: px, dy: py, dist, v: 0.01, turns, turn: 0 });
  return out;
}
export const endOf = (c: DrawnCycle): number => { const s = statesOf(c); return s.length ? s[s.length - 1]!.t : c.start; };

// the events of a round, in the order of their times
export function eventsOf(r: DrawnRound): Uint8Array {
  const out = new Bytes();
  out.add(EV.settings, new Bytes().str(settingsOf(r)));
  out.add(EV.round, new Bytes().u32(r.serial ?? 1).u32(1).u8(0).i64(1767225600).str(MAP));
  // a team for each color: a cycle's wall is drawn toward its team's color
  const colors = [...new Set(r.cycles.map((c) => c.color.join()))];
  colors.forEach((k, i) => { const [a, b, c] = k.split(",").map(Number); out.add(EV.team, new Bytes().u16(i + 1).u8(a!).u8(b!).u8(c!).u32(0).str("Year " + (i + 1))); });
  const player = (c: DrawnCycle, id: number) => out.add(EV.player, new Bytes().u16(id).u16(colors.indexOf(c.color.join()) + 1).u8(c.color[0]).u8(c.color[1]).u8(c.color[2]).u32(0).f32(0).str(c.name));
  r.cycles.forEach((c, i) => player(c, 100 + i));
  (r.zones ?? []).forEach((z, i) => {
    const p = new Bytes().u16(900 + i).f32(0).f32(z.color[0]).f32(z.color[1]).f32(z.color[2]).f32(0).f32(z.x).f32(z.y).f32(0).f32(0).f32(z.r).f32(0).f32(0.3).f32(0).f32(0).str("fortress");
    out.add(EV.zone, p);
  });
  const later: { t: number; type: number; p: Bytes }[] = [];
  r.cycles.forEach((c, i) => {
    const id = 100 + i, states = statesOf(c);
    states.forEach((s, k) => {
      const p = new Bytes().u16(id).u8(s.turn ? 1 : 0).u8(s.turn).u8(0).u16(s.turns).f32(s.t).f32(s.x).f32(s.y).f32(s.dx).f32(s.dy).f32(s.dist).f32(s.v).f32(0).f32(0).f32(1).f32(-1).f32(-1);
      if (k === 0) p.f32(-1e20).u32(i + 1);
      later.push({ t: s.t, type: k === 0 ? EV.spawn : EV.cycle, p });
    });
    const end = states[states.length - 1];
    if (c.dies !== undefined && end) later.push({ t: end.t + 0.001, type: EV.death, p: new Bytes().u16(id).u16(100 + c.dies).u8(1).f32(end.t + 0.001).f32(end.x).f32(end.y).f32(end.dist).str("") });
    if (c.gone !== undefined) later.push({ t: c.gone, type: EV.gone, p: new Bytes().u16(id).f32(c.gone) });
  });
  later.sort((a, b) => a.t - b.t);
  const setup = later.findIndex((e) => e.t > 0);
  later.forEach((e, i) => { if (i === setup) out.add(EV.setup, new Bytes().f32(0)); out.add(e.type, e.p); });
  out.add(EV.end, new Bytes().f32(r.length).u16(1));
  return out.done();
}

export function crc32(b: Uint8Array): number {
  let c = ~0;
  for (const x of b) { c ^= x; for (let k = 0; k < 8; k++) c = (c >>> 1) ^ (c & 1 ? 0xedb88320 : 0); }
  return ~c >>> 0;
}

const BLOCK = 1 << 20; // the reader's limit for a block's raw size
// the round as a record file
export const drawnFile = (r: DrawnRound): Promise<ArrayBuffer> => recordFile(eventsOf(r));
export async function recordFile(raw: Uint8Array, version = 1): Promise<ArrayBuffer> {
  const parts: Uint8Array<ArrayBuffer>[] = [Uint8Array.from([0x52, 0x43, 0x47, 0x52, version, 0, 0, 0])];
  for (let at = 0; at < raw.length; at += BLOCK) {
    const block = raw.slice(at, at + BLOCK);
    const packed = new Uint8Array(await new Response(new Blob([block]).stream().pipeThrough(new CompressionStream("deflate"))).arrayBuffer());
    const head = new DataView(new ArrayBuffer(12));
    head.setUint32(0, block.length, true); head.setUint32(4, packed.length, true); head.setUint32(8, crc32(block), true);
    parts.push(new Uint8Array(head.buffer), packed);
  }
  return new Blob(parts).arrayBuffer();
}
