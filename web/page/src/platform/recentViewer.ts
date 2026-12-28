// Recent games: a session as the replay viewer of the tournament history reads it
// (components/tournaments/history/Replay.tsx, its `local` form): an event of one match of one recording,
// its rounds and chat from a source. The device's sessions read their round files from IndexedDB
// (RecentGames.tsx); the room's sessions and share links come as one pack from the platform
// (playerReplays.ts), read here once it is loaded.
import type { ChatLine, Match, ReplayIndex, TournamentDetail } from "./tournamentTypes";
import type { TourSource } from "./tournaments";
import type { ReplayPack } from "./replayPack";

// the viewer reads its match from an event; a session is an event of one match with no teams
export function viewerEvent(id: string, name: string, mode: string | null, startedAtMs: number): { e: TournamentDetail; match: Match } {
  const at = Math.floor(startedAtMs / 1000);
  const match: Match = {
    id,
    stageId: "local",
    round: 1,
    label: "",
    bestOf: 1,
    scoreLimit: 0,
    startsAt: at,
    state: "done",
    a: null,
    b: null,
    placeholderA: null,
    placeholderB: null,
    seriesA: 0,
    seriesB: 0,
    winner: null,
    games: []
  };
  const e: TournamentDetail = {
    slug: "local-" + id,
    series: "local",
    number: null,
    name,
    kicker: "",
    mode: mode ?? "",
    state: "finished",
    startsAt: at,
    checkInOpensAt: 0,
    checkInClosesAt: 0,
    timeZone: "UTC",
    teamCount: 0,
    maxTeams: 0,
    teamSize: { min: 1, target: 1, max: 1 },
    formatLine: "",
    keyArtUrl: null,
    thumbUrl: null,
    champion: null,
    finalScore: null,
    rules: null,
    teams: [],
    freeAgents: [],
    stages: [{ id: "local", kind: "bracket", name: "", state: "done", matches: [match], tieBreakNeeded: false }],
    me: null,
    version: 1
  };
  return { e, match };
}

// a source with only the replay's parts: everything else refuses
export function viewerSource(parts: Pick<TourSource, "replays" | "file" | "chat" | "pack">): TourSource {
  const no = () => Promise.reject(new Error("not here"));
  return {
    list: no,
    event: no,
    myTeam: no,
    claimInfo: no,
    claim: no,
    register: no,
    update: no,
    changeRequest: no,
    checkIn: no,
    releaseClaim: no,
    setManager: no,
    addPlayer: no,
    searchPlayers: no,
    previousTeam: no,
    confirmAdded: no,
    leaveTeam: no,
    joinAgents: no,
    agentCheckIn: no,
    invite: no,
    answer: no,
    signUp: no,
    discordMessages: no,
    setDiscordMessages: no,
    withdraw: no,
    signupCheckIn: no,
    claimSignup: no,
    cancelClaim: no,
    pick: no,
    watch: () => () => {},
    mine: no,
    join: no,
    useBackup: no,
    help: no,
    cancelHelp: no,
    history: no,
    team: no,
    claimTeam: no,
    ...parts
  };
}

// the index of one recording: its rounds in order, by the record's round serial (the chat lines' `round`)
export function oneRecording(id: string, startedAtMs: number, rounds: { n: number; fileUrl: string; won?: boolean }[], chat: boolean, packUrl: string): ReplayIndex {
  return {
    matchId: id,
    recordings: [
      {
        key: id,
        confidence: "high",
        startsLate: false,
        endsEarly: false,
        clientVersion: null,
        recordedAt: Math.floor(startedAtMs / 1000),
        chatUrl: chat ? packUrl + "/chat" : null,
        packUrl,
        rounds: rounds.map((r) => ({ n: r.n, game: 1, fileUrl: r.fileUrl, partial: false, role: null, end: r.won ? "win" : null }))
      }
    ]
  };
}

// A loaded pack of the platform as the viewer's source: its rounds oldest first (the info's order,
// else the member names'), its chat only when `chat` (a share link's pack has none anyway), the names
// it links (in-game name -> player) only when `names` (a pickup match's pack, a tournament clip's), and which
// record team played each side only when `sides` (a tournament clip's). The viewer
// orders rounds by their number, and a room that restarted in a session counts its serials again, so
// the rounds are numbered 1, 2, ... in the pack's order and the chat lines follow them.
export function packViewer(pack: ReplayPack, id: string, chat: boolean, names = false, sides = false): { source: TourSource; startedAt: number } {
  const played = pack.played ?? null;
  const files = played ? played.filter((r) => pack.rounds.has(r.file)).map((r) => r.file) : [...pack.rounds.keys()];
  const nOfSerial = new Map<number, number>();
  (played ?? []).forEach((r) => {
    const at = files.indexOf(r.file);
    if (at >= 0 && !nOfSerial.has(r.serial)) nOfSerial.set(r.serial, at + 1);
  });
  // with no rounds info the chat's rounds are taken as the rounds' places in the pack
  const roundOf = (r: number) => (played ? nOfSerial.get(r) ?? null : r >= 1 && r <= files.length ? r : null);
  const lines: ChatLine[] = chat && pack.chat ? pack.chat.filter((l) => roundOf(l.round) !== null).map((l) => ({ ...l, round: roundOf(l.round) as number })) : [];
  const startedAt = played?.length ? played[0].startedAt * 1000 : Date.now();
  const base = "pack/" + id;
  const index = oneRecording(
    id,
    startedAt,
    files.map((file, i) => ({ n: i + 1, fileUrl: base + "/" + file })),
    lines.length > 0,
    base
  );
  const kept: ReplayPack = { ...pack, chat: lines.length ? lines : null, sides: sides ? pack.sides : [], names: names ? pack.names : null };
  const source = viewerSource({
    replays: () => Promise.resolve(index),
    file: async (url) => {
      const b = pack.rounds.get(url.slice(url.lastIndexOf("/") + 1));
      if (!b) throw new Error("gone");
      return b;
    },
    chat: () => Promise.resolve(lines),
    pack: () => Promise.resolve(kept)
  });
  return { source, startedAt };
}

// a clip's viewer: its pack (the window and the walls standing at its start) as the first recording; with `whole`,
// the clip's whole round as a second recording fetched only when it is asked for (WATCH THE REST OF THE ROUND)
export function clipViewer(pack: ReplayPack, id: string, chat: boolean, names: boolean, sides: boolean, whole: (() => Promise<ReplayPack>) | null): { source: TourSource; startedAt: number } {
  const own = packViewer(pack, id, chat, names, sides);
  if (!whole) return own;
  // the whole round once it came; a fetch that failed is not kept, so the next ask tries again
  let got: Promise<{ pack: ReplayPack; source: TourSource; first: string }> | null = null;
  const load = () => {
    if (got) return got;
    const asked = whole().then((p) => {
      const first = packViewer(p, id + "-whole", chat, names, sides);
      return first.source.replays("", "").then((ix) => ({ pack: p, source: first.source, first: ix.recordings[0]?.rounds[0]?.fileUrl ?? "" }));
    });
    got = asked;
    asked.catch(() => {
      if (got === asked) got = null;
    });
    return asked;
  };
  const base = "pack/" + id + "-whole";
  return {
    startedAt: own.startedAt,
    source: viewerSource({
      replays: (slug, matchId) =>
        own.source.replays(slug, matchId).then((ix) => ({
          ...ix,
          recordings: [
            ...ix.recordings,
            { ...ix.recordings[0], key: id + "-whole", later: true, chatUrl: chat ? base + "/chat" : null, packUrl: base, rounds: [{ n: 1, game: 1, fileUrl: base + "/round", partial: false, role: null, end: null }] }
          ]
        })),
      file: (url) => (url.startsWith(base + "/") ? load().then((w) => w.source.file(w.first)) : own.source.file(url)),
      chat: (url) => (url.startsWith(base + "/") ? load().then((w) => w.source.chat(url)) : own.source.chat(url)),
      pack: (url) => (url === base ? load().then((w) => w.source.pack(url)) : own.source.pack(url))
    })
  };
}

// the same, from a pack still on its way (the viewer shows its own loading and failure)
export function laterViewer(load: Promise<ReplayPack>, id: string, chat: boolean, names = false): TourSource {
  const ready = load.then((pack) => packViewer(pack, id, chat, names).source);
  return viewerSource({
    replays: (slug, matchId) => ready.then((s) => s.replays(slug, matchId)),
    file: (url) => ready.then((s) => s.file(url)),
    chat: (url) => ready.then((s) => s.chat(url)),
    pack: (url) => ready.then((s) => s.pack(url))
  });
}
