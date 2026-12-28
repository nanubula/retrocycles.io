// The parts of a 1v1 event, whose players sign up alone and play alone: the facts, the player list (the
// places, the line after the last one, the subs), the sign-up sheet (an account first; the way back after a sign-in
// is this sheet), YOUR PLACE, and the bracket with its forecast. The Fort4all parts (Signups.tsx) stay as they are:
// what is the same (a rank, the place's number) is taken from there.
import { useEffect, useRef, useState, type FormEvent, type ReactNode } from "react";
import type { DiscordMessagesState, Match, Rating, Signup, TournamentDetail } from "../../platform/tournamentTypes";
import { localDate, localTime, tourErrorOf, zonedSpan, zonedTime, type TourSource } from "../../platform/tournaments";
import { bracketTree, byRank, isSoloEvent, nextPlace, playerGroups, soloEnd, subNumberOf, type Tree } from "../../platform/solo";
import { Icon } from "../Icons";
import { BrandMark } from "../profile/brands";
import { PlayerFace } from "./parts";
import { RatingTag } from "./Signups";
import { SheetShell, errorWords, type Player } from "./Sheets";
import { SoloBracket } from "./SoloBracket";
import { num, t } from "../../i18n";

const mineOf = (e: TournamentDetail): Signup | null => (e.me?.signupId ? e.signups?.find((s) => s.id === e.me!.signupId) ?? null : null);
const drawnNow = (e: TournamentDetail) => !!e.bracket?.drawn || e.stages.length > 0;

function Rank({ r }: { r: Rating | null }) {
  return r ? <RatingTag r={r} /> : <span className="f4-rating is-none">{t("s1.rank.none")}</span>;
}

// ---- where I stand -------------------------------------------------------------------------------

// the hero's line: my place, or what a sign-up gets now
export function soloStatus(e: TournamentDetail): string | null {
  const mine = mineOf(e);
  const sub = mine && mine.status !== "in" ? subNumberOf(mine, playerGroups(e).subs) : null;
  if (e.state === "cancelled") return t("tour.me.cancelled");
  if (e.state === "finished") return null;
  if (drawnNow(e)) {
    if (!e.me?.teamId) return mine ? (mine.checkedIn ? t("s1.panel.noPlace") : t("s1.me.missed")) : e.state === "live" ? null : t("s1.me.drawn");
    return e.state === "live" ? null : t("s1.me.drawnIn");
  }
  if (mine)
    switch (e.state) {
      case "check_in":
        if (mine.checkedIn) return sub ? t("s1.me.checkedInSub", { n: sub }) : t("s1.me.checkedIn");
        return sub ? t("s1.me.checkInSub", { n: sub }) : t("s1.me.checkIn");
      case "ready":
        return mine.checkedIn ? t("s1.me.drawSoon") : t("s1.me.missed");
      default:
        return sub ? t("s1.me.sub", { n: sub }) : t("s1.me.in", { n: mine.position, max: e.maxTeams });
    }
  if (e.state === "registration" || e.state === "check_in") {
    const next = nextPlace(e);
    return next.sub ? t("s1.me.full", { max: e.maxTeams }) : t("s1.me.left", { n: next.left });
  }
  return e.state === "ready" ? t("s1.me.drawSoon") : t("f4a.me.closed");
}

// ---- the overview ----------------------------------------------------------------------------------

// the best seeds of now; no ranks yet (or an older platform): the first who signed up
export function SoloTop({ e }: { e: TournamentDetail }) {
  const playing = playerGroups(e).playing;
  const seeded = byRank(playing.filter((s) => s.seed != null));
  const top = (seeded.length ? seeded : playing).slice(0, 8);
  if (!top.length) return null;
  return (
    <ol className="s1-top">
      {top.map((s) => (
        <li key={s.id}>
          <span className="s1-top-seed">{num(seeded.length ? s.seed! : s.position)}</span>
          <PlayerFace name={s.name} url={s.avatarUrl} />
          <span className="s1-top-who">
            <span className="s1-top-name">{s.name}</span>
            <Rank r={s.rating} />
          </span>
        </li>
      ))}
    </ol>
  );
}

export function SoloOverview({ e, panel, onPlayers }: { e: TournamentDetail; panel: ReactNode; onPlayers(): void }) {
  const f = e.format;
  const count = e.signupCount ?? e.signups?.length ?? 0;
  return (
    <div className="tn-overview">
      <div className="tn-ov-main">
        <section className="tn-sec">
          <h3 className="tn-h">{t("hist.ev.facts")}</h3>
          <dl className="tn-facts s1-facts">
            <div>
              <dt>{t("tour.ov.start")}</dt>
              <dd>
                {localDate(e.startsAt)} {localTime(e.startsAt)}
              </dd>
            </div>
            <div>
              <dt>{t("tour.ov.checkIn")}</dt>
              <dd>{t("tour.ov.checkInValue", zonedSpan(e.checkInOpensAt, e.checkInClosesAt))}</dd>
            </div>
            <div>
              <dt>{t("s1.fact.format")}</dt>
              <dd>{!f || f.kind === "single_elimination" ? t("s1.fact.single") : e.formatLine}</dd>
            </div>
            <div>
              <dt>{t("s1.fact.match")}</dt>
              <dd>{f ? t("s1.fact.matchValue", { n: f.games, limit: f.limit }) : e.formatLine}</dd>
            </div>
            <div>
              <dt>{t("s1.fact.places")}</dt>
              <dd>{t("s1.fact.placesValue", { n: e.maxTeams })}</dd>
            </div>
            {e.clients !== "desktop" && (
              <div>
                <dt>{t("s1.fact.where")}</dt>
                <dd>{t("s1.fact.whereValue")}</dd>
              </div>
            )}
          </dl>
        </section>
        <section className="tn-sec">
          <h3 className="tn-h">
            {t("f4a.cell.players")}
            <span className="tn-h-count">{t("f4a.list.count", { n: count })}</span>
          </h3>
          <SoloTop e={e} />
          <button type="button" className="tn-text-btn" onClick={onPlayers}>
            {t("f4a.act.viewPlayers")}
            <Icon name="arrow-right" className="tn-text-icon" />
          </button>
        </section>
        {e.state !== "finished" && e.state !== "cancelled" && (
          <section className="tn-sec">
            <h3 className="tn-h">{t("s1.how.title")}</h3>
            <ol className="s1-how">
              <li>{t("s1.how.signUp", { n: e.maxTeams })}</li>
              <li>{t("s1.how.checkIn")}</li>
              <li>{t("s1.how.draw")}</li>
              <li>{t("s1.how.match")}</li>
              <li>{t("s1.how.late")}</li>
            </ol>
          </section>
        )}
      </div>
      {panel}
    </div>
  );
}

// ---- the PLAYERS tab -------------------------------------------------------------------------------

const FIND_FROM = 16; // a shorter list needs no search

export function SoloPlayers({ e }: { e: TournamentDetail }) {
  const [order, setOrder] = useState<"signup" | "rank">("signup");
  const [query, setQuery] = useState("");
  const all = e.signups ?? [];
  const { playing, subs, out } = playerGroups(e);
  const drawn = drawnNow(e);
  const checking = e.state === "check_in" || e.state === "ready" || e.cut?.basis === "checked_in";
  const q = query.trim().toLowerCase();
  const keep = (list: Signup[]) => (q ? list.filter((s) => s.name.toLowerCase().includes(q)) : list);
  const mine = e.me?.signupId ?? null;
  if (!all.length)
    return (
      <section className="tn-sec">
        <h3 className="tn-h">{t("f4a.cell.players")}</h3>
        <p className="tn-say">{t("s1.list.empty")}</p>
      </section>
    );
  const row = (s: Signup) => {
    const sub = s.status !== "in" ? subNumberOf(s, subs) : null;
    return (
      <li key={s.id} className={"s1-row" + (s.id === mine ? " is-me" : "") + (s.status === "in" ? "" : " is-sub")}>
        <span className="s1-pos">{sub ? t("s1.subN", { n: sub }) : num(s.position)}</span>
        <span className="s1-who">
          <PlayerFace name={s.name} url={s.avatarUrl} size="s" />
          <span className="s1-name">{s.name}</span>
          {s.id === mine && <span className="f4-you">{t("f4a.you")}</span>}
        </span>
        <Rank r={s.rating} />
        <span className="s1-seed">{s.seed != null && s.status === "in" ? t("s1.seedN", { n: s.seed }) : ""}</span>
        {checking && (
          <span className={"f4-ci" + (s.checkedIn ? " is-ok" : "")}>
            {s.checkedIn && <Icon name="check" className="tn-flag-icon" />}
            {s.checkedIn ? t("f4a.checkedIn") : t("f4a.notCheckedIn")}
          </span>
        )}
      </li>
    );
  };
  const inRows = keep(order === "rank" ? byRank(playing) : playing);
  const subRows = keep(subs);
  const outRows = keep(out);
  return (
    <section className={"tn-sec s1-players" + (checking ? " has-ci" : "")}>
      <h3 className="tn-h">
        {t("f4a.cell.players")}
        <span className="tn-h-count">{t("f4a.list.count", { n: all.length })}</span>
      </h3>
      <div className="s1-tools">
        <div className="tn-seg s1-order" role="group" aria-label={t("s1.list.order")}>
          {(["signup", "rank"] as const).map((k) => (
            <button key={k} type="button" aria-pressed={order === k} className={"tn-seg-opt" + (order === k ? " is-on" : "")} onClick={() => setOrder(k)}>
              {t(k === "rank" ? "s1.list.byRank" : "s1.list.bySignup")}
            </button>
          ))}
        </div>
        {all.length > FIND_FROM && (
          <label className="hs-find s1-find">
            <span className="vh">{t("s1.list.find")}</span>
            <svg className="hs-find-icon" viewBox="0 0 24 24" aria-hidden="true">
              <path d="M10.5 4a6.5 6.5 0 1 1 0 13 6.5 6.5 0 0 1 0-13zM15.5 15.5L21 21" />
            </svg>
            <input type="search" value={query} placeholder={t("s1.list.find")} onChange={(x) => setQuery(x.target.value)} enterKeyHint="search" />
          </label>
        )}
        {!drawn && playing.some((s) => s.seed != null) && <p className="tn-hint">{t("s1.list.seedsNow")}</p>}
      </div>
      <div className="s1-list">
        <div className="s1-row is-head" aria-hidden="true">
          <span className="s1-pos" />
          <span>{t("s1.col.player")}</span>
          <span>{t("s1.col.rank")}</span>
          <span>{t("s1.col.seed")}</span>
          {checking && <span className="s1-ci-head">{t("s1.col.checkIn")}</span>}
        </div>
        <ol className="s1-rows">{inRows.map(row)}</ol>
        {subRows.length > 0 && (
          <>
            {/* the line after the last place */}
            <p className="f4-cut s1-cut" role="separator">
              <span className="f4-cut-key">{t("s1.cut.line", { n: e.maxTeams })}</span>
              <span className="f4-cut-say">{drawn ? t("s1.cut.drawn") : t("s1.cut.say")}</span>
            </p>
            <ol className="s1-rows">{subRows.map(row)}</ol>
          </>
        )}
        {outRows.length > 0 && (
          <div className="s1-out">
            <h4 className="f4-group-h">{t("f4a.group.out")}</h4>
            <p className="tn-hint">{t("f4a.group.outSay")}</p>
            <ol className="s1-rows">{outRows.map(row)}</ol>
          </div>
        )}
        {q && !inRows.length && !subRows.length && !outRows.length && <p className="tn-say s1-none">{t("s1.list.noneFound")}</p>}
      </div>
    </section>
  );
}

// ---- the BRACKET tab -------------------------------------------------------------------------------

export function SoloBracketTab({ e, tree: given, replays, onMatch }: { e: TournamentDetail; tree?: Tree; replays?: ReadonlySet<string>; onMatch?(m: Match): void }) {
  const tree = given ?? bracketTree(e);
  const b = e.bracket ?? null;
  return (
    <section className="tn-sec">
      <h3 className="tn-h">
        {t("s1.br.title")}
        {tree?.forecast && <span className="tn-chip s1-forecast">{t("s1.br.forecast")}</span>}
      </h3>
      {tree?.forecast && b && (
        <div className="s1-br-intro">
          <p className="tn-say">{t("s1.br.forecastSay")}</p>
          <dl className="s1-br-facts">
            {([["s1.br.size", b.size], ["s1.br.seeds", b.seeds], ["s1.br.byes", b.byes]] as const).map(([k, n]) => (
              <div key={k}>
                <dt>{t(k)}</dt>
                <dd>{num(n)}</dd>
              </div>
            ))}
          </dl>
        </div>
      )}
      {tree ? (
        <SoloBracket tree={tree} mine={(tree.forecast ? e.me?.signupId : e.me?.teamId) ?? null} champion={e.champion?.id ?? null} replays={replays} onMatch={onMatch} />
      ) : (
        <p className="tn-say">{t("s1.br.none")}</p>
      )}
    </section>
  );
}

// ---- YOUR PLACE ------------------------------------------------------------------------------------

// the Discord bot's messages about the check-in: nothing to see without a Discord login or a bot
// on or off, in the panel and in the sign-up form
function MessagesSwitch({ on, busy, say, onPick }: { on: boolean; busy?: boolean; say: string; onPick(on: boolean): void }) {
  return (
    <fieldset className="tn-field s1-dm" disabled={busy}>
      <legend className="tn-field-key">{t("s1.dm.title")}</legend>
      <div className="tn-seg">
        {([true, false] as const).map((x) => (
          <button key={String(x)} type="button" aria-pressed={on === x} className={"tn-seg-opt" + (on === x ? " is-on" : "")} onClick={() => onPick(x)}>
            {t(x ? "s1.dm.on" : "s1.dm.off")}
          </button>
        ))}
      </div>
      <p className="tn-hint" role="status">
        {say}
      </p>
    </fieldset>
  );
}

function DiscordMessages({ source }: { source: TourSource }) {
  const [now, setNow] = useState<DiscordMessagesState | null>(null);
  const [busy, setBusy] = useState(false);
  const [failed, setFailed] = useState(false);
  useEffect(() => {
    let gone = false;
    source.discordMessages().then((s) => !gone && setNow(s), () => {});
    return () => {
      gone = true;
    };
  }, [source]);
  if (!now?.available) return null;
  const pick = (on: boolean) => {
    if (now.chosen && on === now.wanted && !now.refused) return;
    setBusy(true);
    setFailed(false);
    source
      .setDiscordMessages(on)
      .then(setNow, () => setFailed(true))
      .finally(() => setBusy(false));
  };
  // signed up before the form had the switch: asked once, the bot writes to nobody who did not say yes
  if (!now.chosen)
    return (
      <fieldset className="tn-field s1-dm s1-dm-ask" disabled={busy}>
        <legend className="tn-panel-name">{t("s1.dm.ask")}</legend>
        <div className="s1-dm-acts">
          <button type="button" className="tn-btn is-solid" onClick={() => pick(true)}>
            {t("s1.dm.yes")}
          </button>
          <button type="button" className="tn-btn is-line" onClick={() => pick(false)}>
            {t("s1.dm.no")}
          </button>
        </div>
        <p className="tn-hint" role="status">
          {t(failed ? "s1.dm.failed" : "s1.dm.askSay")}
        </p>
      </fieldset>
    );
  return <MessagesSwitch on={now.wanted} busy={busy} onPick={pick} say={t(failed ? "s1.dm.failed" : now.refused ? "s1.dm.refused" : now.wanted ? "s1.dm.onSay" : "s1.dm.offSay")} />;
}

interface SoloPanelProps {
  e: TournamentDetail;
  busy: string | null;
  error: ReactNode;
  onWithdraw(): void;
  source: TourSource;
}

export function SoloPanel({ e, busy, error, onWithdraw, source }: SoloPanelProps) {
  const [leaving, setLeaving] = useState(false);
  const mine = mineOf(e);
  const drawn = drawnNow(e);
  let body: ReactNode;
  if (mine) {
    const sub = mine.status !== "in" ? subNumberOf(mine, playerGroups(e).subs) : null;
    const end = e.me?.teamId ? soloEnd(e, e.me.teamId) : null;
    const missed = !mine.checkedIn && (e.cut?.basis === "checked_in" || drawn);
    const title = end?.won
      ? t("s1.panel.won")
      : end?.out
        ? t("s1.panel.out")
        : missed
          ? t("f4a.notCheckedIn")
          : drawn && e.me?.teamId
            ? t("s1.panel.drawn")
            : sub
              ? t("s1.subN", { n: sub })
              : t("s1.panel.in");
    // the hero says my state; the panel what it means where the hero does not
    const say = sub && !drawn && !missed ? t("s1.cut.say") : null;
    const open = !drawn && e.state !== "finished" && e.state !== "cancelled" && e.state !== "live";
    body = (
      <>
        <div className="s1-place">
          <PlayerFace name={mine.name} url={mine.avatarUrl} size="l" />
          <div className="f4-place-say">
            <p className="tn-panel-name">{title}</p>
            <p className="tn-row-sub">{mine.name}</p>
          </div>
        </div>
        {say && <p className="tn-say">{say}</p>}
        <dl className="f4-place-facts">
          {!sub && !missed && (
            <div>
              <dt>{t("s1.panel.place")}</dt>
              <dd>{t("tour.ov.teamsOf", { n: mine.position, max: e.maxTeams })}</dd>
            </div>
          )}
          <div>
            <dt>{t("s1.col.rank")}</dt>
            <dd>
              <Rank r={mine.rating} />
            </dd>
          </div>
          {mine.seed != null && !sub && (
            <div>
              <dt>{t("s1.col.seed")}</dt>
              <dd>{num(mine.seed)}</dd>
            </div>
          )}
        </dl>
        {!mine.rating && open && <p className="tn-hint">{t("s1.panel.noRank")}</p>}
        {open && e.state === "registration" && <p className="tn-hint">{t("tour.panel.checkInOpens", { time: localDate(e.checkInOpensAt, false) + " " + zonedTime(e.checkInOpensAt) })}</p>}
        {open && <DiscordMessages source={source} />}
        {open && (
          <div className={"tn-panel-acts" + (leaving ? " f4-leaving" : "")} role={leaving ? "alertdialog" : undefined} aria-labelledby={leaving ? "f4-leave-h" : undefined}>
            {leaving ? (
              <>
                <p className="f4-leave-h" id="f4-leave-h">
                  {t("f4a.withdraw.ask", { n: mine.position })}
                </p>
                <button type="button" className="tn-btn is-solid is-danger" disabled={busy === "withdraw"} autoFocus onClick={onWithdraw}>
                  {busy === "withdraw" ? t("tour.act.wait") : t("f4a.withdraw.yes")}
                </button>
                <button type="button" className="tn-btn is-line" onClick={() => setLeaving(false)}>
                  {t("f4a.withdraw.stay")}
                </button>
              </>
            ) : (
              <button type="button" className="tn-text-btn is-small f4-withdraw" onClick={() => setLeaving(true)}>
                {t("f4a.withdraw.act")}
              </button>
            )}
          </div>
        )}
      </>
    );
  } else if (!drawn && (e.state === "registration" || e.state === "check_in")) {
    const next = nextPlace(e);
    body = (
      <>
        <p className="tn-panel-name">{next.sub ? t("tour.panel.full") : t("tour.panel.places", { n: next.left })}</p>
        <p className="tn-say">{next.sub ? t("s1.panel.subSay", { max: e.maxTeams, n: next.sub }) : t("s1.panel.openSay")}</p>
        {next.sub && <p className="tn-say">{t("s1.cut.say")}</p>}
      </>
    );
  } else body = <p className="tn-say">{e.state === "live" ? t("s1.panel.liveSay") : e.state === "finished" ? t("tour.panel.finishedSay") : e.state === "cancelled" ? t("tour.me.cancelled") : drawn ? t("s1.me.drawn") : t("s1.panel.closedSay")}</p>;
  return (
    <aside className="tn-panel" aria-labelledby="tn-panel-h">
      <h3 className="tn-h2" id="tn-panel-h">
        {t("tour.panel.title")}
      </h3>
      {body}
      {error}
    </aside>
  );
}

// ---- the sign-up sheet -------------------------------------------------------------------------------

export function SoloSignUpSheet({ e, player, source, onClose, onDone }: { e: TournamentDetail; player: Player; source: TourSource; onClose(): void; onDone(): void }) {
  const [error, setError] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);
  const send = useRef<HTMLButtonElement>(null);
  // not typed: the nickname on tronstats.gg (the platform finds it by the login), else the one I play under here
  const name = e.me?.signupName ?? player.name;
  const signIn = player.guest && (e.accountsOnly === true || error === "account_required");
  // the form's one button, also when the sign-in is done and the form takes its place
  useEffect(() => {
    if (signIn) return;
    setError((x) => (x === "account_required" ? null : x));
    const timer = window.setTimeout(() => send.current?.focus({ preventScroll: true }), 60);
    return () => window.clearTimeout(timer);
  }, [signIn]);
  // the bot's messages: on unless I turned them off before; null: no Discord login, nothing to choose
  const [dm, setDm] = useState<boolean | null>(null);
  useEffect(() => {
    if (signIn) return;
    let gone = false;
    source.discordMessages().then((s) => !gone && s.available && setDm(!s.chosen || s.wanted), () => {});
    return () => {
      gone = true;
    };
  }, [signIn, source]);
  const next = nextPlace(e);
  const submit = async (ev: FormEvent) => {
    ev.preventDefault();
    if (busy) return;
    setError(null);
    setBusy(true);
    try {
      await source.signUp(e.slug, { name: name.trim() });
      // signed up in any case: when this fails, the panel asks again
      if (dm !== null) await source.setDiscordMessages(dm).catch(() => {});
      onDone();
      onClose();
    } catch (err) {
      setError(tourErrorOf(err));
    } finally {
      setBusy(false);
    }
  };
  const place = (
    <div className="f4-sheet-place">
      <span className="f4-sheet-pos s1-sheet-pos">{next.sub ? t("s1.subN", { n: next.sub }) : num(next.position)}</span>
      <p className="tn-say">
        {next.sub ? t("s1.sheet.sub", { max: e.maxTeams, n: next.sub }) : t("s1.sheet.place", { n: next.position, max: e.maxTeams })}
        {next.sub ? " " + t("s1.cut.say") : ""}
      </p>
    </div>
  );
  if (signIn) {
    const providers = [...(player.providers ?? [])].sort((a, b) => Number(b.id === "discord") - Number(a.id === "discord"));
    const lead = providers[0]?.id === "discord" ? providers[0] : null;
    return (
      <SheetShell title={t("f4a.sheet.title")} onClose={onClose}>
        <div className="tn-form s1-signin">
          {place}
          <div>
            <p className="s1-signin-h">{t("s1.sheet.account")}</p>
            <p className="tn-say">{t("s1.sheet.accountSay")}</p>
          </div>
          {lead && (
            <div className="s1-signin-lead">
              <button type="button" className="tn-btn is-solid is-wide" autoFocus onClick={() => player.onSignInWith?.(lead.id)}>
                {t("s1.sheet.signInWith", { name: lead.name })}
              </button>
              <p className="tn-hint">{t("s1.sheet.discordSay")}</p>
            </div>
          )}
          <div className="s1-signin-more">
            {lead && <p className="tn-say">{t("s1.sheet.haveAccount")}</p>}
            {providers.filter((p) => p !== lead).map((p) => (
              <button key={p.id} type="button" className="tn-btn is-line is-wide" onClick={() => player.onSignInWith?.(p.id)}>
                <BrandMark id={p.id} />
                {t("s1.sheet.signInWith", { name: p.name })}
              </button>
            ))}
            <button type="button" className="tn-btn is-line is-wide" onClick={() => player.onSignInWith?.(null)}>
              {t("s1.sheet.other")}
            </button>
            <p className="tn-hint">{t("s1.sheet.forums")}</p>
          </div>
        </div>
      </SheetShell>
    );
  }
  return (
    <SheetShell
      title={t("f4a.sheet.title")}
      onClose={onClose}
      foot={
        <>
          {error && (
            <p className="tn-err" role="alert">
              {errorWords(error)}
            </p>
          )}
          <button ref={send} type="submit" form="s1-signup" className="tn-btn is-solid is-wide" disabled={busy}>
            {busy ? t("tour.act.wait") : next.sub ? t("s1.act.signUpSub", { n: next.sub }) : t("f4a.act.signUp")}
          </button>
        </>
      }
    >
      <form id="s1-signup" className="tn-form" onSubmit={submit} noValidate>
        {place}
        {e.state === "check_in" && <p className="tn-say">{t("s1.sheet.late")}</p>}
        <div className="tn-field">
          <span className="tn-field-key">{t("f4a.sheet.name")}</span>
          <p className="s1-sheet-name">{name}</p>
          <p className="tn-hint">{t(e.me?.signupName ? "s1.sheet.nameTronstats" : "s1.sheet.nameHere")}</p>
        </div>
        {dm !== null && <MessagesSwitch on={dm} busy={busy} onPick={setDm} say={t(dm ? "s1.dm.formOn" : "s1.dm.offSay")} />}
      </form>
    </SheetShell>
  );
}

// the act on a 1v1 event's card: what a visitor can do there now
export function soloOpen(e: Parameters<typeof isSoloEvent>[0] & { state: string }): boolean {
  return isSoloEvent(e) && (e!.state === "registration" || e!.state === "check_in");
}
