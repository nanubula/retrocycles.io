// The page <-> client contract, typed. Names and shapes are copied from
// web/wasm/API.md verbatim; only what the play page uses is declared here.
// The runtime object is the one aa_api.js builds (AA.prepare), a plain global.

export type SessionState =
  | "idle"
  | "connecting"
  | "syncing"
  | "playing"
  | "fetching"
  | "disconnected"
  | "local"
  | "scene"
  | "replay"; // a game record played back (API.md "Replays"); behaves as local

// API.md "getTeams": a team of the game the client plays in
export interface AaTeam {
  id: number;
  name: string;
  coloredName: string;
  color: [number, number, number];
  players: number;
  humans: number;
  maxPlayers?: number; // the most players the team takes (TEAM_MAX_PLAYERS as the server sends it); absent from older bundles
  locked?: boolean; // only invited players may join; absent from older bundles
  joinable: boolean; // the player may join now (not full, the teams' balance allows it, not locked)
  current: boolean;
  next: boolean;
}

export interface AaPlayer {
  id: number;
  name: string;
  coloredName: string;
  color: [number, number, number];
  // the colour its cycle is drawn in, 0..255: in a team, the player's own blended with the team's
  // (ePlayerNetID::Color); absent from older bundles
  drawColor?: [number, number, number];
  score: number;
  team: string | null;
  teamId: number | null;
  nextTeamId: number | null;
  // the team's own score (in Fortress also round wins and the zone); absent from clients built before the field
  teamScore?: number | null;
  // the deaths this client saw since the match started (or it joined); absent from clients built before the field
  deaths?: number;
  ping: number | null;
  local: boolean;
  bot?: boolean; // an AI player (absent from clients built before the field: treat as false)
  alive?: boolean; // riding now; false while dead or waiting to respawn (absent from clients built before the field)
  spectating: boolean;
  chatting: boolean;
  active: boolean;
}

// API.md "The replay state object": the replay clock and the round as it stands
export interface ReplayPlayer {
  id: number;
  name: string; // with colour codes
  team: number | null; // a team id
  score: number;
  alive: boolean;
  x?: number; // where a living cycle is drawn now (grid units); a newer client
  y?: number;
  color: [number, number, number];
  shade?: [number, number, number]; // with REPLAY_SHADES: the shade of its team's colour its cycle is drawn in, 0..255
}

export interface ReplayTeam {
  id: number;
  name: string;
  score: number;
}

export interface ReplayState {
  time: number; // seconds from the round's start (what replaySeek takes)
  gameTime: number; // the round's game time: start + time (chat.jsonl's t)
  start: number;
  length: number;
  playing: boolean;
  speed: number;
  loading: boolean;
  atEnd: boolean;
  ended: boolean; // the record holds the round's end (false: the recording stopped)
  partial: boolean; // the file was cut short after the setup
  // the record does not say its arena's size and its cycles drive outside the rim the client built: the round
  // cannot play (API.md "Replays"; absent on older bundles)
  wrongArena?: boolean;
  next: boolean; // a next round is queued
  winner: number | null; // a team id, once the round's end is reached
  serial: number;
  rounds: number;
  unixTime: number;
  map: string;
  follow: number | null;
  camera: string;
  alive: number;
  players: ReplayPlayer[];
  teams: ReplayTeam[];
  view?: "game" | "orbit" | "chase" | "fly" | "pose" | "split" | "frame"; // the scripted camera (replayView); absent on older bundles
  posePath?: boolean; // the client takes replayView "pose" with "path" (newer bundles)
  // what this client's replay can do (absent on older bundles and on the desktop client): prepare: replayPrepare and
  // replaySwap, dropIn: replayDropIn
  caps?: { prepare?: boolean; dropIn?: boolean };
  // the viewer drives a cycle (API.md "Drop in"); null without one, absent on older bundles
  dropIn?: ReplayDropInState | null;
  // the player's own view: the players of this round whose view file came (replayViews),
  // the player whose view is shown (-1: none) and the glance key that player holds now (0 forward, 1 back, 2 right,
  // 3 left; -1 none)
  views?: number[];
  ownView?: number;
  glance?: number;
  eye?: [number, number, number];
  look?: [number, number, number]; // the point the camera looks at (newer bundles)
  // the game camera's last picture as drawn, with its glance: eye x, y, z, yaw and pitch (radians) and fov (newer bundles)
  drawn?: [number, number, number, number, number, number];
}

// API.md "replayInfo": a round file's facts, read without playing it; times in seconds from the round's start
export interface RoundInfo {
  serial: number;
  unixTime?: number; // the round's start (the recording's clock); absent on older bundles
  length: number;
  start: number;
  ended: boolean;
  partial: boolean;
  map: string;
  winner: number | null; // a team id
  teams: { id: number; name: string; color: [number, number, number]; scoreStart: number; scoreEnd: number }[];
  players: { id: number; name: string; team: number | null; auth?: string | null; color: [number, number, number] }[]; // auth: the public login the recording pairs with the player (newer clients)
  deaths: { t: number; player: number; killer: number | null; cause: "frag" | "suicide" | "teamkill" | "zone" | "other"; x: number; y: number }[];
  zones: { id: number; t: number; x: number; y: number; radius: number; color: [number, number, number]; effect: string; team: number | null; fell: number | null; gone: number | null; radii?: number[] }[];
  bounds: { x0: number; y0: number; x1: number; y1: number } | null;
  paths?: Record<string, number[]>; // by player id: t, x, y, dx, dy, speed for each state (newer clients)
}

// API.md "replayView": the scripted cameras over a replay
export type ReplayViewSpec = { blend?: number; fov?: number } & (
  | { mode: "game" }
  // watch: a base's attackers (player ids): one within reach and the view frames the base and them (API.md)
  // zoom: [nearest, seconds]: the orbit closes in as the round goes on (API.md replayView orbit)
  | { mode: "orbit"; x?: number; y?: number; radius?: number; height?: number; speed?: number; angle?: number; watch?: number[]; reach?: number; base?: number; zoom?: [number, number]; spinAt?: number }
  | { mode: "chase"; player: number }
  // the player's own view: the game camera as the player had it (only for a player of state.views)
  | { mode: "player"; player: number }
  | { mode: "fly" }
  // path: [start, step, eye x, y, z, target x, y, z, ...]: the camera along those samples on the replay's clock (only
  // where replayState().posePath)
  | { mode: "pose"; eye: [number, number, number]; target: [number, number, number]; path?: number[] }
  // both bases side by side, each [x, y, radius] or [x, y, radius, upX, upY] (up: the way the team's
  // cycles face at the spawn): a on the left (API.md replayView "split")
  | { mode: "split"; a: number[]; b: number[] }
  // the split view on two cycles: a chase camera in each half, chase[0] on the left
  | { mode: "split"; chase: [number, number] }
  // the listed cycles kept in the picture, looking one way (dir on the floor), pitch degrees down (API.md)
  | { mode: "frame"; players: number[]; dir: [number, number]; at?: [number, number]; in?: number; reach?: number; base?: number; behind?: number; spin?: number; spinAt?: number; high?: number; low?: number; dying?: number[]; pitch?: number; margin?: number; min?: number }
);

export type GlanceWay = "forward" | "back" | "right" | "left";

// API.md "Drop in": a driven cycle's state
export interface ReplayDropInRow {
  t: number;
  x: number;
  y: number;
  dx: number;
  dy: number;
  speed: number;
  rubber: number;
  brake: boolean;
  d: number; // from the run's start
  kind: "start" | "turn" | "brake" | "sample" | "end" | "crash";
  turn?: "left" | "right";
}
// API.md "Drop in": the viewer drives a recorded cycle
export type ReplayDropInWho = { player: number };
export interface ReplayDropInOptions {
  mode: "running";
  countdown?: number;
  walls?: "pass" | "solid"; // "solid": the recorded cycles die on the driven cycle's wall
}
export interface ReplayDropInState {
  player: number; // the taken cycle's player
  mode: "running";
  alive: boolean;
  lingering: boolean; // after the crash: the result is out (dropInEnd), the world still shows the crash
  t: number; // the driven cycle's own round time
  from: number;
  countdown: number; // seconds until control starts; 0: the viewer drives
  row: ReplayDropInRow;
  walls?: "pass" | "solid";
  felled?: number[]; // solid walls: the players whose cycles died on the driven cycle's wall, in order
  judge?: ReplayDropInJudge | null; // REPLAY_DROPIN_JUDGE 1 only (API.md "Drop in judge"); null before the drive
}
// a drop in's judge: the viewer's cycle as a server holds it; times from the round's start
export interface ReplayDropInJudge {
  t: number;
  now: number;
  x: number;
  y: number;
  distance: number;
  speed: number;
  rubber: number;
  rubberMax: number;
  effectiveness: number;
  rubberSpeedFactor: number;
  ping: number;
  lag: number;
  credit: number;
  tolerance: number;
  pending: number | null;
  onTheWay: number;
  decision: "alive" | "hold" | "death";
  ownRunOut: number | null; // the driven cycle's own rubber run-out; null: not used up
  stampOffset: number | null; // the stamp model's difference (s); null: the model is off
  death: { now: number; t: number; x: number; y: number; seen: number } | null;
}
// a drop in's result: replayDropInEnd's answer and the dropInEnd event's detail
export interface ReplayDropInResult {
  player: number;
  mode: "running";
  from: number;
  rows: ReplayDropInRow[];
  crash: { t: number; x: number; y: number } | null;
  end: number;
  reason: "crash" | "ended" | "seek" | "load" | "close" | "end";
  // true in the dropInEnd event after a crash: the drop in is still on (the crash is shown) and takes no call until the
  // dropInLeft event
  lingering?: boolean;
}
// the dropInLeft event's detail: the drop in is left, the replay is back and takes the next call
export interface ReplayDropInLeft {
  reason: ReplayDropInResult["reason"];
}
export interface ReplayFlyInput {
  move?: [number, number, number]; // forward, right, up; each -1..1, held until the next call
  look?: [number, number]; // yaw, pitch in radians, added now
  fast?: boolean;
}

// a WebRTC RTCIceServer as connect() takes it (API.md "ICE servers")
export interface IceServer {
  urls: string | string[]; // stun:, stuns:, turn:, turns: URLs
  username?: string;
  credential?: string;
}

// connect()'s options (API.md "Functions")
export interface ConnectOptions {
  loginToken?: string; // a platform login token for this connection (API.md "Platform login")
  iceServers?: IceServer[]; // STUN/TURN servers for this connection (API.md "ICE servers")
  iceTransportPolicy?: "all" | "relay";
  transport?: "webrtc" | "websocket"; // "websocket": game packets on the signalling socket (API.md "WebSocket transport")
}

// the selected ICE candidate pair of the current/last network session (state object `ice`)
export interface AaIceRoute {
  local: "host" | "srflx" | "prflx" | "relay" | "websocket" | string; // "relay": through a TURN server; "websocket": no WebRTC
  remote: string;
  protocol: string; // "udp" | "tcp"
  relayProtocol: "udp" | "tcp" | "tls" | null; // browser -> TURN server, for a relay
}

// "The state object" in API.md
export interface AaState {
  state: SessionState;
  reason: string;
  resource: string | null;
  url: string;
  ice: AaIceRoute | null;
  netstate: 0 | 1 | 2;
  ping: number | null;
  gametime: number | null;
  // the game time the recording of this round began at (RECORD_LOCAL); null: none now; absent on older bundles
  recordSince?: number | null;
  recordUnix?: number | null; // its recordRound event's unixTime
  // why none is: "off" (RECORD_LOCAL 0 in the game), "between" (rounds), "dropped" (this round's recording stopped);
  // null while one is; absent on older bundles
  recordWhy?: "off" | "between" | "dropped" | null;
  // the id of the player whose cycle the camera follows while it is not this client's own (spectating, or dead); null:
  // none; absent on older bundles
  watching?: number | null;
  // how long ago (game seconds) this client's own cycle died; null while it lives or with none; absent on older bundles
  deadFor?: number | null;
  fps: number | null;
  synced: boolean;
  // a respawn game whose server holds a joining player's first cycle until this client said its
  // timer is in sync (RESPAWN_JOIN_READY, client_ready): seconds until it comes (below 0 once due),
  // null when none is due; absent on older bundles (API.md)
  joinIn?: number | null;
  authPending: boolean;
  sceneState: 0 | 1 | 2 | 3 | 4;
  sceneTransitioning: boolean;
  players: AaPlayer[];
}

export interface AaSceneEvent {
  state: 1 | 2 | 3 | 4;
  transitioning: boolean;
}

export interface AaConsoleEvent {
  line: string;
  text: string;
}

// the game's chat key (action CHAT) or a template instant chat: the page opens its chat line
export interface AaChatOpenEvent {
  prefill: string;
  // the desktop client's own chat line (INTERFACE_CHAT 2) got text it cannot show (an input method's Chinese, Japanese
  // or Korean, an emoji): this line goes on here, over the game, for this one line
  handover?: boolean;
}

export interface AaErrorEvent {
  text: string;
}

// the `handshake` event: a network session's handshake reached a step (API.md "Events")
export interface AaHandshakeEvent {
  step: "signalling" | "ice";
}

// the `move` event: the room sends this client to another room (API.md "Moves")
export interface AaMoveEvent {
  moveId: string;
  serverId: string;
  name: string; // may carry the game's colour codes
  signalUrl: string;
  reason: string; // merge, drain, closer, admin
}

// the `round` event: the game's round rhythm (API.md "Events"): a round came into play on
// this client, or left play while the session goes on; they alternate, `started` first
export interface AaRoundEvent {
  state: "started" | "ended";
}

// one entry of getBindings() (API.md "Functions")
export interface AaBinding {
  keysym: number;
  keyName: string;
  code: string | null; // the DOM KeyboardEvent.code
  action: string; // "CYCLE_TURN_LEFT", ...
  player: number; // 1-4 for player actions, 0 for global ones
}

// the `authRequest` event: the server wants a password (API.md "Events"); never carries one
export interface AaAuthRequestEvent {
  username: string; // the name the server asks for: a stock server sends only the name ("ana"), its authority is in serverMessage
  serverMessage: string; // its prompt ("Login with Authority forums")
  method: string; // the scrambling method
  failed: boolean; // the previous answer was refused
  asked?: boolean; // the player typed /login a moment ago, in any chat or the Console (the game knows)
  canRemember?: boolean; // the desktop client's OS password store can keep this login (authRemember)
  stored?: boolean; // the OS store keeps a password for it (authStored answers with it)
}

export interface AaMessageEvent {
  title: string;
  body: string;
  timeout: number;
}

// one entry of getActions(): a bindable action and the game's own words for it
export interface AaAction {
  name: string;
  kind: "player" | "camera" | "global";
  description: string;
  help: string;
  analog: boolean;
}

export interface AaConfigItem {
  name: string;
  value: string;
  savable: boolean;
  writable: boolean;
  requiredLevel?: string;
  // a held item's saved value (holdConfig: what user.cfg and exportConfig keep, the player's own); absent: not held
  saved?: string;
}

export type AudioState = "none" | "suspended" | "running" | "closed";

export type AaListener<T = unknown> = (data: T, type: string) => void;

// the subset of the API object the page calls (API.md "Functions")
// getCycle(): the watched cycle's meters (API.md "getCycle")
export interface AaCycle {
  own: boolean; // the player's own cycle (false: one watched while dead or spectating)
  alive: boolean;
  speed: number; // m/s
  rubber: number; // used, 0..rubberMax
  rubberMax: number; // CYCLE_RUBBER
  rubberMalus: number;
  brake: number; // the reservoir, 1 full .. 0 empty
  braking: boolean;
  // seconds until the player's dead cycle respawns (below 0 while it is on its way), null when
  // none is due; absent on older bundles
  respawnIn?: number | null;
}

export interface Aa {
  ready: boolean;
  persistence: "idbfs" | "memfs" | "none";
  connect(url: string, options?: ConnectOptions): boolean;
  platformLogin(token: string): boolean;
  // the game's own login (the classic menu's Login): the server gets the ID in an AuthWanted message, no chat line, and
  // asks for the password with an authRequest. Absent on an older game
  login?(globalId: string): boolean;
  // answer the pending authRequest; the wasm scrambles the password before it leaves
  auth(username: string, password: string): boolean;
  authCancel(): boolean;
  // the desktop client's OS password store; absent on older bundles. authRemember: auth() that keeps the scrambled
  // password in the store (remember) or removes an older entry; authStored: the answer with the kept one; forgetLogins:
  // Delete Passwords (the run's and the store's)
  authRemember?(username: string, password: string, remember: boolean): boolean;
  authStored?(): boolean;
  forgetLogins?(): boolean;
  disconnect(): void;
  startLocal(): boolean;
  stopLocal(): void;
  scene(k: number): boolean;
  sceneStop(): void;
  // replays (API.md "Replays"): one round of a game record at a time; absent from bundles without the player
  replayLoad?(bytes: ArrayBuffer | Uint8Array): boolean;
  replayPlay?(): void;
  replayPause?(): void;
  replaySeek?(t: number): void;
  replaySpeed?(x: number): void;
  replayStep?(seconds?: number): void;
  replayState?(): ReplayState | null;
  replayFollow?(playerId: number): boolean;
  replayCamera?(what: string): boolean;
  replayClose?(): void;
  // the round being recorded as it is now, as a recordRound event (API.md "Recording my games"); on the desktop client
  // and older bundles it does nothing
  recordFlush?(): void;
  // a round file read without playing it, and the scripted cameras (API.md "Replays"); absent on older bundles. The
  // desktop client answers with a Promise (the native game reads the file)
  replayInfo?(bytes: ArrayBuffer | Uint8Array): RoundInfo | null | Promise<RoundInfo | null>;
  replayView?(spec: ReplayViewSpec): boolean;
  // a round's view file (API.md "replayViews"); absent on older bundles
  replayViews?(bytes: ArrayBuffer | Uint8Array): boolean;
  replayFly?(input: ReplayFlyInput): void;
  // a glance key of the viewer down or up (API.md "replayGlance"); false: nothing to glance from; absent on older bundles
  replayGlance?(which: GlanceWay, down: boolean): boolean;
  // a round held ready in a slot and the cut to it (API.md "A round held ready"), only where replayState().caps.prepare;
  // false: refused (an error event says why)
  replayPrepare?(bytes: ArrayBuffer | Uint8Array | null, to: { slot: number; t?: number }): boolean;
  replaySwap?(to: { slot: number; t?: number }): boolean;
  // a drop in (API.md "Drop in"), only where replayState().caps.dropIn; false: refused (an error event says why).
  // replayState().dropIn has its state, the dropInEnd event (a ReplayDropInResult) its result; replayDropInEnd too
  replayDropIn?(who: ReplayDropInWho, options: ReplayDropInOptions): boolean;
  replayDropInEnd?(): ReplayDropInResult | null;
  getState(): AaState;
  // the cycle the camera follows, as the HUD reads it (API.md "getCycle"); absent on older bundles
  getCycle?(): AaCycle | null;
  // the lag lens (API.md "getLagRing", bugs/lagLens.ts reads it): null on the desktop client (interface.ts hostLagRing);
  // absent on older bundles
  getLagRing?(): unknown;
  // a turn as the turn keys make it: dir < 0 left, else right; count 2 a double turn (API.md "turn")
  turn?(dir: number, count: 1 | 2): number;
  // the brake held (true) or let go (false), as the brake key (API.md "brake")
  brake?(on: boolean): boolean;
  chat(text: string): boolean;
  setChatting(on: boolean): void;
  // the team menu (API.md "getTeams", "joinTeam", "createTeam"); absent from older bundles
  getTeams?(): AaTeam[];
  joinTeam?(id: number): boolean;
  // the spectator switch of player 1 (API.md "setSpectating"; SPECTATOR_MODE_1)
  setSpectating?(on: boolean): boolean;
  createTeam?(): boolean;
  // chat() sends UTF-8 as typed (a room that carries it: an official one), else Latin-1;
  // absent from bundles built before
  setChatUtf8?(on: boolean): void;
  setPageScores?(on: boolean): void; // the page draws the score table; `scores` events
  getConfig(name: string): AaConfigItem | null;
  getBindings(): AaBinding[];
  // every bindable action (API.md "Functions"; Settings' key map)
  getActions(): AaAction[];
  // binds `key` (a DOM KeyboardEvent.code or an SDL keysym) to the action; replaces what the key did
  setBinding(action: string, player: number, key: string | number): boolean;
  unbind(key: string | number): boolean;
  keysymFromCode(code: string): number;
  codeFromKeysym(keysym: number): string | null;
  // user.cfg as the game would write it now, without PASSWORD lines; the browser's autoexec lines appended
  exportConfig(): string;
  // runs user.cfg-syntax lines through the console path and saves; the account sync passes allowlisted lines only
  importConfig(text: string): boolean;
  console(line: string): boolean;
  setConfig(name: string, value: string): boolean;
  // a value set for a while (a replay's HUD and look): saves, exportConfig and a quit keep the value it has now until
  // releaseConfig, or until a game starts; setConfig changes the value meanwhile. Absent: an older bundle
  // kind "profile": a settings profile's hold (settings/profiles.ts), which a game start keeps
  holdConfig?(name: string, kind?: "profile"): boolean;
  // restore: the value from before the hold back live (holdVersion 2; only if no hold came after this one)
  releaseConfig?(name: string, kind?: "profile" | "", restore?: boolean): void;
  // ends a hold with its value back: restore where the game can (holdVersion 2), else value set first, then released
  restoreConfig?(name: string, value: string | null, kind?: "profile" | ""): void;
  restoreHolds?(kind: "profile"): void; // every hold of the kind ends, its values back (holdVersion 2)
  holdVersion?(): number; // 2: holds end in any order, restore, getConfig's `saved`; 0 an older game
  // every configuration value whose name starts with prefix (commands like SAY left out)
  listConfig(prefix: string): AaConfigItem[];
  saveConfig(): void;
  unlockAudio(): void;
  getAudioState(): AudioState;
  on(type: string, fn: AaListener<never>): () => void;
  off(type: string, fn: AaListener<never>): void;
  stripColors(text: string): string;
  colorSpans(text: string): Array<[string, string | null]>;
}

// the static half of aa_api.js
export interface AaStatic {
  prepare(module: EmscriptenModule, options?: { resourceProxy?: string; persist?: boolean }): Aa;
  stripColors(text: string): string;
  colorSpans(text: string): Array<[string, string | null]>;
  resolveSignalUrl(url: string): string;
  loadServers(url?: string): Promise<Array<{ name: string; url: string; description: string; serverId?: string; platformLogin?: boolean }>>;
  normalizeIceServers(list: unknown): IceServer[];
}

// what the page puts on the Emscripten Module object before client_opt.js runs
// (client.html's setup, API.md "Setup (page side)")
export interface EmscriptenModule {
  arguments: string[];
  canvas: HTMLCanvasElement;
  print(text: string): void;
  printErr(text: string): void;
  setStatus?(text: string): void;
  onExit?(code: number): void;
  onAbort?(what: unknown): void;
  onRuntimeInitialized?(): void;
  [key: string]: unknown;
}

// servers.json (API.md "servers.json"): name, url, description, and for platform
// login the server's `serverId` at the platform and `platformLogin: true` (the page
// sends a login token only to such entries). A `lobby` block is not part of the
// contract; it is read only when a feed supplies one.
export interface ServerEntry {
  name: string;
  url: string;
  description: string;
  serverId?: string;
  platformLogin?: boolean;
  lobby?: ServerLobby;
  // a private room: its invite code, and the ticket the platform's answer brought
  // (single use: the connect takes it, a later connect asks for a fresh one)
  privateCode?: string;
  ticket?: string;
  // a tournament match's room: the join that made its ticket, asked again for a fresh one
  tourJoin?: { slug: string; matchId: string; room: "active" | "main" | "backup" };
  // a tournament match watched (WATCH LIVE): the spectator's board and score bug follow it. The
  // connect is a spectator's with no login; relay: through a relay of the room, about a second behind
  tourWatch?: { slug: string; matchId: string; relay?: boolean };
  // the platform's board (GET /v1/servers): a trusted community server, verified by
  // its key and heartbeats (the lobby's `moderated` says the same where the board puts it there)
  moderated?: boolean | null;
  // host:port for the desktop client, where a platform answer says it
  udpAddress?: string;
  // the platform's board (GET /v1/servers): a relay of a tournament's match rooms, to watch only (the lobby's humans are its
  // watchers); the connect is a spectator's
  watchOnly?: boolean;
  // a server reached by Direct Connect, not from the board
  direct?: {
    key: string; // the address as kept: host:port, or the wss:// URL
    host: string;
    gateway: boolean; // through the platform's signalling gateway: WebRTC only
    signalPort: number | null;
    browser: "ok" | "closed" | "unknown" | null; // the probe's word on its browser port
  };
}

// what a lobby feed may say about a server; every
// field is optional, and the board shows a dash for what it does not say
export interface ServerLobby {
  players?: number; // all players (the master server's count; bots included)
  humans?: number; // players who are not bots
  bots?: number;
  active?: number; // humans playing, not spectating
  maxPlayers?: number;
  ping?: number; // ms
  pingEstimated?: boolean; // by region, not measured to this server
  region?: string;
  official?: boolean;
  moderated?: boolean; // verified on our platform (a heartbeat with a server key), never self-declared
  browser?: boolean; // false: no signalling URL, desktop clients only (the board leaves it out; the desktop client lists it)
  udpAddress?: string; // host:port for the desktop client, where the feed says it
  webSocket?: boolean; // the room takes game packets over its signalling WebSocket: the only way in from Discord
  pingUrl?: string; // a host near the server that answers CORS HEAD requests: the page times it for the ping
  version?: string; // the release without its build tail (0.2.9-sty+ct+ap+io)
  release?: string; // the release as the server writes it (0.2.9-sty+ct+ap+io_alpha_z3956 unix dedicated)
  rubber?: number; // CYCLE_RUBBER, from a server that sends it (ours); stock servers send only its ratios to the speed
  friends?: number;
  // handle: the account handle of a player logged in with this platform (null: a guest, another login, none)
  roster?: Array<{ name?: string; handle?: string | null; color?: string | null; score?: number | null; bot?: boolean; friend?: boolean }>;
}

declare global {
  interface Window {
    AA?: AaStatic;
    Module?: EmscriptenModule;
  }
}
