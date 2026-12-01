// A staff warning that no room showed (platform: GET /v1/me/notices). Asked once per start and per sign-in (the user
// id changes); one at a time, outside a game. "I understand" (Enter, Space) records when the player saw it
// (POST /v1/me/notices/{id}/seen) and shows the next. The player reads the reason as staff wrote it, never who.
// The room's own line for the same warning reads "Warning from the Retrocycles staff: <reason>".
import { useCallback, useEffect, useRef, useState, type KeyboardEvent as ReactKeyboardEvent } from "react";
import { t } from "../i18n";
import { getMyNotices, markNoticeSeen, type StaffNotice } from "../platform/client";
import type { PlatformState } from "../platform/types";

export function useStaffNotices(platform: PlatformState): { notice: StaffNotice | null; confirm(): void } {
  const [notices, setNotices] = useState<StaffNotice[]>([]);
  const apiUrl = platform.mode === "platform" ? platform.apiUrl : null;
  const userId = platform.mode === "platform" && platform.config.features.moderation ? platform.user?.id ?? null : null;

  useEffect(() => {
    setNotices([]);
    if (!apiUrl || !userId) return;
    let live = true;
    getMyNotices(apiUrl).then(
      (r) => { if (live) setNotices(Array.isArray(r?.notices) ? r.notices : []); },
      () => {} // an older platform (404) or no network: nothing to show; the next start asks again
    );
    return () => { live = false; };
  }, [apiUrl, userId]);

  const notice = notices[0] ?? null;
  const confirm = useCallback(() => {
    if (!notice || !apiUrl) return;
    setNotices((list) => list.filter((n) => n.id !== notice.id));
    // a failed save shows it again at the next start
    markNoticeSeen(apiUrl, notice.id).catch(() => {});
  }, [notice, apiUrl]);
  return { notice, confirm };
}

// the notice takes the focus when it comes: a key pressed for something else just before (Enter in a menu) must not
// confirm it unread, so the keys confirm only this long after it shows
export const NOTICE_KEYS_AFTER_MS = 500;

export function noticeKeysOpen(shownAt: number, now: number): boolean {
  return now - shownAt >= NOTICE_KEYS_AFTER_MS;
}

export function StaffNoticeView({ notice, onConfirm }: { notice: StaffNotice; onConfirm(): void }) {
  const ok = useRef<HTMLButtonElement>(null);
  const shownAt = useRef(performance.now());
  useEffect(() => {
    shownAt.current = performance.now();
    ok.current?.focus({ preventScroll: true });
  }, [notice.id]);

  // the page's keys here (data-aa-keys): the client takes Enter and Space otherwise; Esc does not close it
  const keys = (e: ReactKeyboardEvent<HTMLDivElement>) => {
    e.stopPropagation();
    if (e.key === "Enter" || e.key === " ") {
      e.preventDefault();
      if (!e.repeat && noticeKeysOpen(shownAt.current, performance.now())) onConfirm();
    } else if (e.key === "Tab" || e.key === "Escape") e.preventDefault();
  };

  return (
    <div className="staff-notice" id="staff-notice" role="alertdialog" aria-modal="true" aria-labelledby="staff-notice-title"
      aria-describedby="staff-notice-reason" data-aa-keys="page" onKeyDown={keys}>
      <p className="staff-notice-title" id="staff-notice-title">{t("home.staff.title")}</p>
      <p className="staff-notice-reason" id="staff-notice-reason">{notice.reason}</p>
      <button className="staff-notice-ok" id="staff-notice-ok" type="button" ref={ok}
        onClick={(e) => {
          // a click the keyboard made (detail 0) waits as the keys do
          if (e.detail === 0 && !noticeKeysOpen(shownAt.current, performance.now())) return;
          onConfirm();
        }}>
        {t("home.staff.ok")}
      </button>
    </div>
  );
}
