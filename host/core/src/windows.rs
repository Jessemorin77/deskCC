//! Windows backends: Core Audio (per-app + master + mic), Global System Media Transport Controls
//! (Spotify and any player that reports to Windows), and the foreground process.
//!
//! None of these APIs change focus or inject input.

use std::collections::BTreeMap;
use std::time::Instant;

use anyhow::{anyhow, Result};
use windows::core::{w, Interface, PCWSTR, PWSTR};
use windows::Media::Control::{
    GlobalSystemMediaTransportControlsSession as GsmtcSession,
    GlobalSystemMediaTransportControlsSessionManager as GsmtcManager,
    GlobalSystemMediaTransportControlsSessionPlaybackStatus as PlaybackStatus,
};
use windows::Storage::Streams::DataReader;
use windows::Win32::Foundation::{CloseHandle, BOOL, HWND, S_OK};
use windows::Win32::Media::Audio::Endpoints::IAudioEndpointVolume;
use windows::Win32::Media::Audio::{
    eCapture, eCommunications, eMultimedia, eRender, AudioSessionStateActive, IAudioSessionControl2,
    IAudioSessionManager2, IMMDevice, IMMDeviceEnumerator, ISimpleAudioVolume, MMDeviceEnumerator,
};
use windows::Win32::System::Com::{CoCreateInstance, CoInitializeEx, CLSCTX_ALL, COINIT_MULTITHREADED};
use windows::Win32::System::Threading::{
    OpenProcess, QueryFullProcessImageNameW, PROCESS_NAME_WIN32, PROCESS_QUERY_LIMITED_INFORMATION,
};
use windows::Win32::System::Time::{GetTimeZoneInformation, TIME_ZONE_INFORMATION};
use windows::Win32::UI::WindowsAndMessaging::{GetForegroundWindow, GetWindowThreadProcessId};

use crate::backend::*;

/// Call once on the engine thread before creating any backend.
pub fn init_com() {
    unsafe {
        let _ = CoInitializeEx(None, COINIT_MULTITHREADED);
    }
}

pub fn exe_name_for_pid(pid: u32) -> Option<String> {
    if pid == 0 {
        return None;
    }
    unsafe {
        let h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, false, pid).ok()?;
        let mut buf = [0u16; 512];
        let mut len = buf.len() as u32;
        let ok = QueryFullProcessImageNameW(h, PROCESS_NAME_WIN32, PWSTR(buf.as_mut_ptr()), &mut len).is_ok();
        let _ = CloseHandle(h);
        if !ok {
            return None;
        }
        let path = String::from_utf16_lossy(&buf[..len as usize]);
        path.rsplit(['\\', '/']).next().map(|s| s.to_string())
    }
}

pub fn utc_offset_min() -> i16 {
    unsafe {
        let mut tz = TIME_ZONE_INFORMATION::default();
        let r = GetTimeZoneInformation(&mut tz);
        // 2 = TIME_ZONE_ID_DAYLIGHT
        let bias = tz.Bias + if r == 2 { tz.DaylightBias } else { tz.StandardBias };
        (-bias) as i16
    }
}

// ============================== audio ==============================

pub struct WinAudio {
    enumerator: IMMDeviceEnumerator,
}

impl WinAudio {
    pub fn new() -> Result<Self> {
        let enumerator: IMMDeviceEnumerator = unsafe { CoCreateInstance(&MMDeviceEnumerator, None, CLSCTX_ALL)? };
        Ok(Self { enumerator })
    }

    fn render(&self) -> Result<IMMDevice> {
        Ok(unsafe { self.enumerator.GetDefaultAudioEndpoint(eRender, eMultimedia)? })
    }

    fn endpoint(&self, mic: bool) -> Result<IAudioEndpointVolume> {
        unsafe {
            let dev = if mic {
                self.enumerator.GetDefaultAudioEndpoint(eCapture, eCommunications)?
            } else {
                self.render()?
            };
            Ok(dev.Activate::<IAudioEndpointVolume>(CLSCTX_ALL, None)?)
        }
    }

    /// (exe, volume interface, active) for every app session on the default output.
    fn app_sessions(&self) -> Result<Vec<(String, ISimpleAudioVolume, bool)>> {
        let mut out = Vec::new();
        unsafe {
            let mgr: IAudioSessionManager2 = self.render()?.Activate(CLSCTX_ALL, None)?;
            let list = mgr.GetSessionEnumerator()?;
            for i in 0..list.GetCount()? {
                let Ok(ctl) = list.GetSession(i) else { continue };
                let Ok(ctl2) = ctl.cast::<IAudioSessionControl2>() else { continue };
                if ctl2.IsSystemSoundsSession() == S_OK {
                    continue;
                }
                let pid = ctl2.GetProcessId().unwrap_or(0);
                let Some(exe) = exe_name_for_pid(pid) else { continue };
                let active = ctl.GetState().map(|s| s == AudioSessionStateActive).unwrap_or(false);
                let Ok(vol) = ctl.cast::<ISimpleAudioVolume>() else { continue };
                out.push((exe, vol, active));
            }
        }
        Ok(out)
    }
}

impl AudioBackend for WinAudio {
    fn sessions(&mut self) -> Result<Vec<AudioSession>> {
        let mut v = Vec::new();
        unsafe {
            if let Ok(ep) = self.endpoint(false) {
                v.push(AudioSession {
                    key: "master".into(),
                    kind: SessionKind::Master,
                    exe: String::new(),
                    display: "Master".into(),
                    volume: ep.GetMasterVolumeLevelScalar().unwrap_or(0.0),
                    muted: ep.GetMute().map(|b| b.as_bool()).unwrap_or(false),
                    active: true,
                });
            }
            if let Ok(ep) = self.endpoint(true) {
                v.push(AudioSession {
                    key: "mic".into(),
                    kind: SessionKind::Mic,
                    exe: String::new(),
                    display: "Mic".into(),
                    volume: ep.GetMasterVolumeLevelScalar().unwrap_or(0.0),
                    muted: ep.GetMute().map(|b| b.as_bool()).unwrap_or(false),
                    active: true,
                });
            }
        }
        // group app sessions by exe (Chrome, Discord etc. open several)
        let mut by_exe: BTreeMap<String, AudioSession> = BTreeMap::new();
        // no output device (e.g. headset unplugged) -> no app sessions, but master/mic may still exist
        let apps = self.app_sessions().unwrap_or_default();
        if v.is_empty() && apps.is_empty() {
            return Err(anyhow!("no audio devices found"));
        }
        for (exe, vol, active) in apps {
            let key = format!("app:{}", exe.to_ascii_lowercase());
            let (volume, muted) = unsafe {
                (vol.GetMasterVolume().unwrap_or(1.0), vol.GetMute().map(|b| b.as_bool()).unwrap_or(false))
            };
            by_exe
                .entry(key.clone())
                .and_modify(|s| {
                    s.active |= active;
                    s.volume = s.volume.max(volume);
                    s.muted &= muted;
                })
                .or_insert(AudioSession { key, kind: SessionKind::App, display: pretty_exe(&exe), exe, volume, muted, active });
        }
        v.extend(by_exe.into_values());
        Ok(v)
    }

    fn set_volume(&mut self, key: &str, volume: f32) -> Result<()> {
        let volume = volume.clamp(0.0, 1.0);
        unsafe {
            match key {
                "master" => self.endpoint(false)?.SetMasterVolumeLevelScalar(volume, std::ptr::null())?,
                "mic" => self.endpoint(true)?.SetMasterVolumeLevelScalar(volume, std::ptr::null())?,
                _ => {
                    let exe = key.strip_prefix("app:").ok_or_else(|| anyhow!("bad key {key}"))?;
                    for (e, vol, _) in self.app_sessions()? {
                        if e.eq_ignore_ascii_case(exe) {
                            vol.SetMasterVolume(volume, std::ptr::null())?;
                        }
                    }
                }
            }
        }
        Ok(())
    }

    fn set_mute(&mut self, key: &str, muted: bool) -> Result<()> {
        let b = BOOL::from(muted);
        unsafe {
            match key {
                "master" => self.endpoint(false)?.SetMute(b, std::ptr::null())?,
                "mic" => self.endpoint(true)?.SetMute(b, std::ptr::null())?,
                _ => {
                    let exe = key.strip_prefix("app:").ok_or_else(|| anyhow!("bad key {key}"))?;
                    for (e, vol, _) in self.app_sessions()? {
                        if e.eq_ignore_ascii_case(exe) {
                            vol.SetMute(b, std::ptr::null())?;
                        }
                    }
                }
            }
        }
        Ok(())
    }
}

// ============================== media ==============================

pub struct WinMedia {
    mgr: Option<GsmtcManager>,
    last_try: Option<Instant>,
}

impl WinMedia {
    pub fn new() -> Self {
        Self { mgr: None, last_try: None }
    }

    fn session(&mut self) -> Option<GsmtcSession> {
        if self.mgr.is_none() {
            if self.last_try.map_or(false, |t| t.elapsed().as_secs() < 5) {
                return None;
            }
            self.last_try = Some(Instant::now());
            self.mgr = GsmtcManager::RequestAsync().and_then(|op| op.get()).ok();
        }
        self.mgr.as_ref()?.GetCurrentSession().ok()
    }
}

impl Default for WinMedia {
    fn default() -> Self {
        Self::new()
    }
}

/// TimeSpan / DateTime are in 100 ns ticks.
const TICKS_PER_SEC: i64 = 10_000_000;

fn now_filetime_ticks() -> i64 {
    // Windows DateTime ticks are since 1601-01-01
    let unix = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap_or_default();
    unix.as_secs() as i64 * TICKS_PER_SEC + unix.subsec_nanos() as i64 / 100 + 116_444_736_000_000_000
}

impl MediaBackend for WinMedia {
    fn now_playing(&mut self) -> Result<Option<MediaInfo>> {
        let Some(s) = self.session() else { return Ok(None) };
        let props = s.TryGetMediaPropertiesAsync()?.get()?;
        let title = props.Title()?.to_string();
        if title.is_empty() {
            return Ok(None);
        }
        let artist = props.Artist()?.to_string();
        let album = props.AlbumTitle()?.to_string();
        let playing = s.GetPlaybackInfo()?.PlaybackStatus()? == PlaybackStatus::Playing;
        let tl = s.GetTimelineProperties()?;
        let mut pos = tl.Position()?.Duration;
        let end = tl.EndTime()?.Duration;
        if playing {
            let updated = tl.LastUpdatedTime()?.UniversalTime;
            if updated > 0 {
                pos += (now_filetime_ticks() - updated).max(0);
            }
        }
        let app = s.SourceAppUserModelId().map(|h| h.to_string()).unwrap_or_default();
        let source = if app.to_ascii_lowercase().contains("spotify") {
            "Spotify".to_string()
        } else {
            let tail = app.rsplit(['\\', '!']).next().unwrap_or(&app).to_string();
            pretty_exe(&tail)
        };
        Ok(Some(MediaInfo {
            art_key: format!("{app}|{artist}|{album}|{title}"),
            title,
            artist,
            album,
            source,
            playing,
            position_s: (pos.max(0) / TICKS_PER_SEC).min(end.max(0) / TICKS_PER_SEC) as u32,
            duration_s: (end.max(0) / TICKS_PER_SEC) as u32,
        }))
    }

    fn artwork(&mut self) -> Result<Option<Vec<u8>>> {
        let Some(s) = self.session() else { return Ok(None) };
        let props = s.TryGetMediaPropertiesAsync()?.get()?;
        let Ok(thumb) = props.Thumbnail() else { return Ok(None) };
        let stream = thumb.OpenReadAsync()?.get()?;
        let size = stream.Size()? as u32;
        if size == 0 || size > 16 * 1024 * 1024 {
            return Ok(None);
        }
        let reader = DataReader::CreateDataReader(&stream)?;
        reader.LoadAsync(size)?.get()?;
        let mut buf = vec![0u8; size as usize];
        reader.ReadBytes(&mut buf)?;
        Ok(Some(buf))
    }

    fn control(&mut self, cmd: MediaCmd) -> Result<()> {
        let s = self.session().ok_or_else(|| anyhow!("no media session"))?;
        match cmd {
            MediaCmd::Toggle => s.TryTogglePlayPauseAsync()?.get()?,
            MediaCmd::Next => s.TrySkipNextAsync()?.get()?,
            MediaCmd::Prev => s.TrySkipPreviousAsync()?.get()?,
        };
        Ok(())
    }
}

// ============================== GPU ==============================

/// GPU load (any vendor) from the Windows "GPU Engine" performance counters, the same source
/// Task Manager uses. Sums 3D-engine utilisation across processes.
struct PdhGpu {
    query: isize,
    counter: isize,
}

impl PdhGpu {
    fn new() -> Option<Self> {
        use windows::Win32::System::Performance::*;
        unsafe {
            let mut query: isize = 0;
            if PdhOpenQueryW(PCWSTR::null(), 0, &mut query) != 0 {
                return None;
            }
            let mut counter: isize = 0;
            if PdhAddEnglishCounterW(query, w!("\\GPU Engine(*engtype_3D)\\Utilization Percentage"), 0, &mut counter) != 0 {
                let _ = PdhCloseQuery(query);
                return None;
            }
            let _ = PdhCollectQueryData(query); // rate counter: first sample primes it
            Some(Self { query, counter })
        }
    }

    fn sample(&mut self) -> Option<f32> {
        use windows::Win32::System::Performance::*;
        unsafe {
            let (query, counter) = (self.query, self.counter);
            if PdhCollectQueryData(query) != 0 {
                return None;
            }
            let (mut size, mut count) = (0u32, 0u32);
            let r = PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE, &mut size, &mut count, None);
            if r != PDH_MORE_DATA || size == 0 {
                return None;
            }
            // buffer of `size` bytes, aligned for the item structs
            let n = (size as usize).div_ceil(std::mem::size_of::<PDH_FMT_COUNTERVALUE_ITEM_W>());
            let mut buf: Vec<PDH_FMT_COUNTERVALUE_ITEM_W> = vec![std::mem::zeroed(); n];
            if PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE, &mut size, &mut count, Some(buf.as_mut_ptr())) != 0 {
                return None;
            }
            let total: f64 = buf[..count as usize]
                .iter()
                .filter(|i| i.FmtValue.CStatus == 0)
                .map(|i| i.FmtValue.Anonymous.doubleValue)
                .sum();
            Some(total.clamp(0.0, 100.0) as f32)
        }
    }
}

impl Drop for PdhGpu {
    fn drop(&mut self) {
        unsafe {
            let _ = windows::Win32::System::Performance::PdhCloseQuery(self.query);
        }
    }
}

/// System stats plus GPU: NVIDIA via NVML (load + temperature), otherwise any vendor via PDH (load only).
pub struct WinStats {
    base: crate::stats::SysStats,
    nvml: Option<nvml_wrapper::Nvml>,
    pdh: Option<PdhGpu>,
}

impl WinStats {
    pub fn new() -> Self {
        let nvml = nvml_wrapper::Nvml::init().ok().filter(|n| n.device_count().map_or(false, |c| c > 0));
        let pdh = if nvml.is_none() { PdhGpu::new() } else { None };
        log::info!("GPU stats: {}", if nvml.is_some() { "NVIDIA (NVML)" } else if pdh.is_some() { "Windows counters" } else { "unavailable" });
        Self { base: crate::stats::SysStats::new(), nvml, pdh }
    }
}

impl Default for WinStats {
    fn default() -> Self {
        Self::new()
    }
}

impl StatsBackend for WinStats {
    fn sample(&mut self) -> StatsSample {
        let mut s = self.base.sample();
        if let Some(nvml) = &self.nvml {
            if let Ok(dev) = nvml.device_by_index(0) {
                s.gpu_pct = dev.utilization_rates().ok().map(|u| u.gpu as f32);
                s.gpu_temp_c = dev
                    .temperature(nvml_wrapper::enum_wrappers::device::TemperatureSensor::Gpu)
                    .ok()
                    .map(|t| t as f32);
            }
        } else if let Some(p) = &mut self.pdh {
            s.gpu_pct = p.sample();
        }
        s
    }
}

// ============================== focus ==============================

pub struct WinFocus;

impl FocusBackend for WinFocus {
    fn foreground_exe(&mut self) -> Option<String> {
        unsafe {
            let hwnd: HWND = GetForegroundWindow();
            if hwnd.0.is_null() {
                return None;
            }
            let mut pid = 0u32;
            GetWindowThreadProcessId(hwnd, Some(&mut pid));
            exe_name_for_pid(pid)
        }
    }
}

/// The real Windows platform. Call from the engine thread.
pub fn platform() -> Result<Platform> {
    init_com();
    Ok(Platform {
        audio: Box::new(WinAudio::new()?),
        media: Box::new(WinMedia::new()),
        stats: Box::new(WinStats::new()),
        focus: Box::new(WinFocus),
    })
}
