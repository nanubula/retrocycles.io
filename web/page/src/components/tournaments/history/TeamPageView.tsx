// A team's page: a persistent team across events. Its
// name, mark and colours (an archive team has chosen none: its initials on grey), its record (titles,
// finals, events, best place) and the finals it played (the won ones with the crown), its latest
// results, the players its rosters name (screen names as written, with how many events), the names
// it played under, and CLAIM THIS TEAM for a team no account owns (accounts only; a guest is told so
// and gets the way to an account). The organisers check each claim.
import { useEffect, useState, type ReactNode } from "react";
import type { EventRef, GroupFinal, SquadRecord, TeamPage } from "../../../platform/tournamentTypes";
import { tourErrorOf, type TourSource } from "../../../platform/tournaments";
import { Icon } from "../../Icons";
import { TeamMark } from "../parts";
import { num, t } from "../../../i18n";
import type { TourView } from "../../../platform/tournaments";
import { roundWord } from "./Knockout";
import { dayText, yearText } from "./dates";
import { plainTeam } from "./marks";

const PLAYERS_SHOWN = 24;

interface TeamPageProps {
  slug: string;
  source: TourSource;
  guest: boolean; // a guest or no session: a claim needs an account
  go(v: TourView): void;
  onAccount(): void; // the way to an account (the Profile's save progress)
}

export function TeamPageView({ slug, source, guest, go, onAccount }: TeamPageProps) {
  const [team, setTeam] = useState<TeamPage | null>(null);
  const [failed, setFailed] = useState<string | null>(null);
  const [allPlayers, setAllPlayers] = useState(false);
  useEffect(() => {
    let gone = false;
    setTeam(null);
    setFailed(null);
    setAllPlayers(false);
    source.team(slug).then(
      (x) => !gone && setTeam(x),
      (err) => !gone && setFailed(tourErrorOf(err))
    );
    return () => {
      gone = true;
    };
  }, [source, slug]);

  // the page's first focus once it has loaded: its way back (unless the reader moved it already)
  useEffect(() => {
    if (!team) return;
    const at = document.activeElement as HTMLElement | null;
    if (at && at !== document.body && !at.classList.contains("tn-tab")) return;
    document.querySelector<HTMLElement>(".tp .mv-crumbs .tn-text-btn")?.focus({ preventScroll: true });
  }, [team]);

  if (failed)
    return (
      <div className="tn-wait">
        <p className="tn-fail" role="alert">
          {failed === "not_found" ? t("hist.team.missing") : t("hist.team.failed")}
        </p>
        <button type="button" className="tn-btn is-line" onClick={() => go({ kind: "archive" })}>
          <Icon name="arrow-left" className="tn-btn-icon" />
          {t("hist.title")}
        </button>
      </div>
    );
  if (!team)
    return (
      <div className="tn-wait" role="status">
        <span className="tn-say">{t("tour.loading")}</span>
      </div>
    );

  const a = team.accolades;
  const titles = new Set(a.titles.map((x) => x.slug));
  const since = team.names.length ? Math.min(...team.names.map((n) => n.from)) : null;
  const players = allPlayers ? team.pastPlayers : team.pastPlayers.slice(0, PLAYERS_SHOWN);
  const toEvent = (x: EventRef) => go({ kind: "event", slug: x.slug, tab: "overview" });
  const otherNames = team.names.filter((n) => n.name !== team.name || n.to !== null);
  const squads = team.squads && team.squads.length > 1 ? team.squads : null;
  const short = (slug: string) => squadShort(squads, slug, team.name);
  const toTeam = (s: string) => go({ kind: "team", slug: s });
  const squadLabel = (slug: string, quiet = false) =>
    slug === team.slug ? (
      <span className={quiet ? "tp-quiet" : undefined}>{short(slug)}</span>
    ) : (
      <button type="button" className={"tp-link" + (quiet ? " is-quiet" : "")} onClick={() => toTeam(slug)}>
        {short(slug)}
      </button>
    );
  // a group's record split by squad: each squad with a count, the most first
  const split = (n: (s: SquadRecord) => number) => (squads ? squads.map((s) => ({ slug: s.slug, n: n(s) })).filter((x) => x.n > 0).sort((a, b) => b.n - a.n) : null);

  return (
    <div className="tp">
      <nav className="mv-crumbs" aria-label={t("hist.crumbs")}>
        <button type="button" className="tn-text-btn" onClick={() => go({ kind: "archive" })}>
          <Icon name="arrow-left" className="tn-text-icon" />
          {t("hist.title")}
        </button>
      </nav>

      <header className="tp-head">
        <TeamMark team={plainTeam(team)} size="xl" />
        <div className="tp-head-text">
          <h1 className="tp-name">{team.name}</h1>
          <p className="tp-sub">
            {team.group && (
              <span>
                {t("hist.group.partOf")}{" "}
                <button type="button" className="tp-link tp-group-link" onClick={() => toTeam(team.group!.slug)}>
                  {team.group.name}
                </button>
              </span>
            )}
            {squads && <span>{t("hist.group.squadCount", { n: squads.length })}</span>}
            {since !== null && <span>{t("hist.team.since", { year: yearText(since) })}</span>}
            <span>{team.owned ? t("hist.team.owned") : t("hist.team.unowned")}</span>
            {team.reserved && <span>{t("hist.team.reserved")}</span>}
          </p>
        </div>
      </header>

      <dl className={"tp-record" + (squads ? " is-split" : "")}>
        <div className={a.titles.length ? "is-gold" : ""}>
          <dt>
            {a.titles.length > 0 && <Icon name="crown" className="tn-crown" />}
            {t("hist.team.titles")}
          </dt>
          <dd>{num(a.titles.length)}</dd>
          <Split items={split((s) => s.titles)} short={short} />
        </div>
        <div>
          <dt>{t("hist.team.finals")}</dt>
          <dd>{num(a.finals.length)}</dd>
          <Split items={split((s) => s.finals)} short={short} />
        </div>
        <div>
          <dt>{t("hist.team.events")}</dt>
          <dd>{num(a.eventsPlayed)}</dd>
          <Split items={split((s) => s.eventsPlayed)} short={short} />
        </div>
        <div>
          <dt>{t("hist.team.best")}</dt>
          <dd>{a.bestPlace === null ? "—" : a.bestPlace === 1 ? t("hist.place.champion") : a.bestPlace === 2 ? t("hist.place.final") : t("hist.place.n", { n: a.bestPlace })}</dd>
        </div>
      </dl>

      <div className="tp-body">
        <div className="tp-main">
          {squads && <SquadTable squads={squads} together={team.together ?? 0} label={(slug) => squadLabel(slug)} />}
          {a.finals.length > 0 && (
            <section className="tn-sec" aria-labelledby="tp-finals-h">
              <h3 className="tn-h" id="tp-finals-h">
                {t("hist.team.finalsH")}
                <span className="tn-h-count">{t("hist.team.finalsWon", { won: a.titles.length, n: a.finals.length })}</span>
              </h3>
              <FinalChips finals={a.finals} titles={titles} onEvent={toEvent} squadOf={squads ? (x) => ((x as GroupFinal).squad === team.slug ? null : short((x as GroupFinal).squad)) : undefined} />
            </section>
          )}

          <section className="tn-sec" aria-labelledby="tp-results-h">
            <h3 className="tn-h" id="tp-results-h">
              {t("hist.team.results")}
            </h3>
            {team.recentResults.length ? (
              <table className="tn-table tp-results">
                <caption className="vh">{t("hist.team.results")}</caption>
                <thead>
                  <tr>
                    <th scope="col">{t("hist.team.event")}</th>
                    {squads && <th scope="col">{t("hist.group.squad")}</th>}
                    <th scope="col">{t("hist.team.round")}</th>
                    <th scope="col">{t("hist.team.against")}</th>
                    <th scope="col" className="tn-num-col">{t("hist.team.score")}</th>
                    <th scope="col" className="tn-num-col">
                      <span className="vh">{t("hist.team.result")}</span>
                    </th>
                  </tr>
                </thead>
                <tbody>
                  {team.recentResults.map((r) => (
                    <tr key={r.matchId} className={"is-" + r.result}>
                      <td>
                        <button type="button" className="tp-link" onClick={() => toEvent(r.event)}>
                          {r.event.name}
                        </button>
                        <span className="tp-cell-sub">{dayText(r.event.startsAt, true, true, false)}</span>
                      </td>
                      {squads && (
                        <td>
                          {r.squad ? squadLabel(r.squad, true) : null}
                        </td>
                      )}
                      <td>
                        <button type="button" className="tp-link is-quiet" onClick={() => go({ kind: "match", slug: r.event.slug, matchId: r.matchId })}>
                          {roundWord(r.label)}
                        </button>
                      </td>
                      <td>
                        {r.opponentSlug ? (
                          <button type="button" className="tp-link" onClick={() => go({ kind: "team", slug: r.opponentSlug! })}>
                            {r.opponentName}
                          </button>
                        ) : (
                          <span>{r.opponentName ?? t("hist.bye")}</span>
                        )}
                      </td>
                      <td className="tn-num-col tn-strong">{r.seriesFor + r.seriesAgainst > 0 ? num(r.seriesFor) + " – " + num(r.seriesAgainst) : "—"}</td>
                      <td className="tn-num-col">
                        <span className={"tp-res is-" + r.result}>{r.result === "win" ? t("hist.res.win") : r.result === "loss" ? t("hist.res.loss") : t("hist.res.draw")}</span>
                      </td>
                    </tr>
                  ))}
                </tbody>
              </table>
            ) : (
              <p className="tn-say">{t("hist.team.noResults")}</p>
            )}
          </section>

          <section className="tn-sec" aria-labelledby="tp-players-h">
            <h3 className="tn-h" id="tp-players-h">
              {t("hist.team.players")}
              <span className="tn-h-count">{num(team.pastPlayers.length)}</span>
            </h3>
            {team.pastPlayers.length ? (
              <>
                <ol className="tp-players">
                  {players.map((p) => (
                    <li key={p.name}>
                      <span className="tp-player">{p.name}</span>
                      <span className="tp-player-n">{t("hist.team.playerEvents", { n: p.events })}</span>
                      <span className="tp-player-last">{yearText(p.lastEventAt)}</span>
                    </li>
                  ))}
                </ol>
                {team.pastPlayers.length > PLAYERS_SHOWN && (
                  <button type="button" className="tn-text-btn tp-more" aria-expanded={allPlayers} onClick={() => setAllPlayers((x) => !x)}>
                    {allPlayers ? t("hist.team.fewer") : t("hist.team.allPlayers", { n: team.pastPlayers.length })}
                  </button>
                )}
                <p className="tn-hint">{t("hist.team.playersSay")}</p>
              </>
            ) : (
              <p className="tn-say">{t("hist.team.noPlayers")}</p>
            )}
          </section>
        </div>

        <aside className="tp-side">
          <ClaimPanel team={team} source={source} guest={guest} onAccount={onAccount} />
          {otherNames.length > 0 && (
            <section className="tp-names" aria-labelledby="tp-names-h">
              <h3 className="tn-h2" id="tp-names-h">
                {t("hist.team.names")}
              </h3>
              <ol className="tp-name-list">
                {team.names.map((n) => (
                  <li key={n.name + n.from}>
                    <span className="tp-old-name">{n.name}</span>
                    <span className="tp-old-when">{n.to === null ? t("hist.team.nameNow", { from: yearText(n.from) }) : yearText(n.from) === yearText(n.to) ? yearText(n.from) : yearText(n.from) + " – " + yearText(n.to)}</span>
                  </li>
                ))}
              </ol>
            </section>
          )}
        </aside>
      </div>
    </div>
  );
}

// squadOf: on a group's page, the squad that played a final (null for the group's own team)
function FinalChips({ finals, titles, onEvent, squadOf }: { finals: EventRef[]; titles: Set<string>; onEvent(x: EventRef): void; squadOf?(x: EventRef): string | null }) {
  return (
    <ol className="tp-finals">
      {finals.map((x) => {
        const won = titles.has(x.slug);
        const squad = squadOf?.(x) ?? null;
        return (
          <li key={x.slug}>
            <button type="button" className={"tp-final" + (won ? " is-won" : "")} onClick={() => onEvent(x)}>
              {won ? <Icon name="crown" className="tn-crown" /> : <span className="tp-final-lost" aria-hidden="true" />}
              <span className="tp-final-name">{x.name}</span>
              <span className="tp-final-year">{yearText(x.startsAt)}</span>
              {squad && <span className="tp-final-squad">{squad}</span>}
              <span className="vh">{won ? t("hist.team.finalWon") : t("hist.team.finalLost")}</span>
            </button>
          </li>
        );
      })}
    </ol>
  );
}

// a squad's name without its group's ("Night Shift Alpha" -> "Alpha", "Speeders 2" stays); the group's own team keeps its name
function squadShort(squads: SquadRecord[] | null, slug: string, group: string): string {
  const name = squads?.find((s) => s.slug === slug)?.name ?? slug;
  if (name.toLowerCase() === group.toLowerCase()) return name;
  if (!name.toLowerCase().startsWith(group.toLowerCase() + " ")) return name;
  // the rest alone must read as a name: "Alpha", "Open Team"; "2" or "B" keeps the whole ("Speeders 2")
  const rest = name.slice(group.length + 1);
  return /[A-Za-z]{3}/.test(rest) ? rest : name;
}

function Split({ items, short }: { items: { slug: string; n: number }[] | null; short(slug: string): string }) {
  if (!items || items.length < 2) return null; // one squad alone only says the number again
  return (
    <dd className="tp-split">
      <span className="vh">{t("hist.group.bySquad")}: </span>
      {items.map((x) => (
        <span key={x.slug} className="tp-split-item">
          <b>{num(x.n)}</b> {short(x.slug)}
        </span>
      ))}
    </dd>
  );
}

function SquadTable({ squads, together, label }: { squads: SquadRecord[]; together: number; label(slug: string): ReactNode }) {
  const years = (s: SquadRecord) => (yearText(s.from) === yearText(s.to) ? yearText(s.from) : yearText(s.from) + " – " + yearText(s.to));
  return (
    <section className="tn-sec" aria-labelledby="tp-squads-h">
      <h3 className="tn-h" id="tp-squads-h">
        {t("hist.group.squads")}
      </h3>
      <table className="tn-table tp-squads">
        <caption className="vh">{t("hist.group.squads")}</caption>
        <thead>
          <tr>
            <th scope="col">{t("hist.group.squad")}</th>
            <th scope="col">{t("hist.group.years")}</th>
            <th scope="col" className="tn-num-col">{t("hist.team.events")}</th>
            <th scope="col" className="tn-num-col">{t("hist.team.titles")}</th>
            <th scope="col" className="tn-num-col">{t("hist.team.finals")}</th>
            <th scope="col" className="tn-num-col">{t("hist.team.best")}</th>
          </tr>
        </thead>
        <tbody>
          {squads.map((s) => (
            <tr key={s.slug}>
              <th scope="row" className="tp-squad-name">
                {label(s.slug)}
              </th>
              <td className="tp-squad-years">{years(s)}</td>
              <td className="tn-num-col">{num(s.eventsPlayed)}</td>
              <td className={"tn-num-col" + (s.titles ? " tp-gold" : " tp-zero")}>
                {s.titles > 0 && <Icon name="crown" className="tn-crown" />}
                {num(s.titles)}
              </td>
              <td className={"tn-num-col" + (s.finals ? "" : " tp-zero")}>{num(s.finals)}</td>
              <td className="tn-num-col">{s.bestPlace === null ? "—" : s.bestPlace === 1 ? t("hist.place.champion") : s.bestPlace === 2 ? t("hist.place.final") : t("hist.place.n", { n: s.bestPlace })}</td>
            </tr>
          ))}
        </tbody>
      </table>
      {together > 0 && <p className="tn-hint">{t("hist.group.together", { n: together })}</p>}
    </section>
  );
}

function ClaimPanel({ team, source, guest, onAccount }: { team: TeamPage; source: TourSource; guest: boolean; onAccount(): void }) {
  const [text, setText] = useState("");
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [sent, setSent] = useState(false);
  if (team.owned)
    return (
      <section className="tn-panel tp-claim" aria-labelledby="tp-claim-h">
        <h3 className="tn-h2" id="tp-claim-h">
          {t("hist.claim.title")}
        </h3>
        <p className="tn-say">{t("hist.claim.ownedSay")}</p>
      </section>
    );
  const send = async () => {
    if (busy || !text.trim()) return;
    setBusy(true);
    setError(null);
    try {
      await source.claimTeam(team.slug, text.trim());
      setSent(true);
    } catch (err) {
      setError(tourErrorOf(err));
    } finally {
      setBusy(false);
    }
  };
  return (
    <section className="tn-panel tp-claim" aria-labelledby="tp-claim-h">
      <h3 className="tn-h2" id="tp-claim-h">
        {t("hist.claim.title")}
      </h3>
      <p className="tn-say">{t("hist.claim.say")}</p>
      {sent || error === "claim_open" ? (
        <p className="tn-note is-ok" role="status">
          <Icon name="check" className="tn-flag-icon" />
          {sent ? t("hist.claim.sent") : t("hist.claim.open")}
        </p>
      ) : guest ? (
        <>
          <p className="tn-hint">{t("hist.claim.account")}</p>
          <button type="button" className="tn-btn is-line is-wide" onClick={onAccount}>
            <Icon name="user" className="tn-btn-icon" />
            {t("hist.claim.signIn")}
          </button>
        </>
      ) : (
        <>
          <label className="tp-claim-field">
            <span className="tp-claim-key">{t("hist.claim.who")}</span>
            <textarea value={text} maxLength={1000} rows={3} onChange={(e) => setText(e.target.value)} placeholder={t("hist.claim.whoHint")} />
          </label>
          <button type="button" className="tn-btn is-solid is-wide" disabled={busy || !text.trim()} onClick={send}>
            {busy ? t("tour.act.wait") : t("hist.claim.send")}
          </button>
          {error && (
            <p className="tn-err" role="alert">
              {claimError(error)}
            </p>
          )}
        </>
      )}
    </section>
  );
}

function claimError(code: string): string {
  switch (code) {
    case "owned":
      return t("hist.claim.err.owned");
    case "account_needed":
    case "not_signed_in":
      return t("hist.claim.account");
    case "bad_text":
      return t("hist.claim.err.text");
    case "network":
      return t("hist.claim.err.network");
    default:
      return t("hist.claim.err.failed");
  }
}
