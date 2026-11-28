//! Appearance of the teacher (suggestion) bar (port of teacher_style.cpp). Pure data + validation;
//! rendering lives in the platform layer. Colours are 0xRRGGBB. Sizes are DIPs.
use serde_json::Value;

use crate::json_util::{self as json, J};

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct TeacherStyle {
    /// màu chữ gợi ý (ơ, ô, à…)
    pub glyph_color: u32,
    /// màu công thức gõ (o + w)
    pub formula_color: u32,
    /// màu nền ô
    pub bg_color: u32,
    /// màu đường viền ô
    pub border_color: u32,
    /// 16..72 DIP
    pub glyph_size: i32,
    /// 10..32 DIP
    pub formula_size: i32,
    pub font_family: String,
    pub bold: bool,
    /// 0..24 DIP between cells
    pub gap: i32,
    /// 0..24 DIP
    pub radius: i32,
    /// 30..100 %
    pub opacity: i32,
}

impl Default for TeacherStyle {
    fn default() -> Self {
        Self {
            glyph_color: 0xC60024,
            formula_color: 0x5E626A,
            bg_color: 0xFFF0F3,
            border_color: 0xEAB8C1,
            glyph_size: 28,
            formula_size: 14,
            font_family: "Segoe UI".to_string(),
            bold: true,
            gap: 6,
            radius: 6,
            opacity: 100,
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum TeacherPreset {
    Small,
    Standard,
    Learning,
    Huge,
}

pub mod teacher_limits {
    pub const GLYPH_MIN: i32 = 16;
    pub const GLYPH_MAX: i32 = 72;
    pub const FORMULA_MIN: i32 = 10;
    pub const FORMULA_MAX: i32 = 32;
    pub const GAP_MIN: i32 = 0;
    pub const GAP_MAX: i32 = 24;
    pub const RADIUS_MIN: i32 = 0;
    pub const RADIUS_MAX: i32 = 24;
    pub const OPACITY_MIN: i32 = 30;
    pub const OPACITY_MAX: i32 = 100;
}
use teacher_limits::*;

/// Applies only the size part of a preset to an existing style (colours/font kept).
pub fn apply_teacher_preset(mut s: TeacherStyle, p: TeacherPreset) -> TeacherStyle {
    let (g, f, gap, r) = match p {
        TeacherPreset::Small => (18, 11, 4, 4),
        TeacherPreset::Standard => (28, 14, 6, 6),
        TeacherPreset::Learning => (42, 18, 8, 8),
        TeacherPreset::Huge => (64, 26, 10, 10),
    };
    s.glyph_size = g;
    s.formula_size = f;
    s.gap = gap;
    s.radius = r;
    clamp_teacher_style(s)
}

/// Keeps colours/font of a default style.
pub fn teacher_preset(p: TeacherPreset) -> TeacherStyle {
    apply_teacher_preset(TeacherStyle::default(), p)
}

pub fn clamp_teacher_style(mut s: TeacherStyle) -> TeacherStyle {
    s.glyph_size = s.glyph_size.clamp(GLYPH_MIN, GLYPH_MAX);
    s.formula_size = s.formula_size.clamp(FORMULA_MIN, FORMULA_MAX);
    s.gap = s.gap.clamp(GAP_MIN, GAP_MAX);
    s.radius = s.radius.clamp(RADIUS_MIN, RADIUS_MAX);
    s.opacity = s.opacity.clamp(OPACITY_MIN, OPACITY_MAX);
    for c in [&mut s.glyph_color, &mut s.formula_color, &mut s.bg_color, &mut s.border_color] {
        *c &= 0xFFFFFF;
    }
    // Font names come from the user/DB: keep them short and printable (64 UTF-16 units max).
    let mut f = String::new();
    let mut units = 0;
    for ch in s.font_family.chars() {
        if (ch as u32) >= 0x20 && ch as u32 != 0x7F {
            let n = ch.len_utf16();
            if units + n > 64 {
                break;
            }
            units += n;
            f.push(ch);
        }
    }
    s.font_family = if f.is_empty() { "Segoe UI".to_string() } else { f };
    s
}

pub fn hex_color(c: u32) -> String {
    const D: &[u8; 16] = b"0123456789ABCDEF";
    let mut b = String::from("#");
    for i in 0..6 {
        b.push(D[((c >> (20 - 4 * i)) & 0xF) as usize] as char);
    }
    b
}

/// "#RRGGBB" / "RRGGBB" / "#RGB" -> colour; `None` if invalid.
pub fn parse_hex_color(input: &str) -> Option<u32> {
    let mut s: Vec<char> = input.chars().filter(|c| !c.is_whitespace()).collect();
    if s.first() == Some(&'#') {
        s.remove(0);
    }
    if s.len() == 3 {
        s = vec![s[0], s[0], s[1], s[1], s[2], s[2]];
    }
    if s.len() != 6 {
        return None;
    }
    let mut v: u32 = 0;
    for ch in s {
        let d = ch.to_digit(16)?;
        if !ch.is_ascii() {
            return None;
        }
        v = (v << 4) | d;
    }
    Some(v)
}

pub(crate) fn teacher_style_value(input: &TeacherStyle) -> J {
    let s = clamp_teacher_style(input.clone());
    J::Obj(vec![
        ("glyph_color".into(), hex_color(s.glyph_color).into()),
        ("formula_color".into(), hex_color(s.formula_color).into()),
        ("bg_color".into(), hex_color(s.bg_color).into()),
        ("border_color".into(), hex_color(s.border_color).into()),
        ("glyph_size".into(), s.glyph_size.into()),
        ("formula_size".into(), s.formula_size.into()),
        ("font_family".into(), s.font_family.clone().into()),
        ("bold".into(), s.bold.into()),
        ("gap".into(), s.gap.into()),
        ("radius".into(), s.radius.into()),
        ("opacity".into(), s.opacity.into()),
    ])
}

pub fn teacher_style_to_json(s: &TeacherStyle) -> String {
    json::dump(&teacher_style_value(s))
}

pub(crate) fn teacher_style_from_value(j: &Value) -> TeacherStyle {
    let mut s = TeacherStyle::default();
    let col = |k: &str, dst: &mut u32| {
        if let Some(v) = json::get(j, k).as_str().and_then(parse_hex_color) {
            *dst = v;
        }
    };
    let num = |k: &str, dst: &mut i32| {
        let v = json::get(j, k);
        if v.is_number() {
            *dst = json::as_number(v, 0.0).round() as i32;
        }
    };
    col("glyph_color", &mut s.glyph_color);
    col("formula_color", &mut s.formula_color);
    col("bg_color", &mut s.bg_color);
    col("border_color", &mut s.border_color);
    num("glyph_size", &mut s.glyph_size);
    num("formula_size", &mut s.formula_size);
    if let Some(f) = json::get(j, "font_family").as_str() {
        s.font_family = f.to_string();
    }
    if let Some(b) = json::get(j, "bold").as_bool() {
        s.bold = b;
    }
    num("gap", &mut s.gap);
    num("radius", &mut s.radius);
    num("opacity", &mut s.opacity);
    clamp_teacher_style(s)
}

/// Invalid/missing fields -> defaults, clamped. Malformed JSON -> defaults.
pub fn teacher_style_from_json(utf8: &str) -> TeacherStyle {
    match json::parse(utf8) {
        Some(j) => teacher_style_from_value(&j),
        None => TeacherStyle::default(),
    }
}

/// WCAG 2.x relative luminance contrast ratio (1..21). Readable text: >= 4.5.
pub fn contrast_ratio(a: u32, b: u32) -> f64 {
    fn ch(v: u32) -> f64 {
        let x = v as f64 / 255.0;
        if x <= 0.03928 {
            x / 12.92
        } else {
            ((x + 0.055) / 1.055).powf(2.4)
        }
    }
    fn lum(c: u32) -> f64 {
        0.2126 * ch((c >> 16) & 0xFF) + 0.7152 * ch((c >> 8) & 0xFF) + 0.0722 * ch(c & 0xFF)
    }
    let (mut l1, mut l2) = (lum(a), lum(b));
    if l1 < l2 {
        std::mem::swap(&mut l1, &mut l2);
    }
    (l1 + 0.05) / (l2 + 0.05)
}
