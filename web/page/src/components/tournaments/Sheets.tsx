// The tournament sheets: over the event page at the right edge, full height, the Profile
// sheet's grammar (square wells inside the cell line, the close cell at the head's right end).
// - Register a team: name, mark (the tag: 1 to 4 characters, symbols allowed, with a preview as a card
//   and the score bug show it), colour (taken colours out of reach), row 1 (you, the name you play under:
//   you manage the team), the players (6 with you; ADD PLAYER adds subs), the crown on one row (the captain,
//   row 1 by default), the Discord name (optional), the rules box. The platform's refusals stand under their fields. After it: the team link with COPY,
//   and for a guest the save prompt.
// - Edit the team (the captain or a manager, until check-in closes): the same form, filled, with the team link;
//   row 1 is my own entry.
// - Join as a free agent: name, global ID, Discord name, role, "show me to captains".
// - Request a change (the captain, after check-in closed): one sentence to the organiser.
// Returning players: SIGN UP A TEAM offers the captain's last event's roster (GET .../teams/previous)
// in one press; each roster row finds a player by nickname (PlayerFind.tsx) and shows a linked account with
// UNLINK; a row can be removed.
import { useCallback, useEffect, useRef, useState, type FormEvent, type ReactNode } from "react";
import { FORT_ROLES, legacyRole, savedRoles, type FortRole, type MyTeam, type PreviousTeam, type TeamBody, type TournamentDetail } from "../../platform/tournamentTypes";
import { TEAM_COLOURS, markInk, onDesktop, tourErrorOf, type TourSource } from "../../platform/tournaments";
import { copyText } from "../../platform/quickplay";
import { Icon } from "../Icons";
import { SheetClose } from "../SheetClose";
import { TeamMark } from "./parts";
import { MARK_MAX, markChars, markOk } from "../../platform/tournamentRules";

import { t, type PlainKey } from "../../i18n";
import { AddPlayerForm } from "./AddPlayer";
import { PlayerFind, type PlayerSearchFn } from "./PlayerFind";
import { EMPTY_ROW, captainAfterRemove, captainRowOf, fillFromPrevious, pickInto, playerInput, removeRow, rosterBody, type RosterRow } from "../../platform/rosterLink";

export interface Player {
  name: string; // the name the player plays under
  guest: boolean; // a guest: after REGISTER, the save prompt
  // the ways to sign in, for an event of accounts only: the platform's providers, and the start of one
  // (called in the press itself, so its popup opens; null: the sign-in form). The page comes back here after it
  providers?: { id: string; name: string }[];
  onSignInWith?(provider: string | null): void;
  organizer?: boolean; // an account that organizes events (GET /v1/me canOrganise): the foot's ORGANIZERS
}

export type SheetKind = { kind: "register" } | { kind: "edit" } | { kind: "agent" } | { kind: "change" } | { kind: "add" } | { kind: "signup" };

// a roster row of the register and edit sheets: the name, a typed name@forums or handle, or a linked account
type Row = RosterRow;

// the player search of a sheet's event (inEvent marks who is in it already)
export function useFindPlayer(source: TourSource, slug: string): PlayerSearchFn {
  return useCallback((q: string, signal: AbortSignal) => source.searchPlayers(q, slug, signal), [source, slug]);
}

interface ShellProps {
  title: string;
  onClose(): void;
  children: ReactNode;
  foot?: ReactNode;
}

export function SheetShell({ title, onClose, children, foot }: ShellProps) {
  // The Way Out Rule's hold: a press off the sheet closes it, but words typed into it keep
  // it up and the close cell flashes instead. Esc and the close cell always close.
  const typed = useRef(false);
  const sheet = useRef<HTMLElement>(null);
  const nudge = useRef(0);
  useEffect(() => () => window.clearTimeout(nudge.current), []);
  const pressOff = () => {
    const el = sheet.current;
    const held = typed.current && !!el && [...el.querySelectorAll<HTMLInputElement | HTMLTextAreaElement>("input:not([type=checkbox]):not([type=radio]):not([type=hidden]), textarea")].some((f) => f.value.trim() !== "");
    if (!held || !el) return onClose();
    el.dataset.nudge = "1";
    window.clearTimeout(nudge.current);
    nudge.current = window.setTimeout(() => delete el.dataset.nudge, 700);
  };
  return (
    <div className="tn-sheet-wrap">
      <button className="tn-sheet-off" type="button" tabIndex={-1} aria-hidden="true" onClick={pressOff} />
      <aside
        className="tn-sheet"
        id="tn-sheet"
        ref={sheet}
        role="dialog"
        aria-modal="true"
        aria-labelledby="tn-sheet-title"
        data-aa-keys="page"
        onInput={(ev) => {
          const f = ev.target as HTMLElement;
          if (f.tagName === "TEXTAREA" || (f.tagName === "INPUT" && !/^(checkbox|radio)$/.test((f as HTMLInputElement).type))) typed.current = true;
        }}
      >
        <header className="tn-sheet-head">
          <h3 className="tn-sheet-title" id="tn-sheet-title">
            {title}
          </h3>
          <SheetClose onClose={onClose} label={title} />
        </header>
        <div className="tn-sheet-body">{children}</div>
        {foot && <footer className="tn-sheet-foot">{foot}</footer>}
      </aside>
    </div>
  );
}

// the platform's refusals (a problem's `code`, also in `error`) and the page's own checks, in words
const ERR: Record<string, PlainKey> = {
  name_taken: "tour.err.nameTaken",
  name_reserved: "tour.err.nameReserved",
  bad_name: "tour.err.badName",
  tag_taken: "tour.err.tagTaken",
  bad_tag: "tour.err.badTag",
  colour_taken: "tour.err.colourTaken",
  bad_colour: "tour.err.badColour",
  bad_player_name: "tour.err.badPlayerName",
  bad_gid: "tour.err.badGid",
  duplicate_player: "tour.err.duplicatePlayer",
  too_many_players: "tour.err.tooManyPlayers",
  rules_not_accepted: "tour.err.rules",
  bad_role: "tour.err.badRole",
  bad_contact: "tour.err.badContact",
  bad_text: "tour.err.badText",
  already_on_team: "tour.err.alreadyOnTeam",
  unknown_player: "tour.err.unknownPlayer",
  closed: "tour.err.closed",
  still_open: "tour.err.stillOpen",
  expired: "tour.err.expired",
  team_full: "tour.err.teamFull",
  captain_entry: "tour.err.captainEntry",
  conflict: "tour.err.conflict",
  claimed: "tour.err.claimed",
  already_claimed_in_event: "tour.err.claimedInEvent",
  not_signed_in: "tour.err.notSignedIn",
  not_captain: "tour.err.notCaptain",
  not_free_agent: "tour.err.notFreeAgent",
  not_found: "tour.err.notFound",
  no_room: "tour.err.noRoom",
  room_unavailable: "tour.ym.err.unavailable",
  help_closed: "tour.ym.err.helpClosed",
  desktop_required: "tour.ym.err.desktopRequired",
  network: "tour.err.network",
  required_colour: "tour.err.colourRequired",
  required_name: "tour.err.nameRequired",
  tag_length: "tour.err.tagLength",
  required_rules: "tour.err.rules",
  required_agent: "tour.err.agentName",
  roster_on_team: "tour.err.rosterOnTeam",
  self_link: "tour.err.selfLink",
  bad_captain: "tour.err.badCaptain",
  last_manager: "tour.err.lastManager",
  not_claimed: "tour.err.notClaimed",
  already_signed_up: "f4a.err.alreadySignedUp",
  not_your_turn: "f4a.err.notYourTurn",
  stale: "f4a.err.stale",
  not_in_pool: "f4a.err.notInPool",
  paused: "f4a.err.paused",
  draft_roster: "f4a.err.draftRoster",
  claim_pending: "f4a.err.claimPending",
  account_required: "s1.err.account",
  claim_request_open: "f4a.err.claimRequestOpen",
  no_claim_request: "f4a.err.noClaimRequest",
  failed: "tour.err.failed"
};

// the words of a refusal (a code the page does not know: the general one)
export function errorWords(code: string): string {
  // the desktop client has no guest session: "reload the page" does not help there, an account does
  if (code === "not_signed_in" && onDesktop()) return t("tour.err.notSignedInDesktop");
  return t(ERR[code] ?? "tour.err.failed");
}

// which field a refusal belongs under (the rest stand above the sheet's button)
const FIELD: Record<string, string> = {
  name_taken: "name",
  name_reserved: "name",
  bad_name: "name",
  tag_taken: "tag",
  bad_tag: "tag",
  colour_taken: "colour",
  bad_colour: "colour",
  bad_player_name: "players",
  bad_gid: "players",
  duplicate_player: "players",
  too_many_players: "players",
  unknown_player: "players",
  self_link: "players",
  bad_captain: "players",
  bad_contact: "contact",
  rules_not_accepted: "rules"
};

// the free agent sheet's fields
const AGENT_FIELD: Record<string, string> = { bad_player_name: "name", required_agent: "name", bad_gid: "gid", bad_contact: "contact", bad_role: "role" };

function FieldError({ code, id }: { code: string | undefined; id: string }) {
  if (!code) return null;
  return (
    <p className="tn-err" id={id} role="alert">
      {errorWords(code)}
    </p>
  );
}

// ---- register / edit ---------------------------------------------------------------------------

interface RegisterProps {
  e: TournamentDetail;
  player: Player;
  source: TourSource;
  edit: MyTeam | null; // the captain's team: the form filled, SAVE
  onClose(): void;
  onDone(): void; // the event changed: read it again
  onSave(): void; // a guest's SAVE YOUR PROGRESS
}

// A sign-up not sent yet, per event, for this visit: closing the sheet (Esc, the close cell, a look at the
// rules) does not lose a typed roster. Kept in memory only; gone once the team is registered.
interface Draft {
  name: string;
  tag: string;
  colour: string;
  players: Row[];
  contact: string;
  captainName: string;
  captain: number;
  rules: boolean;
}
const drafts = new Map<string, Draft>();

export function RegisterSheet({ e, player, source, edit, onClose, onDone, onSave }: RegisterProps) {
  const target = e.teamSize.target;
  const drafted = !!edit && e.entry === "players"; // a drafted team: its roster is the draft's
  const maxRows = Math.max(target, e.teamSize.max);
  const draft = edit ? undefined : drafts.get(e.slug);
  // row 1: my own entry (I sign up the team, or I manage it), else the captain's (a team the organizer made)
  const mine = edit ? (edit.team.roster.find((r) => r.id === e.me?.rosterEntryId) ?? edit.team.roster.find((r) => r.isCaptain)) : undefined;
  const rest = edit ? edit.team.roster.filter((r) => r !== mine) : [];
  // each row: the name as the player plays under it, and an optional name@forums (the captain's view has it)
  const others: Row[] = edit ? rest.map((r) => ({ name: r.name, gid: r.gid ?? "", link: null, id: r.id })) : [];
  const [name, setName] = useState(edit?.team.name ?? draft?.name ?? "");
  const [tag, setTag] = useState(edit?.team.tag ?? draft?.tag ?? "");
  const [colour, setColour] = useState(edit?.team.colour ?? draft?.colour ?? "");
  const [players, setPlayers] = useState<Row[]>(() => {
    if (draft) return draft.players;
    const rows = [...others];
    while (rows.length < target - 1) rows.push({ ...EMPTY_ROW });
    return rows;
  });
  const find = useFindPlayer(source, e.slug);
  // the captain's last event (sign-up only): its roster in one press; null: none, or not asked
  const [previous, setPrevious] = useState<PreviousTeam | null>(null);
  const [filledFrom, setFilledFrom] = useState<string | null>(null);
  useEffect(() => {
    if (edit) return;
    let gone = false;
    source.previousTeam(e.slug).then(
      (p) => {
        if (!gone) setPrevious(p);
      },
      () => {
        /* no offer: the form works as before */
      }
    );
    return () => {
      gone = true;
    };
  }, [edit, source, e.slug]);
  const setRow = (i: number, change: (r: Row) => Row) => setPlayers((list) => list.map((v, j) => (j === i ? change(v) : v)));
  const [contact, setContact] = useState(edit?.contact ?? draft?.contact ?? "");
  // my own row (row 1): the name I play under (the session's name by default, which a desktop player's account
  // name or a guest's made-up name often is not)
  const [captainName, setCaptainName] = useState(mine?.name ?? edit?.team.captainName ?? draft?.captainName ?? player.name);
  // the captain's row among the players (the crown); -1: row 1
  const [captain, setCaptain] = useState(() => (edit ? rest.findIndex((r) => r.isCaptain) : (draft?.captain ?? -1)));
  const [rules, setRules] = useState(!!edit || !!draft?.rules);
  const [errors, setErrors] = useState<Record<string, string>>({});
  const [busy, setBusy] = useState(false);
  const [done, setDone] = useState<{ claimUrl: string; waiting: boolean } | null>(null);
  const first = useRef<HTMLInputElement>(null);
  useEffect(() => {
    first.current?.focus({ preventScroll: true });
  }, []);
  useEffect(() => {
    if (edit) return;
    if (done) drafts.delete(e.slug);
    else if (name.trim() || tag.trim() || contact.trim() || players.some((p) => playerInput(p))) drafts.set(e.slug, { name, tag, colour, players, contact, captainName, captain, rules });
    else drafts.delete(e.slug);
  }, [edit, done, e.slug, name, tag, colour, players, contact, captainName, captain, rules]);

  const taken = new Set(e.teams.filter((x) => x.id !== edit?.team.id).map((x) => x.colour.toLowerCase()));
  const tagOk = markOk(tag);
  const filled = 1 + players.filter((p) => playerInput(p)).length;
  // the crown as the platform takes it: a row with nothing in it gives the captaincy back to row 1
  const captainRow = captainRowOf(players, captain);
  const crownAt = captainRow === null ? -1 : captain;

  const takePrevious = (p: PreviousTeam) => {
    const fill = fillFromPrevious(p, { rows: target - 1, maxRows: maxRows - 1, colours: TEAM_COLOURS, taken });
    setName(fill.name);
    setTag(fill.tag);
    setColour(fill.colour);
    setCaptainName(fill.captainName || player.name);
    setPlayers(fill.players);
    setCaptain(fill.captain);
    setErrors({});
    setFilledFrom(p.from.title);
    first.current?.focus({ preventScroll: true });
  };
  const preview = { id: "preview", name: name.trim() || t("tour.reg.namePlaceholder"), tag: tag.trim() || "?", colour: colour || "#2a313b" };

  const submit = async (ev: FormEvent) => {
    ev.preventDefault();
    if (busy) return;
    const next: Record<string, string> = {};
    if (!name.trim()) next.name = "required_name";
    if (!tagOk) next.tag = "tag_length";
    if (!colour) next.colour = "required_colour";
    if (!rules) next.rules = "required_rules";
    setErrors(next);
    if (Object.keys(next).length) return;
    const body: TeamBody = {
      name: name.trim(),
      tag: tag.trim(),
      colour,
      captainName: captainName.trim() || player.name,
      players: rosterBody(players),
      contact: contact.trim(),
      acceptRules: rules,
      captainRow
    };
    setBusy(true);
    try {
      if (edit) {
        await source.update(e.slug, edit.team.id, body);
        onDone();
        onClose();
      } else {
        const made = await source.register(e.slug, body);
        setDone({ claimUrl: made.claimUrl, waiting: made.team.waiting });
        onDone();
      }
    } catch (err) {
      const code = tourErrorOf(err);
      // already_on_team with linked rows: it can be one of them, not the captain
      const linked = players.some((p) => playerInput(p)?.who);
      if (code === "already_on_team" && linked) setErrors({ players: "roster_on_team" });
      else setErrors({ [FIELD[code] ?? "form"]: code });
    } finally {
      setBusy(false);
    }
  };

  if (done)
    return (
      <SheetShell title={t("tour.reg.doneTitle")} onClose={onClose} foot={<button type="button" className="tn-btn is-solid" onClick={onClose}>{t("tour.reg.done")}</button>}>
        <div className="tn-made">
          <TeamMark team={preview} size="l" />
          <p className="tn-made-name">{preview.name}</p>
        </div>
        {done.waiting && <p className="tn-note is-waiting">{t("tour.reg.waiting")}</p>}
        <ClaimLink url={done.claimUrl} />
        {player.guest && (
          <div className="tn-save">
            <p className="tn-say">{t("tour.reg.saveSay")}</p>
            <button type="button" className="tn-btn is-solid" onClick={onSave}>
              {t("game.summary.save")}
            </button>
          </div>
        )}
      </SheetShell>
    );

  const field = (id: string, label: string, input: ReactNode, error?: string, hint?: string, optional = false) => (
    <div className={"tn-field" + (error ? " is-bad" : "")}>
      <label className="tn-field-key" htmlFor={id}>
        {label}
        {optional && <span className="tn-field-opt">{t("tour.reg.optional")}</span>}
      </label>
      {input}
      {hint && !error && <p className="tn-hint" id={id + "-hint"}>{hint}</p>}
      <FieldError code={error} id={id + "-err"} />
    </div>
  );

  return (
    <SheetShell
      title={edit ? t("tour.reg.editTitle") : t("tour.reg.title", { name: e.name })}
      onClose={onClose}
      foot={
        <>
          {errors.form && <FieldError code={errors.form} id="tn-reg-err" />}
          <button type="submit" form="tn-reg" className="tn-btn is-solid is-wide" disabled={busy}>
            {busy ? t("tour.act.wait") : edit ? t("tour.reg.save") : t("tour.reg.register")}
          </button>
        </>
      }
    >
      <form id="tn-reg" className="tn-form" onSubmit={submit} noValidate>
        {edit && <ClaimLink url={edit.claimUrl} />}
        {!edit && previous && !filledFrom && (
          <div className="tn-prev">
            <p className="tn-prev-say">{t("tour.prev.say", { team: previous.team.name, event: previous.from.title })}</p>
            <button type="button" className="tn-btn is-line is-small" onClick={() => takePrevious(previous)}>
              <Icon name="refresh" className="tn-btn-icon" />
              {t("tour.prev.use", { event: previous.from.title })}
            </button>
          </div>
        )}
        {filledFrom && (
          <p className="tn-note is-ok tn-prev-done" role="status">
            <Icon name="check" className="tn-flag-icon" />
            {t("tour.prev.done", { event: filledFrom })}
          </p>
        )}
        <div className="tn-form-team">
          <TeamMark team={preview} size="l" />
          <div className="tn-form-team-fields">
            {field(
              "tn-reg-name",
              t("tour.reg.name"),
              <input ref={first} id="tn-reg-name" className="tn-well" value={name} maxLength={32} autoComplete="off" spellCheck={false} aria-invalid={!!errors.name} aria-describedby={errors.name ? "tn-reg-name-err" : undefined} onChange={(x) => setName(x.target.value)} />,
              errors.name
            )}
            {field(
              "tn-reg-tag",
              t("tour.reg.tag"),
              <input id="tn-reg-tag" className="tn-well is-tag" value={tag} autoComplete="off" autoCapitalize="off" spellCheck={false} aria-invalid={!!errors.tag} aria-describedby={errors.tag ? "tn-reg-tag-err" : "tn-reg-tag-hint"} onChange={(x) => {
                setTag(markChars(x.target.value).slice(0, MARK_MAX).join(""));
                if (errors.tag) setErrors((v) => ({ ...v, tag: "" }));
              }} />,
              errors.tag,
              t("tour.reg.tagHint")
            )}
            <MarkPreview team={preview} />
          </div>
        </div>

        <fieldset className={"tn-field tn-colours" + (errors.colour ? " is-bad" : "")} aria-describedby={errors.colour ? "tn-reg-colour-err" : undefined}>
          <legend className="tn-field-key">{t("tour.reg.colour")}</legend>
          <div className="tn-swatches" role="radiogroup" aria-label={t("tour.reg.colour")}>
            {TEAM_COLOURS.map((c) => {
              const off = taken.has(c.toLowerCase());
              return (
                <button
                  key={c}
                  type="button"
                  role="radio"
                  aria-checked={colour === c}
                  aria-label={off ? t("tour.reg.colourTaken", { colour: c }) : c}
                  className={"tn-swatch" + (colour === c ? " is-on" : "") + (off ? " is-taken" : "")}
                  style={{ background: c }}
                  disabled={off}
                  onClick={() => {
                    setColour(c);
                    setErrors((x) => ({ ...x, colour: "" }));
                  }}
                >
                  {colour === c && <Icon name="check" className="tn-swatch-check" style={{ color: markInk(c) }} />}
                </button>
              );
            })}
          </div>
          <FieldError code={errors.colour || undefined} id="tn-reg-colour-err" />
        </fieldset>

        {/* a drafted team: the draft owns the roster, the captain changes the name, mark and color only */}
        {drafted ? (
          <p className="tn-hint">{t("f4a.edit.rosterSay")}</p>
        ) : (
        <div className={"tn-field" + (errors.players ? " is-bad" : "")}>
          <span className="tn-field-key">{t("tour.reg.players")}</span>
          <p className="tn-hint">
            {t("tour.reg.selfHint")}
            {crownAt >= 0 && " " + t("tour.reg.captainLater")}
          </p>
          <ol className="tn-roster-form">
            <li className={"tn-pl is-self" + (crownAt < 0 ? " is-captain" : "")}>
              <span className="tn-pl-n">1</span>
              <input
                className="tn-well"
                value={captainName}
                maxLength={24}
                autoComplete="off"
                spellCheck={false}
                aria-label={t("tour.reg.captainName")}
                placeholder={t("tour.reg.playerPlaceholder")}
                onChange={(x) => setCaptainName(x.target.value)}
              />
              <span className="tn-pl-gid" aria-hidden="true" />
              <CaptainPick on={crownAt < 0} n={1} onPick={() => setCaptain(-1)} />
              <span className="tn-pl-mark">{t("tour.reg.you")}</span>
              <span className="tn-pl-x" aria-hidden="true" />
            </li>
            {players.map((p, i) => (
              <li key={i} className={"tn-pl" + (crownAt === i ? " is-captain" : "")}>
                <span className="tn-pl-n">{i + 2}</span>
                <input
                  className="tn-well"
                  value={p.name}
                  maxLength={24}
                  autoComplete="off"
                  spellCheck={false}
                  aria-label={t("tour.reg.playerN", { n: i + 2 })}
                  placeholder={t("tour.reg.playerPlaceholder")}
                  onChange={(x) => setRow(i, (v) => (x.target.value.trim() ? { ...v, name: x.target.value } : { ...v, name: x.target.value, id: undefined }))}
                />
                <PlayerFind
                  id={"tn-reg-find-" + i}
                  className="tn-pl-gid"
                  value={p.gid}
                  link={p.link}
                  label={p.link ? t("tour.find.rowLinked", { n: i + 2 }) : t("tour.find.rowLabel", { n: i + 2 })}
                  search={find}
                  onText={(v) => setRow(i, (r) => ({ ...r, gid: v }))}
                  onPick={(hit) => setRow(i, (r) => pickInto(r, hit))}
                  onUnlink={() => setRow(i, (r) => ({ ...r, link: null }))}
                />
                <CaptainPick on={crownAt === i} n={i + 2} off={!playerInput(p)} onPick={() => setCaptain(i)} />
                <span className="tn-pl-mark">{crownAt === i ? t("tour.roster.captain") : i + 2 > target ? t("tour.roster.sub") : ""}</span>
                <button
                  type="button"
                  className="tn-pl-x"
                  aria-label={t("tour.reg.removePlayer", { n: i + 2 })}
                  data-tip={t("tour.reg.removePlayer", { n: i + 2 })}
                  disabled={!p.name.trim() && !p.gid.trim() && !p.link && players.length <= target - 1}
                  onClick={() => {
                    setPlayers((list) => removeRow(list, i, target - 1));
                    setCaptain((c) => captainAfterRemove(c, i));
                  }}
                >
                  <Icon name="x" />
                </button>
              </li>
            ))}
          </ol>
          <div className="tn-roster-foot">
            <button type="button" className="tn-btn is-line is-small" disabled={players.length + 1 >= maxRows} onClick={() => setPlayers((list) => [...list, { ...EMPTY_ROW }])}>
              <Icon name="plus" className="tn-btn-icon" />
              {t("tour.reg.addPlayer")}
            </button>
            <span className={"tn-count" + (filled < target ? " is-short" : "")}>
              {t("tour.reg.count", { n: filled, target })}
              {filled < target && <span className="tn-flag">{t("tour.team.notFull")}</span>}
            </span>
          </div>
          {errors.players ? <FieldError code={errors.players} id="tn-reg-players-err" /> : <p className="tn-hint">{t("tour.reg.playersHint")} {t("tour.find.rowsHint")}</p>}
        </div>
        )}

        {field(
          "tn-reg-contact",
          t("tour.reg.contact"),
          <input id="tn-reg-contact" className="tn-well" value={contact} maxLength={64} autoComplete="off" spellCheck={false} onChange={(x) => setContact(x.target.value)} />,
          errors.contact,
          t("tour.reg.contactHint"),
          true
        )}

        {!edit && (
          <div className={"tn-field" + (errors.rules ? " is-bad" : "")}>
            <label className="tn-check">
              <input type="checkbox" checked={rules} aria-describedby={errors.rules ? "tn-reg-rules-err" : undefined} onChange={(x) => {
                setRules(x.target.checked);
                if (x.target.checked) setErrors((v) => ({ ...v, rules: "" }));
              }} />
              <span className="tn-check-box" aria-hidden="true">
                <Icon name="check" />
              </span>
              <span>{t("tour.reg.rules")}</span>
            </label>
            <FieldError code={errors.rules || undefined} id="tn-reg-rules-err" />
          </div>
        )}
      </form>
    </SheetShell>
  );
}

// the crown of a roster row: that row is the team's captain (one row at a time; row 1 by default). A row with
// nothing in it cannot take it
function CaptainPick({ on, n, off = false, onPick }: { on: boolean; n: number; off?: boolean; onPick(): void }) {
  const say = on ? t("tour.roster.captain") : t("tour.reg.captainPick", { n });
  return (
    <button type="button" className={"tn-pl-cap" + (on ? " is-on" : "")} aria-pressed={on} aria-label={say} data-tip={say} disabled={off && !on} onClick={onPick}>
      <Icon name="crown" />
    </button>
  );
}

// the mark as the pages show it: on a schedule card beside the name, and on the score bug (the
// team colour bar, the mark as text and a score)
function MarkPreview({ team }: { team: { id: string; name: string; tag: string; colour: string } }) {
  return (
    <div className="tn-mark-pv" aria-hidden="true">
      <span className="tn-mark-pv-key">{t("tour.reg.preview")}</span>
      <span className="tn-mark-pv-card">
        <TeamMark team={team} size="s" />
        <span className="tn-mark-pv-name">{team.name}</span>
      </span>
      <span className="tn-mark-pv-bug" style={{ borderLeftColor: team.colour }}>
        <span className="tn-mark-pv-tag">{team.tag}</span>
        <span className="tn-mark-pv-score">100</span>
      </span>
    </div>
  );
}

// the team link and COPY
export function ClaimLink({ url, say }: { url: string; say?: string }) {
  const [copied, setCopied] = useState(false);
  return (
    <div className="tn-link">
      <span className="tn-field-key">{t("tour.reg.link")}</span>
      <div className="tn-link-row">
        <input className="tn-well tn-link-url" value={url} readOnly aria-label={t("tour.reg.link")} onFocus={(x) => x.target.select()} />
        <button
          type="button"
          className="tn-btn is-line"
          onClick={() => {
            void copyText(url).then((ok) => setCopied(ok));
          }}
        >
          <Icon name={copied ? "check" : "copy"} className="tn-btn-icon" />
          {copied ? t("tour.reg.copied") : t("tour.reg.copy")}
        </button>
      </div>
      <p className="tn-hint">{say ?? t("tour.reg.linkSay")}</p>
    </div>
  );
}

// ---- free agent --------------------------------------------------------------------------------

export function AgentSheet({ e, player, source, onClose, onDone }: { e: TournamentDetail; player: Player; source: TourSource; onClose(): void; onDone(): void }) {
  const [name, setName] = useState(player.name);
  const [gid, setGid] = useState("");
  const [contact, setContact] = useState("");
  const [roles, setRoles] = useState<FortRole[]>(() => savedRoles(e.me)); // none = any; a free agent again: as saved
  const [show, setShow] = useState(true);
  const [error, setError] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);
  const first = useRef<HTMLInputElement>(null);
  useEffect(() => {
    first.current?.focus({ preventScroll: true });
  }, []);
  const submit = async (ev: FormEvent) => {
    ev.preventDefault();
    if (busy) return;
    if (!name.trim()) return setError("required_agent");
    setError(null);
    setBusy(true);
    try {
      await source.joinAgents(e.slug, { name: name.trim(), ...(gid.trim() ? { gid: gid.trim() } : {}), contact: contact.trim(), roles, role: legacyRole(roles), showToCaptains: show });
      onDone();
      onClose();
    } catch (err) {
      setError(tourErrorOf(err));
    } finally {
      setBusy(false);
    }
  };
  const at = (f: string) => (error && AGENT_FIELD[error] === f ? error : undefined);
  const toggle = (r: FortRole) => setRoles((was) => FORT_ROLES.filter((x) => (x === r ? !was.includes(x) : was.includes(x))));
  return (
    <SheetShell
      title={t("tour.agent.title")}
      onClose={onClose}
      foot={
        <>
          {error && !AGENT_FIELD[error] && <FieldError code={error} id="tn-agent-err" />}
          <button type="submit" form="tn-agent" className="tn-btn is-solid is-wide" disabled={busy}>
            {busy ? t("tour.act.wait") : t("tour.act.joinAgent")}
          </button>
        </>
      }
    >
      <form id="tn-agent" className="tn-form" onSubmit={submit} noValidate>
        <p className="tn-say">{t("tour.agent.say")}</p>
        <div className={"tn-field" + (at("name") ? " is-bad" : "")}>
          <label className="tn-field-key" htmlFor="tn-agent-name">
            {t("tour.agent.name")}
          </label>
          <input ref={first} id="tn-agent-name" className="tn-well" value={name} maxLength={24} autoComplete="off" spellCheck={false} onChange={(x) => setName(x.target.value)} />
          <FieldError code={at("name")} id="tn-agent-name-err" />
        </div>
        <div className={"tn-field" + (at("gid") ? " is-bad" : "")}>
          <label className="tn-field-key" htmlFor="tn-agent-gid">
            {t("tour.agent.gid")}
          </label>
          <input id="tn-agent-gid" className="tn-well" value={gid} maxLength={96} autoComplete="off" spellCheck={false} placeholder="name@forums" onChange={(x) => setGid(x.target.value)} />
          {at("gid") ? <FieldError code={at("gid")} id="tn-agent-gid-err" /> : <p className="tn-hint">{t("tour.agent.gidHint")}</p>}
        </div>
        <div className={"tn-field" + (at("contact") ? " is-bad" : "")}>
          <label className="tn-field-key" htmlFor="tn-agent-contact">
            {t("tour.reg.contact")}
            <span className="tn-field-opt">{t("tour.reg.optional")}</span>
          </label>
          <input id="tn-agent-contact" className="tn-well" value={contact} maxLength={64} autoComplete="off" spellCheck={false} onChange={(x) => setContact(x.target.value)} />
          {at("contact") ? <FieldError code={at("contact")} id="tn-agent-contact-err" /> : <p className="tn-hint">{t("tour.reg.contactHint")}</p>}
        </div>
        <fieldset className={"tn-field" + (at("role") ? " is-bad" : "")}>
          <legend className="tn-field-key">{t("tour.agent.role")}</legend>
          <div className="tn-seg" role="group" aria-label={t("tour.agent.role")} aria-describedby="tn-agent-role-hint">
            {FORT_ROLES.map((r) => (
              <button key={r} type="button" aria-pressed={roles.includes(r)} className={"tn-seg-opt" + (roles.includes(r) ? " is-on" : "")} onClick={() => toggle(r)}>
                {t(`tour.role.${r}`)}
              </button>
            ))}
          </div>
          {at("role") ? <FieldError code={at("role")} id="tn-agent-role-err" /> : <p className="tn-hint" id="tn-agent-role-hint">{t("tour.agent.roleHint")}</p>}
        </fieldset>
        <label className="tn-check">
          <input type="checkbox" checked={show} onChange={(x) => setShow(x.target.checked)} />
          <span className="tn-check-box" aria-hidden="true">
            <Icon name="check" />
          </span>
          <span>{t("tour.agent.show")}</span>
        </label>
      </form>
    </SheetShell>
  );
}

// ---- add a player (the captain, from registration until the event is over) ----------------------

export function AddPlayerSheet({ e, teamId, source, onClose, onDone }: { e: TournamentDetail; teamId: string; source: TourSource; onClose(): void; onDone(): void }) {
  const find = useFindPlayer(source, e.slug);
  return (
    <SheetShell title={t("tour.add.title")} onClose={onClose}>
      <AddPlayerForm
        search={find}
        onAdd={async (input) => {
          try {
            const r = await source.addPlayer(e.slug, teamId, input);
            onDone();
            return r;
          } catch (err) {
            return { error: tourErrorOf(err) };
          }
        }}
      />
    </SheetShell>
  );
}

// ---- request a change --------------------------------------------------------------------------

export function ChangeSheet({ e, teamId, source, onClose }: { e: TournamentDetail; teamId: string; source: TourSource; onClose(): void }) {
  const [text, setText] = useState("");
  const [sent, setSent] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);
  const first = useRef<HTMLTextAreaElement>(null);
  useEffect(() => {
    first.current?.focus({ preventScroll: true });
  }, []);
  const submit = async (ev: FormEvent) => {
    ev.preventDefault();
    if (busy || !text.trim()) return;
    setBusy(true);
    try {
      await source.changeRequest(e.slug, teamId, text.trim());
      setSent(true);
    } catch (err) {
      setError(tourErrorOf(err));
    } finally {
      setBusy(false);
    }
  };
  return (
    <SheetShell
      title={t("tour.change.title")}
      onClose={onClose}
      foot={
        sent ? (
          <button type="button" className="tn-btn is-solid is-wide" onClick={onClose}>
            {t("tour.reg.done")}
          </button>
        ) : (
          <>
            {error && <FieldError code={error} id="tn-change-err" />}
            <button type="submit" form="tn-change" className="tn-btn is-solid is-wide" disabled={busy || !text.trim()}>
              {busy ? t("tour.act.wait") : t("tour.change.send")}
            </button>
          </>
        )
      }
    >
      {sent ? (
        <p className="tn-note" role="status">
          {t("tour.change.sent")}
        </p>
      ) : (
        <form id="tn-change" className="tn-form" onSubmit={submit}>
          <p className="tn-say">{t("tour.change.say")}</p>
          <label className="tn-field-key" htmlFor="tn-change-text">
            {t("tour.change.label")}
          </label>
          <textarea ref={first} id="tn-change-text" className="tn-well tn-area" rows={5} maxLength={1000} value={text} onChange={(x) => setText(x.target.value)} />
        </form>
      )}
    </SheetShell>
  );
}
