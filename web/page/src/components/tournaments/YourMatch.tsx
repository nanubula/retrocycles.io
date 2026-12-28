// "Your match": the rostered player's panel on every screen, in the Duel Panel's
// place and grammar (Duel.tsx): the cell line on near-black, a quiet head
// (the event and the match) with the seconds left at its right, the sentence, then the acts: the
// solid one first, lined ones after, a quiet one last. Over a game it takes no focus and no keys
// (the acts take the pointer only); on the home screen and the pages its acts are in the Tab order.
//   scheduled     "Your next match: Tidemark, at 19:30."
//   ready         "Your match is ready on NJ Tournament 1." GO TO MATCH, WATCH, BACKUP ROOM, CALL ORGANISER
//   elsewhere     the same over another game: GO NOW, NOT YET
//   disconnected  "You left your match. Your place is held." REJOIN
//   between       "Next: hmm at 20:15. You are 2nd." STANDINGS
//   done          "Your team finished 3rd." WATCH THE FINAL (while the final is on, or after it)
// A captain also gets USE BACKUP, with the other captain's vote; CALL ORGANISER turns the panel into
// a small sheet (a text box, the match ticked), then "The organiser is told." with CANCEL.
// The organiser's newest announcement (round 6) stands as one line under the head, over a game too.
// On the Tournaments page it stands in the page (inline: the full content column, the acts at the
// right); floating elsewhere it can fold to a chip (YourMatchChip: the state word, GO TO MATCH when
// ready), which App keeps per match and state for the tab's session.
import { useEffect, useRef, useState, type FormEvent, type KeyboardEvent as ReactKeyboardEvent, type MouseEvent, type ReactNode } from "react";
import type { MatchPanel, ReadyParts, SoloPart, TeamPresence } from "../../platform/matchDay";
import { currentLang, t } from "../../i18n";
import { desktopDownloadUrl, localTime, utcTime, zonedTime } from "../../platform/tournaments";
import { etaLines, type EtaLine } from "../../platform/matchDay";
import { onDesktop } from "../../platform/tournaments";
import type { PlayerInput, TournamentDetail } from "../../platform/tournamentTypes";
import { roundOf } from "../../platform/solo";
import { Faces, TeamMark } from "./parts";
import { roundWord } from "./history/Knockout";
import { AnnounceLine } from "./Announce";
import { AddPlayerForm, type AddResult } from "./AddPlayer";
import type { PlayerSearchFn } from "./PlayerFind";

export interface YourMatchProps {
  panel: MatchPanel;
  home?: boolean; // no game holds the keys: the acts are in the Tab order
  busy?: boolean;
  error?: string | null; // a failed act, in plain words (a failed join says so under the menu, as any connect)
  desktop?: boolean; // the desktop client: COPY ADDRESS too
  copied?: boolean;
  helping?: boolean; // CALL ORGANISER's sheet is open
  adding?: boolean; // ADD A PLAYER's sheet is open (the captain)
  onAdd?(): void; // ADD A PLAYER
  onAddPlayer?(input: PlayerInput): Promise<AddResult>;
  onFindPlayer?: PlayerSearchFn; // find a player by nickname (returning players)
  onCloseAdd?(): void;
  alert?: "ask" | "on" | null; // ALERT ME: the browser may notify (ask: not asked yet; on: allowed); null: no way
  onAlert?(): void;
  inline?: boolean; // in the Tournaments page's flow, not floating
  onFold?(): void; // floating on the home screen or a page: FOLD (to YourMatchChip)
  onGo(other: boolean): void; // GO TO MATCH / GO NOW / REJOIN (the active room), BACKUP ROOM / MAIN ROOM (the other)
  onWatch?(): void; // WATCH my own match (a spectator with no login); absent: no way
  onNotYet(): void;
  onCall(): void;
  onSendHelp(text: string, aboutMatch: boolean): Promise<string | null>; // null when sent, else the words
  onCloseHelp(): void;
  onCancelHelp(): void;
  onVote(on: boolean): void;
  onCopy(): void;
  onStandings(): void;
  onWatchFinal(): void;
}

const keepFocus = (e: MouseEvent<HTMLButtonElement>) => e.preventDefault();

// "1st", "2nd", "3rd"; in the other languages their own form ("3.", "3e")
export function ordinal(n: number): string {
  if (currentLang() !== "en") return t("tour.ym.ord", { n });
  const tens = n % 100;
  const suffix = tens >= 11 && tens <= 13 ? "th" : n % 10 === 1 ? "st" : n % 10 === 2 ? "nd" : n % 10 === 3 ? "rd" : "th";
  return n + suffix;
}

// the platform's match label in the page's words ("Round 2", "Final")
export function matchLabel(label: string): string {
  const round = /^Round (\d+)$/.exec(label);
  if (round) return t("tour.rr.round", { n: Number(round[1]) });
  if (label === "Final") return t("tour.stage.final");
  if (label === "Playoff" || label === "Tie-break") return t("tour.stage.playoff");
  return roundOf(label) !== null ? roundWord(label) : label;
}

// the connecting screen's line for a match: "Ladle 184  Round 2  vs Tidemark"
export function matchSub(p: MatchPanel): string {
  return t("tour.ym.sub", { event: p.event, label: matchLabel(p.label), team: p.opponentName });
}

// an estimate's line in words (`at` as the local time with its zone, and UTC)
export function etaSay(l: EtaLine): string {
  if (l.key === "tour.eta.at") {
    const at = Number(l.vars.at);
    return t("tour.eta.at", { time: localTime(at) + " (" + utcTime(at) + ")" });
  }
  return t(l.key as "tour.eta.waitLive", l.vars as { a: string; b: string; sa: number; sb: number; limit: number });
}

// the panel's estimate: what my next match waits for and about when it starts (scheduled, between)
export function panelEta(p: MatchPanel, nowMs = Date.now()): string | null {
  if ((p.kind !== "scheduled" && p.kind !== "between") || !p.match) return null;
  // the panel holds the match and the one it waits for: enough of the event for the lines
  const e = { stages: [{ matches: [p.match, ...(p.waitingOn ? [p.waitingOn] : [])] }] } as unknown as TournamentDetail;
  const lines = etaLines(e, p.match, nowMs);
  return lines.length ? lines.map(etaSay).join(" ") : null;
}

// "In the room: 4 of 6", which opens to the names there and the names not there yet
export function PresenceLine({ p, stop = 0, center = false }: { p: TeamPresence; stop?: number; center?: boolean }) {
  const names = (key: "tour.ym.presenceIn" | "tour.ym.presenceAway", list: string[]) =>
    list.length > 0 && (
      <p className="ym-presence-names">
        <span className="ym-presence-key">{t(key)}</span> {list.join(", ")}
      </p>
    );
  return (
    <details className={"ym-presence" + (center ? " is-center" : "")} data-tip={p.inRoom.join(", ")}>
      <summary tabIndex={stop}>{t("tour.ym.presence", { n: p.inRoom.length, total: p.total })}</summary>
      {names("tour.ym.presenceIn", p.inRoom)}
      {names("tour.ym.presenceAway", p.away)}
    </details>
  );
}

// a 1v1 event's sentence: the opponent, or the match that decides who it is; then how it ended
function soloSay(p: MatchPanel, solo: SoloPart): string {
  switch (p.kind) {
    case "ready":
    case "elsewhere":
      return p.active ? t("s1.ym.playIn", { name: p.opponentName, room: p.active.name }) : t("tour.ym.readyNoRoom");
    case "disconnected":
      return t("tour.ym.left");
    case "scheduled":
    case "between":
      if (!p.match) return t("s1.ym.waitUnknown");
      if (p.opponent) return p.at && typeof p.match.expectedAt !== "number" ? t("s1.ym.playAt", { name: p.opponentName, time: zonedTime(p.at) }) : t("s1.ym.play", { name: p.opponentName });
      return solo.winnerOf ? t("s1.ym.wait", solo.winnerOf) : t("s1.ym.waitUnknown");
    case "done":
      if (p.won) return t("s1.ym.won", { event: p.event });
      if (!solo.lost) return t("s1.ym.done");
      return solo.lost.final ? t("s1.ym.lostFinal", { event: p.event, name: solo.lost.by }) : t("s1.ym.lost", { name: solo.lost.by, round: matchLabel(solo.lost.label) });
  }
}

// the panel's sentence
export function panelSay(p: MatchPanel): string {
  if (p.solo) return soloSay(p, p.solo);
  // with the platform's estimate the schedule's time is not said (it is often past on match day): the estimate is
  const est = typeof p.match?.expectedAt === "number";
  switch (p.kind) {
    case "scheduled":
      return p.at && !est ? t("tour.ym.next", { team: p.opponentName, time: zonedTime(p.at) }) : t("tour.ym.nextNoTime", { team: p.opponentName });
    case "ready":
    case "elsewhere":
      return p.active ? t("tour.ym.ready", { room: p.active.name }) : t("tour.ym.readyNoRoom");
    case "disconnected":
      return t("tour.ym.left");
    case "between": {
      const place = p.place ? ordinal(p.place) : null;
      if (p.match) {
        const next = p.at && !est ? t("tour.ym.betweenAt", { team: p.opponentName, time: zonedTime(p.at) }) : t("tour.ym.betweenNext", { team: p.opponentName });
        return place ? next + " " + t("tour.ym.place", { place }) : next;
      }
      return place ? t("tour.ym.doneForNow", { place }) : t("tour.ym.doneForNowPlain");
    }
    case "done":
      if (p.won) return t("tour.ym.won", { event: p.event });
      return p.place ? t("tour.ym.finished", { place: ordinal(p.place) }) : t("tour.ym.finishedPlain");
  }
}

// the words that differ where the sides are players
const claimSay = (p: MatchPanel) => (p.solo ? t("s1.ym.account") : t("tour.ym.claimFirst"));
function voteSay(p: ReadyParts): string {
  const v = { team: p.opponentName, name: p.opponentName };
  if (p.solo) return p.myVote ? t("s1.ym.youWantBackup", v) : p.theirVote ? t("s1.ym.theyWantBackup", v) : t("s1.ym.backupSay");
  return p.myVote ? t("tour.ym.youWantBackup", v) : p.theirVote ? t("tour.ym.theyWantBackup", v) : t("tour.ym.backupSay");
}
// the 5 minute rule of a 1v1 event, while I wait for my opponent
const lateSay = (p: MatchPanel) => (p.solo && p.kind === "ready" && p.match?.state === "ready" && p.canJoin ? t("s1.ym.late", { name: p.opponentName }) : null);

export function YourMatch(props: YourMatchProps) {
  return (
    <Faces.Provider value={props.panel.solo?.faces ?? null}>
      <MatchCorner {...props} />
    </Faces.Provider>
  );
}

function MatchCorner(props: YourMatchProps) {
  const { panel: p, home = false, busy = false, error, desktop, copied, helping, inline = false, onFold } = props;
  const stop = home ? 0 : -1;
  const ready = p.kind === "ready" || p.kind === "elsewhere" || p.kind === "disconnected" ? p : null;
  const head = p.label ? p.event + "  " + matchLabel(p.label) : p.event;
  const sentence = panelSay(p);
  const eta = panelEta(p);
  // a desktop-only event in a browser: the client's download in place of the ways into the room
  const barred = p.desktopOnly && !desktop;
  const act = (id: string, label: string, onClick: () => void, cls = "", disabled = false) => (
    <button className={"duel-act" + cls} type="button" id={id} tabIndex={stop} disabled={disabled || busy} onMouseDown={home ? undefined : keepFocus} onClick={onClick}>
      {label}
    </button>
  );

  // WATCH: second to GO TO MATCH, not over another game (its two acts ask for an answer)
  const watchAct = ready && p.kind !== "elsewhere" && ready.active && props.onWatch ? act("ym-watch", t("tour.ym.watch"), props.onWatch) : null;

  if (helping) return <HelpSheet panel={p} home={home} inline={inline} onSend={props.onSendHelp} onClose={props.onCloseHelp} />;
  if (props.adding && props.onAddPlayer) return <AddSheet home={home} inline={inline} onAdd={props.onAddPlayer} search={props.onFindPlayer ?? null} onClose={() => props.onCloseAdd?.()} />;

  return (
    <section className={"duel ym" + (inline ? " is-inline" : "") + (onFold ? " has-fold" : "")} id="your-match" aria-label={t("tour.ym.label")} data-kind={p.kind}>
      <p className="duel-said" aria-live="polite">
        {sentence}
      </p>
      {onFold && (
        <button className="ym-fold" type="button" id="ym-fold" tabIndex={stop} aria-label={t("tour.ym.fold")} data-tip={t("tour.ym.fold")} onMouseDown={home ? undefined : keepFocus} onClick={onFold}>
          <i aria-hidden="true" />
        </button>
      )}
      {/* the words: the event and the match, the opponent, the sentence and its notes */}
      <div className="ym-info">
        <div className="duel-top" aria-hidden="true">
          <h2 className="duel-head ym-head">{head}</h2>
      </div>
      {p.announcement && <AnnounceLine a={p.announcement} />}
      {p.opponent && p.kind !== "done" && (
        <p className="ym-vs">
          <TeamMark team={p.opponent} size="s" />
          <span>{t("tour.ym.vs", { team: p.opponentName })}</span>
        </p>
      )}
      <p className={"duel-say" + (ready ? " is-ink" : "")} id="ym-say">
        {sentence}
      </p>
      {ready?.interrupted && <p className="duel-format ym-interrupted">{t("tour.match.interrupted", { a: ready.interrupted.mine, b: ready.interrupted.theirs })}</p>}
      {ready && ready.activeIs === "backup" && <p className="duel-format">{t("tour.ym.onBackup")}</p>}
      {ready?.presence && !p.solo && <PresenceLine p={ready.presence} stop={stop} />}
      {lateSay(p) && <p className="duel-foot">{lateSay(p)}</p>}
      {barred && p.kind !== "done" && <p className="duel-foot ym-desktop">{t("tour.desktop.panel")}</p>}
      {ready && !ready.canJoin && <p className="duel-foot">{claimSay(p)}</p>}
      {eta && <p className="duel-foot ym-eta">{eta}</p>}
      </div>
      {/* the acts: under the words, or at the right in the page's flow */}
      <div className="ym-side">
        {ready && ready.canJoin && barred && (
          <div className="duel-acts">
            <a className="duel-act is-solid" id="ym-download" href={desktopDownloadUrl()} target="_blank" rel="noopener" tabIndex={stop}>
              {t("tour.desktop.download")}
            </a>
            {watchAct}
          </div>
        )}
        {ready && !ready.canJoin && watchAct && <div className="duel-acts">{watchAct}</div>}
        {ready && ready.canJoin && !barred && (
          <div className="duel-acts">
            {p.kind === "elsewhere" && (
              <>
                {act("ym-go-now", t("tour.ym.goNow"), () => props.onGo(false), " is-solid", !ready.active)}
                {act("ym-not-yet", t("tour.ym.notYet"), props.onNotYet)}
              </>
            )}
            {p.kind === "disconnected" && act("ym-rejoin", t("tour.ym.rejoin"), () => props.onGo(false), " is-solid", !ready.active)}
            {p.kind === "ready" && act("ym-go", t("tour.ym.go"), () => props.onGo(false), " is-solid", !ready.active)}
            {watchAct}
            {p.kind !== "elsewhere" && ready.other && act("ym-other", ready.otherIs === "backup" ? t("tour.ym.backupRoom") : t("tour.ym.mainRoom"), () => props.onGo(true))}
          </div>
        )}
        {ready && desktop && ready.active?.address && (
          <div className="duel-acts ym-acts-quiet">
            <button className="ym-quiet" type="button" id="ym-copy" tabIndex={stop} data-done={copied ? "" : undefined} onMouseDown={home ? undefined : keepFocus} onClick={props.onCopy}>
              {copied ? t("tour.ym.copied") : t("tour.ym.copyAddress")}
            </button>
            <code className="ym-address">{"connect " + ready.active.address}</code>
          </div>
        )}
        {ready && ready.captain && p.kind !== "elsewhere" && ready.activeIs === "main" && ready.other && (
          <div className="ym-vote">
            <p className="duel-foot">
              {voteSay(ready)}
            </p>
            {act("ym-vote", ready.myVote ? t("tour.ym.takeBack") : t("tour.ym.useBackup"), () => props.onVote(!ready.myVote), ready.theirVote && !ready.myVote ? " is-lined-strong" : "")}
          </div>
        )}
        {(p.kind === "between" || (p.solo && (p.kind === "scheduled" || (p.kind === "done" && !p.finalOn)))) && <div className="duel-acts">{p.solo ? act("ym-bracket", t("s1.act.bracket"), props.onWatchFinal) : act("ym-standings", t("tour.ym.standings"), props.onStandings)}</div>}
        {(p.kind === "scheduled" || p.kind === "between") && p.match && props.alert === "ask" && props.onAlert && (
          <div className="duel-acts ym-acts-quiet">
            <button className="ym-quiet" type="button" id="ym-alert" tabIndex={stop} onMouseDown={home ? undefined : keepFocus} onClick={props.onAlert}>
              {t("tour.ym.alert")}
            </button>
          </div>
        )}
        {(p.kind === "scheduled" || p.kind === "between") && p.match && props.alert === "on" && <p className="duel-foot ym-alert-on">{t("tour.ym.alertOn")}</p>}
        {p.canAddPlayers && p.kind !== "elsewhere" && p.kind !== "done" && props.onAdd && (
          <div className="duel-acts ym-acts-quiet">
            <button className="ym-quiet" type="button" id="ym-add" tabIndex={stop} onMouseDown={home ? undefined : keepFocus} onClick={props.onAdd}>
              {t("tour.add.act")}
            </button>
          </div>
        )}
        {p.kind === "done" && p.final && p.finalOn && <div className="duel-acts">{act("ym-final", t("tour.ym.watchFinal"), props.onWatchFinal, " is-solid")}</div>}

        {error && (
          <p className="duel-foot ym-error" role="alert">
            {error}
          </p>
        )}
        {p.canHelp && p.kind !== "elsewhere" && !(p.solo && p.kind === "done" && !p.helpId) && (
          <div className="ym-help">
            {p.helpId ? (
              <>
                <span className="ym-told">{t("tour.ym.told")}</span>
                <button className="ym-quiet" type="button" id="ym-help-cancel" tabIndex={stop} onMouseDown={home ? undefined : keepFocus} onClick={props.onCancelHelp}>
                  {t("tour.ym.cancel")}
                </button>
              </>
            ) : (
              (ready || p.kind === "scheduled" || p.kind === "between") && (
                <button className="ym-quiet" type="button" id="ym-call" tabIndex={stop} onMouseDown={home ? undefined : keepFocus} onClick={props.onCall}>
                  {t("tour.ym.call")}
                </button>
              )
            )}
          </div>
        )}
      </div>
    </section>
  );
}

// the match ready (or left) on the home screen and over the pages: it takes the screen, as a lobby
// does (a corner card under a menu that kept QUICK PLAY first was too quiet for
// the one act of the day). The event and the match, the title, both teams face to face, the room;
// GO TO MATCH (REJOIN) solid with the focus, NOT NOW lined (folds to the chip, as Esc does). The
// backup room, a captain's vote and CALL ORGANISER wait behind PROBLEMS?, so the main act stands alone

// The take-over is a modal dialog: Tab and the arrows stay among its own controls (the page's key handler
// would move the focus through the home screen behind it), and nothing but Esc leaves it by key.
function holdKeys(e: ReactKeyboardEvent<HTMLElement>) {
  const field = (e.target as HTMLElement).matches("input, textarea, select");
  const along = e.key === "ArrowDown" || e.key === "ArrowRight";
  const against = e.key === "ArrowUp" || e.key === "ArrowLeft";
  if (e.key !== "Tab" && !((along || against) && !field)) return;
  e.stopPropagation();
  const list = [...e.currentTarget.querySelectorAll<HTMLElement>('button:not([disabled]), a[href], input:not([disabled]), textarea:not([disabled]), select:not([disabled]), summary, [tabindex]:not([tabindex="-1"])')].filter(
    (el) => el.getClientRects().length > 0
  );
  if (!list.length) return;
  e.preventDefault();
  const at = list.indexOf(document.activeElement as HTMLElement);
  const step = e.key === "Tab" ? (e.shiftKey ? -1 : 1) : along ? 1 : -1;
  list[(at + step + list.length) % list.length].focus();
}

export function MatchReady(props: YourMatchProps & { onNotNow(): void }) {
  return (
    <Faces.Provider value={props.panel.solo?.faces ?? null}>
      <MatchTake {...props} />
    </Faces.Provider>
  );
}

function MatchTake(props: YourMatchProps & { onNotNow(): void }) {
  const { panel: p, busy = false, error, desktop, copied } = props;
  const ready = p.kind === "ready" || p.kind === "disconnected" ? p : null;
  const go = useRef<HTMLButtonElement>(null);
  const [problems, setProblems] = useState(!!p.helpId); // an open request to the organiser stays in view
  // the dialog takes the focus: GO, else (the player cannot join here) the download or NOT NOW
  useEffect(() => {
    (go.current ?? document.querySelector<HTMLElement>("#ym-download, #ym-not-now"))?.focus({ preventScroll: true });
  }, [p.kind]);
  if (!ready) return null;
  // its sheets stand on the same dimmed screen (a sheet alone stood under the page's frame: no pointer reached it)
  const sheetOver = (sheet: ReactNode) => (
    <div className="ym-take is-sheet" role="dialog" aria-modal="true" data-kind={p.kind} onKeyDown={holdKeys}>
      {sheet}
    </div>
  );
  if (props.helping) return sheetOver(<HelpSheet panel={p} home inline={false} onSend={props.onSendHelp} onClose={props.onCloseHelp} />);
  if (props.adding && props.onAddPlayer) return sheetOver(<AddSheet home inline={false} onAdd={props.onAddPlayer} search={props.onFindPlayer ?? null} onClose={() => props.onCloseAdd?.()} />);
  const mine = ready.match ? (ready.side === "a" ? ready.match.a : ready.match.b) : null;
  const head = p.label ? p.event + "  " + matchLabel(p.label) : p.event;
  const left = p.kind === "disconnected";
  const vote = ready.captain && ready.activeIs === "main" && !!ready.other;
  const barred = p.desktopOnly && !desktop;
  const hasProblems = (!!ready.other && !barred) || vote || p.canHelp || (desktop && !!ready.active?.address) || (p.canAddPlayers && !!props.onAdd);
  return (
    <div
      className="ym-take"
      role="dialog"
      aria-modal="true"
      aria-labelledby="ym-take-title"
      aria-describedby="ym-take-say"
      data-kind={p.kind}
      onKeyDown={(e) => {
        if (e.key === "Escape") {
          e.preventDefault();
          e.stopPropagation();
          props.onNotNow();
        } else holdKeys(e);
      }}
    >
      <section className="ym-take-panel" id="your-match">
        <p className="ym-take-head">{head}</p>
        <h2 className="ym-take-title" id="ym-take-title">
          {left ? t("tour.ym.leftTitle") : t("tour.ym.readyTitle")}
        </h2>
        {p.announcement && <AnnounceLine a={p.announcement} />}
        <div className="ym-take-vs">
          <span className="ym-take-team is-mine">
            <TeamMark team={mine} size="l" />
            <span className="ym-take-name">{mine?.name ?? ""}</span>
          </span>
          <span className="ym-take-versus">{t("tour.ym.versus")}</span>
          <span className="ym-take-team">
            <span className="ym-take-name">{p.opponentName}</span>
            <TeamMark team={p.opponent} size="l" />
          </span>
        </div>
        <p className="ym-take-say" id="ym-take-say">
          {panelSay(p)}
        </p>
        {ready.interrupted && <p className="ym-take-note is-waiting">{t("tour.match.interrupted", { a: ready.interrupted.mine, b: ready.interrupted.theirs })}</p>}
        {ready.activeIs === "backup" && <p className="ym-take-note">{t("tour.ym.onBackup")}</p>}
        {!ready.canJoin && <p className="ym-take-note">{claimSay(p)}</p>}
        {barred && <p className="ym-take-note">{t("tour.desktop.panel")}</p>}
        {ready.presence && !p.solo && <PresenceLine p={ready.presence} center />}
        {lateSay(p) && <p className="ym-take-note">{lateSay(p)}</p>}
        <div className="ym-take-acts">
          {ready.canJoin && barred && (
            <a className="duel-act is-solid ym-take-go" id="ym-download" href={desktopDownloadUrl()} target="_blank" rel="noopener">
              {t("tour.desktop.download")}
            </a>
          )}
          {ready.canJoin && !barred && (
            <button ref={go} className="duel-act is-solid ym-take-go" type="button" id="ym-go" disabled={busy || !ready.active} onClick={() => props.onGo(false)}>
              {left ? t("tour.ym.rejoin") : t("tour.ym.go")}
            </button>
          )}
          {ready.active && props.onWatch && (
            <button className="duel-act ym-take-later" type="button" id="ym-watch" disabled={busy} onClick={props.onWatch}>
              {t("tour.ym.watch")}
            </button>
          )}
          <button className="duel-act ym-take-later" type="button" id="ym-not-now" onClick={props.onNotNow}>
            {t("tour.ym.notNow")}
          </button>
        </div>
        {error && (
          <p className="ym-take-note is-waiting" role="alert">
            {error}
          </p>
        )}
        {hasProblems && (
          <div className="ym-take-problems">
            <button className="ym-quiet" type="button" id="ym-problems" aria-expanded={problems} aria-controls="ym-problems-list" onClick={() => setProblems((x) => !x)}>
              {problems ? t("tour.ym.problemsClose") : t("tour.ym.problems")}
            </button>
            {problems && (
              <div className="ym-take-more" id="ym-problems-list">
                {ready.other && ready.canJoin && !barred && (
                  <button className="duel-act" type="button" id="ym-other" disabled={busy} onClick={() => props.onGo(true)}>
                    {ready.otherIs === "backup" ? t("tour.ym.backupRoom") : t("tour.ym.mainRoom")}
                  </button>
                )}
                {vote && (
                  <div className="ym-vote">
                    <p className="duel-foot">
                      {voteSay(ready)}
                    </p>
                    <button className={"duel-act" + (ready.theirVote && !ready.myVote ? " is-lined-strong" : "")} type="button" id="ym-vote" disabled={busy} onClick={() => props.onVote(!ready.myVote)}>
                      {ready.myVote ? t("tour.ym.takeBack") : t("tour.ym.useBackup")}
                    </button>
                  </div>
                )}
                {desktop && ready.active?.address && (
                  <div className="duel-acts ym-acts-quiet">
                    <button className="ym-quiet" type="button" id="ym-copy" data-done={copied ? "" : undefined} onClick={props.onCopy}>
                      {copied ? t("tour.ym.copied") : t("tour.ym.copyAddress")}
                    </button>
                    <code className="ym-address">{"connect " + ready.active.address}</code>
                  </div>
                )}
                {p.canAddPlayers && props.onAdd && (
                  <button className="ym-quiet" type="button" id="ym-add" onClick={props.onAdd}>
                    {t("tour.add.act")}
                  </button>
                )}
                {p.canHelp &&
                  (p.helpId ? (
                    <p className="ym-take-told">
                      <span className="ym-told">{t("tour.ym.told")}</span>
                      <button className="ym-quiet" type="button" id="ym-help-cancel" onClick={props.onCancelHelp}>
                        {t("tour.ym.cancel")}
                      </button>
                    </p>
                  ) : (
                    <button className="ym-quiet" type="button" id="ym-call" onClick={props.onCall}>
                      {t("tour.ym.call")}
                    </button>
                  ))}
              </div>
            )}
          </div>
        )}
      </section>
    </div>
  );
}

// the panel folded: one line in its corner, the state in a word and the opponent's mark; GO TO MATCH
// while the room is ready (and the player may join); pressing the word opens the panel again
export function chipWord(p: MatchPanel): string {
  switch (p.kind) {
    case "ready":
    case "elsewhere":
      return t("tour.ym.chip.ready");
    case "disconnected":
      return t("tour.ym.chip.left");
    case "scheduled":
    case "between":
      return p.match ? t("tour.ym.chip.next") : t("tour.ym.chip.wait");
    case "done":
      return t("tour.ym.chip.done");
  }
}

export function YourMatchChip({ panel: p, home = false, busy = false, onUnfold, onGo }: { panel: MatchPanel; home?: boolean; busy?: boolean; onUnfold(): void; onGo(): void }) {
  const stop = home ? 0 : -1;
  const go = p.kind === "ready" && p.canJoin && !!p.active && !(p.desktopOnly && !onDesktop());
  return (
    <Faces.Provider value={p.solo?.faces ?? null}>
    <section className="ym-chip" id="your-match-chip" aria-label={t("tour.ym.label")} data-kind={p.kind}>
      <button className="ym-chip-open" type="button" id="ym-unfold" tabIndex={stop} aria-expanded={false} data-tip={t("tour.ym.unfold")} onMouseDown={home ? undefined : keepFocus} onClick={onUnfold}>
        <span className="ym-chip-word">{chipWord(p)}</span>
        {p.opponent && p.kind !== "done" && <TeamMark team={p.opponent} size="s" />}
        <i className="ym-chip-chev" aria-hidden="true" />
      </button>
      {go && (
        <button className="duel-act is-solid ym-chip-go" type="button" id="ym-chip-go" tabIndex={stop} disabled={busy} onMouseDown={home ? undefined : keepFocus} onClick={onGo}>
          {t("tour.ym.go")}
        </button>
      )}
    </section>
    </Faces.Provider>
  );
}

// ADD A PLAYER in the panel's frame: the form, then the new player's link to copy; CLOSE
function AddSheet({ home, inline, onAdd, search, onClose }: { home: boolean; inline: boolean; onAdd(input: PlayerInput): Promise<AddResult>; search: PlayerSearchFn | null; onClose(): void }) {
  return (
    <section
      className={"duel ym ym-sheet" + (inline ? " is-inline" : "")}
      id="your-match"
      aria-label={t("tour.add.title")}
      data-kind="add"
      data-home={home ? "" : undefined}
      onKeyDown={(e) => {
        if (e.key === "Escape") {
          e.preventDefault();
          e.stopPropagation();
          onClose();
        }
      }}
    >
      <div className="duel-top">
        <h2 className="duel-head">{t("tour.add.title")}</h2>
      </div>
      <AddPlayerForm
        onAdd={onAdd}
        search={search}
        idPrefix="ym-add"
        compact
        close={
          <button className="duel-act" type="button" id="ym-add-close" onClick={onClose}>
            {t("tour.ym.help.close")}
          </button>
        }
      />
    </section>
  );
}

// CALL ORGANISER: what is wrong, and whether it is about the match; SEND, CLOSE
function HelpSheet({ panel: p, home, inline, onSend, onClose }: { panel: MatchPanel; home: boolean; inline: boolean; onSend: YourMatchProps["onSendHelp"]; onClose(): void }) {
  const [text, setText] = useState("");
  const [about, setAbout] = useState(!!p.match);
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const box = useRef<HTMLTextAreaElement>(null);
  useEffect(() => {
    box.current?.focus({ preventScroll: true });
  }, []);
  const submit = async (e: FormEvent) => {
    e.preventDefault();
    if (busy) return;
    setBusy(true);
    setError(null);
    const why = await onSend(text.trim(), about);
    setBusy(false);
    if (why) setError(why);
  };
  return (
    <section className={"duel ym ym-sheet" + (inline ? " is-inline" : "")} id="your-match" aria-label={t("tour.ym.help.title")} data-kind="help" data-home={home ? "" : undefined}>
      <div className="duel-top">
        <h2 className="duel-head">{t("tour.ym.help.title")}</h2>
      </div>
      <form
        onSubmit={submit}
        onKeyDown={(e) => {
          if (e.key === "Escape") {
            e.preventDefault();
            e.stopPropagation();
            onClose();
          }
        }}
      >
        <p className="duel-foot">{t("tour.ym.help.say")}</p>
        <label className="ym-field">
          <span className="vh">{t("tour.ym.help.label")}</span>
          <textarea ref={box} id="ym-help-text" rows={3} maxLength={500} value={text} placeholder={t("tour.ym.help.placeholder")} onChange={(e) => setText(e.target.value)} />
        </label>
        {p.match && p.opponentName && (
          <label className="ym-check">
            <input type="checkbox" checked={about} onChange={(e) => setAbout(e.target.checked)} />
            <span>{(p.solo ? t("s1.ym.about", { name: p.opponentName }) : t("tour.ym.help.about", { team: p.opponentName }))}</span>
          </label>
        )}
        {error && (
          <p className="duel-foot ym-error" role="alert">
            {error}
          </p>
        )}
        <div className="duel-acts">
          <button className="duel-act is-solid" type="submit" id="ym-help-send" disabled={busy || (!text.trim() && !about)}>
            {t("tour.ym.help.send")}
          </button>
          <button className="duel-act" type="button" id="ym-help-close" onClick={onClose}>
            {t("tour.ym.help.close")}
          </button>
        </div>
      </form>
    </section>
  );
}
