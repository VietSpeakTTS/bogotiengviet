//! Small built-in word lists used at word boundaries only (port of lexicon.cpp):
//!  * common English words  — a Telex token whose raw keys spell one may be committed as typed;
//!  * common Vietnamese syllables — protected: their Vietnamese form wins outside English context.
//!
//! The data files are verbatim copies of src/core/lexicon_en.inc / lexicon_vi.inc (C++ raw string
//! literal fragments); their literals are concatenated exactly as the C++ compiler does.
use std::collections::HashSet;
use std::sync::OnceLock;

use crate::vn_text as text;

const EN_INC: &str = include_str!("../data/lexicon_en.inc");
const VI_INC: &str = include_str!("../data/lexicon_vi.inc");

/// Concatenates the contents of every `R"TAG( ... )TAG"` literal in the file.
fn raw_literals(src: &str, tag: &str) -> String {
    let open = format!("R\"{tag}(");
    let close = format!("){tag}\"");
    let mut out = String::new();
    let mut rest = src;
    while let Some(p) = rest.find(&open) {
        let after = &rest[p + open.len()..];
        match after.find(&close) {
            Some(q) => {
                out.push_str(&after[..q]);
                rest = &after[q + close.len()..];
            }
            None => break,
        }
    }
    out
}

fn build(all: &str) -> HashSet<Vec<char>> {
    let mut s = HashSet::new();
    let mut w: Vec<char> = Vec::new();
    for c in all.chars() {
        if c == ' ' || c == '\n' || c == '\r' || c == '\t' {
            if !w.is_empty() {
                s.insert(std::mem::take(&mut w));
            }
        } else {
            w.push(c);
        }
    }
    if !w.is_empty() {
        s.insert(w);
    }
    s
}

fn english() -> &'static HashSet<Vec<char>> {
    static S: OnceLock<HashSet<Vec<char>>> = OnceLock::new();
    S.get_or_init(|| build(&raw_literals(EN_INC, "EN")))
}
fn vietnamese() -> &'static HashSet<Vec<char>> {
    static S: OnceLock<HashSet<Vec<char>>> = OnceLock::new();
    S.get_or_init(|| build(&raw_literals(VI_INC, "VI")))
}
fn lower(w: &[char]) -> Vec<char> {
    w.iter()
        .map(|&c| {
            let d = text::decompose(c);
            if d.is_letter {
                text::compose(d.base, d.modifier, d.tone, false).unwrap_or('\0')
            } else {
                c
            }
        })
        .collect()
}

/// Case-insensitive, ASCII letters only.
pub fn is_english_word(w: &[char]) -> bool {
    if w.is_empty() || w.len() > 24 {
        return false;
    }
    let mut l = Vec::with_capacity(w.len());
    for &c in w {
        if !text::is_ascii_letter(c) {
            return false;
        }
        l.push(text::ascii_lower(c));
    }
    let en = english();
    if en.contains(&l) {
        return true;
    }
    // Regular plurals / 3rd person of words of 4+ letters: chairs, charts, users, watches. Short stems are
    // excluded: stem(3)+s is exactly how Telex types a sắc tone (nuts = nút, toos = tố, cows = cớ).
    if l.len() >= 5 && *l.last().unwrap() == 's' {
        if en.contains(&l[..l.len() - 1]) {
            return true;
        }
        if l.len() >= 6 && l[l.len() - 2] == 'e' && en.contains(&l[..l.len() - 2]) {
            return true;
        }
    }
    false
}

/// Case-insensitive, NFC.
pub fn is_common_vietnamese(w: &[char]) -> bool {
    if w.is_empty() || w.len() > 12 {
        return false;
    }
    vietnamese().contains(&lower(&text::to_nfc_vietnamese(w)))
}

pub fn english_size() -> usize {
    english().len()
}
pub fn vietnamese_size() -> usize {
    vietnamese().len()
}
