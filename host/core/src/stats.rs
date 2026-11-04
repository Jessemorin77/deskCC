//! Real system stats via `sysinfo` (works on Windows, Linux and macOS).

use std::time::Instant;

use sysinfo::{Components, Networks, System};

use crate::backend::{StatsBackend, StatsSample};

pub struct SysStats {
    sys: System,
    nets: Networks,
    comps: Components,
    last: Instant,
}

impl SysStats {
    pub fn new() -> Self {
        let mut sys = System::new();
        sys.refresh_cpu_usage();
        sys.refresh_memory();
        Self { sys, nets: Networks::new_with_refreshed_list(), comps: Components::new_with_refreshed_list(), last: Instant::now() }
    }
}

impl Default for SysStats {
    fn default() -> Self {
        Self::new()
    }
}

impl StatsBackend for SysStats {
    fn sample(&mut self) -> StatsSample {
        let dt = self.last.elapsed().as_secs_f64().max(0.05);
        self.last = Instant::now();
        self.sys.refresh_cpu_usage();
        self.sys.refresh_memory();
        self.nets.refresh();
        let (mut rx, mut tx) = (0u64, 0u64);
        for (_name, data) in self.nets.iter() {
            rx += data.received();
            tx += data.transmitted();
        }
        self.comps.refresh();
        let cpu_temp = self
            .comps
            .iter()
            .filter(|c| {
                let l = c.label().to_ascii_lowercase();
                l.contains("cpu") || l.contains("package") || l.contains("tctl") || l.contains("core")
            })
            .map(|c| c.temperature())
            .filter(|t| t.is_finite() && *t > 0.0)
            .fold(None, |acc: Option<f32>, t| Some(acc.map_or(t, |a| a.max(t))));
        StatsSample {
            cpu_pct: self.sys.global_cpu_usage(),
            ram_used_mb: self.sys.used_memory() / (1024 * 1024),
            ram_total_mb: self.sys.total_memory() / (1024 * 1024),
            net_down_kbps: ((rx as f64 * 8.0 / 1000.0) / dt) as u64,
            net_up_kbps: ((tx as f64 * 8.0 / 1000.0) / dt) as u64,
            gpu_pct: None,
            cpu_temp_c: cpu_temp,
            gpu_temp_c: None,
        }
    }
}
