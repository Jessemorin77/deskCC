//! User configuration: link, profiles (knob targets + key bindings, auto-switched by foreground game)
//! and shortcuts. Stored as TOML.

use std::path::{Path, PathBuf};

use anyhow::{bail, Context, Result};
use serde::{Deserialize, Serialize};

use crate::obs::ObsCmd;

/// What a knob controls.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Target {
    Master,
    Mic,
    /// The foreground app's audio session if it has one, else master.
    GameOrMaster,
    App(String),
}

/// What a key / knob push does.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Binding {
    None,
    Tab(u8),
    TabCycle,
    MicToggle,
    Media(crate::backend::MediaCmd),
    Shortcut(u8),
    /// Mute/unmute the knob's own target (only meaningful on knob pushes).
    MuteTarget,
    Obs(ObsCmd),
    /// Mute/unmute one app, by exe name
    MuteApp(String),
    /// Open a URL, app or file
    Open(String),
}

impl Target {
    pub fn parse(s: &str) -> Result<Self> {
        let s = s.trim();
        Ok(match s.to_ascii_lowercase().as_str() {
            "master" => Target::Master,
            "mic" => Target::Mic,
            "game_or_master" | "game" => Target::GameOrMaster,
            _ => match s.split_once(':') {
                Some((k, exe)) if k.eq_ignore_ascii_case("app") && !exe.is_empty() => Target::App(exe.to_string()),
                _ => bail!("unknown knob target '{s}' (use master, mic, game_or_master, app:<exe>)"),
            },
        })
    }
    pub fn to_config(&self) -> String {
        match self {
            Target::Master => "master".into(),
            Target::Mic => "mic".into(),
            Target::GameOrMaster => "game_or_master".into(),
            Target::App(e) => format!("app:{e}"),
        }
    }
}

impl Binding {
    pub fn parse(s: &str) -> Result<Self> {
        use crate::backend::MediaCmd::*;
        let l = s.trim().to_ascii_lowercase();
        Ok(match l.as_str() {
            "" | "none" => Binding::None,
            "mic_toggle" => Binding::MicToggle,
            "mute_target" => Binding::MuteTarget,
            "media:toggle" => Binding::Media(Toggle),
            "media:next" => Binding::Media(Next),
            "media:prev" => Binding::Media(Prev),
            "tab:cycle" => Binding::TabCycle,
            "tab:home" => Binding::Tab(0),
            "tab:volumes" => Binding::Tab(1),
            "tab:system" => Binding::Tab(2),
            "tab:music" => Binding::Tab(3),
            "tab:deck" | "tab:webview" => Binding::Tab(4), // the web tab became the button screen
            "obs:record" => Binding::Obs(ObsCmd::ToggleRecord),
            "obs:pause" => Binding::Obs(ObsCmd::TogglePause),
            "obs:stream" => Binding::Obs(ObsCmd::ToggleStream),
            "obs:replay" => Binding::Obs(ObsCmd::SaveReplay),
            _ => match l.split_once(':') {
                Some(("shortcut", n)) => Binding::Shortcut(n.parse().context("shortcut:<index>")?),
                // names keep their upper and lower case
                Some(("open", _)) => Binding::Open(s.trim()[5..].trim().to_string()),
                Some(("mute", exe)) if !exe.is_empty() => Binding::MuteApp(exe.to_string()),
                Some(("obs", r)) if r.starts_with("scene:") => Binding::Obs(ObsCmd::Scene(s.trim()[10..].to_string())),
                _ => bail!("unknown binding '{s}'"),
            },
        })
    }
}

#[derive(Debug, Clone, Serialize, Deserialize, PartialEq)]
#[serde(default)]
pub struct Profile {
    pub name: String,
    /// Foreground executables that activate this profile (case-insensitive). Empty = default profile.
    pub match_exe: Vec<String>,
    pub left_knob: String,
    pub right_knob: String,
    pub left_press: String,
    pub right_press: String,
    pub key1: String,
    pub key1_long: String,
    pub key2: String,
    pub key2_long: String,
    pub key3: String,
    pub key3_long: String,
}

impl Default for Profile {
    fn default() -> Self {
        Self {
            name: "Default".into(),
            match_exe: vec![],
            left_knob: "game_or_master".into(),
            right_knob: "app:Discord.exe".into(),
            left_press: "mute_target".into(),
            right_press: "mute_target".into(),
            key1: "tab:cycle".into(),
            key1_long: "tab:home".into(),
            key2: "mic_toggle".into(),
            key2_long: "none".into(),
            key3: "media:toggle".into(),
            key3_long: "media:next".into(),
        }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize, PartialEq)]
#[serde(default)]
pub struct Shortcut {
    pub label: String,
    /// generic | record | clip | camera | chat | game | globe | music
    pub icon: String,
    /// A URL or file/app to open (e.g. "discord://", "steam://open/main", "C:\\Tools\\x.exe").
    pub open: String,
    /// Opening an app moves focus. Shown with an orange dot on the device.
    pub steals_focus: bool,
}

impl Default for Shortcut {
    fn default() -> Self {
        Self { label: "Shortcut".into(), icon: "generic".into(), open: String::new(), steals_focus: true }
    }
}

/// One button on the device's button screen.
#[derive(Debug, Clone, Serialize, Deserialize, PartialEq)]
#[serde(default)]
pub struct DeckButton {
    pub label: String,
    /// See `icon_code`
    pub icon: String,
    /// cyan | orange | red | green | purple | blue | pink | white
    pub color: String,
    /// Same actions as keys: "obs:record", "obs:scene:NAME", "mute:APP.exe", "open:URL", "media:next"...
    pub action: String,
}

impl Default for DeckButton {
    fn default() -> Self {
        Self { label: "Button".into(), icon: "generic".into(), color: "cyan".into(), action: "none".into() }
    }
}

/// OBS connection. Everything empty = read it from OBS's own settings on this PC.
#[derive(Debug, Clone, Serialize, Deserialize, PartialEq)]
#[serde(default)]
pub struct ObsConfig {
    pub enabled: bool,
    pub host: String,
    pub port: u16,
    pub password: String,
}

impl Default for ObsConfig {
    fn default() -> Self {
        Self { enabled: true, host: String::new(), port: 0, password: String::new() }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize, PartialEq)]
#[serde(default)]
pub struct Config {
    /// "auto" (find the USB device), "tcp:127.0.0.1:7878" (simulator) or "serial:COM5".
    pub link: String,
    /// Volume change per knob detent, in percent.
    pub volume_step: u8,
    /// Swap the turn direction of both knobs, for builds where clockwise turns the volume down.
    pub reverse_knobs: bool,
    /// Show the screen saver after `sleep_minutes` without touch, knob or key.
    pub sleep_enabled: bool,
    pub sleep_minutes: u16,
    pub obs: ObsConfig,
    pub deck: Vec<DeckButton>,
    pub profiles: Vec<Profile>,
    pub shortcuts: Vec<Shortcut>,
}

impl Default for Config {
    fn default() -> Self {
        let cs2 = Profile {
            name: "CS2".into(),
            match_exe: vec!["cs2.exe".into()],
            left_knob: "app:cs2.exe".into(),
            ..Profile::default()
        };
        let siege = Profile {
            name: "Siege".into(),
            match_exe: vec!["RainbowSix.exe".into(), "RainbowSix_BE.exe".into(), "RainbowSix_Vulkan.exe".into()],
            left_knob: "game_or_master".into(),
            ..Profile::default()
        };
        let sc = |label: &str, icon: &str, open: &str, steals: bool| Shortcut {
            label: label.into(), icon: icon.into(), open: open.into(), steals_focus: steals,
        };
        Self {
            link: "auto".into(),
            volume_step: 2,
            reverse_knobs: false,
            sleep_enabled: true,
            sleep_minutes: 2,
            obs: ObsConfig::default(),
            deck: [
                ("Record", "record_dot", "red", "obs:record"),
                ("Pause rec", "pause", "orange", "obs:pause"),
                ("Save clip", "clip", "cyan", "obs:replay"),
                ("Go live", "stream", "purple", "obs:stream"),
                ("Mute mic", "mute", "orange", "mic_toggle"),
                ("Mute Discord", "chat", "blue", "mute:Discord.exe"),
                ("Play / pause", "play", "green", "media:toggle"),
                ("Next song", "next", "green", "media:next"),
                ("Discord", "chat", "blue", "open:discord://"),
                ("Steam", "game", "white", "open:steam://open/main"),
                ("Spotify", "music", "green", "open:spotify:"),
                ("Home", "home", "cyan", "tab:home"),
            ]
            .map(|(label, icon, color, action)| DeckButton { label: label.into(), icon: icon.into(), color: color.into(), action: action.into() })
            .to_vec(),
            profiles: vec![Profile::default(), cs2, siege],
            shortcuts: vec![
                sc("Discord", "chat", "discord://", true),
                sc("Steam", "game", "steam://open/main", true),
                sc("Spotify", "music", "spotify:", true),
                sc("R6 Tracker", "globe", "https://r6.tracker.network", true),
                sc("Leetify", "globe", "https://leetify.com", true),
                sc("Screenshots", "camera", "shell:::{20D04FE0-3AEA-1069-A2D8-08002B30309D}", true),
            ],
        }
    }
}

impl Config {
    pub fn default_path() -> PathBuf {
        let base = std::env::var_os("APPDATA")
            .map(PathBuf::from)
            .or_else(|| std::env::var_os("XDG_CONFIG_HOME").map(PathBuf::from))
            .or_else(|| std::env::var_os("HOME").map(|h| PathBuf::from(h).join(".config")))
            .unwrap_or_else(|| PathBuf::from("."));
        base.join("DeskCC").join("config.toml")
    }

    /// Load, or create the default file if missing.
    pub fn load_or_create(path: &Path) -> Result<Self> {
        if path.exists() {
            let text = std::fs::read_to_string(path).with_context(|| format!("reading {}", path.display()))?;
            let cfg: Config = toml::from_str(&text).with_context(|| format!("parsing {}", path.display()))?;
            cfg.validate()?;
            Ok(cfg)
        } else {
            let cfg = Config::default();
            cfg.save(path)?;
            Ok(cfg)
        }
    }

    pub fn save(&self, path: &Path) -> Result<()> {
        self.validate()?;
        if let Some(dir) = path.parent() {
            std::fs::create_dir_all(dir)?;
        }
        std::fs::write(path, toml::to_string_pretty(self)?)?;
        Ok(())
    }

    /// Check every target and binding parses, so a typo fails loudly at save time.
    pub fn validate(&self) -> Result<()> {
        if self.profiles.is_empty() {
            bail!("at least one profile is required");
        }
        for p in &self.profiles {
            for t in [&p.left_knob, &p.right_knob] {
                Target::parse(t).with_context(|| format!("profile '{}'", p.name))?;
            }
            for b in [&p.left_press, &p.right_press, &p.key1, &p.key1_long, &p.key2, &p.key2_long, &p.key3, &p.key3_long] {
                Binding::parse(b).with_context(|| format!("profile '{}'", p.name))?;
            }
        }
        if self.deck.len() > deskcc_proto::MAX_DECK {
            bail!("the button screen holds {} buttons", deskcc_proto::MAX_DECK);
        }
        for b in &self.deck {
            Binding::parse(&b.action).with_context(|| format!("button '{}'", b.label))?;
        }
        Ok(())
    }

    /// Idle seconds before the device sleeps, 0 = never.
    pub fn sleep_after_s(&self) -> u16 {
        if self.sleep_enabled { self.sleep_minutes.clamp(1, 1000) * 60 } else { 0 }
    }

    /// The profile for a foreground exe: first profile whose match_exe contains it, else the first
    /// profile with an empty match list, else the first profile.
    pub fn profile_for(&self, exe: Option<&str>) -> &Profile {
        if let Some(exe) = exe {
            if let Some(p) = self.profiles.iter().find(|p| p.match_exe.iter().any(|m| m.eq_ignore_ascii_case(exe))) {
                return p;
            }
        }
        self.profiles.iter().find(|p| p.match_exe.is_empty()).unwrap_or(&self.profiles[0])
    }
}

pub fn icon_code(name: &str) -> u8 {
    match name.to_ascii_lowercase().as_str() {
        "record" => 1,
        "clip" => 2,
        "camera" => 3,
        "chat" => 4,
        "game" => 5,
        "globe" => 6,
        "music" => 7,
        "record_dot" => 8,
        "pause" => 9,
        "stream" => 10,
        "scene" => 11,
        "volume" => 12,
        "mute" => 13,
        "play" => 14,
        "next" => 15,
        "prev" => 16,
        "folder" => 17,
        "home" => 18,
        "settings" => 19,
        "bell" => 20,
        "bolt" => 21,
        "save" => 22,
        "power" => 23,
        _ => 0,
    }
}

pub fn color_code(name: &str) -> u8 {
    ["cyan", "orange", "red", "green", "purple", "blue", "pink", "white"].iter().position(|c| name.eq_ignore_ascii_case(c)).unwrap_or(0) as u8
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn default_roundtrips_and_validates() {
        let c = Config::default();
        let text = toml::to_string_pretty(&c).unwrap();
        let back: Config = toml::from_str(&text).unwrap();
        assert_eq!(c, back);
        back.validate().unwrap();
    }

    #[test]
    fn profile_matching() {
        let c = Config::default();
        assert_eq!(c.profile_for(Some("CS2.EXE")).name, "CS2");
        assert_eq!(c.profile_for(Some("RainbowSix_BE.exe")).name, "Siege");
        assert_eq!(c.profile_for(Some("notepad.exe")).name, "Default");
        assert_eq!(c.profile_for(None).name, "Default");
    }

    #[test]
    fn parse_errors_are_reported() {
        assert!(Target::parse("app:").is_err());
        assert!(Binding::parse("tab:nope").is_err());
        assert_eq!(Target::parse("APP:Discord.exe").unwrap(), Target::App("Discord.exe".into()));
        assert_eq!(Binding::parse("shortcut:3").unwrap(), Binding::Shortcut(3));
        assert_eq!(Binding::parse("obs:record").unwrap(), Binding::Obs(ObsCmd::ToggleRecord));
        assert_eq!(Binding::parse("obs:scene:Face Cam: Big").unwrap(), Binding::Obs(ObsCmd::Scene("Face Cam: Big".into())));
        assert_eq!(Binding::parse("open:C:\\Games\\A.exe").unwrap(), Binding::Open("C:\\Games\\A.exe".into()));
        assert_eq!(Binding::parse("mute:Discord.exe").unwrap(), Binding::MuteApp("discord.exe".into()));
        assert!(Binding::parse("obs:nope").is_err());
    }

    #[test]
    fn partial_file_gets_defaults() {
        let c: Config = toml::from_str("link = \"tcp:127.0.0.1:7878\"").unwrap();
        assert_eq!(c.volume_step, 2);
        assert_eq!(c.sleep_after_s(), 120, "configs from before the setting keep the old behavior");
        assert_eq!(c.profiles.len(), 3);
    }
}
