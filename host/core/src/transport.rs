//! Device links: USB serial (CDC) for the real device, TCP for the desktop simulator.

use std::io::{Read, Write};
use std::net::{Shutdown, TcpStream};
use std::time::Duration;

use anyhow::{anyhow, bail, Context, Result};

/// Espressif's USB vendor ID (TinyUSB default on ESP32-S2/S3/P4).
pub const ESPRESSIF_VID: u16 = 0x303A;
/// WCH (CH340/CH343) USB-UART bridge: the CrowPanel P4's "USB1" port, used by prototype firmware v0.
pub const WCH_VID: u16 = 0x1A86;

pub struct Link {
    pub reader: Box<dyn Read + Send>,
    pub writer: Box<dyn Write + Send>,
    pub description: String,
    closer: Box<dyn FnMut() + Send>,
}

impl Link {
    /// Unblock the reader thread and close the connection.
    pub fn close(&mut self) {
        (self.closer)();
    }
}

pub fn open(spec: &str) -> Result<Link> {
    let spec = spec.trim();
    if let Some(addr) = spec.strip_prefix("tcp:") {
        open_tcp(addr)
    } else if let Some(port) = spec.strip_prefix("serial:") {
        // serial:COM3 or serial:COM3@2000000
        let (name, baud) = match port.split_once('@') {
            Some((n, b)) => (n, b.parse().with_context(|| format!("bad baud rate '{b}'"))?),
            None => (port, DEFAULT_BAUD),
        };
        open_serial(name, baud)
    } else if spec.eq_ignore_ascii_case("auto") {
        let port = find_device_port()?;
        open_serial(&port, DEFAULT_BAUD)
    } else {
        bail!("unknown link '{spec}' (use auto, tcp:HOST:PORT or serial:PORT)")
    }
}

fn open_tcp(addr: &str) -> Result<Link> {
    let sock = addr
        .parse()
        .or_else(|_| std::net::ToSocketAddrs::to_socket_addrs(addr).map_err(|e| anyhow!(e))?.next().ok_or_else(|| anyhow!("no address")))
        .with_context(|| format!("bad address {addr}"))?;
    let s = TcpStream::connect_timeout(&sock, Duration::from_secs(2)).with_context(|| format!("connecting to {addr}"))?;
    s.set_nodelay(true)?;
    let r = s.try_clone()?;
    let w = s.try_clone()?;
    Ok(Link {
        reader: Box::new(r),
        writer: Box::new(w),
        description: format!("simulator at {addr}"),
        closer: Box::new(move || {
            let _ = s.shutdown(Shutdown::Both);
        }),
    })
}

/// Serial reads time out every 2 ms. On Windows the reader and writer share one synchronous
/// handle, so a write waits until the pending read returns: a long read timeout throttles every
/// write to that timeout (we measured ~200 ms per message). Short timeouts keep writes immediate.
struct SerialReader {
    port: Box<dyn serialport::SerialPort>,
    stop: std::sync::Arc<std::sync::atomic::AtomicBool>,
}

impl Read for SerialReader {
    fn read(&mut self, buf: &mut [u8]) -> std::io::Result<usize> {
        loop {
            if self.stop.load(std::sync::atomic::Ordering::Relaxed) {
                return Ok(0);
            }
            match self.port.read(buf) {
                Err(e) if e.kind() == std::io::ErrorKind::TimedOut => continue,
                other => return other,
            }
        }
    }
}

/// Must match LINK_BAUD in firmware/p4/main/link_uart.c.
pub const DEFAULT_BAUD: u32 = 921_600;

fn open_serial(name: &str, baud: u32) -> Result<Link> {
    let mut port = serialport::new(name, baud)
        .timeout(Duration::from_millis(2))
        .flow_control(serialport::FlowControl::None)
        .open()
        .with_context(|| format!("opening {name}"))?;
    // Boards with the ESP auto-download circuit: DTR=0 while RTS=1 pulls EN low (reset).
    // Windows opens the port with both asserted, so release RTS first, then DTR: the
    // intermediate state (DTR=1, RTS=0) only touches the boot pin, never EN.
    let _ = port.write_request_to_send(false);
    let _ = port.write_data_terminal_ready(false);
    let w = port.try_clone()?;
    let stop = std::sync::Arc::new(std::sync::atomic::AtomicBool::new(false));
    let stop2 = stop.clone();
    Ok(Link {
        reader: Box::new(SerialReader { port, stop }),
        writer: Box::new(w),
        description: format!("USB {name} @ {baud}"),
        closer: Box::new(move || stop2.store(true, std::sync::atomic::Ordering::Relaxed)),
    })
}

/// Find the DeskCC device among serial ports: product string "DeskCC", else an Espressif VID port,
/// else a WCH USB-UART (prototype board on its CH340 port).
pub fn find_device_port() -> Result<String> {
    let ports = serialport::available_ports().context("listing serial ports")?;
    let (mut esp, mut wch) = (None, None);
    for p in ports {
        if let serialport::SerialPortType::UsbPort(info) = &p.port_type {
            if info.product.as_deref().map_or(false, |s| s.contains("DeskCC")) {
                return Ok(p.port_name);
            }
            if info.vid == ESPRESSIF_VID && esp.is_none() {
                esp = Some(p.port_name.clone());
            } else if info.vid == WCH_VID && wch.is_none() {
                wch = Some(p.port_name.clone());
            }
        }
    }
    esp.or(wch).ok_or_else(|| anyhow!("DeskCC device not found (is it plugged in?)"))
}
