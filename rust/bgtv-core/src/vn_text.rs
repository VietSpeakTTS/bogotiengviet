//! Vietnamese character tables, composition/decomposition and case helpers (port of vn_text.cpp).
use std::collections::HashMap;
use std::sync::OnceLock;

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Default)]
pub enum Mod {
    #[default]
    None,
    Hat,
    Breve,
    Horn,
    Stroke,
}

/// Tone index: 0 none, 1 sac, 2 huyen, 3 hoi, 4 nga, 5 nang.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Decomposed {
    /// Lowercase ASCII base letter if `is_letter`, else the original scalar.
    pub base: char,
    pub upper: bool,
    pub modifier: Mod,
    pub tone: i32,
    /// ASCII letter or Vietnamese precomposed letter.
    pub is_letter: bool,
}

struct VowelRow {
    base: char,
    modifier: Mod,
    lower: [char; 6],
    upper: [char; 6],
}

// Data table v1 (Unicode 15 code points, Vietnamese Latin repertoire).
const ROWS: [VowelRow; 12] = [
    VowelRow { base: 'a', modifier: Mod::None, lower: ['a', 'á', 'à', 'ả', 'ã', 'ạ'], upper: ['A', 'Á', 'À', 'Ả', 'Ã', 'Ạ'] },
    VowelRow { base: 'a', modifier: Mod::Breve, lower: ['ă', 'ắ', 'ằ', 'ẳ', 'ẵ', 'ặ'], upper: ['Ă', 'Ắ', 'Ằ', 'Ẳ', 'Ẵ', 'Ặ'] },
    VowelRow { base: 'a', modifier: Mod::Hat, lower: ['â', 'ấ', 'ầ', 'ẩ', 'ẫ', 'ậ'], upper: ['Â', 'Ấ', 'Ầ', 'Ẩ', 'Ẫ', 'Ậ'] },
    VowelRow { base: 'e', modifier: Mod::None, lower: ['e', 'é', 'è', 'ẻ', 'ẽ', 'ẹ'], upper: ['E', 'É', 'È', 'Ẻ', 'Ẽ', 'Ẹ'] },
    VowelRow { base: 'e', modifier: Mod::Hat, lower: ['ê', 'ế', 'ề', 'ể', 'ễ', 'ệ'], upper: ['Ê', 'Ế', 'Ề', 'Ể', 'Ễ', 'Ệ'] },
    VowelRow { base: 'i', modifier: Mod::None, lower: ['i', 'í', 'ì', 'ỉ', 'ĩ', 'ị'], upper: ['I', 'Í', 'Ì', 'Ỉ', 'Ĩ', 'Ị'] },
    VowelRow { base: 'o', modifier: Mod::None, lower: ['o', 'ó', 'ò', 'ỏ', 'õ', 'ọ'], upper: ['O', 'Ó', 'Ò', 'Ỏ', 'Õ', 'Ọ'] },
    VowelRow { base: 'o', modifier: Mod::Hat, lower: ['ô', 'ố', 'ồ', 'ổ', 'ỗ', 'ộ'], upper: ['Ô', 'Ố', 'Ồ', 'Ổ', 'Ỗ', 'Ộ'] },
    VowelRow { base: 'o', modifier: Mod::Horn, lower: ['ơ', 'ớ', 'ờ', 'ở', 'ỡ', 'ợ'], upper: ['Ơ', 'Ớ', 'Ờ', 'Ở', 'Ỡ', 'Ợ'] },
    VowelRow { base: 'u', modifier: Mod::None, lower: ['u', 'ú', 'ù', 'ủ', 'ũ', 'ụ'], upper: ['U', 'Ú', 'Ù', 'Ủ', 'Ũ', 'Ụ'] },
    VowelRow { base: 'u', modifier: Mod::Horn, lower: ['ư', 'ứ', 'ừ', 'ử', 'ữ', 'ự'], upper: ['Ư', 'Ứ', 'Ừ', 'Ử', 'Ữ', 'Ự'] },
    VowelRow { base: 'y', modifier: Mod::None, lower: ['y', 'ý', 'ỳ', 'ỷ', 'ỹ', 'ỵ'], upper: ['Y', 'Ý', 'Ỳ', 'Ỷ', 'Ỹ', 'Ỵ'] },
];

fn tables() -> &'static HashMap<char, Decomposed> {
    static T: OnceLock<HashMap<char, Decomposed>> = OnceLock::new();
    T.get_or_init(|| {
        let mut dec = HashMap::new();
        for r in ROWS.iter() {
            for t in 0..6 {
                dec.insert(r.lower[t], Decomposed { base: r.base, upper: false, modifier: r.modifier, tone: t as i32, is_letter: true });
                dec.insert(r.upper[t], Decomposed { base: r.base, upper: true, modifier: r.modifier, tone: t as i32, is_letter: true });
            }
        }
        dec.insert('đ', Decomposed { base: 'd', upper: false, modifier: Mod::Stroke, tone: 0, is_letter: true });
        dec.insert('Đ', Decomposed { base: 'd', upper: true, modifier: Mod::Stroke, tone: 0, is_letter: true });
        dec
    })
}

fn tone_of_mark(m: char) -> i32 {
    match m as u32 {
        0x0301 => 1,
        0x0300 => 2,
        0x0309 => 3,
        0x0303 => 4,
        0x0323 => 5,
        _ => 0,
    }
}
fn mod_of_mark(m: char) -> Mod {
    match m as u32 {
        0x0302 => Mod::Hat,
        0x0306 => Mod::Breve,
        0x031B => Mod::Horn,
        _ => Mod::None,
    }
}
const TONE_MARKS: [char; 6] = ['\0', '\u{0301}', '\u{0300}', '\u{0309}', '\u{0303}', '\u{0323}'];

pub fn is_ascii_letter(c: char) -> bool {
    c.is_ascii_alphabetic()
}
pub fn is_vowel_base(b: char) -> bool {
    matches!(b, 'a' | 'e' | 'i' | 'o' | 'u' | 'y')
}
pub fn ascii_lower(c: char) -> char {
    c.to_ascii_lowercase()
}
pub fn ascii_upper(c: char) -> char {
    c.to_ascii_uppercase()
}

/// Decompose a single precomposed scalar (or ASCII letter).
pub fn decompose(c: char) -> Decomposed {
    if is_ascii_letter(c) {
        return Decomposed { base: ascii_lower(c), upper: c.is_ascii_uppercase(), modifier: Mod::None, tone: 0, is_letter: true };
    }
    if let Some(d) = tables().get(&c) {
        return *d;
    }
    Decomposed { base: c, upper: false, modifier: Mod::None, tone: 0, is_letter: false }
}

/// Compose base + mod + tone (+case). Returns `None` if no precomposed form exists
/// (the C++ returns 0).
pub fn compose(base: char, m: Mod, tone: i32, upper: bool) -> Option<char> {
    if base == 'd' {
        if m == Mod::Stroke {
            return Some(if upper { 'Đ' } else { 'đ' });
        }
        if m == Mod::None && tone == 0 {
            return Some(if upper { 'D' } else { 'd' });
        }
        return None;
    }
    if !(0..=5).contains(&tone) {
        return None;
    }
    for r in ROWS.iter() {
        if r.base == base && r.modifier == m {
            return Some(if upper { r.upper[tone as usize] } else { r.lower[tone as usize] });
        }
    }
    if m == Mod::None && tone == 0 && base.is_ascii_lowercase() {
        return Some(if upper { ascii_upper(base) } else { base });
    }
    None
}

pub fn is_combining_mark(c: char) -> bool {
    let c = c as u32;
    (0x0300..=0x036F).contains(&c)
        || (0x1AB0..=0x1AFF).contains(&c)
        || (0x1DC0..=0x1DFF).contains(&c)
        || (0x20D0..=0x20FF).contains(&c)
        || (0xFE20..=0xFE2F).contains(&c)
        || c == 0x200D
        || (0xFE00..=0xFE0F).contains(&c)
}

/// NFC for the Vietnamese repertoire: combines base + U+0300/0301/0302/0303/0306/0309/031B/0323
/// sequences into precomposed scalars. Other text is left unchanged.
pub fn to_nfc_vietnamese(s: &[char]) -> Vec<char> {
    let mut out = Vec::with_capacity(s.len());
    let mut i = 0;
    while i < s.len() {
        let c = s[i];
        let d = decompose(c);
        let mut j = i + 1;
        if d.is_letter {
            let mut m = d.modifier;
            let mut tone = d.tone;
            let mut leftovers = Vec::new();
            while j < s.len() && is_combining_mark(s[j]) {
                let mk = s[j];
                let t = tone_of_mark(mk);
                let mm = mod_of_mark(mk);
                if t != 0 && tone == 0 {
                    tone = t;
                } else if mm != Mod::None && m == Mod::None {
                    m = mm;
                } else {
                    leftovers.push(mk);
                }
                j += 1;
            }
            match compose(d.base, m, tone, d.upper) {
                Some(composed) => {
                    out.push(composed);
                    out.extend_from_slice(&leftovers);
                }
                None => out.extend_from_slice(&s[i..j]),
            }
        } else {
            out.push(c);
        }
        i = j;
    }
    out
}

/// NFD for the Vietnamese repertoire (used by the optional NFD output/converter).
pub fn to_nfd_vietnamese(s: &[char]) -> Vec<char> {
    let mut out = Vec::new();
    for &c in s {
        let d = decompose(c);
        if !d.is_letter || (d.modifier == Mod::None && d.tone == 0) || d.modifier == Mod::Stroke {
            out.push(c);
            continue;
        }
        out.push(if d.upper { ascii_upper(d.base) } else { d.base });
        match d.modifier {
            Mod::Hat => out.push('\u{0302}'),
            Mod::Breve => out.push('\u{0306}'),
            Mod::Horn => out.push('\u{031B}'),
            _ => {}
        }
        if d.tone != 0 {
            out.push(TONE_MARKS[d.tone as usize]);
        }
    }
    out
}

/// Vietnamese + ASCII + Latin-1 aware.
pub fn to_lower_char(c: char) -> char {
    if c.is_ascii_uppercase() {
        return ascii_lower(c);
    }
    let d = decompose(c);
    if d.is_letter && d.upper {
        if let Some(r) = compose(d.base, d.modifier, d.tone, false) {
            return r;
        }
    }
    let u = c as u32;
    if (0xC0..=0xDE).contains(&u) && u != 0xD7 {
        return char::from_u32(u + 32).unwrap_or(c);
    }
    c
}
pub fn to_upper_char(c: char) -> char {
    if c.is_ascii_lowercase() {
        return ascii_upper(c);
    }
    let d = decompose(c);
    if d.is_letter && !d.upper {
        if let Some(r) = compose(d.base, d.modifier, d.tone, true) {
            return r;
        }
    }
    let u = c as u32;
    if (0xE0..=0xFE).contains(&u) && u != 0xF7 {
        return char::from_u32(u - 32).unwrap_or(c);
    }
    c
}
pub fn to_lower(s: &[char]) -> Vec<char> {
    s.iter().map(|&c| to_lower_char(c)).collect()
}
pub fn to_upper(s: &[char]) -> Vec<char> {
    s.iter().map(|&c| to_upper_char(c)).collect()
}
/// Canonical alias key: NFC + Vietnamese/ASCII case fold. Never locale dependent.
pub fn alias_key(s: &[char]) -> Vec<char> {
    to_lower(&to_nfc_vietnamese(s))
}

/// Index where the last grapheme starts (base + combining marks; CRLF kept together).
pub fn last_grapheme_start(s: &[char]) -> usize {
    if s.is_empty() {
        return 0;
    }
    let mut i = s.len() - 1;
    if s[i] == '\n' && i > 0 && s[i - 1] == '\r' {
        return i - 1;
    }
    while i > 0 && is_combining_mark(s[i]) {
        i -= 1;
    }
    // Keep emoji ZWJ sequences together (simplified UAX #29 GB11 handling).
    while i >= 2 && s[i - 1] == '\u{200D}' {
        i -= 2;
        while i > 0 && is_combining_mark(s[i]) {
            i -= 1;
        }
    }
    i
}

pub fn utf8_to_u32(s: &str) -> Vec<char> {
    s.chars().collect()
}
pub fn u32_to_utf8(s: &[char]) -> String {
    s.iter().collect()
}
pub fn u32_to_u16(s: &[char]) -> Vec<u16> {
    let mut out = Vec::with_capacity(s.len());
    let mut buf = [0u16; 2];
    for &c in s {
        out.extend_from_slice(c.encode_utf16(&mut buf));
    }
    out
}
/// Lone surrogates (which the C++ keeps as raw code units) become U+FFFD, since a Rust `char`
/// cannot hold a surrogate.
pub fn u16_to_u32(s: &[u16]) -> Vec<char> {
    char::decode_utf16(s.iter().copied()).map(|r| r.unwrap_or('\u{FFFD}')).collect()
}
