import { useEffect, useMemo, useState } from "react";
import { api, Config, Profile, Shortcut, Status } from "./api";
import Deck, { OBS_ACTIONS } from "./Deck";
import ObsSection from "./ObsSection";

const PRESS_OPTIONS: [string, string][] = [
  ["none", "Nothing"],
  ["mute_target", "Mute this knob's app"],
  ["mic_toggle", "Mute microphone"],
  ["media:toggle", "Play / pause"],
  ["media:next", "Next track"],
  ["media:prev", "Previous track"],
  ["tab:cycle", "Next tab"],
  ["tab:home", "Home tab"],
  ["tab:volumes", "Volumes tab"],
  ["tab:system", "System tab"],
  ["tab:music", "Music tab"],
  ["tab:deck", "Deck tab (buttons)"],
  ...OBS_ACTIONS,
];
const ICONS = ["generic", "record", "clip", "camera", "chat", "game", "globe", "music"];
const SLEEP_MINUTES = [1, 2, 5, 10, 15, 30, 60, 120];
const minutesLabel = (m: number) => (m % 60 === 0 ? `${m / 60} hour${m === 60 ? "" : "s"}` : `${m} minute${m === 1 ? "" : "s"}`);
const SIM_LINK = "tcp:127.0.0.1:7878";

function knobOptions(apps: string[], current: string[]): [string, string][] {
  const exes = new Set<string>(apps);
  for (const c of current) if (c.toLowerCase().startsWith("app:")) exes.add(c.slice(4));
  return [
    ["game_or_master", "Game in focus (else master)"],
    ["master", "Master volume"],
    ["mic", "Microphone level"],
    ...[...exes].sort((a, b) => a.localeCompare(b)).map((e) => [`app:${e}`, e] as [string, string]),
  ];
}

function Select(props: { value: string; options: [string, string][]; onChange: (v: string) => void; label: string }) {
  const known = props.options.some(([v]) => v === props.value);
  return (
    <label className="field">
      <span>{props.label}</span>
      <select value={props.value} onChange={(e) => props.onChange(e.target.value)}>
        {!known && <option value={props.value}>{props.value}</option>}
        {props.options.map(([v, l]) => (
          <option key={v} value={v}>
            {l}
          </option>
        ))}
      </select>
    </label>
  );
}

export default function App() {
  const [cfg, setCfg] = useState<Config | null>(null);
  const [saved, setSaved] = useState<string>("");
  const [status, setStatus] = useState<Status | null>(null);
  const [ports, setPorts] = useState<string[]>([]);
  const [path, setPath] = useState("");
  const [sel, setSel] = useState(0);
  const [msg, setMsg] = useState<{ ok: boolean; text: string } | null>(null);

  useEffect(() => {
    api.getConfig().then((c) => {
      setCfg(c);
      setSaved(JSON.stringify(c));
    });
    api.listPorts().then(setPorts);
    api.configPath().then(setPath);
    const tick = () => api.getStatus().then(setStatus).catch(() => {});
    tick();
    const t = setInterval(tick, 1000);
    return () => clearInterval(t);
  }, []);

  const dirty = cfg !== null && JSON.stringify(cfg) !== saved;
  const profile = cfg?.profiles[sel];

  const pressOptions = useMemo<[string, string][]>(() => {
    const sc = (cfg?.shortcuts ?? []).map((s, i) => [`shortcut:${i}`, `Shortcut: ${s.label}`] as [string, string]);
    return [...PRESS_OPTIONS, ...sc];
  }, [cfg?.shortcuts]);

  if (!cfg || !profile) return <div className="loading">Loading...</div>;

  const update = (f: (c: Config) => void) => {
    const c = structuredClone(cfg);
    f(c);
    setCfg(c);
    setMsg(null);
  };
  const setProfile = (k: keyof Profile, v: string | string[]) =>
    update((c) => {
      (c.profiles[sel] as unknown as Record<string, unknown>)[k] = v;
    });
  const setShortcut = (i: number, k: keyof Shortcut, v: string | boolean) =>
    update((c) => {
      (c.shortcuts[i] as unknown as Record<string, unknown>)[k] = v;
    });

  const save = async () => {
    try {
      await api.saveConfig(cfg);
      setSaved(JSON.stringify(cfg));
      setMsg({ ok: true, text: "Saved. The device updates right away." });
    } catch (e) {
      setMsg({ ok: false, text: String(e) });
    }
  };

  const linkChoice = cfg.link === "auto" ? "auto" : cfg.link === SIM_LINK ? "sim" : cfg.link.startsWith("serial:") ? cfg.link : "custom";
  const knobs = knobOptions(status?.apps ?? [], [profile.left_knob, profile.right_knob]);

  return (
    <div className="app">
      <header>
        <h1>DeskCC</h1>
        <div className={`pill ${status?.connected ? "ok" : "wait"}`}>
          <span className="dot" />
          {status?.connected ? `Connected - ${status.device}` : "Waiting for device"}
        </div>
      </header>
      {status && (
        <p className="sub">
          {status.connected
            ? `Profile ${status.profile || "Default"} - foreground: ${status.foreground || "unknown"}${status.mic_muted ? " - mic muted" : ""}`
            : status.last_error ?? "Looking for the device..."}
        </p>
      )}

      <section>
        <h2>Connection</h2>
        <div className="row">
          <label className="field">
            <span>Device link</span>
            <select
              value={linkChoice}
              onChange={(e) => {
                const v = e.target.value;
                update((c) => {
                  c.link = v === "sim" ? SIM_LINK : v === "custom" ? "tcp:192.168.1.50:7878" : v;
                });
              }}
            >
              <option value="auto">Automatic (USB device)</option>
              <option value="sim">Simulator on this PC</option>
              {ports.map((p) => (
                <option key={p} value={`serial:${p}`}>
                  Serial port {p}
                </option>
              ))}
              <option value="custom">Custom...</option>
            </select>
          </label>
          {linkChoice === "custom" && (
            <label className="field grow">
              <span>Custom link</span>
              <input value={cfg.link} onChange={(e) => update((c) => (c.link = e.target.value))} placeholder="tcp:HOST:PORT or serial:COM5" />
            </label>
          )}
          <label className="field narrow">
            <span>Volume step</span>
            <input
              type="number"
              min={1}
              max={10}
              value={cfg.volume_step}
              onChange={(e) => update((c) => (c.volume_step = Math.max(1, Math.min(10, Number(e.target.value) || 2))))}
            />
          </label>
          <label className="field narrow">
            <span>Knob direction</span>
            <select
              value={cfg.reverse_knobs ? "reversed" : "normal"}
              onChange={(e) => update((c) => (c.reverse_knobs = e.target.value === "reversed"))}
            >
              <option value="normal">Normal</option>
              <option value="reversed">Reversed</option>
            </select>
          </label>
        </div>
      </section>

      <section>
        <h2>Sleep</h2>
        <p className="hint">When you haven't touched the device for a while, it shows the clock screen. A touch, knob or key wakes it.</p>
        <div className="row">
          <label className="check">
            <input type="checkbox" checked={cfg.sleep_enabled} onChange={(e) => update((c) => (c.sleep_enabled = e.target.checked))} />
            Go to sleep when idle
          </label>
          <label className="field">
            <span>Sleep after</span>
            <select
              disabled={!cfg.sleep_enabled}
              value={cfg.sleep_minutes}
              onChange={(e) => update((c) => (c.sleep_minutes = Number(e.target.value)))}
            >
              {[...new Set([...SLEEP_MINUTES, cfg.sleep_minutes])]
                .sort((a, b) => a - b)
                .map((m) => (
                  <option key={m} value={m}>
                    {minutesLabel(m)}
                  </option>
                ))}
            </select>
          </label>
        </div>
      </section>

      <ObsSection cfg={cfg} obs={status?.obs} update={update} />

      <section>
        <h2>Profiles</h2>
        <p className="hint">A profile switches on automatically when its game is in the foreground.</p>
        <div className="tabs">
          {cfg.profiles.map((p, i) => (
            <button key={i} className={i === sel ? "tab on" : "tab"} onClick={() => setSel(i)}>
              {p.name || "(unnamed)"}
            </button>
          ))}
          <button
            className="tab add"
            onClick={() =>
              update((c) => {
                c.profiles.push({ ...structuredClone(c.profiles[0]), name: "New profile", match_exe: ["game.exe"] });
                setSel(c.profiles.length - 1);
              })
            }
          >
            + Add
          </button>
        </div>

        <div className="card">
          <div className="row">
            <label className="field">
              <span>Name</span>
              <input value={profile.name} onChange={(e) => setProfile("name", e.target.value)} />
            </label>
            <label className="field grow">
              <span>Activates for (comma-separated .exe names; empty = default)</span>
              <input
                value={profile.match_exe.join(", ")}
                onChange={(e) =>
                  setProfile(
                    "match_exe",
                    e.target.value
                      .split(",")
                      .map((s) => s.trim())
                      .filter(Boolean),
                  )
                }
              />
            </label>
          </div>
          <h3>Knobs</h3>
          <div className="grid2">
            <Select label="Left knob turns" value={profile.left_knob} options={knobs} onChange={(v) => setProfile("left_knob", v)} />
            <Select label="Right knob turns" value={profile.right_knob} options={knobs} onChange={(v) => setProfile("right_knob", v)} />
            <Select label="Left knob push" value={profile.left_press} options={pressOptions} onChange={(v) => setProfile("left_press", v)} />
            <Select label="Right knob push" value={profile.right_press} options={pressOptions} onChange={(v) => setProfile("right_press", v)} />
          </div>
          <h3>Keys</h3>
          <div className="grid2">
            <Select label="Key 1 press" value={profile.key1} options={pressOptions} onChange={(v) => setProfile("key1", v)} />
            <Select label="Key 1 hold" value={profile.key1_long} options={pressOptions} onChange={(v) => setProfile("key1_long", v)} />
            <Select label="Key 2 press" value={profile.key2} options={pressOptions} onChange={(v) => setProfile("key2", v)} />
            <Select label="Key 2 hold" value={profile.key2_long} options={pressOptions} onChange={(v) => setProfile("key2_long", v)} />
            <Select label="Key 3 press" value={profile.key3} options={pressOptions} onChange={(v) => setProfile("key3", v)} />
            <Select label="Key 3 hold" value={profile.key3_long} options={pressOptions} onChange={(v) => setProfile("key3_long", v)} />
          </div>
          {cfg.profiles.length > 1 && (
            <button
              className="danger"
              onClick={() =>
                update((c) => {
                  c.profiles.splice(sel, 1);
                  setSel(0);
                })
              }
            >
              Delete this profile
            </button>
          )}
        </div>
      </section>

      <Deck cfg={cfg} apps={status?.apps ?? []} obs={status?.obs} update={update} />

      <section>
        <h2>Shortcuts</h2>
        <p className="hint">The first six appear on the Home tab. Shortcuts that open an app move focus away from your game; the device marks them with an orange dot.</p>
        {cfg.shortcuts.map((s, i) => (
          <div className="card row shortcut" key={i}>
            <label className="field">
              <span>Label</span>
              <input value={s.label} onChange={(e) => setShortcut(i, "label", e.target.value)} />
            </label>
            <label className="field narrow">
              <span>Icon</span>
              <select value={s.icon} onChange={(e) => setShortcut(i, "icon", e.target.value)}>
                {ICONS.map((ic) => (
                  <option key={ic}>{ic}</option>
                ))}
              </select>
            </label>
            <label className="field grow">
              <span>Opens (URL, app or file)</span>
              <input value={s.open} onChange={(e) => setShortcut(i, "open", e.target.value)} placeholder="discord:// or C:\\Path\\App.exe" />
            </label>
            <label className="check">
              <input type="checkbox" checked={s.steals_focus} onChange={(e) => setShortcut(i, "steals_focus", e.target.checked)} />
              Leaves game
            </label>
            <button className="icon" aria-label={`Remove ${s.label}`} onClick={() => update((c) => c.shortcuts.splice(i, 1))}>
              x
            </button>
          </div>
        ))}
        {cfg.shortcuts.length < 12 && (
          <button onClick={() => update((c) => c.shortcuts.push({ label: "New", icon: "generic", open: "", steals_focus: true }))}>
            + Add shortcut
          </button>
        )}
      </section>

      <footer>
        <span className="path">{path}</span>
        {msg && <span className={msg.ok ? "msg ok" : "msg err"}>{msg.text}</span>}
        <button disabled={!dirty} onClick={() => setCfg(JSON.parse(saved))}>
          Revert
        </button>
        <button className="primary" disabled={!dirty} onClick={save}>
          Save
        </button>
      </footer>
    </div>
  );
}
