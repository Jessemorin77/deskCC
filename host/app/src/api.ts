import { invoke } from "@tauri-apps/api/core";

export interface Profile {
  name: string;
  match_exe: string[];
  left_knob: string;
  right_knob: string;
  left_press: string;
  right_press: string;
  key1: string;
  key1_long: string;
  key2: string;
  key2_long: string;
  key3: string;
  key3_long: string;
}

export interface Shortcut {
  label: string;
  icon: string;
  open: string;
  steals_focus: boolean;
}

export interface Config {
  link: string;
  volume_step: number;
  reverse_knobs: boolean;
  sleep_enabled: boolean;
  sleep_minutes: number;
  profiles: Profile[];
  shortcuts: Shortcut[];
}

export interface Status {
  connected: boolean;
  apps: string[];
  link: string;
  device: string;
  profile: string;
  foreground: string;
  mic_muted: boolean;
  last_error: string | null;
}

const inTauri = "__TAURI_INTERNALS__" in window;

// Browser preview (npm run dev without Tauri): sample data so the UI can be worked on anywhere.
const demoConfig: Config = {
  link: "auto",
  volume_step: 2,
  reverse_knobs: false,
  sleep_enabled: true,
  sleep_minutes: 2,
  profiles: [
    { name: "Default", match_exe: [], left_knob: "game_or_master", right_knob: "app:Discord.exe", left_press: "mute_target", right_press: "mute_target", key1: "tab:cycle", key1_long: "tab:home", key2: "mic_toggle", key2_long: "none", key3: "media:toggle", key3_long: "media:next" },
    { name: "CS2", match_exe: ["cs2.exe"], left_knob: "app:cs2.exe", right_knob: "app:Discord.exe", left_press: "mute_target", right_press: "mute_target", key1: "tab:cycle", key1_long: "tab:home", key2: "mic_toggle", key2_long: "none", key3: "media:toggle", key3_long: "media:next" },
  ],
  shortcuts: [{ label: "Discord", icon: "chat", open: "discord://", steals_focus: true }],
};

export const api = {
  getConfig: (): Promise<Config> => (inTauri ? invoke("get_config") : Promise.resolve(structuredClone(demoConfig))),
  saveConfig: (config: Config): Promise<void> => (inTauri ? invoke("save_config", { config }) : Promise.resolve()),
  getStatus: (): Promise<Status> =>
    inTauri
      ? invoke("get_status")
      : Promise.resolve({ connected: true, apps: ["cs2.exe", "Discord.exe", "Spotify.exe"], link: "preview", device: "simulator", profile: "CS2", foreground: "cs2.exe", mic_muted: false, last_error: null }),
  listPorts: (): Promise<string[]> => (inTauri ? invoke("list_ports") : Promise.resolve(["COM3"])),
  configPath: (): Promise<string> => (inTauri ? invoke("get_config_path") : Promise.resolve("(preview)")),
};
