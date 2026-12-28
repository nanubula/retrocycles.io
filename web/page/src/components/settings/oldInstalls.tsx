// Settings > IMPORT on the desktop client, above the paste box: the old Armagetron installs on this computer, each
// with its IMPORT (platform/desktopImport.ts), what the import did, and its undo at the next start. A veteran who
// downloads the standard client finds their keys and camera here; the Classic package offers the same list at its
// first start.
import { useEffect, useState } from "react";
import { findOldInstalls, importOldInstall, undoImportAtNextStart, type ImportDone, type OldInstalls } from "../../platform/desktopImport";
import { num, t } from "../../i18n";

type Step = { kind: "idle" } | { kind: "busy"; root: string } | { kind: "done"; done: ImportDone } | { kind: "gone" } | { kind: "undone" };

export function OldInstallList({ onImported }: { onImported(): void }) {
  const [found, setFound] = useState<OldInstalls | null>(null);
  const [step, setStep] = useState<Step>({ kind: "idle" });

  useEffect(() => {
    let gone = false;
    void findOldInstalls().then((f) => !gone && setFound(f));
    return () => {
      gone = true;
    };
  }, []);

  if (!found) return null;
  const busy = step.kind === "busy";
  // the HUD files and the moviepack the import copied, said apart from the .cfg files and textures
  const hudFiles = step.kind === "done" ? Math.min(step.done.cockpits ?? 0, step.done.copied) : 0;
  const packFiles = step.kind === "done" ? Math.min(step.done.moviepack ?? 0, step.done.copied - hudFiles) : 0;
  const otherFiles = step.kind === "done" ? step.done.copied - hudFiles - packFiles : 0;
  const canUndo = (found.undo || step.kind === "done") && step.kind !== "undone";

  const run = (root: string) => {
    setStep({ kind: "busy", root });
    void importOldInstall(root).then((done) => {
      if (!done.ok) {
        setStep({ kind: "gone" });
        return;
      }
      setStep({ kind: "done", done });
      setFound((f) => (f ? { ...f, undo: true } : f));
      onImported();
    });
  };

  const undo = () => {
    void undoImportAtNextStart().then(() => setStep({ kind: "undone" }));
  };

  return (
    <section className="st-old" aria-labelledby="st-old-head">
      <h4 className="st-group-head st-old-head" id="st-old-head">
        {t("settings.old.head")}
      </h4>
      {found.installs.length === 0 ? (
        <p className="pf-say st-old-none">{t("settings.old.none")}</p>
      ) : (
        <ul className="st-old-list">
          {found.installs.map((x) => (
            <li className="pf-session st-old-row" key={x.root}>
              <span className="st-old-what">
                <span className="st-old-version">{x.version}</span>
                {x.player && <span className="st-old-player">{x.player}</span>}
                <span className="st-old-date">{x.date}</span>
              </span>
              <button className="pf-row-act st-old-act" type="button" data-nav="" disabled={busy} onClick={() => run(x.root)}>
                {busy && step.root === x.root ? t("settings.old.importing") : t("settings.old.import")}
              </button>
            </li>
          ))}
        </ul>
      )}
      {found.installs.length > 0 && <p className="pf-say st-old-or">{t("settings.old.or")}</p>}
      {step.kind === "done" && (
        <div className="st-old-done" role="status">
          <p className="st-old-said">{t("settings.old.done", { settings: num(step.done.settings), keys: num(step.done.keys), version: step.done.version })}</p>
          {otherFiles > 0 && <p className="pf-say">{t("settings.old.copied", { n: otherFiles })}</p>}
          {hudFiles > 0 && <p className="pf-say">{t("settings.old.copied-hud", { n: hudFiles })}</p>}
          {packFiles > 0 && <p className="pf-say">{t("settings.old.copied-moviepack")}</p>}
          <p className="pf-say">{t("settings.old.skipped", { secrets: num(step.done.secrets), machine: num(step.done.machine), unknown: num(step.done.unknown) })}</p>
        </div>
      )}
      {step.kind === "gone" && (
        <p className="pf-say st-old-done" role="status">
          {t("settings.old.gone")}
        </p>
      )}
      {step.kind === "undone" && (
        <p className="pf-say st-old-done" role="status">
          {t("settings.old.undone")}
        </p>
      )}
      {canUndo && (
        <button className="pf-row-act st-old-undo" type="button" data-nav="" onClick={undo}>
          {t("settings.old.undo")}
        </button>
      )}
    </section>
  );
}
