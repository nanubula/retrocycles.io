// Find a player (returning players): the account well of a roster row and of ADD
// A PLAYER. The captain types a nickname (2 characters or more; the search asks 300 ms after the last key)
// and picks a player from the list: each hit shows its nicknames, its handle and every auth. A player
// already in the event shows where, and cannot be picked. Typed text that is not picked stays as it was:
// a name@forums, or a handle. A pick links the row: the well shows the auth with UNLINK.
// The ARIA combobox pattern (an input with a listbox popup, the active option by aria-activedescendant):
// Down and Up move, Enter picks, Esc closes the list (not the sheet). On touch a tap picks.
import { useEffect, useId, useRef, useState } from "react";
import type { PlayerHit } from "../../platform/tournamentTypes";
import { FIND_WAIT_MS, findQuery, hitView, linkLabel, type Linked } from "../../platform/rosterLink";
import { Icon } from "../Icons";
import { t } from "../../i18n";

export type PlayerSearchFn = (q: string, signal: AbortSignal) => Promise<PlayerHit[]>;

interface Props {
  id: string;
  value: string; // the typed text
  link: Linked | null;
  label: string; // the well's name for a screen reader
  search: PlayerSearchFn | null; // null: a plain well (no search)
  onText(v: string): void;
  onPick(hit: PlayerHit): void;
  onUnlink(): void;
  className?: string;
  invalid?: boolean;
  describedBy?: string;
}

type Found = { q: string; state: "wait" } | { q: string; state: "done"; hits: PlayerHit[] } | { q: string; state: "failed"; limited: boolean };

// a hit in words, for a screen reader (the option's name)
function hitWords(hit: PlayerHit): string {
  const v = hitView(hit);
  const parts = [v.title];
  if (v.also.length) parts.push(t("tour.find.also", { names: v.also.join(", ") }));
  if (v.handle) parts.push(t("tour.find.handleIs", { handle: v.handle }));
  parts.push(t("tour.find.authsAre", { auths: v.auths.join(", ") }));
  if (v.taken) parts.push(v.taken.teamName ? t("tour.find.onTeam", { team: v.taken.teamName }) : t("tour.find.freeAgent"));
  return parts.join(". ");
}

export function PlayerFind({ id, value, link, label, search, onText, onPick, onUnlink, className, invalid, describedBy }: Props) {
  const listId = useId();
  const [found, setFound] = useState<Found | null>(null);
  const [open, setOpen] = useState(false);
  const [active, setActive] = useState(-1);
  const input = useRef<HTMLInputElement>(null);
  const unlink = useRef<HTMLButtonElement>(null);
  const pop = useRef<HTMLDivElement>(null);
  // after a pick the focus goes to UNLINK; after UNLINK back to the well
  const refocus = useRef<"unlink" | "input" | null>(null);

  const q = search && !link ? findQuery(value) : null;
  useEffect(() => {
    if (!q || !search) {
      setFound(null);
      return;
    }
    const abort = new AbortController();
    const timer = window.setTimeout(() => {
      setFound({ q, state: "wait" });
      search(q, abort.signal).then(
        (hits) => {
          if (!abort.signal.aborted) setFound({ q, state: "done", hits });
        },
        (e: unknown) => {
          // 429 rate_limited: too many searches in a minute
          const limited = (e as { code?: unknown } | null)?.code === "rate_limited";
          if (!abort.signal.aborted) setFound({ q, state: "failed", limited });
        }
      );
    }, FIND_WAIT_MS);
    return () => {
      window.clearTimeout(timer);
      abort.abort();
    };
  }, [q, search]);

  useEffect(() => {
    const to = refocus.current;
    refocus.current = null;
    if (to === "unlink") unlink.current?.focus({ preventScroll: true });
    else if (to === "input") input.current?.focus({ preventScroll: true });
  }, [link]);

  const hits = found && found.q === q && found.state === "done" ? found.hits : [];
  const shown = open && !!q && !!found && found.q === q;
  useEffect(() => setActive(-1), [found]);
  // a list that opens under the sheet's fold (a low row, a phone) scrolls into view
  useEffect(() => {
    if (shown) pop.current?.scrollIntoView({ block: "nearest" });
  }, [shown, found]);

  const pick = (hit: PlayerHit | undefined) => {
    if (!hit || hit.inEvent) return;
    refocus.current = "unlink";
    setOpen(false);
    onPick(hit);
  };

  if (link) {
    const { auth, more } = linkLabel(link);
    return (
      <div className={"tn-linked" + (className ? " " + className : "")} role="group" aria-label={label} data-tip={link.auths.join("\n")}>
        <Icon name="link" className="tn-linked-icon" />
        <span className="tn-linked-key">{t("tour.find.linked")}</span>
        <span className="tn-linked-auth">{auth}</span>
        {more > 0 && <span className="tn-linked-more">{t("tour.find.more", { n: more })}</span>}
        <button
          ref={unlink}
          type="button"
          className="tn-linked-x"
          aria-label={t("tour.find.unlink", { auth })}
          data-tip={t("tour.find.unlink", { auth })}
          onClick={() => {
            refocus.current = "input";
            onUnlink();
          }}
        >
          <Icon name="x" />
        </button>
      </div>
    );
  }

  const status = !shown || !found ? "" : found.state === "wait" ? t("tour.find.searching") : found.state === "failed" ? t(found.limited ? "tour.find.limited" : "tour.find.failed") : hits.length ? t("tour.find.found", { n: hits.length }) : t("tour.find.none");
  const move = (by: number) => {
    if (!hits.length) return;
    setActive((i) => (i < 0 ? (by > 0 ? 0 : hits.length - 1) : (i + by + hits.length) % hits.length));
  };
  return (
    <div className={"tn-find" + (className ? " " + className : "") + (shown ? " is-open" : "")}>
      <input
        ref={input}
        id={id}
        className="tn-well tn-find-well"
        value={value}
        maxLength={96}
        autoComplete="off"
        autoCapitalize="off"
        spellCheck={false}
        placeholder={search ? t("tour.find.placeholder") : "name@forums"}
        aria-label={label}
        aria-invalid={invalid || undefined}
        aria-describedby={describedBy}
        {...(search
          ? {
              role: "combobox",
              "aria-autocomplete": "list" as const,
              "aria-expanded": shown && hits.length > 0,
              "aria-controls": listId,
              "aria-activedescendant": shown && active >= 0 ? listId + "-" + active : undefined
            }
          : {})}
        onChange={(x) => {
          onText(x.target.value);
          setOpen(true);
        }}
        onFocus={() => setOpen(true)}
        onBlur={() => setOpen(false)}
        onKeyDown={(ev) => {
          if (!search) return;
          if (ev.key === "ArrowDown" || ev.key === "ArrowUp") {
            ev.preventDefault();
            ev.stopPropagation();
            if (!open) setOpen(true);
            else move(ev.key === "ArrowDown" ? 1 : -1);
          } else if (ev.key === "Enter" && shown && active >= 0) {
            ev.preventDefault();
            pick(hits[active]);
          } else if (ev.key === "Escape" && shown) {
            ev.preventDefault();
            ev.stopPropagation();
            setOpen(false);
          }
        }}
      />
      {search && (
        <span className="tn-find-status" role="status" aria-live="polite">
          {status}
        </span>
      )}
      {shown && (
        // a press in the list keeps the focus in the well (so the list stays up until the pick)
        <div className="tn-find-pop" ref={pop} onPointerDown={(ev) => ev.preventDefault()}>
          {hits.length > 0 && (
            <ul className="tn-find-list" id={listId} role="listbox" aria-label={t("tour.find.list")}>
              {hits.map((hit, i) => {
                const v = hitView(hit);
                return (
                  <li
                    key={hit.who}
                    id={listId + "-" + i}
                    role="option"
                    aria-selected={i === active}
                    aria-disabled={v.taken ? true : undefined}
                    aria-label={hitWords(hit)}
                    className={"tn-hit" + (i === active ? " is-active" : "") + (v.taken ? " is-taken" : "")}
                    onPointerEnter={() => setActive(i)}
                    onClick={() => pick(hit)}
                  >
                    <span className="tn-hit-names">
                      <span className="tn-hit-title">{v.title}</span>
                      {v.also.map((n) => (
                        <span key={n} className="tn-hit-also">
                          {n}
                        </span>
                      ))}
                    </span>
                    <span className="tn-hit-ids">
                      {v.handle && (
                        <span className="tn-hit-handle">
                          <span className="tn-hit-key">{t("tour.find.handle")}</span>
                          {v.handle}
                        </span>
                      )}
                      {v.auths.map((a) => (
                        <span key={a} className="tn-hit-auth">
                          {a}
                        </span>
                      ))}
                    </span>
                    {v.taken && <span className="tn-hit-taken">{v.taken.teamName ? t("tour.find.onTeam", { team: v.taken.teamName }) : t("tour.find.freeAgent")}</span>}
                  </li>
                );
              })}
            </ul>
          )}
          {!hits.length && <p className="tn-find-say">{status}</p>}
        </div>
      )}
    </div>
  );
}
