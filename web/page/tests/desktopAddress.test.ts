import test from "node:test";
import assert from "node:assert/strict";
import { desktopCanPlay } from "../src/aa/host/desktopAddress.ts";

test("the desktop client plays a UDP address", () => {
  for (const url of ["udp://203.0.113.5:4534", "203.0.113.5:4534", "ws://203.0.113.5:4535/", "game.example:4534"]) assert.equal(desktopCanPlay(url), true, url);
});

test("no wss address and no private room's ticket", () => {
  for (const url of ["wss://rooms.example/signal/qp1", "wss://rooms.example/signal?ticket=abc", "ws://203.0.113.5:4535/?ticket=abc", "udp://203.0.113.5:4534/x", "udp://203.0.113.5:4534?ticket=abc", "no-port", "/signal/qp1"]) {
    assert.equal(desktopCanPlay(url), false, url);
  }
});

test("a master list entry and the board room it is share a key", async () => {
  const { desktopKeys } = await import("../src/aa/host/desktopAddress.ts");
  const board = { name: "0xff2a2aDeathmatch! 0xffcc00Respawns On", url: "wss://nj.example/signal/qpt", lobby: { udpAddress: "203.0.113.20:4536" } };
  const master = { name: "0xff2a2aDeathmatch! 0xffcc00Respawns On", url: "udp://203.0.113.20:4536" };
  const byHost = { name: "Open Fortress US", url: "wss://nj.example/signal/fort1", lobby: { udpAddress: "nj.example:4546" } };
  const masterFort = { name: "0x00f5ffOpen Fortress US", url: "udp://203.0.113.20:4546" };
  const other = { name: "Open Fortress US", url: "udp://203.0.113.9:4534" };
  const shares = (a: { name: string; url: string }, b: { name: string; url: string }) => desktopKeys(a).some((k) => desktopKeys(b).includes(k));
  assert.equal(shares(board, master), true);
  assert.equal(shares(byHost, masterFort), true);
  assert.equal(shares(byHost, other), false); // the same name on another port is another server
  assert.deepEqual(desktopKeys({ name: "x", url: "wss://a/b" }), ["wss://a/b"]);
});

test("a master list entry named by host name meets its board room by the IP address the game reached", async () => {
  const { desktopKeys } = await import("../src/aa/host/desktopAddress.ts");
  const board = { name: "Deathmatch 1", url: "wss://lhr.example/signal/qp1", lobby: { udpAddress: "203.0.113.30:4534" } };
  const master = { name: ".io | Deathmatch | UK 1", url: "udp://lon.example:4534", udpAddress: "203.0.113.30:4534" };
  assert.equal(desktopKeys(master).some((k) => desktopKeys(board).includes(k)), true);
});
