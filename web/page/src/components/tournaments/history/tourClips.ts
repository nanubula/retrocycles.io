// CLIP in a tournament's replay viewer: the same host as Recent games' (RecentGames.tsx hostOf), for an
// archive event's rounds and a live event's (tournamentOrigin, platform/clipsModel.ts).
import { useMemo, useSyncExternalStore } from "react";
import { LIVE_CLIPS, clipLink, useClips, type ClipsApi } from "../../../platform/clips";
import { tournamentOrigin } from "../../../platform/clipsModel";
import { platformState, subscribePlatform } from "../../../platform/session";
import type { ClipHost } from "./Replay";

// only whether clips are on and the player may save them is read here: no tronstats clips
const TOUR_CLIPS: ClipsApi = { ...LIVE_CLIPS, tronstats: () => Promise.resolve({ linked: false, nickname: null, clips: [] }) };

// the host while `active` (the viewer is up); null: clips are off, or not known yet
export function useTourClips(active: boolean, signIn: () => void): ClipHost | null {
  const platform = useSyncExternalStore(subscribePlatform, platformState);
  const who = platform.mode === "platform" && platform.user ? platform.user.id : null;
  const { status } = useClips(TOUR_CLIPS, active, who);
  const on = active && (status === "ready" || status === "signedOut" || status === "failed");
  const signedIn = status !== "signedOut" && who !== null;
  return useMemo(
    () =>
      on
        ? {
            signedIn,
            signIn,
            origin: async (fileUrl) => tournamentOrigin(fileUrl),
            save: async (o, w, camera, title) => {
              const made = await LIVE_CLIPS.save(o, w, camera, title);
              return { link: clipLink(made.token, made.id) };
            }
          }
        : null,
    [on, signedIn, signIn]
  );
}
