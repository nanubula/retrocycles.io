// ADD A PLAYER (contract POST .../teams/{id}/players): the captain puts one more
// name on the roster, from registration until the event is finished (also on match day, after check-in
// closed). The name as the player plays under it and an optional name@forums; the answer's team link
// stands under it with COPY, to send to the new player (who claims the name from it). ADD ANOTHER
// clears the form. The same form on the event page (a sheet) and in "Your match" (the panel's sheet).
// Returning players: the second well finds a player by nickname (PlayerFind.tsx); a picked
// player is linked to the team at once (`who`), and can then leave the name empty (the platform fills it).
import { useEffect, useRef, useState, type FormEvent, type ReactNode } from "react";
import { t } from "../../i18n";
import { ClaimLink, errorWords } from "./Sheets";
import { PlayerFind, type PlayerSearchFn } from "./PlayerFind";
import { EMPTY_ROW, pickInto, playerInput, type RosterRow } from "../../platform/rosterLink";
import type { PlayerInput } from "../../platform/tournamentTypes";

// what the platform answered: the link to send, or the refusal's code
export type AddResult = { claimUrl: string } | { error: string };

// the code's field: the name, the name@forums, or the form
export function addFieldOf(code: string): "name" | "gid" | "form" {
  if (code === "bad_player_name" || code === "duplicate_player" || code === "required_name") return "name";
  if (code === "bad_gid" || code === "unknown_player" || code === "already_on_team" || code === "self_link") return "gid";
  return "form";
}

// compact: in "Your match" (the panel's buttons, `close` beside ADD); else the page's sheet
// the words of a refusal here: already_on_team is the new player's, not the captain's; self_link: I found myself
function addErrorWords(code: string): string {
  return code === "already_on_team" ? t("tour.err.playerOnTeam") : code === "self_link" ? t("tour.err.selfAdd") : errorWords(code);
}

export function AddPlayerForm({ onAdd, search = null, idPrefix = "tn-add", compact = false, close }: { onAdd(input: PlayerInput): Promise<AddResult>; search?: PlayerSearchFn | null; idPrefix?: string; compact?: boolean; close?: ReactNode }) {
  const acts = compact ? "duel-acts" : "tn-add-acts";
  const [row, setRow] = useState<RosterRow>(EMPTY_ROW);
  const name = row.name;
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [made, setMade] = useState<{ name: string; claimUrl: string; account: boolean } | null>(null);
  const first = useRef<HTMLInputElement>(null);
  useEffect(() => {
    if (!made) first.current?.focus({ preventScroll: true });
  }, [made]);

  const submit = async (ev: FormEvent) => {
    ev.preventDefault();
    if (busy) return;
    const input = playerInput(row);
    if (!input || (!input.name && !input.who)) return setError("required_name");
    setBusy(true);
    setError(null);
    const r = await onAdd(input);
    setBusy(false);
    if ("error" in r) setError(r.error);
    else {
      setMade({ name: input.name || row.link?.handle || input.who || "", claimUrl: r.claimUrl, account: !!row.link?.handle });
      setRow(EMPTY_ROW);
    }
  };

  if (made)
    return (
      <div className={"tn-add" + (compact ? " is-compact" : "")}>
        <p className="tn-note is-ok" role="status">
          {made.account ? t("tour.add.doneLinked", { name: made.name }) : t("tour.add.done", { name: made.name })}
        </p>
        {!made.account && <ClaimLink url={made.claimUrl} say={t("tour.add.linkSay", { name: made.name })} />}
        <div className={acts}>
          <button type="button" className={compact ? "duel-act" : "tn-btn is-line is-small"} onClick={() => setMade(null)}>
            {t("tour.add.another")}
          </button>
          {close}
        </div>
      </div>
    );

  const field = error ? addFieldOf(error) : null;
  return (
    <form className={"tn-form tn-add" + (compact ? " is-compact" : "")} id={idPrefix} onSubmit={submit} noValidate>
      <p className="tn-say">{t("tour.add.say")}</p>
      <div className={"tn-field" + (field === "name" ? " is-bad" : "")}>
        <label className="tn-field-key" htmlFor={idPrefix + "-name"}>
          {t("tour.add.name")}
        </label>
        <input ref={first} id={idPrefix + "-name"} className="tn-well" value={name} maxLength={24} autoComplete="off" spellCheck={false} placeholder={t("tour.reg.playerPlaceholder")} aria-invalid={field === "name"} onChange={(x) => setRow((v) => ({ ...v, name: x.target.value }))} />
        {field === "name" && error && (
          <p className="tn-err" role="alert">
            {addErrorWords(error)}
          </p>
        )}
      </div>
      <div className={"tn-field" + (field === "gid" ? " is-bad" : "")}>
        <label className="tn-field-key" htmlFor={idPrefix + "-gid"}>
          {search ? t("tour.find.key") : t("tour.agent.gid")}
          <span className="tn-field-opt">{t("tour.reg.optional")}</span>
        </label>
        <PlayerFind
          id={idPrefix + "-gid"}
          value={row.gid}
          link={row.link}
          label={search ? t("tour.find.key") : t("tour.agent.gid")}
          search={search}
          invalid={field === "gid"}
          describedBy={idPrefix + "-gid-say"}
          onText={(v) => setRow((x) => ({ ...x, gid: v }))}
          onPick={(hit) => {
            setRow((x) => pickInto(x, hit));
            if (error && addFieldOf(error) !== "form") setError(null);
          }}
          onUnlink={() => setRow((x) => ({ ...x, link: null }))}
        />
        {field === "gid" && error ? (
          <p className="tn-err" role="alert" id={idPrefix + "-gid-say"}>
            {addErrorWords(error)}
          </p>
        ) : (
          <p className="tn-hint" id={idPrefix + "-gid-say"}>
            {row.link ? t("tour.find.linkedHint") : search ? t("tour.find.addHint") : t("tour.add.gidHint")}
          </p>
        )}
      </div>
      {field === "form" && error && (
        <p className="tn-err" role="alert">
          {addErrorWords(error)}
        </p>
      )}
      <div className={acts}>
        <button type="submit" className={compact ? "duel-act is-solid" : "tn-btn is-solid"} disabled={busy}>
          {busy ? t("tour.act.wait") : t("tour.add.add")}
        </button>
        {close}
      </div>
    </form>
  );
}
