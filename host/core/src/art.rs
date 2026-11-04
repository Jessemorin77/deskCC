//! Album art: decode PNG/JPEG, centre-crop to a square, resize, convert to RGB565 for the device.

use anyhow::Result;
use image::imageops::FilterType;

pub fn to_rgb565_square(encoded: &[u8], size: u32) -> Result<Vec<u8>> {
    let img = image::load_from_memory(encoded)?.to_rgb8();
    let (w, h) = img.dimensions();
    let side = w.min(h);
    let cropped = image::imageops::crop_imm(&img, (w - side) / 2, (h - side) / 2, side, side).to_image();
    let resized = image::imageops::resize(&cropped, size, size, FilterType::Triangle);
    let mut out = Vec::with_capacity((size * size * 2) as usize);
    for p in resized.pixels() {
        let [r, g, b] = p.0;
        let v: u16 = ((r as u16 & 0xF8) << 8) | ((g as u16 & 0xFC) << 3) | (b as u16 >> 3);
        out.extend_from_slice(&v.to_le_bytes());
    }
    Ok(out)
}

/// Stable non-zero 32-bit id for an art key (FNV-1a).
pub fn art_id(key: &str) -> u32 {
    let mut h: u32 = 0x811C_9DC5;
    for b in key.bytes() {
        h ^= b as u32;
        h = h.wrapping_mul(0x0100_0193);
    }
    if h == 0 { 1 } else { h }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn converts_and_sizes() {
        let mut png = Vec::new();
        let img = image::RgbImage::from_pixel(40, 20, image::Rgb([255, 0, 0]));
        img.write_to(&mut std::io::Cursor::new(&mut png), image::ImageFormat::Png).unwrap();
        let out = to_rgb565_square(&png, 8).unwrap();
        assert_eq!(out.len(), 8 * 8 * 2);
        assert_eq!(u16::from_le_bytes([out[0], out[1]]), 0xF800); // pure red
        assert_ne!(art_id("x"), 0);
    }
}
