//! DeskCC host engine. Platform-independent except for the `windows` module.

pub mod art;
pub mod backend;
pub mod config;
pub mod engine;
pub mod mock;
pub mod obs;
pub mod stats;
pub mod transport;
#[cfg(windows)]
pub mod windows;

pub use config::Config;
pub use engine::{spawn, Control, EngineHandle, Status};

/// The platform for this OS: real backends on Windows; on other systems real stats with mock
/// audio/media/focus (useful for developing against the simulator on Linux/macOS).
pub fn native_platform() -> anyhow::Result<backend::Platform> {
    #[cfg(windows)]
    {
        windows::platform()
    }
    #[cfg(not(windows))]
    {
        let (mut p, _, _) = mock::platform();
        p.stats = Box::new(stats::SysStats::new());
        Ok(p)
    }
}
