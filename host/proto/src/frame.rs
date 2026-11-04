//! Framing: CRC-16/CCITT-FALSE, COBS, and a streaming frame decoder.

pub const MAX_BODY: usize = 8192;
const HEADER: usize = 4; // type, seq, len(2)
const TRAILER: usize = 2; // crc

/// CRC-16/CCITT-FALSE: poly 0x1021, init 0xFFFF, no reflection, no xorout.
pub fn crc16(data: &[u8]) -> u16 {
    let mut crc: u16 = 0xFFFF;
    for &b in data {
        crc ^= (b as u16) << 8;
        for _ in 0..8 {
            crc = if crc & 0x8000 != 0 { (crc << 1) ^ 0x1021 } else { crc << 1 };
        }
    }
    crc
}

/// COBS-encode `input` into `out` (no trailing delimiter).
pub fn cobs_encode(input: &[u8], out: &mut Vec<u8>) {
    let mut code_idx = out.len();
    out.push(0);
    let mut code: u8 = 1;
    for &b in input {
        if b == 0 {
            out[code_idx] = code;
            code_idx = out.len();
            out.push(0);
            code = 1;
        } else {
            out.push(b);
            code += 1;
            if code == 0xFF {
                out[code_idx] = code;
                code_idx = out.len();
                out.push(0);
                code = 1;
            }
        }
    }
    out[code_idx] = code;
}

/// COBS-decode one frame (without delimiter). Returns None if malformed.
pub fn cobs_decode(input: &[u8]) -> Option<Vec<u8>> {
    let mut out = Vec::with_capacity(input.len());
    let mut i = 0;
    while i < input.len() {
        let code = input[i] as usize;
        if code == 0 || i + code > input.len() {
            return None;
        }
        let block = &input[i + 1..i + code];
        if block.contains(&0) {
            return None;
        }
        out.extend_from_slice(block);
        i += code;
        if code < 0xFF && i < input.len() {
            out.push(0);
        }
    }
    Some(out)
}

/// A decoded raw frame.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct RawFrame {
    pub msg_type: u8,
    pub seq: u8,
    pub body: Vec<u8>,
}

/// Build the on-wire bytes for one frame, delimiter included.
pub fn encode_frame(msg_type: u8, seq: u8, body: &[u8]) -> Vec<u8> {
    assert!(body.len() <= MAX_BODY, "body too large: {}", body.len());
    let mut raw = Vec::with_capacity(HEADER + body.len() + TRAILER);
    raw.push(msg_type);
    raw.push(seq);
    raw.extend_from_slice(&(body.len() as u16).to_le_bytes());
    raw.extend_from_slice(body);
    let crc = crc16(&raw);
    raw.extend_from_slice(&crc.to_le_bytes());
    let mut out = Vec::with_capacity(raw.len() + raw.len() / 254 + 2);
    cobs_encode(&raw, &mut out);
    out.push(0);
    out
}

/// Parse one COBS-decoded raw buffer into a frame, checking length and CRC.
pub fn parse_raw(raw: &[u8]) -> Result<RawFrame, FrameError> {
    if raw.len() < HEADER + TRAILER {
        return Err(FrameError::TooShort);
    }
    let len = u16::from_le_bytes([raw[2], raw[3]]) as usize;
    if len > MAX_BODY || raw.len() != HEADER + len + TRAILER {
        return Err(FrameError::BadLength);
    }
    let crc_rx = u16::from_le_bytes([raw[HEADER + len], raw[HEADER + len + 1]]);
    if crc16(&raw[..HEADER + len]) != crc_rx {
        return Err(FrameError::BadCrc);
    }
    Ok(RawFrame { msg_type: raw[0], seq: raw[1], body: raw[HEADER..HEADER + len].to_vec() })
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum FrameError {
    TooShort,
    BadLength,
    BadCrc,
    BadCobs,
    Overflow,
}

/// Streaming decoder: feed arbitrary byte chunks, get complete frames out.
#[derive(Default)]
pub struct FrameDecoder {
    buf: Vec<u8>,
    overflow: bool,
    pub errors: u64,
}

impl FrameDecoder {
    pub fn new() -> Self {
        Self::default()
    }

    /// Push bytes; returns every complete, valid frame. Invalid frames are counted and dropped.
    pub fn push(&mut self, data: &[u8]) -> Vec<RawFrame> {
        let mut frames = Vec::new();
        for &b in data {
            if b == 0 {
                if !self.buf.is_empty() && !self.overflow {
                    match cobs_decode(&self.buf).ok_or(FrameError::BadCobs).and_then(|r| parse_raw(&r)) {
                        Ok(f) => frames.push(f),
                        Err(_) => self.errors += 1,
                    }
                } else if self.overflow {
                    self.errors += 1;
                }
                self.buf.clear();
                self.overflow = false;
            } else if self.buf.len() < 2 * (MAX_BODY + HEADER + TRAILER) {
                self.buf.push(b);
            } else {
                self.overflow = true;
            }
        }
        frames
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn crc_check_value() {
        // Standard check value for CRC-16/CCITT-FALSE.
        assert_eq!(crc16(b"123456789"), 0x29B1);
    }

    #[test]
    fn cobs_roundtrip_edge_cases() {
        let cases: Vec<Vec<u8>> = vec![
            vec![],
            vec![0],
            vec![0, 0],
            vec![1, 2, 3],
            vec![1, 0, 2, 0, 0, 3],
            (1..=254u8).collect(),
            (0..=255u8).collect(),
            vec![0xFF; 600],
            (0..2000).map(|i| (i % 7) as u8).collect(),
        ];
        for c in cases {
            let mut enc = Vec::new();
            cobs_encode(&c, &mut enc);
            assert!(!enc.contains(&0), "encoded contains zero: {:?}", c.len());
            assert_eq!(cobs_decode(&enc).unwrap(), c, "len {}", c.len());
        }
    }

    #[test]
    fn decoder_handles_split_and_garbage() {
        let a = encode_frame(0x02, 7, &[1, 2, 0, 3]);
        let b = encode_frame(0x0A, 8, &[1]);
        let mut stream = vec![0x55, 0x66, 0x00]; // garbage then delimiter
        stream.extend_from_slice(&a);
        stream.extend_from_slice(&b);
        let mut d = FrameDecoder::new();
        let mut got = Vec::new();
        for chunk in stream.chunks(3) {
            got.extend(d.push(chunk));
        }
        assert_eq!(got.len(), 2);
        assert_eq!(got[0], RawFrame { msg_type: 0x02, seq: 7, body: vec![1, 2, 0, 3] });
        assert_eq!(got[1].msg_type, 0x0A);
        assert_eq!(d.errors, 1);
    }

    #[test]
    fn decoder_rejects_bad_crc() {
        let mut f = encode_frame(0x01, 0, b"hello");
        // flip a byte inside (not the delimiter, not making it zero)
        f[3] ^= 0x01;
        if f[3] == 0 {
            f[3] = 0x7F;
        }
        let mut d = FrameDecoder::new();
        assert!(d.push(&f).is_empty());
        assert_eq!(d.errors, 1);
    }
}
