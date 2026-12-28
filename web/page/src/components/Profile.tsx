// The Profile: who is playing and
// their account, opened from the chip: a full-height square sheet on the right edge hung
// from the chip, the in-game menu's grammar mirrored. Its plate is the player: the swatch,
// the name as an input (PLAYER_1: the name the game shows) and a sentence saying who that
// is to the platform (a guest, an account, nobody). Under it one view at a time: home (the
// level, its bar and four numbers, then a guest's SAVE YOUR PROGRESS, or an account's
// lanes), sign in, save your progress (sign up), forgot password, a new password (emailed
// link), the handle after an external sign-up, the account's details, change password,
// sessions, Linked IDs (features.linking), game passwords (features.gamePasswords), "Link
// <provider> to <handle>?", and the result of an
// emailed confirmation link. Whatever has the focus fills near-black and shows a short ink
// bar at its left edge (profile.css); the cyan trail is the home menu's alone. Esc steps
// back to home, then closes (App.tsx calls back()). Only platform/ talks to the platform; this component calls it and keeps the store
// (platform/session.ts) up to date, so the chip, the page's data-platform-user and the
// next connect's login token follow at once.
import { forwardRef, useCallback, useEffect, useImperativeHandle, useRef, useState, type ReactNode } from "react";
import { DISCORD } from "../links";
import { claim } from "../platform/analytics";
import * as api from "../platform/client";
import { onExternalResult, openExternalPopup, resultExpected } from "../platform/external";
import { answerCheck } from "../platform/linking";
import { communityChoiceOf, communityLoginOf, playAsWanted } from "../platform/communityLogin";
import { plainGid } from "../platform/gameNames";
import { progressionOn, refreshProgression, useProgression } from "../platform/progression";
import { loadPageConfig, refreshPlatformUser, setPlatformUser } from "../platform/session";
import { desktopDeviceSignIn, desktopPasswordSignIn, desktopSignIn, DesktopSignInStopped, desktopSignUp, stopBrowserSignIn } from "../platform/desktopSignIn";
import { isDesktop } from "../aa/host/interface";
import { offlineNow } from "../offline";
import type { AccountInfo, ExternalResult, GamePasswordInfo, LinkedIdInfo, PendingLink, PlatformState, PlatformUser, ProviderInfo, SessionInfo } from "../platform/types";
import { randomName, signedInName } from "../player";
import { typedName } from "../nameRules";
import { SHARED_COMPUTER_KEY } from "./Settings";
import { ColorInput } from "./ColorInput";
import { SheetClose } from "./SheetClose";
import { PlateSwatch, type PlateColour } from "./profile/colour";
import { Notice, focusFirstInvalid } from "./profile/bits";
import { removedLoginNames } from "../platform/confirmLink";
import { ForgotForm, HandleForm, PasswordForm, ResetForm, SignInForm, SignUpForm, type FieldErrors, type SignUpValues } from "./profile/forms";
import { externalText, fieldTexts, problemText } from "./profile/messages";
import { t } from "../i18n";
import { AccountHome, AccountView, ConfirmLink, GamePasswords, GuestHome, LinkedIds, Sessions, Verified, type LoginChoice } from "./profile/views";


// Settings' "this is a shared computer" (localStorage, a bare flag; blocked storage: no)
function sharedComputer(): boolean {
  try {
    return window.localStorage.getItem(SHARED_COMPUTER_KEY) === "1";
  } catch {
    return false;
  }
}

export type ProfileView = "home" | "signin" | "signup" | "forgot" | "reset" | "verify" | "handle" | "account" | "password" | "sessions" | "linked" | "game-passwords" | "confirm";

// an emailed link the page was opened with (App.tsx reads it from the URL and removes it)
export interface ProfileIntent {
  kind: "verify-email" | "reset-password";
  userId: string;
  token: string;
}

export interface ProfileHandle {
  // Esc: true when it stepped back inside the stage, false when the stage should close
  back(): boolean;
  // a provider's sign-in started from another screen (a tournament's sign-up): called in the press, so its popup opens
  signInWith(provider: string): void;
}

interface ProfileProps {
  shown: boolean; // rendered (outlives `open` by the shrink)
  open: boolean; // the sheet is out (it grows down from the chip, and back into it)
  platform: PlatformState;
  inGame: boolean;
  name: string;
  rawName?: string; // PLAYER_1 with its colour codes: what the plate edits, so they survive
  onName(value: string): string; // write PLAYER_1
  onTypedName?(value: string): string; // a name typed in the plate (checked first; else onName)
  nameRefused?: { name: string; at: number } | null; // the last typed name the platform refused
  intent: ProfileIntent | null;
  onIntentTaken(): void;
  // the view to open on instead of home ("save your progress" in the match summary: signup)
  startView?: ProfileView | null;
  onSignedIn?(): void; // a sign-in is done, its handle chosen: the screen that asked for it goes on
  onWantOpen(): void; // a popup result arrived while the stage was closed
  onClose(): void; // the head's close cell, clicked
  colour: PlateColour | null; // the cycle colour the swatch sets (null: no client yet)
  // the login game servers get (rc.communityLogin, communityLogin.ts): Linked IDs' choice. The value as stored (null:
  // nothing chosen), and its setter
  communityLogin?: { value: string | null; set(value: string): void } | null;
}

type FocusTarget = "name" | "name-select" | "body";

export const Profile = forwardRef<ProfileHandle, ProfileProps>(function Profile(props, ref) {
  const { shown, open, platform, inGame, name, rawName, onName, intent, onIntentTaken, startView, onSignedIn, onWantOpen, onClose, colour } = props;
  const apiUrl = platform.mode === "platform" ? platform.apiUrl : null;
  const user = platform.mode === "platform" ? platform.user : null;
  const accounts = platform.mode === "platform" && platform.config.features.accounts;
  const providers: ProviderInfo[] = platform.mode === "platform" ? platform.config.providers ?? [] : [];
  const authority = platform.mode === "platform" ? platform.config.authority : "";
  const isAccount = !!user && !user.isGuest;
  // Linked IDs: what the platform offers
  const linking = platform.mode === "platform" && !!platform.config.features.linking;
  const linkByPassword = platform.mode === "platform" && !!platform.config.features.linking && !!platform.config.features.linkByPassword;
  // Game passwords are retired (the game logs in with a one-time password by itself, communityLogin.ts): none is made or
  // shown again. An account that still has some sees them in their lane, to revoke them; any other account sees no lane
  const gamePasswordsFeature = platform.mode === "platform" && !!platform.config.features.gamePasswords;

  const [view, setView] = useState<ProfileView>("home");
  const [account, setAccount] = useState<AccountInfo | null>(null);
  const [sessions, setSessions] = useState<SessionInfo[] | null>(null);
  const [linkedIds, setLinkedIds] = useState<LinkedIdInfo[] | null>(null);
  const [gamePasswords, setGamePasswords] = useState<GamePasswordInfo[] | null>(null);
  const gamePasswordsOn = gamePasswordsFeature && !!gamePasswords?.length;
  const [pending, setPending] = useState<PendingLink | null>(null);
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [fields, setFields] = useState<FieldErrors>({});
  const [notice, setNotice] = useState<string | null>(null);
  // "this is a shared computer" left the forms for Settings, PLAYER, THIS
  // BROWSER: kept for this browser, it shapes every sign-in from here
  const shared = sharedComputer();
  const [waiting, setWaiting] = useState<string | null>(null);
  const [prefill, setPrefill] = useState<{ login: string; password: string } | null>(null);
  const [forgot, setForgot] = useState<{ email: string; sent: boolean }>({ email: "", sent: false });
  const [reset, setReset] = useState<{ userId: string; token: string; expired: boolean } | null>(null);
  const [verify, setVerify] = useState<"pending" | "ok" | "failed">("pending");
  const plateName = rawName ?? name;
  const [draft, setDraft] = useState(plateName);
  const [focusTick, setFocusTick] = useState(0);
  const [tints, setTints] = useState(false); // the swatch's colour tray

  const titleRef = useRef<HTMLInputElement>(null);
  const bodyRef = useRef<HTMLDivElement>(null);
  const focusTarget = useRef<FocusTarget>("name");
  // guest: the popup started from a guest session (a claim, for the usage events)
  const popup = useRef<{ provider: string; mode: "signin" | "link"; userId: string | null; guest: boolean; at: number } | null>(null);
  // when this tab last opened a sign-in popup (external.ts resultExpected); kept when the sheet closes
  const popupAt = useRef<number | null>(null);
  const intentTaken = useRef(false); // an emailed link chose the first view, not "home"

  useEffect(() => setDraft(plateName), [plateName]);

  const providerName = useCallback((id: string | undefined) => providers.find((p) => p.id === id)?.name ?? id ?? t("profile.theProvider"), [providers]);

  // ---- view changes and focus --------------------------------------------------------

  const go = useCallback((next: ProfileView, say: string | null = null, focus: FocusTarget = "body") => {
    setView(next);
    setError(null);
    setFields({});
    setNotice(say);
    focusTarget.current = focus;
    setFocusTick((n) => n + 1);
  }, []);

  // the focus follows the view: the view's first field or action (data-first), else the
  // name. Never while a game runs (the page does not take the focus from the game).
  useEffect(() => {
    if (!shown || inGame) return;
    const id = window.requestAnimationFrame(() => {
      const target = focusTarget.current;
      if (target !== "body") {
        titleRef.current?.focus({ preventScroll: true });
        if (target === "name-select") titleRef.current?.select();
        else titleRef.current?.setSelectionRange(titleRef.current.value.length, titleRef.current.value.length);
        return;
      }
      const body = bodyRef.current;
      const first = body?.querySelector<HTMLElement>("[data-first]:not([disabled])") ?? body?.querySelector<HTMLElement>("input, button:not([disabled])");
      first?.focus({ preventScroll: true });
      first?.scrollIntoView?.({ block: "nearest" });
    });
    return () => window.cancelAnimationFrame(id);
  }, [shown, focusTick, inGame]);

  // opening the stage: home, focus in the name (renaming is "the chip, type, Enter")
  useEffect(() => {
    if (!shown) {
      popup.current = null;
      setWaiting(null);
      return;
    }
    if (!intentTaken.current) {
      if (startView) go(startView);
      else go("home", null, "name");
    }
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [shown]);

  // a view taller than the body scrolls inside it; while there is more below, the body
  // says so (data-more: its foot fades, profile.css)
  useEffect(() => {
    const body = bodyRef.current;
    if (!body || !shown) return;
    const mark = () => body.toggleAttribute("data-more", body.scrollTop + body.clientHeight < body.scrollHeight - 2);
    mark();
    const watch = new ResizeObserver(mark);
    watch.observe(body);
    for (const child of Array.from(body.children)) watch.observe(child);
    body.addEventListener("scroll", mark, { passive: true });
    return () => {
      watch.disconnect();
      body.removeEventListener("scroll", mark);
    };
  }, [shown, view]);

  // ---- the account ----------------------------------------------------------------

  const loadAccount = useCallback(async (): Promise<AccountInfo | null> => {
    if (!apiUrl) return null;
    try {
      const a = await api.getAccount(apiUrl);
      setAccount(a);
      return a;
    } catch (e) {
      if (e instanceof api.PlatformError && e.status === 401) await refreshPlatformUser();
      setAccount(null);
      return null;
    }
  }, [apiUrl]);

  useEffect(() => {
    if (!shown || !isAccount) {
      if (!isAccount) setAccount(null);
      return;
    }
    void loadAccount();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [shown, isAccount, user?.id, user?.gid]);

  // back in this tab (a confirmation link opened elsewhere, another tab signed out):
  // the account again while the stage is up
  useEffect(() => {
    if (!shown) return;
    const again = () => {
      if (document.visibilityState !== "visible") return;
      void refreshPlatformUser().then((u) => {
        if (u && !u.isGuest) void loadAccount();
      });
    };
    document.addEventListener("visibilitychange", again);
    return () => document.removeEventListener("visibilitychange", again);
  }, [shown, loadAccount]);

  // the player's level, XP and stats (platform/progression.ts), fresh whenever the stage opens
  const showProgress = progressionOn(platform);
  const progression = useProgression();
  useEffect(() => {
    if (shown && showProgress) void refreshProgression();
  }, [shown, showProgress, user?.id]);

  // ---- calls ------------------------------------------------------------------------

  // one call at a time; a failure becomes the reversed cell and the field texts
  const run = useCallback(async <T,>(work: () => Promise<T>): Promise<T | undefined> => {
    setBusy(true);
    setError(null);
    try {
      return await work();
    } catch (e) {
      const f = fieldTexts(e);
      setFields(f);
      setError(problemText(e));
      if (Object.keys(f).length) focusFirstInvalid();
      console.info("platform: " + String(e instanceof Error ? e.message : e));
      if (e instanceof api.PlatformError && e.status === 401 && !e.code) void refreshPlatformUser();
      return undefined;
    } finally {
      setBusy(false);
    }
  }, []);

  // someone else is playing now: a guest gets their name or a new one; an account keeps the
  // name played under (signedInName, once the handle is known). Never the account's name:
  // external sign-in fills that from the Google full name or the Discord name
  const playing = rawName ?? name;
  const become = useCallback(
    (next: PlatformUser | null, guestName?: string) => {
      setPlatformUser(next);
      setAccount(null);
      setSessions(null);
      // the desktop client keeps the player's name: no guests there, and PLAYER_1 is theirs
      if ((!next || next.isGuest) && !isDesktop()) onName(guestName ?? randomName());
    },
    [onName]
  );

  const afterSignIn = useCallback(
    async (next: PlatformUser, say: string) => {
      become(next);
      setPrefill(null);
      const a = await loadAccount();
      if (!a?.needsHandle) onName(signedInName(playing, next.handle));
      if (a?.needsHandle) return go("handle", null);
      go("home", say);
      onSignedIn?.();
    },
    [become, go, loadAccount, onName, onSignedIn, playing]
  );

  // guest -> account (usage events): only from a guest session, only the method and kind
  const signIn = (login: string, password: string) =>
    apiUrl &&
    run(async () => {
      const guest = !!user?.isGuest;
      if (guest) claim(false, "password", "signin");
      // the desktop client keeps no cookie: a device session, as the browser's sign-in gives
      const next = isDesktop() ? await desktopPasswordSignIn(apiUrl, login, password) : await api.signIn(apiUrl, login, password, shared);
      if (guest) claim(true, "password", "signin");
      await afterSignIn(next, t("profile.notice.signedInAs", { gid: next.gid }));
    });

  const signUp = (v: SignUpValues) =>
    apiUrl &&
    run(async () => {
      const guest = !!user?.isGuest;
      if (guest) claim(false, "password", "signup");
      const body = { email: v.email, handle: v.handle, name: v.name || undefined, password: v.password, newsEmails: v.newsEmails };
      const next = isDesktop() ? await desktopSignUp(apiUrl, body) : await api.register(apiUrl, { ...body, sharedComputer: shared });
      if (guest) claim(true, "password", "signup");
      await afterSignIn(next, t("profile.notice.created", { gid: next.gid, email: v.email }));
    });

  const sendForgot = (email: string) =>
    apiUrl &&
    run(async () => {
      await api.forgotPassword(apiUrl, email);
      setForgot({ email, sent: true });
      setNotice(t("profile.notice.resetSent"));
    });

  const setNewPassword = (password: string) => {
    if (!apiUrl || !reset) return;
    void run(async () => {
      try {
        await api.resetPassword(apiUrl, reset.userId, reset.token, password);
      } catch (e) {
        if (e instanceof api.PlatformError && e.code === "invalid_token") setReset({ ...reset, expired: true });
        throw e;
      }
      setReset(null);
      await refreshPlatformUser(); // this browser may have been one of the account's sessions
      setPrefill({ login: "", password });
      go("signin", t("profile.notice.passwordReset"));
    });
  };

  const setHandle = (handle: string, newsEmails?: boolean) =>
    apiUrl &&
    run(async () => {
      const next = await api.chooseHandle(apiUrl, handle, newsEmails);
      setPlatformUser(next);
      // a name the page gave, kept while the handle was only suggested, becomes the handle
      onName(signedInName(playing, next.handle));
      await loadAccount();
      go("home", t("profile.notice.yourId", { gid: next.gid }));
      onSignedIn?.();
    });

  const changePassword = (current: string | null, next: string) =>
    apiUrl &&
    run(async () => {
      await api.changePassword(apiUrl, current, next);
      await loadAccount();
      go("home", current === null ? t("profile.notice.passwordAdded") : t("profile.notice.passwordChanged"));
    });

  const resend = () =>
    apiUrl &&
    run(async () => {
      await api.resendVerification(apiUrl);
      setNotice(account?.email ? t("profile.notice.sentAgainTo", { email: account.email }) : t("profile.notice.sentAgain"));
    });

  // the home's one-time question; either answer is kept, so it is not asked again
  const newsAsk = (on: boolean) =>
    apiUrl &&
    run(async () => {
      await api.setNewsEmails(apiUrl, on, "ask");
      setAccount((a) => a && { ...a, newsEmails: on, newsEmailsAsk: false });
      go("home", on ? t("profile.notice.newsOn") : t("profile.notice.newsAskNo"));
    });

  const news = (on: boolean) =>
    apiUrl &&
    run(async () => {
      await api.setNewsEmails(apiUrl, on, DISCORD ? "discord" : "account");
      setAccount((a) => a && { ...a, newsEmails: on });
      setNotice(on ? t("profile.notice.newsOn") : t("profile.notice.newsOff"));
    });

  const unlink = (p: ProviderInfo) =>
    apiUrl &&
    run(async () => {
      await api.unlinkProvider(apiUrl, p.id);
      await loadAccount();
      setNotice(t("profile.notice.unlinked", { name: p.name }));
    });

  const showSessions = () => {
    if (!apiUrl) return;
    setSessions(null);
    go("sessions");
    void run(async () => setSessions(await api.getSessions(apiUrl)));
  };

  // ---- Linked IDs ---------------------------------------------------------------------

  const showLinked = () => {
    setLinkedIds(null);
    go("linked");
    if (apiUrl && isAccount) void run(async () => setLinkedIds(await api.getLinkedIds(apiUrl)));
  };

  // the login game servers get: the account's own or a linked old ID (communityLogin.ts communityChoiceOf; null when
  // the platform names no community authority)
  const communityAccount = platform.mode === "platform" ? communityLoginOf(user, platform.config) : null;
  let loginChoice: LoginChoice | null = null;
  if (communityAccount && props.communityLogin) {
    const choice = communityChoiceOf(props.communityLogin.value, communityAccount, linkedIds);
    loginChoice = { account: communityAccount, chosen: choice.kind === "off" ? null : choice.kind === "account" ? "account" : choice.login, kept: isDesktop() };
  }
  // the choice is the ID LOG IN sends, and in the desktop client also the ID our rooms see ("play as": rooms that take
  // the login token)
  const chooseLogin = (value: string) => {
    props.communityLogin?.set(value);
    const said = t("profile.linked.chosen", { gid: value === "account" ? communityAccount ?? "" : plainGid(value) });
    if (!apiUrl || !isDesktop()) return setNotice(said);
    void run(async () => {
      await api.setPlayAs(apiUrl, value === "account" ? null : value);
      setLinkedIds(await api.getLinkedIds(apiUrl));
      setNotice(said);
    });
  };

  // after a link or an unlink: the desktop client's "play as" follows the ID now in use (playAsWanted), as a selection
  // sets it; the list as it is after that
  const linkedInUse = async (url: string) => {
    const ids = await api.getLinkedIds(url);
    if (!isDesktop() || !communityAccount || !props.communityLogin) return ids;
    const want = playAsWanted(communityChoiceOf(props.communityLogin.value, communityAccount, ids), ids);
    if (!want) return ids;
    await api.setPlayAs(url, want.gid);
    return api.getLinkedIds(url);
  };

  // the old id and its password: the platform hands over the authority's method and a salt, the
  // answer is made here (platform/linking.ts) and only it is sent
  const linkWithPassword = (gid: string, password: string) =>
    apiUrl &&
    run(async () => {
      const check = await api.startLinkCheck(apiUrl, gid);
      const linked = await api.finishLinkCheck(apiUrl, check.check, answerCheck(check, password));
      setLinkedIds(await linkedInUse(apiUrl));
      setNotice(t("profile.notice.idLinked", { gid: plainGid(linked.gid) }));
      setFocusTick((n) => n + 1);
    });

  const unlinkGid = (gid: string) =>
    apiUrl &&
    run(async () => {
      try {
        await api.unlinkId(apiUrl, gid);
      } catch (e) {
        if (!(e instanceof api.PlatformError && e.code === "not_linked")) throw e;
      }
      setLinkedIds(await linkedInUse(apiUrl));
      setNotice(t("profile.notice.unlinked", { name: plainGid(gid) }));
      setFocusTick((n) => n + 1);
    });

  // ---- game passwords ------------------------------------------------------------------

  // the account's game passwords, read as the sheet opens: the lane shows only while there are some
  useEffect(() => {
    if (!shown || !isAccount || !gamePasswordsFeature || !apiUrl) return;
    let live = true;
    api.getGamePasswords(apiUrl).then(
      (list) => {
        if (live) setGamePasswords(list);
      },
      () => {} // the lane stays as it was
    );
    return () => {
      live = false;
    };
  }, [shown, isAccount, gamePasswordsFeature, apiUrl]);

  const showGamePasswords = () => {
    go("game-passwords");
    if (apiUrl) void run(async () => setGamePasswords(await api.getGamePasswords(apiUrl)));
  };

  const revokeGamePassword = (p: GamePasswordInfo) =>
    apiUrl &&
    run(async () => {
      try {
        await api.revokeGamePassword(apiUrl, p.id);
      } catch (e) {
        if (!(e instanceof api.PlatformError && e.code === "game_password_not_found")) throw e;
      }
      setGamePasswords(await api.getGamePasswords(apiUrl));
      setNotice(t("profile.notice.gamePasswordRevoked", { label: p.label }));
      setFocusTick((n) => n + 1);
    });

  // the desktop client: the player's own browser signs in
  const signInWithBrowser = () =>
    apiUrl &&
    run(async () => {
      setNotice(t("profile.desktop.waiting"));
      try {
        const next = await desktopSignIn(apiUrl, (await loadPageConfig()).siteUrl);
        await afterSignIn(next, t("profile.notice.yourId", { gid: next.gid }));
      } catch (e) {
        setNotice(null);
        if (e instanceof DesktopSignInStopped) {
          if (e.why !== "switched") setError(desktopStopText(e.why));
        } else throw e;
      }
    });

  // Discord or Google from the desktop client's forms: the player's own browser signs in, and home shows the wait with the code lane
  const providerSignIn = (p: ProviderInfo) => {
    if (!isDesktop()) return external(p, "signin");
    go("home");
    void signInWithBrowser();
  };

  // the fallback: a short code the player types on the site, in any browser
  const [deviceCode, setDeviceCode] = useState<{ code: string; site: string } | null>(null);
  const deviceStop = useRef<AbortController | null>(null);
  const desktopStopText = (why: DesktopSignInStopped["why"]) =>
    why === "timeout" ? t("profile.desktop.timeout") : why === "cancelled" ? t("profile.desktop.cancelled") : why === "denied" ? t("profile.desktop.denied") : t("profile.desktop.failed");
  const signInWithCode = () => {
    if (!apiUrl) return;
    stopBrowserSignIn();
    // after the browser's wait has ended and let go of the busy state
    window.setTimeout(() => {
      void run(async () => {
        setNotice(null);
        const stop = new AbortController();
        deviceStop.current = stop;
        const site = (await loadPageConfig()).siteUrl.replace(/^https?:\/\//, "").replace(/\/+$/, "") + "/#device";
        try {
          const next = await desktopDeviceSignIn(apiUrl, (code) => setDeviceCode({ code, site }), stop.signal);
          setDeviceCode(null);
          await afterSignIn(next, t("profile.notice.yourId", { gid: next.gid }));
        } catch (e) {
          setDeviceCode(null);
          if (!(e instanceof DesktopSignInStopped)) throw e;
          if (!stop.signal.aborted) setError(desktopStopText(e.why));
        }
      });
    }, 0);
  };
  useEffect(() => () => deviceStop.current?.abort(), []);

  const signOut = (say = t("profile.notice.signedOut")) =>
    apiUrl &&
    run(async () => {
      await api.logout(apiUrl);
      become(null);
      go("home", isDesktop() ? t("profile.notice.signedOutDesktop") : say);
    });

  const revoke = (s: SessionInfo) => {
    if (!apiUrl) return;
    if (s.current) return void signOut();
    void run(async () => {
      try {
        await api.revokeSession(apiUrl, s.id);
      } catch (e) {
        if (!(e instanceof api.PlatformError && e.code === "session_not_found")) throw e;
      }
      setSessions(await api.getSessions(apiUrl));
      setNotice(t("profile.notice.signedOutDevice", { device: s.device || t("profile.notice.thatBrowser") }));
      setFocusTick((n) => n + 1);
    });
  };

  const everywhere = () =>
    apiUrl &&
    run(async () => {
      await api.logoutAll(apiUrl);
      become(null);
      go("home", isDesktop() ? t("profile.notice.signedOutAllDesktop") : t("profile.notice.signedOutAll"));
    });

  const newPlayer = () =>
    apiUrl &&
    run(async () => {
      const name = randomName();
      const next = await api.newPlayer(apiUrl, name);
      become(next, name);
      go("home", t("profile.notice.newGuest"), "name-select");
    });

  // with the account's password, or without it (null): then the notice says what the platform removed
  const confirm = (password: string | null) =>
    apiUrl &&
    run(async () => {
      let result: Awaited<ReturnType<typeof api.confirmLink>>;
      try {
        result = await api.confirmLink(apiUrl, password);
      } catch (e) {
        if (!(password && e instanceof api.PlatformError && e.status === 401 && e.code === "invalid_credentials")) throw e;
        setFields({ confirmPassword: t("profile.confirm.wrongPassword") }); // the link still waits: try again
        focusFirstInvalid();
        return;
      }
      const { user: next, removed } = result;
      setPending(null);
      const say = [pending ? t("profile.notice.providerLinkedSignedIn", { provider: pending.providerName, gid: next.gid }) : t("profile.notice.signedInAs", { gid: next.gid })];
      if (removed?.password) say.push(t("profile.notice.linkRemovedPassword"));
      if (removed?.logins.length) say.push(t("profile.notice.linkRemovedLogins", { providers: removedLoginNames(removed.logins, providers).join(", ") }));
      if (removed?.sessions) say.push(t("profile.notice.linkSessionsEnded", { n: removed.sessions }));
      if (removed?.password) say.push(t("profile.notice.linkSetPassword"));
      await afterSignIn(next, say.join(" "));
    });

  // ---- external sign-in (popup) ----------------------------------------------------------

  const external = (p: ProviderInfo, mode: "signin" | "link") => {
    if (!apiUrl) return;
    setError(null);
    // the desktop client: Google refuses an embedded webview and the provider's page needs the site's cookie, so a link happens on
    // the site, in the player's own browser, for the account signed in there
    if (isDesktop()) {
      void loadPageConfig().then(({ siteUrl }) => {
        window.open(siteUrl.replace(/\/+$/, "") + "/", "_blank");
        setNotice(t("profile.desktop.linkInBrowser", { provider: p.name, handle: user?.handle ?? "" }));
        setFocusTick((n) => n + 1);
      });
      return;
    }
    const guest = mode === "signin" && !!user?.isGuest;
    if (guest) claim(false, p.id, "signin");
    popup.current = { provider: p.id, mode, userId: user?.id ?? null, guest, at: Date.now() };
    popupAt.current = Date.now();
    openExternalPopup(api.externalStartUrl(apiUrl, p.id, mode, mode === "signin" && shared));
    setWaiting(p.name);
  };

  const onResult = useRef<(r: ExternalResult) => void>(() => {});
  onResult.current = (r: ExternalResult) => {
    // a result this tab did not ask for (another tab's popup, a relay page opened by hand): nothing to show
    if (!resultExpected(popupAt.current, Date.now())) return;
    popupAt.current = null;
    const started = popup.current;
    popup.current = null;
    setWaiting(null);
    if (!shown && !inGame) onWantOpen();
    const name = providerName(r.provider);
    if (r.status === "error") {
      setError(externalText(r.error));
      setFocusTick((n) => n + 1);
      return;
    }
    if (!apiUrl) return;
    void run(async () => {
      if (r.status === "confirm_link") {
        const p = await api.getPendingLink(apiUrl);
        if (!p) throw new api.PlatformError("no pending link", 404, "no_pending_link");
        setPending(p);
        go("confirm");
        return;
      }
      if (r.status === "linked") {
        await loadAccount();
        go("home", t("profile.notice.linked", { name }));
        return;
      }
      const next = await api.getMe(apiUrl);
      if (!next) throw new api.PlatformError("not signed in", 401, "external_failed");
      // the guest became the account (a new one: same id) or was merged into an existing one
      if (started?.guest && r.provider) claim(true, r.provider, next.id === started.userId ? "signup" : "signin");
      become(next);
      const a = await loadAccount();
      if (!r.needsHandle && !a?.needsHandle) onName(signedInName(playing, next.handle));
      if (r.needsHandle || a?.needsHandle) return go("handle");
      go("home", t("profile.notice.signedInWith", { provider: name, gid: next.gid }));
      onSignedIn?.();
    });
  };

  useEffect(() => {
    if (!apiUrl) return;
    return onExternalResult(new URL(apiUrl).origin, (r) => onResult.current(r));
  }, [apiUrl]);

  // no message came (no BroadcastChannel, the relay not configured): when this window
  // gets the focus back, ask the platform what happened
  useEffect(() => {
    if (!waiting || !apiUrl) return;
    let timer = 0;
    const check = () => {
      window.clearTimeout(timer);
      timer = window.setTimeout(async () => {
        const started = popup.current;
        if (!started) return;
        const pendingLink = await api.getPendingLink(apiUrl).catch(() => null);
        if (!popup.current) return;
        if (pendingLink) return onResult.current({ type: "rc-auth", status: "confirm_link", provider: started.provider });
        const now = await api.getMe(apiUrl).catch(() => null);
        if (!popup.current) return;
        if (now && !now.isGuest && (now.id !== started.userId || started.mode === "link"))
          onResult.current({ type: "rc-auth", status: started.mode === "link" ? "linked" : "signed_in", provider: started.provider });
      }, 2500);
    };
    window.addEventListener("focus", check);
    return () => {
      window.removeEventListener("focus", check);
      window.clearTimeout(timer);
    };
  }, [waiting, apiUrl]);

  // ---- emailed links ------------------------------------------------------------------

  useEffect(() => {
    if (!intent || !shown || !apiUrl) return;
    intentTaken.current = true;
    onIntentTaken();
    if (intent.kind === "reset-password") {
      setReset({ userId: intent.userId, token: intent.token, expired: false });
      go("reset");
      return;
    }
    setVerify("pending");
    go("verify");
    void (async () => {
      setBusy(true);
      try {
        await api.verifyEmail(apiUrl, intent.userId, intent.token);
        setVerify("ok");
        if (isAccount) await loadAccount();
      } catch (e) {
        setError(problemText(e));
        setVerify("failed");
      } finally {
        setBusy(false);
        setFocusTick((n) => n + 1);
      }
    })();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [intent, shown, apiUrl]);
  useEffect(() => {
    if (!shown) {
      intentTaken.current = false;
      setTints(false);
    }
  }, [shown]);

  // ---- Esc ------------------------------------------------------------------------

  useImperativeHandle(ref, () => ({
    back() {
      if (tints) {
        setTints(false);
        return true;
      }
      if (view === "home") return false;
      go(backOf(view));
      return true;
    },
    signInWith(id) {
      const p = providers.find((x) => x.id === id);
      if (p) providerSignIn(p);
    }
  }));

  // ---- the sheet --------------------------------------------------------------------

  // the name before an input method's composition started
  const composedFrom = useRef("");
  const commitName = () => {
    const next = (props.onTypedName ?? onName)(draft);
    setDraft(next);
  };

  // a typed name the platform refused: the plate is back to the old one, the notice says why
  const refusedAt = props.nameRefused?.at;
  useEffect(() => {
    if (refusedAt && props.nameRefused) setNotice(t("profile.notice.nameNotAllowed", { name: props.nameRefused.name }));
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [refusedAt]);

  let who: string;
  // the desktop client with no network connection: the name still works in Training; the account comes back with the connection
  if (offlineNow()) who = t("home.offline.line");
  else if (platform.mode !== "platform" || !accounts) who = platform.mode === "community" ? t("profile.who.communityNoAccounts") : t("profile.who.community");
  else if (!user) who = isDesktop() ? t("profile.who.desktopNobody") : t("profile.who.nobody");
  else if (user.isGuest) who = t("profile.who.guest");
  else who = t("profile.who.account", { gid: user.gid });

  const common = { busy, error, fields, onFields: setFields };

  let body: ReactNode = null;
  if (platform.mode === "platform" && accounts) {
    if (view === "home")
      body =
        user && !user.isGuest ? (
          <AccountHome
            progression={showProgress ? progression : null}
            account={account}
            busy={busy}
            error={error}
            linked={linking}
            gamePasswords={gamePasswordsOn}
            onAccount={() => go("account")}
            onLinked={showLinked}
            onGamePasswords={showGamePasswords}
            onSessions={showSessions}
            onSignOut={() => void signOut()}
            onNewsAsk={newsAsk}
          />
        ) : (
          <GuestHome
            progression={showProgress && user ? progression : null}
            user={user}
            busy={busy}
            error={error}
            linked={linking}
            desktop={isDesktop()}
            onSignUp={() => go("signup")}
            onSignIn={() => go("signin")}
            onBrowser={() => void signInWithBrowser()}
            deviceCode={deviceCode}
            onUseCode={signInWithCode}
            onCancelCode={() => deviceStop.current?.abort()}
            onNewPlayer={newPlayer}
            onLinked={showLinked}
          />
        );
    else if (view === "signin")
      body = (
        <SignInForm
          {...common}
          isGuest={!!user?.isGuest}
          providers={providers}
          prefill={prefill}
          waiting={waiting}
          onSubmit={signIn}
          onForgot={(email) => {
            setForgot({ email, sent: false });
            go("forgot");
          }}
          onSignUp={() => go("signup")}
          onProvider={providerSignIn}
        />
      );
    else if (view === "signup")
      body = (
        <SignUpForm
          {...common}
          isGuest={!!user?.isGuest}
          authority={authority}
          name={name}
          providers={providers}
          waiting={waiting}
          onSubmit={signUp}
          onSignIn={() => go("signin")}
          onProvider={providerSignIn}
        />
      );
    else if (view === "forgot") body = <ForgotForm {...common} email={forgot.email} sent={forgot.sent} onSubmit={sendForgot} onBack={() => go("signin")} />;
    else if (view === "reset")
      body = (
        <ResetForm
          {...common}
          expired={!!reset?.expired}
          onSubmit={setNewPassword}
          onNewLink={() => {
            setForgot({ email: "", sent: false });
            go("forgot");
          }}
        />
      );
    else if (view === "verify") body = <Verified state={verify} error={error} onDone={() => go("home")} />;
    else if (view === "handle")
      body = (
        <HandleForm
          {...common}
          suggested={account?.handle ?? user?.handle ?? ""}
          authority={authority}
          offerNews={!DISCORD && !!account?.email && account.newsEmailsAsk === true}
          onSubmit={setHandle}
        />
      );
    else if (view === "account" && user && !user.isGuest)
      body = (
        <AccountView
          user={user}
          account={account}
          providers={providers}
          busy={busy}
          error={error}
          onHandle={() => go("handle")}
          onResend={resend}
          onPassword={() => go("password")}
          onNews={news}
          onLink={(p) => external(p, "link")}
          onUnlink={unlink}
          onBack={() => go("home")}
        />
      );
    else if (view === "password") body = <PasswordForm {...common} hasPassword={!!account?.hasPassword} onSubmit={changePassword} onBack={() => go("account")} />;
    else if (view === "sessions")
      body = <Sessions sessions={sessions} busy={busy} error={error} onRevoke={revoke} onEverywhere={everywhere} onBack={() => go("home")} />;
    else if (view === "linked" && linking)
      body = (
        <LinkedIds
          account={isAccount}
          ids={linkedIds}
          byPassword={linkByPassword}
          login={loginChoice}
          busy={busy}
          error={error}
          onChoose={chooseLogin}
          onLink={(gid, password) => void linkWithPassword(gid, password)}
          onUnlink={(gid) => void unlinkGid(gid)}
          onSave={() => go("signup")}
          onBack={() => go("home")}
        />
      );
    else if (view === "game-passwords" && gamePasswordsFeature && user && !user.isGuest)
      body = (
        <GamePasswords
          login={user.gid}
          passwords={gamePasswords}
          busy={busy}
          error={error}
          onRevoke={(p) => void revokeGamePassword(p)}
          onBack={() => go("home")}
        />
      );
    else if (view === "confirm" && pending)
      body = (
        <ConfirmLink
          pending={pending}
          busy={busy}
          error={error}
          passwordError={fields.confirmPassword ?? null}
          onPasswordTyped={() => fields.confirmPassword && setFields({})}
          onConfirm={(password) => void confirm(password)}
          onCancel={() => go("home", t("profile.notice.nothingLinked"))}
        />
      );
  }

  // hovering a lane or a button gives it the focus, as in the in-game menu, unless a field
  // is being typed in
  const hover = (e: React.MouseEvent<HTMLElement>) => {
    const el = (e.target as HTMLElement).closest<HTMLElement>(".pf-lane, .pf-solid, .pf-provider");
    if (!el || document.activeElement === el || (el as HTMLButtonElement).disabled) return;
    const active = document.activeElement as HTMLElement | null;
    if (active && (active.tagName === "INPUT" || active.tagName === "TEXTAREA")) return;
    el.focus({ preventScroll: true });
  };

  return (
    <section
      className={"pf" + (open ? " is-open" : "")}
      id="profile"
      role="dialog"
      aria-modal="true"
      aria-label={t("profile.aria.dialog")}
      data-view={view}
      data-busy={busy ? "1" : "0"}
      hidden={!shown}
      onMouseOver={hover}
    >
      <header className="pf-plate">
        <PlateSwatch colour={colour} open={tints && shown} onOpen={setTints} />
        <div className="pf-who">
          <div className="pf-name-well">
            <ColorInput
              wrapClassName="pf-name-cin"
              className="pf-name"
              id="profile-name"
              ref={titleRef}
              value={draft}
              spellCheck={false}
              autoComplete="off"
              aria-label={t("profile.aria.name")}
              aria-describedby="profile-who"
              onChange={(e) => {
                // an input method composing a letter (a dead key's accent, an IME): the name is filtered once it is done
                if ((e.nativeEvent as InputEvent).isComposing) return setDraft(e.target.value);
                const next = typedName(e.target.value, draft);
                setDraft(next.value);
                if (next.refused.length) setNotice(t("profile.notice.nameLetters", { letters: next.refused.join(" ") }));
              }}
              onCompositionStart={() => (composedFrom.current = draft)}
              onCompositionEnd={(e) => {
                const next = typedName(e.currentTarget.value, composedFrom.current);
                setDraft(next.value);
                if (next.refused.length) setNotice(t("profile.notice.nameLetters", { letters: next.refused.join(" ") }));
              }}
              onBlur={commitName}
              onKeyDown={(e) => {
                if (e.key === "Enter") {
                  e.preventDefault();
                  commitName();
                  go(view, notice, "body");
                }
              }}
            />
          </div>
          <p className="pf-who-say" id="profile-who">
            {who}
          </p>
        </div>
        <SheetClose label={t("profile.title")} onClose={onClose} />
      </header>

      <div className="pf-body" ref={bodyRef}>
        <Notice text={notice} />
        <div className="pf-swap" key={view}>
          {body}
        </div>
      </div>

      {/* Esc's other meaning, inside a view, and the pointer's way to it (closing is the head's cell) */}
      {view !== "home" && (
        <button className="pf-foot" type="button" tabIndex={-1} onClick={() => go(backOf(view))}>
          <span className="pf-foot-key">{t("common.esc")}</span> {t("profile.foot.back")}
        </button>
      )}

    </section>
  );
});

// where Esc goes from a view: the form it came from, else home
function backOf(view: ProfileView): ProfileView {
  if (view === "forgot") return "signin";
  if (view === "password") return "account";
  return "home";
}
