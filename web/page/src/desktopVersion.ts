// A desktop release's version, from its number N (desktop.N): one number, written two ways, so no other file names a
// version (desktop/release/version.sh; the same rule in the game: gUpdReleaseName).
//   N = major * 1000000 + minor * 10000 + fix * 100 + rebuild
// 0.9.0 is desktop.90000; 0.9.0.1 is a data-only rebuild of it (a tournament day's release).

// the N of "desktop.N", or null
export function releaseNumber(tag: string): number | null {
  const m = /^desktop\.([1-9]\d{0,8})$/.exec(tag);
  return m ? Number(m[1]) : null;
}

export function releaseVersion(n: number): string {
  const parts = [Math.floor(n / 1000000), Math.floor(n / 10000) % 100, Math.floor(n / 100) % 100];
  if (n % 100) parts.push(n % 100);
  return parts.join(".");
}

// what players read: "0.9.0 beta", "1.0.0"
export function releaseLabel(n: number): string {
  return releaseVersion(n) + (n < 1000000 ? " beta" : "");
}

// the game's name with its version, from a number or a "desktop.N"; an id that is no release stays as it is
export function releaseName(release: number | string): string {
  const n = typeof release === "number" ? release : releaseNumber(release);
  return n === null ? String(release) : "Retrocycles " + releaseLabel(n);
}
