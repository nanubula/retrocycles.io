// The desktop client's sign-in with a code, on the site (the fallback of the sign-in through the browser): the page opened with #device, in any browser. The
// Profile signs the player in as always; this cell takes the six letters the game shows. It never takes them from the address: a
// stranger's link cannot fill them in, and the player reads the warning before typing.
import { useState } from "react";
import { t } from "../i18n";
import { approveDesktopDevice, PlatformError } from "../platform/client";
import type { PlatformState } from "../platform/types";

function refusal(code: string | null | undefined): string {
  if (code === "invalid_code") return t("desktop.device.invalid");
  if (code === "code_expired") return t("desktop.device.expired");
  if (code === "code_used") return t("desktop.device.used");
  if (code === "too_many_tries") return t("desktop.device.tooMany");
  return t("desktop.device.failed");
}

export function DesktopDevice({ platform }: { platform: PlatformState }) {
  const [code, setCode] = useState("");
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [done, setDone] = useState<"allowed" | "refused" | null>(null);
  if (platform.mode !== "platform" || !platform.config.features.desktopSignIn) return null;
  const user = platform.user && !platform.user.isGuest ? platform.user : null;
  const answer = async (allow: boolean) => {
    setBusy(true);
    setError(null);
    try {
      await approveDesktopDevice(platform.apiUrl, code, allow);
      setDone(allow ? "allowed" : "refused");
    } catch (e) {
      setError(refusal(e instanceof PlatformError ? e.code : undefined));
    } finally {
      setBusy(false);
    }
  };
  return (
    <div className="desktop-return" id="desktop-device" role="dialog" aria-label={t("desktop.device.title")}>
      <p className="desktop-return-title">{t("desktop.device.title")}</p>
      {done ? (
        <p id="desktop-device-done">{t(done === "allowed" ? "desktop.device.allowed" : "desktop.device.refused")}</p>
      ) : user ? (
        <form
          onSubmit={(e) => {
            e.preventDefault();
            void answer(true);
          }}
        >
          <p>{t("desktop.device.say", { handle: user.handle })}</p>
          <p>{t("desktop.device.warn")}</p>
          <input
            id="desktop-device-code"
            aria-label={t("desktop.device.field")}
            placeholder={t("desktop.device.field")}
            autoComplete="off"
            spellCheck={false}
            maxLength={12}
            value={code}
            disabled={busy}
            onChange={(e) => setCode(e.target.value.toUpperCase())}
          />
          <div className="desktop-return-acts">
            <button id="desktop-device-allow" type="submit" disabled={busy || !code.trim()}>
              {t("desktop.device.allow")}
            </button>
            <button id="desktop-device-refuse" type="button" disabled={busy || !code.trim()} onClick={() => void answer(false)}>
              {t("desktop.device.refuse")}
            </button>
          </div>
          {error && <p id="desktop-device-error">{error}</p>}
        </form>
      ) : (
        <p id="desktop-device-signin">{t("desktop.device.signIn")}</p>
      )}
    </div>
  );
}
