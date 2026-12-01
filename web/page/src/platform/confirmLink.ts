// "Link <provider> to <handle>?" (GET /v1/auth/external/pending, POST /v1/auth/external/confirm-link). An account
// with a password (`hasPassword`) is confirmed with it, and stays as it is; or without it, and then the platform
// removes the account's password, its other sign-in methods and its sessions, and the answer says what it removed
// (`passwordRemoved`, `loginsRemoved`: provider ids, `sessionsEnded`). A platform from before this sends none of
// these fields: no password is asked for and nothing was removed.
import type { PendingLink, PlatformUser, ProviderInfo } from "./types";

// what a confirmation without the password removed
export interface LinkRemoved {
  password: boolean;
  logins: string[]; // provider ids ("google", "discord")
  sessions: number; // sessions ended (the other devices)
}

export function pendingLinkOf(raw: unknown): PendingLink | null {
  if (!raw || typeof raw !== "object") return null;
  const m = raw as Record<string, unknown>;
  const text = (v: unknown) => (typeof v === "string" ? v : "");
  if (!text(m.provider) || !text(m.handle)) return null;
  return {
    provider: text(m.provider),
    providerName: text(m.providerName) || text(m.provider),
    handle: text(m.handle),
    email: text(m.email),
    hasPassword: m.hasPassword === true
  };
}

// the signed-in user and what was removed (null: nothing)
export function confirmResultOf(raw: PlatformUser & Record<string, unknown>): { user: PlatformUser; removed: LinkRemoved | null } {
  const { passwordRemoved, loginsRemoved, sessionsEnded, ...user } = raw;
  const removed: LinkRemoved = {
    password: passwordRemoved === true,
    logins: Array.isArray(loginsRemoved) ? loginsRemoved.filter((p): p is string => typeof p === "string" && p !== "") : [],
    sessions: typeof sessionsEnded === "number" && Number.isFinite(sessionsEnded) && sessionsEnded > 0 ? Math.floor(sessionsEnded) : 0
  };
  const any = removed.password || removed.logins.length > 0 || removed.sessions > 0;
  return { user: user as PlatformUser, removed: any ? removed : null };
}

// the removed providers by the names the platform offers them under, each once
export function removedLoginNames(logins: string[], providers: ProviderInfo[]): string[] {
  const names = logins.map((id) => providers.find((p) => p.id.toLowerCase() === id.toLowerCase())?.name ?? id);
  return [...new Set(names)];
}

// the confirm-link body: the password when one was typed, else none (confirm without it)
export function confirmBody(password: string | null): { password: string } | undefined {
  return password ? { password } : undefined;
}
