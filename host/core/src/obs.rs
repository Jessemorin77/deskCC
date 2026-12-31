//! OBS Studio control over obs-websocket v5 (built into OBS 28 and newer).
//!
//! Runs on its own thread, so a slow or closed OBS never holds up the device. With no address or
//! password configured, both come from OBS's own settings file on this PC: the user only has to
//! switch the WebSocket server on in OBS.

use std::net::{TcpStream, ToSocketAddrs};
use std::path::PathBuf;
use std::sync::mpsc::{self, Receiver, RecvTimeoutError, Sender};
use std::sync::{Arc, Mutex};
use std::thread;
use std::time::{Duration, Instant};

use anyhow::{anyhow, bail, Context, Result};
use base64::{engine::general_purpose::STANDARD as B64, Engine as _};
use log::{debug, info};
use serde_json::{json, Value};
use sha2::{Digest, Sha256};
use tungstenite::{Message, WebSocket};

use crate::config::ObsConfig;

const POLL_EVERY: Duration = Duration::from_millis(500);
const RETRY_EVERY: Duration = Duration::from_secs(3);
const IO_TIMEOUT: Duration = Duration::from_secs(3);
const DEFAULT_PORT: u16 = 4455;

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum ObsCmd {
    ToggleRecord,
    TogglePause,
    ToggleStream,
    /// Save the replay buffer; starts the buffer first if it isn't running.
    SaveReplay,
    Scene(String),
}

/// What OBS is doing. `error` says in plain words why there is no connection.
#[derive(Debug, Clone, Default, PartialEq, serde::Serialize)]
pub struct ObsState {
    pub connected: bool,
    pub recording: bool,
    pub paused: bool,
    pub streaming: bool,
    pub replay: bool,
    pub record_s: u32,
    pub scene: String,
    pub scenes: Vec<String>,
    pub error: Option<String>,
}

enum Msg {
    Cmd(ObsCmd),
    Config(ObsConfig),
}

pub struct Obs {
    tx: Sender<Msg>,
    state: Arc<Mutex<ObsState>>,
    notices: Receiver<String>,
}

impl Obs {
    /// The worker ends when this handle is dropped.
    pub fn spawn(cfg: ObsConfig) -> Self {
        let (tx, rx) = mpsc::channel();
        let (ntx, notices) = mpsc::channel();
        let state = Arc::new(Mutex::new(ObsState::default()));
        let st = state.clone();
        thread::Builder::new().name("deskcc-obs".into()).spawn(move || worker(cfg, rx, st, ntx)).expect("spawn obs thread");
        Self { tx, state, notices }
    }
    pub fn send(&self, c: ObsCmd) {
        let _ = self.tx.send(Msg::Cmd(c));
    }
    pub fn configure(&self, c: ObsConfig) {
        let _ = self.tx.send(Msg::Config(c));
    }
    pub fn state(&self) -> ObsState {
        self.state.lock().unwrap().clone()
    }
    /// Short messages for the person, such as "Recording saved".
    pub fn notice(&self) -> Option<String> {
        self.notices.try_recv().ok()
    }
}

fn worker(mut cfg: ObsConfig, rx: Receiver<Msg>, state: Arc<Mutex<ObsState>>, notices: Sender<String>) {
    loop {
        let why = if !cfg.enabled {
            "OBS control is turned off in settings".to_string()
        } else {
            match Client::connect(&cfg) {
                Ok(mut c) => {
                    info!("OBS connected");
                    match c.run(&rx, &state, &notices) {
                        Ok(Some(new)) => {
                            cfg = new;
                            *state.lock().unwrap() = ObsState::default();
                            continue;
                        }
                        Ok(None) => return,
                        Err(e) => debug!("OBS: {e:#}"),
                    }
                    "OBS was closed".to_string()
                }
                Err(e) => format!("{e:#}"),
            }
        };
        *state.lock().unwrap() = ObsState { error: Some(why.clone()), ..Default::default() };
        // wait before the next try; answer button presses meanwhile
        let until = Instant::now() + RETRY_EVERY;
        loop {
            match rx.recv_timeout(until.saturating_duration_since(Instant::now())) {
                Ok(Msg::Cmd(_)) => {
                    let _ = notices.send(why.clone());
                }
                Ok(Msg::Config(c)) => {
                    cfg = c;
                    break;
                }
                Err(RecvTimeoutError::Timeout) => break,
                Err(RecvTimeoutError::Disconnected) => return,
            }
        }
    }
}

/// OBS's own WebSocket settings on this PC.
fn local_settings_path() -> Option<PathBuf> {
    let base = std::env::var_os("APPDATA").map(PathBuf::from)?;
    Some(base.join("obs-studio").join("plugin_config").join("obs-websocket").join("config.json"))
}

fn endpoint(cfg: &ObsConfig, local: Option<&str>) -> Result<(String, u16, String)> {
    let manual = !cfg.host.trim().is_empty() || !cfg.password.is_empty() || cfg.port != 0;
    let mut port = DEFAULT_PORT;
    let mut password = String::new();
    let remote = !matches!(cfg.host.trim(), "" | "localhost" | "127.0.0.1");
    if !remote {
        match local {
            Some(text) => {
                let v: Value = serde_json::from_str(text.trim_start_matches('\u{feff}')).context("OBS settings file is not readable")?;
                if v["server_enabled"].as_bool() == Some(false) {
                    bail!("Turn on the WebSocket server in OBS: Tools, WebSocket Server Settings");
                }
                port = v["server_port"].as_u64().and_then(|p| u16::try_from(p).ok()).unwrap_or(DEFAULT_PORT);
                password = v["server_password"].as_str().unwrap_or("").to_string();
            }
            None if !manual => bail!("OBS Studio 28 or newer was not found on this PC"),
            None => {}
        }
    }
    let host = if cfg.host.trim().is_empty() { "127.0.0.1".to_string() } else { cfg.host.trim().to_string() };
    if cfg.port != 0 {
        port = cfg.port;
    }
    if !cfg.password.is_empty() {
        password = cfg.password.clone();
    }
    Ok((host, port, password))
}

fn auth_string(password: &str, salt: &str, challenge: &str) -> String {
    let secret = B64.encode(Sha256::digest(format!("{password}{salt}")));
    B64.encode(Sha256::digest(format!("{secret}{challenge}")))
}

struct Client {
    ws: WebSocket<TcpStream>,
    next_id: u64,
}

impl Client {
    fn connect(cfg: &ObsConfig) -> Result<Self> {
        let local = local_settings_path().and_then(|p| std::fs::read_to_string(p).ok());
        let (host, port, password) = endpoint(cfg, local.as_deref())?;
        let closed = || anyhow!("OBS isn't open");
        let addr = (host.as_str(), port).to_socket_addrs().map_err(|_| anyhow!("Can't find the PC \"{host}\""))?.next().ok_or_else(closed)?;
        let tcp = TcpStream::connect_timeout(&addr, Duration::from_secs(1)).map_err(|_| closed())?;
        tcp.set_nodelay(true).ok();
        tcp.set_read_timeout(Some(IO_TIMEOUT))?;
        tcp.set_write_timeout(Some(IO_TIMEOUT))?;
        let (ws, _) = tungstenite::client(format!("ws://{host}:{port}"), tcp).map_err(|_| anyhow!("OBS did not answer on port {port}"))?;
        let mut c = Self { ws, next_id: 0 };
        let hello = c.read_op(0).context("OBS did not say hello")?;
        // eventSubscriptions 0: this client polls, so it needs no events
        let mut ident = json!({ "rpcVersion": 1, "eventSubscriptions": 0 });
        if let Some(a) = hello.get("authentication") {
            let s = |k: &str| a[k].as_str().unwrap_or("").to_string();
            ident["authentication"] = json!(auth_string(&password, &s("salt"), &s("challenge")));
        }
        c.write(1, ident)?;
        c.read_op(2).map_err(|_| anyhow!("OBS refused the password. Check it in OBS: Tools, WebSocket Server Settings"))?;
        Ok(c)
    }

    fn write(&mut self, op: u8, d: Value) -> Result<()> {
        self.ws.send(Message::text(json!({ "op": op, "d": d }).to_string()))?;
        Ok(())
    }

    /// Next message with this op; anything else is skipped.
    fn read_op(&mut self, op: u64) -> Result<Value> {
        loop {
            match self.ws.read()? {
                Message::Text(t) => {
                    let mut v: Value = serde_json::from_str(t.as_str())?;
                    if v["op"].as_u64() == Some(op) {
                        return Ok(v["d"].take());
                    }
                }
                Message::Close(_) => bail!("closed"),
                _ => {}
            }
        }
    }

    /// Outer error: the connection is gone. Inner error: OBS answered no, with its reason.
    fn request(&mut self, kind: &str, data: Value) -> Result<std::result::Result<Value, String>> {
        self.next_id += 1;
        let id = self.next_id.to_string();
        self.write(6, json!({ "requestType": kind, "requestId": id, "requestData": data }))?;
        loop {
            let mut d = self.read_op(7)?;
            if d["requestId"].as_str() != Some(&id) {
                continue;
            }
            return Ok(if d["requestStatus"]["result"].as_bool() == Some(true) {
                Ok(d["responseData"].take())
            } else {
                Err(d["requestStatus"]["comment"].as_str().unwrap_or("OBS said no").to_string())
            });
        }
    }

    fn poll(&mut self) -> Result<ObsState> {
        let on = |v: &Value, k: &str| v[k].as_bool().unwrap_or(false);
        let rec = self.request("GetRecordStatus", json!({}))?.unwrap_or_default();
        let stream = self.request("GetStreamStatus", json!({}))?.unwrap_or_default();
        // fails when the replay buffer is switched off in OBS's output settings
        let replay = self.request("GetReplayBufferStatus", json!({}))?.unwrap_or_default();
        let scenes = self.request("GetSceneList", json!({}))?.unwrap_or_default();
        let mut names: Vec<String> =
            scenes["scenes"].as_array().map(|a| a.iter().filter_map(|s| s["sceneName"].as_str().map(String::from)).collect()).unwrap_or_default();
        names.reverse(); // OBS lists them bottom to top
        Ok(ObsState {
            connected: true,
            recording: on(&rec, "outputActive"),
            paused: on(&rec, "outputPaused"),
            record_s: (rec["outputDuration"].as_f64().unwrap_or(0.0) / 1000.0) as u32,
            streaming: on(&stream, "outputActive"),
            replay: on(&replay, "outputActive"),
            scene: scenes["currentProgramSceneName"].as_str().unwrap_or("").to_string(),
            scenes: names,
            error: None,
        })
    }

    fn command(&mut self, c: ObsCmd, now: &ObsState) -> Result<Option<String>> {
        let (kind, data, done) = match c {
            ObsCmd::ToggleRecord => ("ToggleRecord", json!({}), now.recording.then_some("Recording saved")),
            ObsCmd::TogglePause if !now.recording => return Ok(Some("Nothing is recording".into())),
            ObsCmd::TogglePause => ("ToggleRecordPause", json!({}), None),
            ObsCmd::ToggleStream => ("ToggleStream", json!({}), None),
            ObsCmd::SaveReplay if now.replay => ("SaveReplayBuffer", json!({}), Some("Clip saved")),
            ObsCmd::SaveReplay => ("StartReplayBuffer", json!({}), Some("Replay buffer started. Press again to save a clip")),
            ObsCmd::Scene(name) => ("SetCurrentProgramScene", json!({ "sceneName": name }), None),
        };
        Ok(match self.request(kind, data)? {
            Ok(_) => done.map(String::from),
            Err(_) if kind == "StartReplayBuffer" => Some("Turn on Replay Buffer in OBS: Settings, Output".into()),
            Err(why) => Some(format!("OBS: {why}")),
        })
    }

    /// Ok(Some) = new settings, reconnect. Ok(None) = the app is closing.
    fn run(&mut self, rx: &Receiver<Msg>, state: &Mutex<ObsState>, notices: &Sender<String>) -> Result<Option<ObsConfig>> {
        loop {
            let s = self.poll()?;
            *state.lock().unwrap() = s.clone();
            match rx.recv_timeout(POLL_EVERY) {
                Ok(Msg::Cmd(c)) => {
                    if let Some(n) = self.command(c, &s)? {
                        let _ = notices.send(n);
                    }
                    // OBS needs a moment before its status shows the change
                    thread::sleep(Duration::from_millis(60));
                }
                Ok(Msg::Config(c)) => return Ok(Some(c)),
                Err(RecvTimeoutError::Timeout) => {}
                Err(RecvTimeoutError::Disconnected) => return Ok(None),
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::net::TcpListener;

    #[test]
    fn auth_matches_the_documented_steps() {
        // password, salt and challenge from obs-websocket's protocol.md; result computed with python hashlib
        assert_eq!(
            auth_string("supersecretpassword", "lM1GncleQOaCu9lT1yeUZhFYnqhsLLP1G5lAGo3ixaI=", "+IxH4CnCiqpX1rM9scsNynZzbOe4KhDeYcTNS3PDaeY="),
            "1Ct943GAT+6YQUUX47Ia/ncufilbe6+oD6lY+5kaCu4="
        );
    }

    #[test]
    fn address_comes_from_obs_settings_unless_overridden() {
        let auto = ObsConfig::default();
        let file = r#"{"server_enabled":true,"server_port":4460,"server_password":"pw"}"#;
        assert_eq!(endpoint(&auto, Some(file)).unwrap(), ("127.0.0.1".into(), 4460, "pw".into()));
        assert!(endpoint(&auto, Some(r#"{"server_enabled":false}"#)).unwrap_err().to_string().contains("Turn on the WebSocket server"));
        assert!(endpoint(&auto, None).is_err());
        // a second streaming PC: this PC's own OBS settings must not leak into it
        let remote = ObsConfig { host: "192.168.1.20".into(), password: "x".into(), ..Default::default() };
        assert_eq!(endpoint(&remote, Some(file)).unwrap(), ("192.168.1.20".into(), 4455, "x".into()));
    }

    /// Just enough of OBS: password check, status and toggles.
    fn fake_obs(l: TcpListener) {
        let mut ws = tungstenite::accept(l.accept().unwrap().0).unwrap();
        let say = |ws: &mut WebSocket<TcpStream>, op: u8, d: Value| ws.send(Message::text(json!({"op": op, "d": d}).to_string()));
        say(&mut ws, 0, json!({"rpcVersion": 1, "authentication": {"salt": "s", "challenge": "c"}})).unwrap();
        let (mut rec, mut scene) = (false, "Game".to_string());
        while let Ok(m) = ws.read() {
            let Message::Text(t) = m else { continue };
            let v: Value = serde_json::from_str(t.as_str()).unwrap();
            if v["op"] == 1 {
                assert_eq!(v["d"]["authentication"], auth_string("pw", "s", "c"));
                say(&mut ws, 2, json!({"negotiatedRpcVersion": 1})).unwrap();
                continue;
            }
            let d = &v["d"];
            let mut ok = true;
            let data = match d["requestType"].as_str().unwrap() {
                "ToggleRecord" => { rec = !rec; json!({"outputActive": rec}) }
                "GetRecordStatus" => json!({"outputActive": rec, "outputPaused": false, "outputDuration": if rec { 61500 } else { 0 }}),
                "GetStreamStatus" => json!({"outputActive": false}),
                "GetSceneList" => json!({"currentProgramSceneName": scene, "scenes": [{"sceneName": "Face cam"}, {"sceneName": "Game"}]}),
                "SetCurrentProgramScene" => { scene = d["requestData"]["sceneName"].as_str().unwrap().into(); json!({}) }
                _ => { ok = false; Value::Null }
            };
            let r = json!({"requestType": d["requestType"], "requestId": d["requestId"], "requestStatus": {"result": ok, "code": if ok {100} else {501}}, "responseData": data});
            if say(&mut ws, 7, r).is_err() { break; }
        }
    }

    fn wait(o: &Obs, what: &str, f: impl Fn(&ObsState) -> bool) -> ObsState {
        let end = Instant::now() + Duration::from_secs(5);
        while Instant::now() < end {
            let s = o.state();
            if f(&s) { return s; }
            thread::sleep(Duration::from_millis(10));
        }
        panic!("timed out: {what}: {:?}", o.state());
    }

    #[test]
    fn records_and_switches_scenes() {
        let l = TcpListener::bind("127.0.0.1:0").unwrap();
        let port = l.local_addr().unwrap().port();
        thread::spawn(move || fake_obs(l));
        let o = Obs::spawn(ObsConfig { port, password: "pw".into(), ..Default::default() });
        let s = wait(&o, "connect", |s| s.connected);
        assert_eq!((s.recording, s.scenes.clone()), (false, vec!["Game".to_string(), "Face cam".to_string()]));
        o.send(ObsCmd::ToggleRecord);
        assert_eq!(wait(&o, "recording", |s| s.recording).record_s, 61);
        o.send(ObsCmd::Scene("Face cam".into()));
        wait(&o, "scene", |s| s.scene == "Face cam");
        o.send(ObsCmd::SaveReplay);
        o.send(ObsCmd::ToggleRecord);
        wait(&o, "stopped", |s| s.connected && !s.recording);
        assert_eq!(o.notice().unwrap(), "Turn on Replay Buffer in OBS: Settings, Output");
        assert_eq!(o.notice().unwrap(), "Recording saved");
    }

    #[test]
    fn a_press_without_obs_explains_itself() {
        let port = TcpListener::bind("127.0.0.1:0").unwrap().local_addr().unwrap().port();
        let o = Obs::spawn(ObsConfig { port, ..Default::default() });
        wait(&o, "error", |s| s.error.is_some());
        o.send(ObsCmd::ToggleRecord);
        thread::sleep(Duration::from_millis(100));
        assert_eq!(o.notice().unwrap(), "OBS isn't open");
    }
}
