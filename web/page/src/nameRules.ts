// A player's name as the game and the rooms keep it (PLAYER_1). The game's text is Latin-1: a letter outside it becomes
// "?" there, so the page never writes one. A room keeps a name that shows at most NAME_SHOWN_MAX characters; a longer
// one it keeps only without its colours, cut to that (the rooms' ePlayer.cpp). Colour codes (0xRRGGBB, 0xRESETT) do not
// count, and a cut never goes through one. The import of old settings cuts the same way (src/tools/tSettingsImport.h
// CutName, nameShownMax).

export const NAME_SHOWN_MAX = 15;

const CODE = /^0x(?:[0-9a-fA-F]{6}|RESETT)/;

// a colour code at i
function codeAt(text: string, i: number): boolean {
  return text.startsWith("0x", i) && CODE.test(text.slice(i, i + 8));
}

// the characters the name shows: colour codes left out
export function shownLength(value: string): number {
  let n = 0;
  for (let i = 0; i < value.length; ) {
    if (codeAt(value, i)) i += 8;
    else {
      i += 1;
      n += 1;
    }
  }
  return n;
}

// the name as it is typed: at most NAME_SHOWN_MAX characters that show, colour codes whole. A code being typed stays
// as it is (it shows until its last digit)
export function limitName(value: string): string {
  let out = "";
  let shown = 0;
  for (let i = 0; i < value.length && shown < NAME_SHOWN_MAX; ) {
    if (codeAt(value, i)) {
      out += value.slice(i, i + 8);
      i += 8;
    } else {
      out += value[i++];
      shown += 1;
    }
  }
  return out;
}

// the name as it is kept: limitName, and no colour code or piece of one at its end (it colours nothing)
export function cutName(value: string): string {
  let out = limitName(value);
  for (;;) {
    if (out.length >= 8 && codeAt(out, out.length - 8)) {
      out = out.slice(0, -8);
      continue;
    }
    const piece = out.lastIndexOf("0x");
    if (piece >= 0 && out.length - piece < 8 && /^[0-9a-fA-F]*$/.test(out.slice(piece + 2))) {
      out = out.slice(0, piece);
      continue;
    }
    return out;
  }
}

// the letters of a name the game cannot keep (outside Latin-1), each once, in their order
export function lettersOutside(value: string): string[] {
  const out: string[] = [];
  for (const ch of value) if (ch.codePointAt(0)! > 0xff && !out.includes(ch)) out.push(ch);
  return out;
}

// the name without them
export function keepableName(value: string): string {
  let out = "";
  for (const ch of value) if (ch.codePointAt(0)! <= 0xff) out += ch;
  return out;
}

// what a typed name becomes in its field: the letters the game keeps, at most NAME_SHOWN_MAX shown; `refused` names
// the letters taken out (empty when none)
export function typedName(value: string): { value: string; refused: string[] } {
  return { value: limitName(keepableName(value)), refused: lettersOutside(value) };
}
