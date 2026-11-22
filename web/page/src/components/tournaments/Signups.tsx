// Fort4all: the parts of an event whose players sign up alone. The team blocks (the sign-ups as whole
// teams of six: full blocks play, the open block shows how many more make one more team), the PLAYERS tab (the
// list in sign-up order, cut into those blocks, the reserve under the line), a rating as tronstats writes it,
// THAT'S ME for a name the organizer put on the list, the sign-up sheet, and the YOUR PLACE panel.
import { useEffect, useRef, useState, type FormEvent, type ReactNode } from "react";
import type { Rating, Signup, TournamentDetail } from "../../platform/tournamentTypes";
import { localDate, tourErrorOf, zonedTime, type TourSource } from "../../platform/tournaments";
import { moreForNextTeam, notCounted, pickOf, ratingWords, signupGroups, tierOf } from "../../platform/draft";
import { Icon } from "../Icons";
import { TeamMark } from "./parts";
import { SheetShell, errorWords, type Player } from "./Sheets";
import { num, t } from "../../i18n";

// ---- a rating ----------------------------------------------------------------------------------

// the tronstats Fortress rank: a square in the tier's color, the rank and division, the points (RP); the
// organizer's own number says so
export function RatingTag({ r, compact = false }: { r: Rating | null | undefined; compact?: boolean }) {
  const w = ratingWords(r);
  if (!w) return <span className="f4-rating is-none">{t("f4a.rating.none")}</span>;
  const tier = tierOf(r);
  return (
    <span className={"f4-rating is-" + tier + (compact ? " is-compact" : "")} title={r?.byOrganizer ? t("f4a.rating.byOrganizer") : undefined}>
      <span className="f4-tier" aria-hidden="true" />
      <span className="f4-rank">
        {w.rank}
        {w.division ? " " + w.division : ""}
      </span>
      {w.lp !== null && (
        <span className="f4-lp">
          {num(w.lp)}
          <span className="f4-lp-unit"> {t("f4a.rating.rp")}</span>
        </span>
      )}
      {r?.provisional && !compact && <span className="f4-prov">{t("f4a.rating.provisional")}</span>}
      {r?.byOrganizer && <span className="vh">{t("f4a.rating.byOrganizer")}</span>}
    </span>
  );
}

// ---- the team blocks ---------------------------------------------------------------------------

// Every sign-up that counts as a square, in blocks of a team each: a full block plays, the first block that is not
// full is the next team, its empty squares the places still open. The line under it says it in words.
export function TeamBlocks({ e, big = false }: { e: TournamentDetail; big?: boolean }) {
  const cut = e.cut;
  const signups = e.signups ?? [];
  if (!cut) return null;
  const groups = signupGroups(signups, cut);
  const more = moreForNextTeam(cut);
  const mine = e.me?.signupId ?? null;
  const blocks = groups;
  return (
    <div className={"f4-blocks" + (big ? " is-big" : "")}>
      <ol className="f4-blocks-row" aria-label={t("f4a.blocks.label")}>
        {blocks.map((g) => (
          <li key={g.n} className={"f4-block" + (g.playing ? " is-in" : " is-next")}>
            <span className="f4-block-cells" aria-hidden="true">
              {g.rows.map((s) => (
                <span key={s.id} className={"f4-cell" + (s.id === mine ? " is-me" : "") + (s.captain ? " is-captain" : "")} />
              ))}
              {Array.from({ length: g.missing }, (_, i) => (
                <span key={"o" + i} className="f4-cell is-open" />
              ))}
            </span>
            <span className="f4-block-key">{g.playing ? t("f4a.blocks.team", { from: (g.n - 1) * cut.teamSize + 1, to: g.n * cut.teamSize }) : t("f4a.blocks.next")}</span>
            <span className="vh">{g.playing ? t("f4a.blocks.full") : t("f4a.blocks.open", { n: g.missing })}</span>
          </li>
        ))}
      </ol>
      <p className="f4-blocks-say">
        <span className="f4-blocks-play">{cut.teams > 0 ? t("f4a.blocks.play", { n: cut.playing, teams: cut.teams, size: cut.teamSize }) : t("f4a.blocks.noTeam", { size: cut.teamSize })}</span>
        {!cut.locked && more !== null && more > 0 && <span className="f4-blocks-more">{cut.basis === "checked_in" ? t("f4a.blocks.moreIn", { n: more, team: cut.teams + 1 }) : t("f4a.blocks.more", { n: more, team: cut.teams + 1 })}</span>}
      </p>
      {big && (
        <p className="f4-blocks-key" aria-hidden="true">
          <span className="f4-key"><span className="f4-cell is-captain" />{t("f4a.blocks.keyCaptain")}</span>
          {mine && <span className="f4-key"><span className="f4-cell is-me" />{t("f4a.blocks.keyYou")}</span>}
          <span className="f4-key"><span className="f4-cell is-open" />{t("f4a.blocks.keyOpen")}</span>
        </p>
      )}
    </div>
  );
}

// ---- the PLAYERS tab ---------------------------------------------------------------------------

// THAT'S ME on a row: a visitor with no place in the list can ask for a pasted name; the organizer decides
export interface RowClaim {
  busy: boolean;
  error: ReactNode;
  onClaim(id: string): void;
}

export function SignupList({ e, claim = null }: { e: TournamentDetail; claim?: RowClaim | null }) {
  const [asking, setAsking] = useState<string | null>(null);
  const over = e.state === "finished" || e.state === "cancelled";
  // only a platform that knows claim requests sends claimPending on its rows (an older one: no row buttons)
  const supported = (e.signups ?? []).some((s) => s.claimPending !== undefined);
  const canAsk = !!claim && supported && !over && !e.me?.signupId && !e.me?.claimRequest;
  const myAsk = e.me?.claimRequest?.signupId ?? null;
  const cut = e.cut ?? null;
  const signups = e.signups ?? [];
  const mine = e.me?.signupId ?? null;
  const checking = e.state === "check_in" || e.state === "ready" || cut?.basis === "checked_in";
  const groups = signupGroups(signups, cut);
  const out = notCounted(signups, cut);
  const lastIn = groups.filter((g) => g.playing).length;
  const draft = e.draft ?? null;
  const row = (s: Signup) => {
    const pick = draft ? pickOf(draft, s.id) : null;
    const team = draft ? (pick ? e.teams.find((x) => x.id === pick.teamId) : e.teams.find((x) => draft.captains.some((c) => c.signupId === s.id && c.teamId === x.id))) ?? null : null;
    return (
      <li key={s.id} className={"f4-row" + (s.id === mine ? " is-me" : "") + (s.status === "in" ? "" : " is-reserve")}>
        <span className="f4-pos">{num(s.position)}</span>
        <span className="f4-name">
          <span className="f4-name-text">{s.name}</span>
          {s.id === mine && <span className="f4-you">{t("f4a.you")}</span>}
        </span>
        <span className="f4-row-flags">
          {s.captain && (
            <span className="f4-cap" title={cut?.locked ? undefined : t("f4a.captain.projectedHint")}>
              {t("f4a.captain")}
            </span>
          )}
          {team && (
            <span className="f4-row-team">
              <TeamMark team={team} size="s" />
              <span className="vh">{team.name}</span>
            </span>
          )}
        </span>
        <RatingTag r={s.rating} />
        {checking && (
          <span className={"f4-ci" + (s.checkedIn ? " is-ok" : "")}>
            {s.checkedIn ? (
              <>
                <Icon name="check" className="tn-flag-icon" />
                {t("f4a.checkedIn")}
              </>
            ) : (
              t("f4a.notCheckedIn")
            )}
          </span>
        )}
        {s.claimPending ? (
          <span className="f4-ask is-pending">{s.id === myAsk ? t("f4a.ask.mine") : t("f4a.ask.pending")}</span>
        ) : (
          canAsk &&
          !s.claimed &&
          (asking === s.id ? (
            <span className="f4-ask is-asking" role="group" aria-label={t("f4a.ask.confirm", { name: s.name })}>
              <span className="f4-ask-say">{t("f4a.ask.confirm", { name: s.name })}</span>
              <button type="button" className="tn-btn is-solid is-small" disabled={claim!.busy} autoFocus onClick={() => claim!.onClaim(s.id)}>
                {claim!.busy ? t("tour.act.wait") : t("f4a.ask.send")}
              </button>
              <button type="button" className="tn-text-btn is-small" onClick={() => setAsking(null)}>
                {t("f4a.ask.cancel")}
              </button>
            </span>
          ) : (
            <button type="button" className="tn-text-btn is-small f4-ask" onClick={() => setAsking(s.id)}>
              {t("f4a.claim.act")}
            </button>
          ))
        )}
      </li>
    );
  };
  if (!signups.length)
    return (
      <section className="tn-sec">
        <h3 className="tn-h">{t("f4a.cell.players")}</h3>
        <p className="tn-say">{t("f4a.list.empty")}</p>
      </section>
    );
  return (
    <div className="f4-players">
      <section className="tn-sec">
        <h3 className="tn-h">
          {t("f4a.cell.players")}
          <span className="tn-h-count">{t("f4a.list.count", { n: signups.length })}</span>
        </h3>
        <TeamBlocks e={e} big />
        <p className="tn-hint">{cut?.locked ? t("f4a.list.locked") : cut?.basis === "checked_in" ? t("f4a.list.basisIn") : t("f4a.list.basisAll", { size: cut?.teamSize ?? 6 })}</p>
        {canAsk && <p className="tn-hint">{t("f4a.ask.hint")}</p>}
        {claim?.error}
      </section>
      <section className="tn-sec f4-list" aria-label={t("f4a.list.label")}>
        {groups.map((g, i) => (
          <div key={g.n} className={"f4-group" + (g.playing ? "" : " is-reserve")}>
            {/* the cut: after the last block that plays */}
            {!g.playing && i === lastIn && (
              <p className="f4-cut" role="separator">
                <span className="f4-cut-key">{lastIn > 0 ? t("f4a.cut.line", { n: cut?.playing ?? 0 }) : t("f4a.cut.none")}</span>
                <span className="f4-cut-say">{t("f4a.cut.reserve")}</span>
              </p>
            )}
            <h4 className="f4-group-h">
              {g.playing ? t("f4a.group.in", { from: (g.n - 1) * (cut?.teamSize ?? 6) + 1, to: g.n * (cut?.teamSize ?? 6) }) : t("f4a.group.reserve")}
              {!g.playing && g.missing > 0 && <span className="f4-group-more">{t("f4a.group.missing", { n: g.missing })}</span>}
            </h4>
            {g.rows.length > 0 && <ol className="f4-rows">{g.rows.map(row)}</ol>}
            {!g.playing && g.missing > 0 && (
              <ol className="f4-rows is-open" aria-hidden="true">
                {Array.from({ length: Math.min(g.missing, 3) }, (_, k) => (
                  <li key={k} className="f4-row is-open">
                    <span className="f4-pos" />
                    <span className="f4-name">{t("f4a.open")}</span>
                  </li>
                ))}
              </ol>
            )}
          </div>
        ))}
        {out.length > 0 && (
          <div className="f4-group is-out">
            <h4 className="f4-group-h">{t("f4a.group.out")}</h4>
            <p className="tn-hint">{t("f4a.group.outSay")}</p>
            <ol className="f4-rows">{out.map(row)}</ol>
          </div>
        )}
      </section>
    </div>
  );
}

// ---- THAT'S ME ----------------------------------------------------------------------------------

// a name the organizer put on the list (a pasted sign-up) that is the visitor's name: claim it, keep its place
export function ClaimSignups({ e, busy, onClaim, error }: { e: TournamentDetail; busy: boolean; onClaim(id: string): void; error: ReactNode }) {
  const list = e.me?.claimable ?? [];
  if (!list.length || e.me?.signupId) return null;
  return (
    <section className="tn-invites" aria-label={t("f4a.claim.label")}>
      {list.map((c) => (
        <div key={c.id} className="tn-invite f4-claim">
          <span className="f4-claim-pos" aria-hidden="true">
            {num(c.position)}
          </span>
          <p className="tn-invite-say">
            <span className="tn-invite-h">{t("f4a.claim.title", { name: c.name, n: c.position })}</span>
            <span className="tn-invite-sub">{t("f4a.claim.say")}</span>
          </p>
          <button type="button" className="tn-btn is-solid is-small" disabled={busy} onClick={() => onClaim(c.id)}>
            {busy ? t("tour.act.wait") : t("f4a.claim.act")}
          </button>
        </div>
      ))}
      {error}
    </section>
  );
}

// ---- the sign-up sheet -------------------------------------------------------------------------

const SIGNUP_FIELD: Record<string, string> = { bad_player_name: "name", required_agent: "name", name_taken: "name", bad_gid: "gid", bad_contact: "contact" };

export function SignUpSheet({ e, player, source, onClose, onDone }: { e: TournamentDetail; player: Player; source: TourSource; onClose(): void; onDone(): void }) {
  const [name, setName] = useState(player.name);
  const [gid, setGid] = useState("");
  const [contact, setContact] = useState("");
  const [error, setError] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);
  const first = useRef<HTMLInputElement>(null);
  useEffect(() => {
    first.current?.focus({ preventScroll: true });
  }, []);
  const late = e.state === "check_in";
  const position = (e.signupCount ?? e.signups?.length ?? 0) + 1;
  const submit = async (ev: FormEvent) => {
    ev.preventDefault();
    if (busy) return;
    if (!name.trim()) return setError("required_agent");
    setError(null);
    setBusy(true);
    try {
      await source.signUp(e.slug, { name: name.trim(), ...(gid.trim() ? { gid: gid.trim() } : {}), ...(contact.trim() ? { contact: contact.trim() } : {}) });
      onDone();
      onClose();
    } catch (err) {
      setError(tourErrorOf(err));
    } finally {
      setBusy(false);
    }
  };
  const at = (f: string) => (error && SIGNUP_FIELD[error] === f ? error : undefined);
  const fieldErr = (code: string | undefined, id: string) =>
    code ? (
      <p className="tn-err" id={id} role="alert">
        {errorWords(code)}
      </p>
    ) : null;
  return (
    <SheetShell
      title={t("f4a.sheet.title")}
      onClose={onClose}
      foot={
        <>
          {error && !SIGNUP_FIELD[error] && fieldErr(error, "f4-signup-err")}
          <button type="submit" form="f4-signup" className="tn-btn is-solid is-wide" disabled={busy}>
            {busy ? t("tour.act.wait") : t("f4a.act.signUp")}
          </button>
        </>
      }
    >
      <form id="f4-signup" className="tn-form" onSubmit={submit} noValidate>
        <p className="f4-sheet-place">
          <span className="f4-sheet-pos">{num(position)}</span>
          <span className="tn-say">{late ? t("f4a.sheet.placeLate", { n: position }) : t("f4a.sheet.place", { n: position })}</span>
        </p>
        <p className="tn-say">{t("f4a.sheet.say", { size: e.teamSize.target })}</p>
        <p className="tn-say">{t("f4a.sheet.onList")}</p>
        <div className={"tn-field" + (at("name") ? " is-bad" : "")}>
          <label className="tn-field-key" htmlFor="f4-signup-name">
            {t("f4a.sheet.name")}
          </label>
          <input ref={first} id="f4-signup-name" className="tn-well" value={name} maxLength={24} autoComplete="off" spellCheck={false} onChange={(x) => setName(x.target.value)} />
          {at("name") ? fieldErr(at("name"), "f4-signup-name-err") : <p className="tn-hint">{t("f4a.sheet.nameHint")}</p>}
        </div>
        <div className={"tn-field" + (at("gid") ? " is-bad" : "")}>
          <label className="tn-field-key" htmlFor="f4-signup-gid">
            {t("tour.agent.gid")}
            <span className="tn-field-opt">{t("tour.reg.optional")}</span>
          </label>
          <input id="f4-signup-gid" className="tn-well" value={gid} maxLength={96} autoComplete="off" spellCheck={false} placeholder="name@forums" onChange={(x) => setGid(x.target.value)} />
          {at("gid") && fieldErr(at("gid"), "f4-signup-gid-err")}
        </div>
        <div className={"tn-field" + (at("contact") ? " is-bad" : "")}>
          <label className="tn-field-key" htmlFor="f4-signup-contact">
            {t("tour.reg.contact")}
            <span className="tn-field-opt">{t("tour.reg.optional")}</span>
          </label>
          <input id="f4-signup-contact" className="tn-well" value={contact} maxLength={64} autoComplete="off" spellCheck={false} onChange={(x) => setContact(x.target.value)} />
          {at("contact") ? fieldErr(at("contact"), "f4-signup-contact-err") : <p className="tn-hint">{t("tour.reg.contactHint")}</p>}
        </div>
      </form>
    </SheetShell>
  );
}

// ---- YOUR PLACE --------------------------------------------------------------------------------

interface PlacePanelProps {
  e: TournamentDetail;
  busy: string | null;
  error: ReactNode;
  onWithdraw(): void;
  onDraft(): void;
  onEdit?: () => void; // a draft captain: the team's name, mark and color (until the event is live)
  onCancelClaim?: (signupId: string) => void; // my THAT'S ME on a pasted name, taken back
}

// the visitor's place in a players event: the number in the list, in or reserve, checked in, the rating; once the
// draft made the teams, the team. WITHDRAW asks once more (until the draft starts).
export function PlacePanel({ e, busy, error, onWithdraw, onDraft, onEdit, onCancelClaim }: PlacePanelProps) {
  const [leaving, setLeaving] = useState(false);
  const me = e.me;
  const mine = me?.signupId ? e.signups?.find((s) => s.id === me.signupId) ?? null : null;
  const team = me?.draftTeamId ? e.teams.find((x) => x.id === me.draftTeamId) ?? null : null;
  const cut = e.cut ?? null;
  const draft = e.draft ?? null;
  let body: ReactNode;
  const ask = !mine && !team ? me?.claimRequest ?? null : null;
  if (ask) {
    body = (
      <>
        <div className="f4-place">
          <span className="f4-place-pos">{num(ask.position)}</span>
          <div className="f4-place-say">
            <p className="tn-panel-name">{t("f4a.ask.panelTitle")}</p>
            <p className="tn-row-sub">{t("f4a.ask.panelSay", { name: ask.name })}</p>
          </div>
        </div>
        {onCancelClaim && (
          <button type="button" className="tn-text-btn is-small f4-withdraw" disabled={busy === "claim-signup"} onClick={() => onCancelClaim(ask.signupId)}>
            {t("f4a.ask.takeBack")}
          </button>
        )}
      </>
    );
  } else if (team) {
    body = (
      <>
        <div className="tn-panel-team">
          <TeamMark team={team} size="l" />
          <div>
            <p className="tn-panel-name">{team.name}</p>
            <p className="tn-row-sub">{me?.draftCaptain ? t("tour.panel.youCaptain") : t("f4a.panel.picked", { captain: team.captainName })}</p>
          </div>
        </div>
        {draft && draft.state !== "done" && (
          <button type="button" className="tn-btn is-line" onClick={onDraft}>
            {t("f4a.act.watchDraft")}
          </button>
        )}
        {onEdit && (
          <button type="button" className="tn-btn is-line" onClick={onEdit}>
            {t("tour.act.editTeam")}
          </button>
        )}
      </>
    );
  } else if (mine) {
    const more = moreForNextTeam(cut);
    // check-in is open and I have not checked in: that is what decides whether I play
    const checkInDue = e.state === "check_in" && !mine.checkedIn && !cut?.locked;
    body = (
      <>
        <div className="f4-place">
          <span className={"f4-place-pos" + (mine.status === "in" ? " is-in" : "")}>{num(mine.position)}</span>
          <div className="f4-place-say">
            <p className="tn-panel-name">{checkInDue ? t("f4a.panel.checkIn") : mine.status === "in" ? t("f4a.panel.in") : t("f4a.panel.reserve")}</p>
            <p className="tn-row-sub">
              {checkInDue
                ? t("f4a.panel.checkInSay")
                : mine.status === "in"
                ? cut?.locked
                  ? t("f4a.panel.inLocked")
                  : t("f4a.panel.inSay")
                : more !== null && more > 0 && !cut?.locked
                  ? t("f4a.panel.reserveMore", { n: more })
                  : t("f4a.panel.reserveSay")}
            </p>
          </div>
        </div>
        <dl className="f4-place-facts">
          <div>
            <dt>{t("f4a.panel.rating")}</dt>
            <dd>
              <RatingTag r={mine.rating} />
            </dd>
          </div>
          {mine.captain && (
            <div>
              <dt>{t("f4a.captain")}</dt>
              <dd>{cut?.locked ? t("f4a.panel.captainYes") : t("f4a.panel.captainNow")}</dd>
            </div>
          )}
        </dl>
        {!mine.rating && <p className="tn-hint">{t("f4a.panel.noRating")}</p>}
        {mine.checkedIn && (e.state === "check_in" || e.state === "ready") && (
          <p className="tn-note is-ok" role="status">
            <Icon name="check" className="tn-flag-icon" />
            {t("f4a.me.checkedIn")}
          </p>
        )}
        {e.state === "registration" && <p className="tn-hint">{t("tour.panel.checkInOpens", { time: localDate(e.checkInOpensAt, false) + " " + zonedTime(e.checkInOpensAt) })}</p>}
        {!cut?.locked && !draft && (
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
  } else if (!draft && (e.state === "registration" || e.state === "check_in")) {
    body = (
      <>
        <p className="tn-panel-name">{t("f4a.panel.open", { n: (e.signupCount ?? e.signups?.length ?? 0) + 1 })}</p>
        <p className="tn-say">{e.state === "check_in" ? t("f4a.panel.openLateSay", { size: e.teamSize.target }) : t("f4a.panel.openSay", { size: e.teamSize.target })}</p>
      </>
    );
  } else {
    body = <p className="tn-say">{draft && draft.state !== "done" ? t("f4a.panel.draftSay") : e.state === "live" ? t("tour.panel.liveSay") : e.state === "finished" ? t("tour.panel.finishedSay") : e.state === "cancelled" ? t("tour.me.cancelled") : t("f4a.panel.closedSay")}</p>;
  }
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
