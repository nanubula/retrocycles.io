// Pure (tests/watch.test.ts), for pageBuild.ts.

// the build an index.html names; null where it names none (the dev server)
export function buildOf(html: string): string | null {
  const client = /<html[^>]*\sdata-client="([^"]*)"/.exec(html)?.[1] ?? "";
  const scripts = [...html.matchAll(/<script[^>]*\ssrc="([^"]*)"/g)].map((m) => m[1].replace(/^.*\/(?=assets\/)/, "").replace(/^\.\//, "")).filter((s) => /^assets\/[^/]+\.js$/.test(s));
  return client || scripts.length ? [client, ...scripts].join(" ") : null;
}
