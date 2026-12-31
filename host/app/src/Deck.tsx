import { useState } from "react";
import { Config, DeckButton, ObsState } from "./api";

const MAX = 12;
// name (same as icon_code() in the engine), what it looks like here, plain description
const ICONS: [string, string, string][] = [
  ["record_dot", "\u25CF", "Record dot"],
  ["pause", "\u2016", "Pause"],
  ["play", "\u25B6\uFE0E", "Play"],
  ["next", "\u23ED\uFE0E", "Next"],
  ["prev", "\u23EE\uFE0E", "Previous"],
  ["stream", "\u25C9", "Live signal"],
  ["scene", "\u2630", "Scene"],
  ["clip", "\u21BB", "Clip / replay"],
  ["camera", "\u25A3", "Picture"],
  ["record", "\u25AE", "Video"],
  ["volume", "\u266C", "Speaker"],
  ["mute", "\u00D7", "Mute"],
  ["chat", "\u260E\uFE0E", "Call / chat"],
  ["game", "\u2328\uFE0E", "Game"],
  ["globe", "\u25CE", "Website"],
  ["music", "\u266B", "Music"],
  ["folder", "\u25B0", "Folder"],
  ["home", "\u2302", "Home"],
  ["settings", "\u2699\uFE0E", "Gear"],
  ["bell", "\u237E", "Bell"],
  ["bolt", "\u26A1\uFE0E", "Bolt"],
  ["save", "\u2B07\uFE0E", "Save"],
  ["power", "\u23FB\uFE0E", "Power"],
  ["generic", "\u2713", "Check mark"],
];
const COLORS: Record<string, string> = {
  cyan: "#39e4ff", orange: "#ffb23e", red: "#ff4b4b", green: "#4be08a", purple: "#b07cff", blue: "#5b9bff", pink: "#ff7ac8", white: "#e8eef5",
};
export const OBS_ACTIONS: [string, string][] = [
  ["obs:record", "OBS: start / stop recording"],
  ["obs:pause", "OBS: pause recording"],
  ["obs:replay", "OBS: save replay clip"],
  ["obs:stream", "OBS: start / stop streaming"],
];
const SCENE = "obs:scene:";

function actionOptions(cfg: Config, current: string, apps: string[], scenes: string[]): [string, [string, string][]][] {
  const scene = current.startsWith(SCENE) ? current.slice(SCENE.length) : null;
  const mute = current.startsWith("mute:") ? current.slice(5) : null;
  const sceneNames = [...new Set([...scenes, ...(scene ? [scene] : [])])];
  const appNames = [...new Set([...apps, ...(mute && !apps.some((a) => a.toLowerCase() === mute.toLowerCase()) ? [mute] : [])])];
  return [
    ["OBS", [...OBS_ACTIONS, ...sceneNames.map((s) => [SCENE + s, `OBS: switch to "${s}"`] as [string, string])]],
    ["Sound", [
      ["mic_toggle", "Mute microphone"],
      ...appNames.map((a) => [`mute:${a}`, `Mute ${a.replace(/\.exe$/i, "")}`] as [string, string]),
      ["media:toggle", "Play / pause"],
      ["media:next", "Next track"],
      ["media:prev", "Previous track"],
    ]],
    ["Open", [["open:", "Open a website, app or file"], ...cfg.shortcuts.map((s, i) => [`shortcut:${i}`, `Shortcut: ${s.label}`] as [string, string])]],
    ["Device", [["tab:home", "Home tab"], ["tab:volumes", "Volumes tab"], ["tab:system", "System tab"], ["tab:music", "Music tab"], ["none", "Nothing"]]],
  ];
}

export default function Deck(props: { cfg: Config; apps: string[]; obs: ObsState | undefined; update: (f: (c: Config) => void) => void }) {
  const { cfg, update } = props;
  const [sel, setSel] = useState<number | null>(null);
  const b = sel !== null ? cfg.deck[sel] : undefined;
  const set = (k: keyof DeckButton, v: string) => update((c) => (c.deck[sel!][k] = v));
  const move = (d: number) => {
    const to = sel! + d;
    update((c) => {
      [c.deck[sel!], c.deck[to]] = [c.deck[to], c.deck[sel!]];
    });
    setSel(to);
  };
  const groups = b ? actionOptions(cfg, b.action, props.apps, props.obs?.scenes ?? []) : [];
  const kind = b?.action.startsWith("open:") ? "open:" : b?.action.toLowerCase().startsWith("mute:")
    ? groups[1][1].find(([v]) => v.toLowerCase() === b.action.toLowerCase())?.[0]
    : b?.action;

  return (
    <section>
      <h2>Button screen</h2>
      <p className="hint">These are the buttons on the device's Deck tab. Pick one to change it.</p>
      <div className="deck">
        {cfg.deck.map((d, i) => (
          <button key={i} className={i === sel ? "deckbtn on" : "deckbtn"} aria-pressed={i === sel} onClick={() => setSel(i === sel ? null : i)}>
            <span className="ic" style={{ color: COLORS[d.color] ?? COLORS.cyan }}>
              {ICONS.find(([n]) => n === d.icon)?.[1] ?? "\u2713"}
            </span>
            <span className="lb">{d.label || "(no name)"}</span>
          </button>
        ))}
        {cfg.deck.length < MAX && (
          <button
            className="deckbtn add"
            onClick={() => {
              update((c) => c.deck.push({ label: "New", icon: "generic", color: "cyan", action: "none" }));
              setSel(cfg.deck.length);
            }}
          >
            + Add button
          </button>
        )}
      </div>
      {b && (
        <div className="card">
          <div className="row">
            <label className="field">
              <span>Name</span>
              <input value={b.label} maxLength={24} onChange={(e) => set("label", e.target.value)} />
            </label>
            <label className="field grow">
              <span>What it does</span>
              <select value={kind} onChange={(e) => set("action", e.target.value)}>
                {groups.map(([g, opts]) => (
                  <optgroup key={g} label={g}>
                    {opts.map(([v, l]) => (
                      <option key={v} value={v}>
                        {l}
                      </option>
                    ))}
                  </optgroup>
                ))}
              </select>
            </label>
            {kind === "open:" && (
              <label className="field grow">
                <span>Website, app or file</span>
                <input value={b.action.slice(5)} onChange={(e) => set("action", "open:" + e.target.value)} placeholder="https://twitch.tv or C:\Path\App.exe" />
              </label>
            )}
          </div>
          <div className="row deckrow">
            <label className="field">
              <span>Icon</span>
              <select value={b.icon} onChange={(e) => set("icon", e.target.value)}>
                {ICONS.map(([n, , l]) => (
                  <option key={n} value={n}>
                    {l}
                  </option>
                ))}
              </select>
            </label>
            <div className="field">
              <span>Color</span>
              <div className="swatches">
                {Object.entries(COLORS).map(([n, hex]) => (
                  <button key={n} aria-label={n} title={n} aria-pressed={b.color === n} className={b.color === n ? "sw on" : "sw"} style={{ background: hex }} onClick={() => set("color", n)} />
                ))}
              </div>
            </div>
            <button disabled={sel === 0} onClick={() => move(-1)}>
              Move left
            </button>
            <button disabled={sel === cfg.deck.length - 1} onClick={() => move(1)}>
              Move right
            </button>
            <button
              className="danger flat"
              onClick={() => {
                update((c) => c.deck.splice(sel!, 1));
                setSel(null);
              }}
            >
              Remove
            </button>
          </div>
        </div>
      )}
    </section>
  );
}
