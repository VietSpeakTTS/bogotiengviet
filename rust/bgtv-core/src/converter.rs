//! TextConverter: separate from the key mapper (port of converter.cpp). Only encodings with a
//! verified mapping are enabled; others report Unsupported instead of silently returning unchanged text.
use std::sync::OnceLock;

use crate::vn_text::{self as text, Mod};

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum Encoding {
    UnicodeNFC,
    UnicodeNFD,
    Viqr,
    Tcvn3,
    VniWindows,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Capability {
    pub encoding: Encoding,
    pub id: &'static str,
    pub label: &'static str,
    pub available: bool,
    /// why unavailable
    pub reason: &'static str,
}

pub fn capabilities() -> &'static [Capability] {
    static CAPS: OnceLock<Vec<Capability>> = OnceLock::new();
    CAPS.get_or_init(|| {
        vec![
            Capability { encoding: Encoding::UnicodeNFC, id: "unicode_nfc", label: "Unicode dựng sẵn (NFC)", available: true, reason: "" },
            Capability { encoding: Encoding::UnicodeNFD, id: "unicode_nfd", label: "Unicode tổ hợp (NFD)", available: true, reason: "" },
            Capability { encoding: Encoding::Viqr, id: "viqr", label: "VIQR (RFC 1456)", available: true, reason: "" },
            Capability {
                encoding: Encoding::Tcvn3,
                id: "tcvn3",
                label: "TCVN3 (ABC)",
                available: false,
                reason: "Chưa khả dụng trong bản này: chưa có bảng ánh xạ TCVN3 đã kiểm chứng và test round-trip.",
            },
            Capability {
                encoding: Encoding::VniWindows,
                id: "vni_windows",
                label: "VNI Windows",
                available: false,
                reason: "Chưa khả dụng trong bản này: chưa có bảng ánh xạ VNI Windows đã kiểm chứng và test round-trip.",
            },
        ]
    })
}

pub fn is_available(e: Encoding) -> bool {
    capabilities().iter().find(|c| c.encoding == e).map(|c| c.available).unwrap_or(false)
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub enum Status {
    #[default]
    Ok,
    Unsupported,
    Unrepresentable,
}

#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct ConvertResult {
    pub status: Status,
    pub text: Vec<char>,
    /// count of scalars that could not be mapped (kept as-is)
    pub unrepresentable: usize,
}

fn tone_symbol(t: i32) -> char {
    const S: [char; 6] = ['\0', '\'', '`', '?', '~', '.'];
    S[t as usize]
}
fn is_mark_char(c: char) -> bool {
    matches!(c, '\'' | '`' | '?' | '~' | '.' | '^' | '(' | '+' | '\\')
}

/// Unicode -> VIQR (RFC 1456 mnemonics).
pub fn unicode_to_viqr(input: &[char], mut unrep: Option<&mut usize>) -> Vec<char> {
    let s = text::to_nfc_vietnamese(input);
    let mut out = Vec::new();
    let mut prev_vowel = false;
    let mut prev_d = false;
    for &c in &s {
        let d = text::decompose(c);
        if d.is_letter {
            let base = if d.upper { text::ascii_upper(d.base) } else { d.base };
            if d.base == 'd' && d.modifier == Mod::Stroke {
                out.push(base);
                out.push(if d.upper { 'D' } else { 'd' });
                prev_vowel = false;
                prev_d = false;
                continue;
            }
            if d.base == 'd' && prev_d {
                out.push('\\'); // literal "dd"
            }
            out.push(base);
            match d.modifier {
                Mod::Hat => out.push('^'),
                Mod::Breve => out.push('('),
                Mod::Horn => out.push('+'),
                _ => {}
            }
            if d.tone != 0 {
                out.push(tone_symbol(d.tone));
            }
            prev_vowel = text::is_vowel_base(d.base);
            prev_d = d.base == 'd';
            continue;
        }
        if text::is_combining_mark(c) {
            if let Some(u) = unrep.as_deref_mut() {
                *u += 1;
            }
        }
        if is_mark_char(c) && (prev_vowel || c == '\\') {
            out.push('\\');
        }
        out.push(c);
        prev_vowel = false;
        prev_d = false;
    }
    out
}

/// VIQR -> Unicode (NFC).
pub fn viqr_to_unicode(s: &[char]) -> Vec<char> {
    let mut out = Vec::new();
    let mut i = 0;
    while i < s.len() {
        let c = s[i];
        if c == '\\' && i + 1 < s.len() {
            out.push(s[i + 1]);
            i += 2;
            continue;
        }
        if text::is_ascii_letter(c) {
            let base = text::ascii_lower(c);
            let upper = c != base;
            if base == 'd' && i + 1 < s.len() && text::ascii_lower(s[i + 1]) == 'd' {
                out.push(if upper { 'Đ' } else { 'đ' });
                i += 2;
                continue;
            }
            let mut m = Mod::None;
            let mut tone = 0;
            let mut j = i + 1;
            if text::is_vowel_base(base) {
                if j < s.len() {
                    let mk = s[j];
                    if mk == '^' && (base == 'a' || base == 'e' || base == 'o') {
                        m = Mod::Hat;
                        j += 1;
                    } else if mk == '(' && base == 'a' {
                        m = Mod::Breve;
                        j += 1;
                    } else if mk == '+' && (base == 'o' || base == 'u') {
                        m = Mod::Horn;
                        j += 1;
                    }
                }
                if j < s.len() {
                    tone = match s[j] {
                        '\'' => 1,
                        '`' => 2,
                        '?' => 3,
                        '~' => 4,
                        '.' => 5,
                        _ => 0,
                    };
                    if tone != 0 {
                        j += 1;
                    }
                }
            }
            match text::compose(base, m, tone, upper) {
                None => {
                    out.push(c);
                    i += 1;
                }
                Some(r) => {
                    out.push(r);
                    i = j;
                }
            }
            continue;
        }
        out.push(c);
        i += 1;
    }
    text::to_nfc_vietnamese(&out)
}

/// Text in any supported encoding (as Unicode scalars for VIQR/Unicode forms) -> target encoding.
pub fn convert(input: &[char], from: Encoding, to: Encoding) -> ConvertResult {
    let mut r = ConvertResult::default();
    if !is_available(from) || !is_available(to) {
        r.status = Status::Unsupported;
        return r;
    }
    let uni = match from {
        Encoding::Viqr => viqr_to_unicode(input),
        _ => text::to_nfc_vietnamese(input),
    };
    match to {
        Encoding::UnicodeNFC => r.text = uni,
        Encoding::UnicodeNFD => r.text = text::to_nfd_vietnamese(&uni),
        Encoding::Viqr => {
            let mut n = 0;
            r.text = unicode_to_viqr(&uni, Some(&mut n));
            r.unrepresentable = n;
        }
        _ => {
            r.status = Status::Unsupported;
            return r;
        }
    }
    if r.unrepresentable != 0 {
        r.status = Status::Unrepresentable;
    }
    r
}
