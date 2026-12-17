// The game's stacked holds (tConfItemBase::Hold, API.md "holdConfig") as a model: the desktop host's mirror answers
// from it before the game says, and the tests use it as the game. Per item, its holds in the order they began, each
// with the item's text from just before it. The first one's text is what a save writes; an earlier hold's end, in any
// order, passes its text to the next, so the first text stays the player's own; the last hold's end with restore
// puts its text back live.
export class HeldValues {
  private held = new Map<string, Array<{ kind: string; text: string }>>();

  // false: this kind holds it already (the first text stays)
  hold(name: string, kind: string, live: string): boolean {
    const holds = this.held.get(name) ?? [];
    if (holds.some((h) => h.kind === kind)) return false;
    holds.push({ kind, text: live });
    this.held.set(name, holds);
    return true;
  }

  // ends kind's hold: the text to set live (restore, the last hold), else null
  release(name: string, kind: string, restore: boolean): string | null {
    const holds = this.held.get(name);
    const at = holds ? holds.findIndex((h) => h.kind === kind) : -1;
    if (!holds || at < 0) return null;
    const [h] = holds.splice(at, 1);
    let back: string | null = null;
    if (at < holds.length) holds[at].text = h.text;
    else if (restore) back = h.text;
    if (!holds.length) this.held.delete(name);
    return back;
  }

  // every hold of the kind ends (a game start: the page's): the texts to set live
  releaseKind(kind: string, restore: boolean): Array<[string, string]> {
    const back: Array<[string, string]> = [];
    for (const name of [...this.held.keys()]) {
      const text = this.release(name, kind, restore);
      if (text !== null) back.push([name, text]);
    }
    return back;
  }

  saved(name: string): string | undefined {
    return this.held.get(name)?.[0]?.text;
  }

  has(name: string, kind?: string): boolean {
    const holds = this.held.get(name);
    return !!holds && (kind === undefined || holds.some((h) => h.kind === kind));
  }
}
