//! DeskCC tray app.
//!
//! At rest there are **no windows**: just the tray icon and the engine thread, so no WebView2
//! process is running while you game. The settings window is created when opened from the tray
//! and destroyed when closed.

use std::path::PathBuf;
use std::sync::Mutex;
use std::time::Duration;

use deskcc_core::{config::Config, Control, EngineHandle, Status};
use tauri::menu::{Menu, MenuItem, PredefinedMenuItem};
use tauri::tray::{MouseButton, MouseButtonState, TrayIconBuilder, TrayIconEvent};
use tauri::{AppHandle, Manager, WebviewUrl, WebviewWindowBuilder};

struct AppState {
    engine: Mutex<Option<EngineHandle>>,
    config_path: PathBuf,
    config: Mutex<Config>,
}

// ---------------- commands (settings window) ----------------

#[tauri::command]
fn get_config(state: tauri::State<AppState>) -> Config {
    state.config.lock().unwrap().clone()
}

#[tauri::command]
fn save_config(state: tauri::State<AppState>, config: Config) -> Result<(), String> {
    config.save(&state.config_path).map_err(|e| format!("{e:#}"))?;
    *state.config.lock().unwrap() = config.clone();
    if let Some(engine) = state.engine.lock().unwrap().as_ref() {
        let _ = engine.control.send(Control::Reload(config));
    }
    Ok(())
}

#[tauri::command]
fn get_status(state: tauri::State<AppState>) -> Status {
    state.engine.lock().unwrap().as_ref().map(|e| e.status.lock().unwrap().clone()).unwrap_or_default()
}

#[tauri::command]
fn list_ports() -> Vec<String> {
    serialport::available_ports().map(|v| v.into_iter().map(|p| p.port_name).collect()).unwrap_or_default()
}

#[tauri::command]
fn get_config_path(state: tauri::State<AppState>) -> String {
    state.config_path.display().to_string()
}

// ---------------- windows / tray ----------------

fn open_settings(app: &AppHandle) {
    if let Some(w) = app.get_webview_window("settings") {
        let _ = w.unminimize();
        let _ = w.set_focus();
        return;
    }
    let _ = WebviewWindowBuilder::new(app, "settings", WebviewUrl::App("index.html".into()))
        .title("DeskCC Settings")
        .inner_size(760.0, 720.0)
        .min_inner_size(560.0, 480.0)
        .build();
}

fn status_line(st: &Status) -> String {
    if st.connected {
        format!("Connected - {} profile", if st.profile.is_empty() { "Default" } else { &st.profile })
    } else {
        "Waiting for device".to_string()
    }
}

pub fn run() {
    env_logger::Builder::new().filter_level(log::LevelFilter::Info).init();
    let config_path = Config::default_path();
    let config = match Config::load_or_create(&config_path) {
        Ok(c) => c,
        Err(e) => {
            log::error!("config: {e:#}; using defaults");
            Config::default()
        }
    };

    tauri::Builder::default()
        .manage(AppState { engine: Mutex::new(None), config_path, config: Mutex::new(config.clone()) })
        .invoke_handler(tauri::generate_handler![get_config, save_config, get_status, list_ports, get_config_path])
        .setup(move |app| {
            // engine
            let engine = deskcc_core::spawn(config, || deskcc_core::native_platform().expect("platform init"));
            let status = engine.status.clone();
            *app.state::<AppState>().engine.lock().unwrap() = Some(engine);

            // tray
            let status_item = MenuItem::with_id(app, "status", "Starting...", false, None::<&str>)?;
            let settings = MenuItem::with_id(app, "settings", "Settings...", true, None::<&str>)?;
            let quit = MenuItem::with_id(app, "quit", "Quit DeskCC", true, None::<&str>)?;
            let sep = PredefinedMenuItem::separator(app)?;
            let menu = Menu::with_items(app, &[&status_item, &sep, &settings, &quit])?;
            let icon = tauri::image::Image::from_bytes(include_bytes!("../icons/tray.png"))?;
            let tray = TrayIconBuilder::with_id("main")
                .icon(icon)
                .tooltip("DeskCC")
                .menu(&menu)
                .show_menu_on_left_click(false)
                .on_menu_event(|app, ev| match ev.id().as_ref() {
                    "settings" => open_settings(app),
                    "quit" => {
                        if let Some(e) = app.state::<AppState>().engine.lock().unwrap().take() {
                            e.stop();
                        }
                        app.exit(0);
                    }
                    _ => {}
                })
                .on_tray_icon_event(|tray, ev| {
                    if let TrayIconEvent::Click { button: MouseButton::Left, button_state: MouseButtonState::Up, .. } = ev {
                        open_settings(tray.app_handle());
                    }
                })
                .build(app)?;

            // keep the tray status line current
            std::thread::spawn(move || {
                let mut last = String::new();
                loop {
                    std::thread::sleep(Duration::from_millis(750));
                    let st = status.lock().unwrap().clone();
                    let line = status_line(&st);
                    if line != last {
                        let _ = status_item.set_text(&line);
                        let _ = tray.set_tooltip(Some(format!("DeskCC - {line}")));
                        last = line;
                    }
                }
            });
            Ok(())
        })
        .build(tauri::generate_context!())
        .expect("building DeskCC")
        .run(|_app, event| {
            // Closing the settings window must not quit the app: it keeps running in the tray.
            if let tauri::RunEvent::ExitRequested { api, code, .. } = event {
                if code.is_none() {
                    api.prevent_exit();
                }
            }
        });
}
