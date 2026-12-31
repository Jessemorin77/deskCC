import { useState } from "react";
import { Config, ObsState } from "./api";

export default function ObsSection(props: { cfg: Config; obs: ObsState | undefined; update: (f: (c: Config) => void) => void }) {
  const { cfg, obs, update } = props;
  const o = cfg.obs;
  const [manual, setManual] = useState(o.host !== "" || o.port !== 0 || o.password !== "");
  const line = !o.enabled
    ? "Off"
    : obs?.connected
      ? obs.recording
        ? obs.paused ? "Connected, recording paused" : "Connected, recording"
        : "Connected"
      : (obs?.error ?? "Looking for OBS...");
  return (
    <section>
      <h2>OBS</h2>
      <p className="hint">
        Start and stop recording from the device. One-time setup in OBS: open Tools, WebSocket Server Settings, tick "Enable WebSocket server", then OK. DeskCC finds the
        password on its own.
      </p>
      <div className="row">
        <label className="check">
          <input type="checkbox" checked={o.enabled} onChange={(e) => update((c) => (c.obs.enabled = e.target.checked))} />
          Control OBS
        </label>
        <div className={`pill ${o.enabled && obs?.connected ? "ok" : "wait"}`}>
          <span className="dot" />
          {line}
        </div>
      </div>
      <label className="check">
        <input
          type="checkbox"
          checked={manual}
          disabled={!o.enabled}
          onChange={(e) => {
            setManual(e.target.checked);
            if (!e.target.checked) update((c) => (c.obs = { ...c.obs, host: "", port: 0, password: "" }));
          }}
        />
        Enter the connection myself (for OBS on another PC)
      </label>
      {manual && o.enabled && (
        <div className="row">
          <label className="field">
            <span>PC address (empty = this PC)</span>
            <input value={o.host} placeholder="192.168.1.20" onChange={(e) => update((c) => (c.obs.host = e.target.value.trim()))} />
          </label>
          <label className="field narrow">
            <span>Port</span>
            <input
              inputMode="numeric"
              value={o.port || ""}
              placeholder="4455"
              onChange={(e) => update((c) => (c.obs.port = Math.min(65535, Number(e.target.value.replace(/\D/g, "")) || 0)))}
            />
          </label>
          <label className="field">
            <span>Password</span>
            <input type="password" value={o.password} onChange={(e) => update((c) => (c.obs.password = e.target.value))} />
          </label>
        </div>
      )}
    </section>
  );
}
