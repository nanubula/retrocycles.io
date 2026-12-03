// Server-sent events read by hand (messages.ts): a bearer session (the desktop client, a Discord Activity) cannot use
// EventSource, which sends no Authorization header, so the page reads GET /v1/me/stream with fetch() and splits its
// text here. The format (the HTML standard's "event stream"): lines "field: value", an empty line ends an event, a line
// that starts with ":" is a comment (the platform's ": ping" heartbeat). Pure: no network.

export interface SseEvent {
  event: string; // "message" when the event names none
  data: string; // the data lines joined with "\n"
  id: string | null; // the event's id, when it has one
}

export interface SseParser {
  // text as it comes, in any pieces: the events it completes
  feed(text: string): SseEvent[];
  // the last id an event carried (the Last-Event-ID of a reconnect), and the retry the stream asked for (ms)
  lastId(): string | null;
  retry(): number | null;
}

export function sseParser(): SseParser {
  let rest = "";
  let event = "";
  let data: string[] = [];
  let id: string | null = null;
  let lastId: string | null = null;
  let retry: number | null = null;
  let started = false;

  const line = (text: string, out: SseEvent[]) => {
    if (text === "") {
      if (data.length) {
        if (id !== null) lastId = id;
        out.push({ event: event || "message", data: data.join("\n"), id });
      }
      event = "";
      data = [];
      id = null;
      return;
    }
    if (text.startsWith(":")) return;
    const colon = text.indexOf(":");
    const field = colon < 0 ? text : text.slice(0, colon);
    let value = colon < 0 ? "" : text.slice(colon + 1);
    if (value.startsWith(" ")) value = value.slice(1);
    if (field === "event") event = value;
    else if (field === "data") data.push(value);
    else if (field === "id") id = value.includes("\0") ? id : value;
    else if (field === "retry" && /^\d+$/.test(value)) retry = Number(value);
  };

  return {
    feed(text: string) {
      const out: SseEvent[] = [];
      rest += text;
      // a byte order mark at the very start is not part of the first line
      if (!started && rest.length) {
        started = true;
        if (rest.charCodeAt(0) === 0xfeff) rest = rest.slice(1);
      }
      for (;;) {
        const m = /\r\n|\r|\n/.exec(rest);
        // a lone "\r" at the end may be the first half of "\r\n": wait for the next piece
        if (!m || (m[0] === "\r" && m.index === rest.length - 1)) break;
        line(rest.slice(0, m.index), out);
        rest = rest.slice(m.index + m[0].length);
      }
      return out;
    },
    lastId: () => lastId,
    retry: () => retry
  };
}
