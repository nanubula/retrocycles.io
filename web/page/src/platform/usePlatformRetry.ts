// The desktop client after a start with no answer from the platform (src/offline.ts): the platform is asked again when the
// connection comes back, and from time to time while the game says it is online (a LAN with no internet, a captive portal, the
// platform down), quickly at first, then once a minute. A kept sign-in is read again as at a start.
import { useEffect } from "react";
import { isDesktop } from "../aa/host/interface";
import { onBackOnline, platformRetryMs } from "../offline";
import { platformUnreachable, retryPlatform } from "./session";

export function usePlatformRetry(offline: boolean, platformMode: string): void {
  useEffect(() => (isDesktop() ? onBackOnline(() => void retryPlatform()) : undefined), []);
  useEffect(() => {
    if (!isDesktop() || offline || platformMode !== "community" || !platformUnreachable()) return;
    let tries = 0;
    let timer = 0;
    const next = () => {
      timer = window.setTimeout(() => {
        tries++;
        void retryPlatform().then(() => {
          if (platformUnreachable()) next();
        });
      }, platformRetryMs(tries));
    };
    next();
    return () => window.clearTimeout(timer);
  }, [offline, platformMode]);
}
