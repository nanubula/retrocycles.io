// The desktop Server Browser's classic list while it is open: the R and P keys' limits, the quiet polls' timing (no poll
// on one not done, none after close), and P's address of a row.
import test from "node:test";
import assert from "node:assert/strict";

const g = globalThis as unknown as Record<string, unknown>;
if (!g.location) g.location = { search: "", pathname: "/", hash: "", hostname: "localhost", href: "http://localhost/", origin: "http://localhost" };
if (!g.window) g.window = { location: g.location, addEventListener: () => {}, removeEventListener: () => {}, setTimeout, clearTimeout, innerWidth: 1536 };
const { CLASSIC_GAME_MS, CLASSIC_PLATFORM_MS, PING_KEY_MS, REFRESH_KEY_MS, classicAddress, classicKey, keyGate, startClassicPoll } = await import("../src/classicPoll.ts");
const { pingMasterServer, listMasterServers } = await import("../src/aa/host/interface.ts");

test("R: the whole list at most once per 2 s", () => {
  assert.equal(REFRESH_KEY_MS, 2000);
  const r = keyGate(REFRESH_KEY_MS);
  assert.equal(r("list", 1000), true);
  assert.equal(r("list", 1500), false);
  assert.equal(r("list", 2999), false);
  assert.equal(r("list", 3000), true);
});

test("P: each row at most once per 0.5 s, rows apart", () => {
  assert.equal(PING_KEY_MS, 500);
  const p = keyGate(PING_KEY_MS);
  assert.equal(p("udp://a:4534", 0), true);
  assert.equal(p("udp://a:4534", 499), false);
  assert.equal(p("udp://b:4534", 100), true);
  assert.equal(p("udp://a:4534", 500), true);
});

test("R and P act on the board only: not while FIND takes the typing, not with Ctrl, Alt or Meta", () => {
  const key = (k: string, mods: Partial<{ ctrlKey: boolean; metaKey: boolean; altKey: boolean }> = {}) => ({ key: k, ctrlKey: false, metaKey: false, altKey: false, ...mods });
  assert.equal(classicKey(key("r"), false, true), "refresh");
  assert.equal(classicKey(key("R"), false, true), "refresh");
  assert.equal(classicKey(key("p"), false, true), "ping");
  assert.equal(classicKey(key("r"), true, false), null); // typing in FIND
  assert.equal(classicKey(key("p"), true, true), null);
  assert.equal(classicKey(key("r"), false, false), null); // a button of the details has the focus
  assert.equal(classicKey(key("r", { ctrlKey: true }), false, true), null); // Ctrl+R is not R
  assert.equal(classicKey(key("p", { metaKey: true }), false, true), null);
  assert.equal(classicKey(key("x"), false, true), null);
});

test("P's address: classic rows only", () => {
  assert.deepEqual(classicAddress("udp://203.0.113.5:4534"), { host: "203.0.113.5", port: 4534 });
  assert.deepEqual(classicAddress("udp://fort.example.org:4540"), { host: "fort.example.org", port: 4540 });
  assert.deepEqual(classicAddress("udp://2001:db8::1:4534"), { host: "2001:db8::1", port: 4534 });
  for (const bad of ["wss://a.example/signal", "udp://:4534", "udp://a:0", "udp://a:x", "udp://a"]) assert.equal(classicAddress(bad), null, bad);
});

// timers the test moves by hand
function handTimers() {
  let now = 0;
  const all = new Map<number, { fn: () => void; ms: number; next: number }>();
  let id = 0;
  return {
    timers: {
      every: (fn: () => void, ms: number) => (all.set(++id, { fn, ms, next: ms }), id),
      stop: (i: unknown) => void all.delete(i as number),
    },
    async to(t: number) {
      while (true) {
        const due = [...all.values()].filter((x) => x.next <= t).sort((a, b) => a.next - b.next)[0];
        if (!due) break;
        now = due.next;
        due.next += due.ms;
        due.fn();
        await new Promise((r) => setTimeout(r, 0));
      }
      now = t;
    },
    get live() {
      return all.size;
    },
    get now() {
      return now;
    },
  };
}

test("the game asks every 10 s and the platform every 15 s; both stop at close", async () => {
  assert.equal(CLASSIC_GAME_MS, 10000);
  assert.equal(CLASSIC_PLATFORM_MS, 15000);
  const h = handTimers();
  const game: number[] = [];
  const platform: number[] = [];
  const stop = startClassicPoll(
    { askGame: () => game.push(h.now), askPlatform: async () => void platform.push(h.now), busy: () => false },
    h.timers,
  );
  await h.to(30000);
  assert.deepEqual(game, [10000, 20000, 30000]);
  assert.deepEqual(platform, [15000, 30000]);
  stop();
  assert.equal(h.live, 0);
  await h.to(60000);
  assert.equal(game.length, 3);
});

test("a game poll waits while the game is busy, a platform poll while the last one is out", async () => {
  const h = handTimers();
  let busy = true;
  let game = 0;
  let platform = 0;
  let release: () => void = () => {};
  startClassicPoll(
    {
      askGame: () => game++,
      askPlatform: () => {
        platform++;
        return new Promise<void>((r) => (release = r));
      },
      busy: () => busy,
    },
    h.timers,
  );
  await h.to(30000);
  assert.equal(game, 0); // busy all along: nothing stacks on it
  assert.equal(platform, 1); // the first is still out at 30 s
  busy = false;
  release();
  await h.to(45000);
  assert.equal(game, 1); // 40 s
  assert.equal(platform, 2); // 45 s
});

test("a failed platform poll asks no master and the next one still comes", async () => {
  const h = handTimers();
  let platform = 0;
  let game = 0;
  startClassicPoll({ askGame: () => game++, askPlatform: () => (platform++, Promise.reject(new Error("down"))), busy: () => false }, h.timers);
  await h.to(30000);
  assert.equal(platform, 2);
  assert.equal(game, 3); // the game's own polls only: the host is never asked for the masters here
});

test("P and the quiet list go to a game that says it takes them, else nothing", () => {
  const sent: string[] = [];
  (g.window as Record<string, unknown>).__rcDesktop = {
    canPingMaster: () => true,
    pingMaster: (host: string, port: number) => sent.push("ping " + host + ":" + port),
    canListMaster: () => true,
    listMaster: (_f: unknown, s: unknown[]) => sent.push("list " + s.length),
  };
  assert.equal(pingMasterServer("203.0.113.5", 4534), true);
  assert.equal(listMasterServers(() => {}, [{ host: "a", port: 1, name: "", players: 0, maxPlayers: 0, release: "" }]), true);
  assert.equal(listMasterServers(() => {}, []), false);
  assert.deepEqual(sent, ["ping 203.0.113.5:4534", "list 1"]);
  (g.window as Record<string, unknown>).__rcDesktop = { canPingMaster: () => false, pingMaster: () => sent.push("x") };
  assert.equal(pingMasterServer("203.0.113.5", 4534), false);
  assert.equal(sent.length, 2);
});
