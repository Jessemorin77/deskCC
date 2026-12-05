//! deskcc-headless: run the DeskCC host engine in a console.
//!
//!   deskcc-headless [--link auto|tcp:HOST:PORT|serial:COM5] [--mock] [--config PATH] [-v]
//!
//! --mock    simulated audio/media/stats/focus (no Windows APIs touched)
//! -v        debug logging

use std::time::Duration;

use anyhow::{bail, Result};
use deskcc_core::{mock, Config};

fn main() -> Result<()> {
    let mut link = None;
    let mut use_mock = false;
    let mut cfg_path = Config::default_path();
    let mut verbose = false;
    let mut args = std::env::args().skip(1);
    while let Some(a) = args.next() {
        match a.as_str() {
            "--link" => link = args.next(),
            "--mock" => use_mock = true,
            "--config" => cfg_path = args.next().map(Into::into).unwrap_or(cfg_path),
            "-v" | "--verbose" => verbose = true,
            "-h" | "--help" => {
                println!("deskcc-headless [--link auto|tcp:HOST:PORT|serial:PORT] [--mock] [--config PATH] [-v]");
                return Ok(());
            }
            other => bail!("unknown argument {other}"),
        }
    }
    env_logger::Builder::new()
        .filter_level(if verbose { log::LevelFilter::Debug } else { log::LevelFilter::Info })
        .format_timestamp_millis()
        .init();

    let mut cfg = Config::load_or_create(&cfg_path)?;
    log::info!("config: {}", cfg_path.display());
    if let Some(l) = link {
        cfg.link = l;
    }
    log::info!("build: {}", option_env!("GITHUB_SHA").map(|s| &s[..7]).unwrap_or("local"));
    log::info!("link: {}{}", cfg.link, if use_mock { " (mock platform)" } else { "" });

    let handle = deskcc_core::spawn(cfg, move || {
        if use_mock {
            mock::platform().0
        } else {
            deskcc_core::native_platform().expect("platform init")
        }
    });

    let mut last = deskcc_core::Status::default();
    loop {
        std::thread::sleep(Duration::from_millis(500));
        let st = handle.status.lock().unwrap().clone();
        if st.connected != last.connected || st.profile != last.profile {
            if st.connected {
                log::info!("device: {}  link: {}  profile: {}", st.device, st.link, st.profile);
            } else if let Some(e) = &st.last_error {
                log::info!("waiting for device: {e}");
            }
        }
        last = st;
    }
}
