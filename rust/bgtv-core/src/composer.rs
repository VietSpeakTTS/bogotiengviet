//! Token-level composer: deterministic replay of the raw keys of the current append run
//! on top of a semantic seed (port of composer.cpp). No platform, storage or network dependencies.
use std::sync::OnceLock;

use crate::vn_text::{self as text, Mod};

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Default)]
pub enum Method {
    #[default]
    Telex,
    Vni,
    SimpleTelex,
    Viqr,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Default)]
pub enum Phase {
    #[default]
    Empty,
    Composing,
    LiteralEscaped,
    LiteralOverflow,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum Validity {
    Valid,
    ValidPrefix,
    Invalid,
    Unknown,
}

pub fn phase_name(p: Phase) -> &'static str {
    match p {
        Phase::Empty => "Empty",
        Phase::Composing => "Composing",
        Phase::LiteralEscaped => "LiteralEscaped",
        Phase::LiteralOverflow => "LiteralOverflow",
    }
}
pub fn validity_name(v: Validity) -> &'static str {
    match v {
        Validity::Valid => "VALID",
        Validity::ValidPrefix => "VALID_PREFIX",
        Validity::Invalid => "INVALID",
        Validity::Unknown => "UNKNOWN",
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ComposerOptions {
    pub method: Method,
    /// false: hòa/thúy, true: hoà/thuý
    pub modern_tone: bool,
    pub spelling_check: bool,
    pub free_mark_order: bool,
    pub repeated_escape: bool,
    /// Telex only
    pub standalone_w_to_u: bool,
    /// Telex only
    pub bracket_shortcuts: bool,
    /// Telex only
    pub quick_telex: bool,
    /// acronym protection (API, HTTP)
    pub protect_uppercase: bool,
    pub allow_final_k: bool,
    /// As soon as a transformed token can no longer become a Vietnamese syllable, show the raw keys.
    /// Requires spelling_check.
    pub restore_invalid_live: bool,
    /// ALL-CAPS short tokens with marks but no tone are abbreviations (HDDND -> HĐND): not restored live.
    pub caps_abbreviations: bool,
}

impl Default for ComposerOptions {
    fn default() -> Self {
        Self {
            method: Method::Telex,
            modern_tone: false,
            spelling_check: true,
            free_mark_order: true,
            repeated_escape: true,
            standalone_w_to_u: false,
            bracket_shortcuts: false,
            quick_telex: false,
            protect_uppercase: false,
            allow_final_k: false,
            restore_invalid_live: false,
            caps_abbreviations: false,
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct Letter {
    /// lowercase ASCII base for letters, otherwise the literal scalar
    pub ch: char,
    pub upper: bool,
    pub modifier: Mod,
    pub alpha: bool,
    /// VIQR backslash-escaped letter: never transformed
    pub locked: bool,
}

impl Letter {
    fn new(ch: char, upper: bool, modifier: Mod, alpha: bool, locked: bool) -> Self {
        Self { ch, upper, modifier, alpha, locked }
    }
}

#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct TeacherChip {
    pub glyph: Vec<char>,
    pub formula: Vec<char>,
    pub remaining_keys: Vec<char>,
    pub explanation: Vec<char>,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct SyllableParts {
    pub onset_end: usize,
    pub nucleus_end: usize,
}

// ---- Syllable data tables (rule_version 1).
const ONSETS: [&str; 27] = [
    "", "b", "c", "ch", "d", "đ", "g", "gh", "gi", "h", "k", "kh", "l", "m", "n", "ng", "ngh", "nh", "p", "ph", "qu", "r", "s",
    "t", "th", "tr", "v",
];

// Nuclei with modifiers (toneless precomposed spelling).
const NUCLEI: [&str; 56] = [
    "a", "ă", "â", "e", "ê", "i", "o", "ô", "ơ", "u", "ư", "y", "ai", "ao", "au", "ay", "âu", "ây", "eo", "êu", "ia", "iê", "iu",
    "oa", "oă", "oe", "oi", "ôi", "ơi", "oo", "ua", "uâ", "uê", "ui", "uô", "uơ", "uy", "ưa", "ưi", "ươ", "ưu", "yê", "ya", "iêu",
    "oai", "oay", "oao", "oeo", "uây", "uôi", "ươi", "ươu", "uya", "uyê", "uyu", "yêu",
];

const CODAS: [&str; 8] = ["c", "ch", "m", "n", "ng", "nh", "p", "t"];
// Open nuclei: never followed by a final consonant (coín, aim, oin… cannot be Vietnamese).
const OPEN_NUCLEI: [&str; 32] = [
    "ai", "ao", "au", "ay", "âu", "ây", "eo", "êu", "ia", "iu", "oi", "ôi", "ơi", "ui", "ưi", "ưu", "ua", "ưa", "uơ", "ya", "iêu",
    "oai", "oay", "oao", "oeo", "uây", "uôi", "ươi", "ươu", "uya", "uyu", "yêu",
];
// Base-letter sequences whose every spelling is open (used while marks may still be added).
const OPEN_BASES: [&str; 23] = [
    "ai", "ao", "au", "ay", "eo", "eu", "ia", "iu", "oi", "ui", "uu", "ya", "ieu", "oai", "oay", "oao", "oeo", "uay", "uoi", "uou",
    "uya", "uyu", "yeu",
];
// Nuclei that only exist with a final consonant (ăn, ân, tiên, muôn, người, xoong…).
const NEED_CODA: [&str; 10] = ["ă", "â", "iê", "yê", "uô", "ươ", "oă", "uâ", "uyê", "oo"];

struct NucleusKey {
    bases: Vec<char>,
    mods: Vec<Mod>,
}

fn nuclei() -> &'static Vec<NucleusKey> {
    static V: OnceLock<Vec<NucleusKey>> = OnceLock::new();
    V.get_or_init(|| {
        NUCLEI
            .iter()
            .map(|n| {
                let mut k = NucleusKey { bases: Vec::new(), mods: Vec::new() };
                for c in n.chars() {
                    let d = text::decompose(c);
                    k.bases.push(d.base);
                    k.mods.push(d.modifier);
                }
                k
            })
            .collect()
    })
}

fn eq_str(s: &[char], lit: &str) -> bool {
    let mut it = lit.chars();
    for &c in s {
        if it.next() != Some(c) {
            return false;
        }
    }
    it.next().is_none()
}
/// `lit` starts with `s`.
fn lit_starts_with(lit: &str, s: &[char]) -> bool {
    let mut it = lit.chars();
    for &c in s {
        if it.next() != Some(c) {
            return false;
        }
    }
    true
}

fn onset_string(l: &[Letter], end: usize) -> Vec<char> {
    l[..end].iter().map(|x| if x.ch == 'd' && x.modifier == Mod::Stroke { 'đ' } else { x.ch }).collect()
}

fn onset_full(s: &[char]) -> bool {
    if eq_str(s, "x") {
        return true;
    }
    ONSETS.iter().any(|o| eq_str(s, o))
}
fn onset_prefix(s: &[char]) -> bool {
    if s.is_empty() || eq_str(s, "x") {
        return true;
    }
    ONSETS.iter().any(|o| lit_starts_with(o, s))
}
fn coda_full(s: &[char], allow_k: bool) -> bool {
    if s.is_empty() {
        return true;
    }
    if allow_k && eq_str(s, "k") {
        return true;
    }
    CODAS.iter().any(|c| eq_str(s, c))
}
fn coda_prefix(s: &[char], allow_k: bool) -> bool {
    if s.is_empty() {
        return true;
    }
    if allow_k && eq_str(s, "k") {
        return true;
    }
    CODAS.iter().any(|c| lit_starts_with(c, s))
}
fn in_list(s: &[char], list: &[&str]) -> bool {
    list.iter().any(|x| eq_str(s, x))
}
// A typed nucleus is a prefix of a table nucleus when the bases match and every mark already
// typed matches too (an unmarked letter may still receive its mark later: "uo" -> "ươ").
fn nucleus_prefix_of(k: &NucleusKey, nb: &[char], nm: &[Mod]) -> bool {
    if k.bases.len() < nb.len() || k.bases[..nb.len()] != *nb {
        return false;
    }
    for i in 0..nm.len() {
        if nm[i] != Mod::None && nm[i] != k.mods[i] {
            return false;
        }
    }
    true
}
fn nucleus_text(nb: &[char], nm: &[Mod]) -> Vec<char> {
    // compose() of a valid nucleus letter never fails; '\0' mirrors the C++ 0 otherwise.
    nb.iter().zip(nm.iter()).map(|(&b, &m)| text::compose(b, m, 0, false).unwrap_or('\0')).collect()
}
// Final-consonant / nucleus spelling rules: "ng"/"c" never follow i/y (inh, ích), and "nh"/"ch"
// only follow a, ê, i, y (anh, ênh, inh, uynh, oanh, ách, ếch, ích).
fn coda_fits(nb: &[char], nm: &[Mod], coda: &[char]) -> bool {
    if coda.is_empty() || nb.is_empty() {
        return true;
    }
    let last = *nb.last().unwrap();
    let lm = *nm.last().unwrap();
    if (eq_str(coda, "ng") || eq_str(coda, "c")) && (last == 'i' || last == 'y') {
        return false;
    }
    if eq_str(coda, "nh") || eq_str(coda, "ch") {
        return (last == 'a' && lm == Mod::None) || (last == 'e' && lm == Mod::Hat) || last == 'i' || last == 'y';
    }
    true
}
fn is_stop_coda(s: &[char]) -> bool {
    eq_str(s, "c") || eq_str(s, "ch") || eq_str(s, "p") || eq_str(s, "t") || eq_str(s, "k")
}

fn is_vowel_letter(l: &Letter) -> bool {
    l.alpha && text::is_vowel_base(l.ch)
}
fn all_alpha(l: &[Letter]) -> bool {
    l.iter().all(|x| x.alpha)
}
fn has_vowel(l: &[Letter]) -> bool {
    l.iter().any(is_vowel_letter)
}

fn telex_tone(kl: char) -> i32 {
    match kl {
        's' => 1,
        'f' => 2,
        'r' => 3,
        'x' => 4,
        'j' => 5,
        _ => -1,
    }
}
fn viqr_tone(k: char) -> i32 {
    match k {
        '\'' => 1,
        '`' => 2,
        '?' => 3,
        '~' => 4,
        '.' => 5,
        _ => -1,
    }
}
fn is_viqr_symbol(k: char) -> bool {
    viqr_tone(k) > 0 || k == '^' || k == '(' || k == '+' || k == '\\'
}
fn fold_key(k: char) -> char {
    text::ascii_lower(k)
}

fn nucleus_of(l: &[Letter], p: &SyllableParts) -> (Vec<char>, Vec<Mod>) {
    let nb = l[p.onset_end..p.nucleus_end].iter().map(|x| x.ch).collect();
    let nm = l[p.onset_end..p.nucleus_end].iter().map(|x| x.modifier).collect();
    (nb, nm)
}

/// Exposed for tests and the validator.
pub fn parse_syllable(l: &[Letter]) -> SyllableParts {
    let n = l.len();
    let mut i = 0;
    while i < n && l[i].alpha && !is_vowel_letter(&l[i]) {
        i += 1;
    }
    if i == 1 && l[0].ch == 'q' && i < n && l[i].alpha && l[i].ch == 'u' {
        i = 2;
    } else if i == 1 && l[0].ch == 'g' && i + 1 < n && l[i].ch == 'i' && l[i].modifier == Mod::None && is_vowel_letter(&l[i + 1]) {
        i = 2;
    }
    let mut j = i;
    while j < n && is_vowel_letter(&l[j]) {
        j += 1;
    }
    SyllableParts { onset_end: i, nucleus_end: j }
}

pub fn valid_prefix(l: &[Letter], allow_k: bool) -> bool {
    if !all_alpha(l) {
        return false;
    }
    let p = parse_syllable(l);
    let onset = onset_string(l, p.onset_end);
    if p.nucleus_end == p.onset_end {
        // No nucleus yet: onset must be a prefix (rest would be consonants too).
        return p.onset_end == l.len() && onset_prefix(&onset);
    }
    if !onset_full(&onset) {
        return false;
    }
    let (nb, nm) = nucleus_of(l, &p);
    if !nuclei().iter().any(|k| nucleus_prefix_of(k, &nb, &nm)) {
        return false;
    }
    let mut coda = Vec::new();
    for x in &l[p.nucleus_end..] {
        if is_vowel_letter(x) {
            return false;
        }
        coda.push(x.ch);
    }
    if !coda.is_empty() && (in_list(&nb, &OPEN_BASES) || in_list(&nucleus_text(&nb, &nm), &OPEN_NUCLEI)) {
        return false; // an open nucleus never takes a final consonant
    }
    if !coda_prefix(&coda, allow_k) {
        return false;
    }
    if coda.len() >= 2 {
        return coda_fits(&nb, &nm, &coda); // "ing", "onh" can't continue
    }
    true
}

pub fn classify_syllable(l: &[Letter], tone: i32, allow_k: bool) -> Validity {
    if l.is_empty() || !all_alpha(l) {
        return Validity::Unknown;
    }
    let p = parse_syllable(l);
    let onset = onset_string(l, p.onset_end);
    if p.nucleus_end == p.onset_end {
        if p.onset_end == l.len() && onset_prefix(&onset) {
            return Validity::ValidPrefix;
        }
        return Validity::Invalid;
    }
    if !onset_full(&onset) {
        return Validity::Invalid;
    }
    let (nb, nm) = nucleus_of(l, &p);
    let mut exact = false;
    let mut prefix = false;
    for k in nuclei() {
        if k.bases == nb && k.mods == nm {
            exact = true;
        }
        if nucleus_prefix_of(k, &nb, &nm) {
            prefix = true;
        }
    }
    if !prefix {
        return Validity::Invalid;
    }
    let mut coda = Vec::new();
    for x in &l[p.nucleus_end..] {
        if is_vowel_letter(x) {
            return Validity::Invalid;
        }
        coda.push(x.ch);
    }
    if !coda.is_empty() && (in_list(&nb, &OPEN_BASES) || in_list(&nucleus_text(&nb, &nm), &OPEN_NUCLEI)) {
        return Validity::Invalid;
    }
    if !coda_full(&coda, allow_k) {
        return if coda_prefix(&coda, allow_k) { Validity::ValidPrefix } else { Validity::Invalid };
    }
    if !coda_fits(&nb, &nm, &coda) {
        return Validity::Invalid;
    }
    if is_stop_coda(&coda) && (tone == 2 || tone == 3 || tone == 4) {
        return Validity::Invalid;
    }
    // "lă", "tiê", "muô" need a final consonant; a bare vowel cluster ("ươ", "iê", "â") typed alone is kept.
    if exact && coda.is_empty() && p.onset_end > 0 && in_list(&nucleus_text(&nb, &nm), &NEED_CODA) {
        return Validity::ValidPrefix;
    }
    if exact {
        Validity::Valid
    } else {
        Validity::ValidPrefix
    }
}

/// Index of the letter that carries the tone, or -1.
pub fn tone_target(l: &[Letter], modern: bool) -> i32 {
    let p = parse_syllable(l);
    let (ns, ne) = (p.onset_end, p.nucleus_end);
    if ns == ne {
        // "qu" / "gi" without a further vowel: the u / i carries the tone.
        if p.onset_end == 2 && (l[0].ch == 'q' || l[0].ch == 'g') {
            return 1;
        }
        for (i, x) in l.iter().enumerate() {
            if is_vowel_letter(x) {
                return i as i32;
            }
        }
        return -1;
    }
    let mut modded: i32 = -1;
    for i in ns..ne {
        if matches!(l[i].modifier, Mod::Hat | Mod::Breve | Mod::Horn) {
            modded = i as i32;
        }
    }
    if modded >= 0 {
        return modded;
    }
    let n = ne - ns;
    if n == 1 {
        return ns as i32;
    }
    if n >= 3 {
        return (ns + 1) as i32;
    }
    let has_coda = ne < l.len();
    if has_coda {
        return (ns + 1) as i32;
    }
    let (a, b) = (l[ns].ch, l[ns + 1].ch);
    let special = (a == 'o' && b == 'a') || (a == 'o' && b == 'e') || (a == 'u' && b == 'y');
    if special {
        return if modern { (ns + 1) as i32 } else { ns as i32 };
    }
    ns as i32
}

// ---------------------------------------------------------------------------------------------

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum KeyResult {
    Transformed,
    Appended,
    Rejected,
}

#[derive(Debug, Clone)]
struct State {
    letters: Vec<Letter>,
    tone: i32,
    phase: Phase,
    literal: Vec<char>,
    /// folded key of the last successful transform ('\0' = none)
    last_key: char,
    any_transform: bool,
    escape_next: bool,
    rendered: Vec<char>,
    last_result: KeyResult,
}

impl Default for State {
    fn default() -> Self {
        Self {
            letters: Vec::new(),
            tone: 0,
            phase: Phase::Composing,
            literal: Vec::new(),
            last_key: '\0',
            any_transform: false,
            escape_next: false,
            rendered: Vec::new(),
            last_result: KeyResult::Appended,
        }
    }
}

fn gate(l: &[Letter], o: &ComposerOptions) -> bool {
    if !all_alpha(l) {
        return false;
    }
    !o.spelling_check || valid_prefix(l, o.allow_final_k)
}
fn push_letter(l: &mut Vec<Letter>, key: char, locked: bool) {
    if text::is_ascii_letter(key) {
        l.push(Letter::new(text::ascii_lower(key), key.is_ascii_uppercase(), Mod::None, true, locked));
        return;
    }
    // Pre-composed letters from another layout are kept as-is (literal, not transformable).
    l.push(Letter::new(key, false, Mod::None, false, true));
}
// Returns indices to horn/breve for Telex 'w'.
fn telex_w_targets(l: &[Letter], free_order: bool) -> Vec<usize> {
    let p = parse_syllable(l);
    let (ns, ne) = (p.onset_end, p.nucleus_end);
    if ns == ne {
        return vec![];
    }
    if !free_order && ne < l.len() {
        return vec![];
    }
    let mut k = ns;
    while k + 1 < ne {
        if l[k].ch == 'u'
            && l[k + 1].ch == 'o'
            && l[k + 1].modifier != Mod::Hat
            && !(l[k].modifier == Mod::Horn && l[k + 1].modifier == Mod::Horn)
        {
            return vec![k, k + 1];
        }
        k += 1;
    }
    if ne - ns >= 2 && l[ns].ch == 'u' && l[ns + 1].ch == 'u' && l[ns].modifier == Mod::None {
        return vec![ns];
    }
    if ne - ns == 2 && l[ns].ch == 'u' && l[ns + 1].ch == 'a' && l[ns].modifier == Mod::None && l[ns + 1].modifier == Mod::None {
        return vec![ns];
    }
    for k in (ns..ne).rev() {
        let c = &l[k];
        if c.locked {
            continue;
        }
        if c.ch == 'a' && (c.modifier == Mod::None || c.modifier == Mod::Hat) {
            return vec![k];
        }
        if c.ch == 'o' && (c.modifier == Mod::None || c.modifier == Mod::Hat) {
            return vec![k];
        }
        if c.ch == 'u' && c.modifier == Mod::None {
            return vec![k];
        }
    }
    vec![]
}
fn w_mod_for(base: char) -> Mod {
    if base == 'a' {
        Mod::Breve
    } else {
        Mod::Horn
    }
}

#[derive(Debug, Clone)]
pub struct TokenComposer {
    opt: ComposerOptions,
    seed: Vec<char>,
    seed_phase: Phase,
    raw: Vec<char>,
    state: State,
}

impl Default for TokenComposer {
    fn default() -> Self {
        Self {
            opt: ComposerOptions::default(),
            seed: Vec::new(),
            seed_phase: Phase::Composing,
            raw: Vec::new(),
            state: State::default(),
        }
    }
}

impl TokenComposer {
    pub const MAX_RAW_EVENTS: usize = 256;
    pub const MAX_GRAPHEMES: usize = 64;

    pub fn new() -> Self {
        Self::default()
    }

    pub fn set_options(&mut self, o: ComposerOptions) {
        self.opt = o;
    }
    pub fn options(&self) -> &ComposerOptions {
        &self.opt
    }

    pub fn reset(&mut self) {
        self.seed.clear();
        self.seed_phase = Phase::Composing;
        self.raw.clear();
        self.state = State::default();
    }

    /// Semantic seed: displayed text established before the current raw run.
    pub fn seed(&mut self, t: &[char], phase: Phase) {
        self.reset();
        self.seed = text::to_nfc_vietnamese(t);
        self.seed_phase = if phase == Phase::Empty { Phase::Composing } else { phase };
        self.state = self.replay();
    }

    /// Whether this scalar is consumed by the composer as a key of the current method
    /// (letters, digits and method-specific symbols). Others are boundaries.
    pub fn accepts_key(&self, k: char) -> bool {
        if text::is_ascii_letter(k) || k.is_ascii_digit() {
            return true;
        }
        if self.state.escape_next {
            return true;
        }
        if self.state.phase == Phase::LiteralEscaped && !self.empty() && self.opt.method == Method::Viqr {
            return false;
        }
        let d = text::decompose(k);
        if d.is_letter {
            return true;
        }
        if self.opt.method == Method::Telex && self.opt.bracket_shortcuts && (k == '[' || k == ']') {
            return true;
        }
        if self.opt.method == Method::Viqr && is_viqr_symbol(k) {
            return k == '\\' || !self.empty();
        }
        false
    }

    pub fn push(&mut self, key: char) -> KeyResult {
        // Bounded token: beyond the limits, keep what is shown and continue literally.
        if self.raw.len() >= Self::MAX_RAW_EVENTS || self.state.rendered.len() >= Self::MAX_GRAPHEMES * 4 {
            self.seed = self.state.rendered.clone();
            self.seed_phase = Phase::LiteralOverflow;
            self.raw.clear();
        }
        self.raw.push(key);
        let st = self.replay();
        if st.last_result == KeyResult::Rejected {
            self.raw.pop();
            return KeyResult::Rejected;
        }
        self.state = st;
        self.state.last_result
    }

    /// Deletes the last displayed grapheme and rebases. Returns false if nothing to delete.
    pub fn backspace(&mut self) -> bool {
        let r = &self.state.rendered;
        let next: Vec<char> = if self.state.escape_next {
            r[..r.len().saturating_sub(1)].to_vec()
        } else {
            if r.is_empty() {
                return false;
            }
            r[..text::last_grapheme_start(r)].to_vec()
        };
        let keep = if matches!(self.state.phase, Phase::LiteralEscaped | Phase::LiteralOverflow) {
            self.state.phase
        } else {
            Phase::Composing
        };
        if next.is_empty() {
            self.reset();
            return true;
        }
        self.seed = text::to_nfc_vietnamese(&next);
        self.seed_phase = keep;
        self.raw.clear();
        self.state = self.replay();
        true
    }

    pub fn empty(&self) -> bool {
        self.seed.is_empty() && self.raw.is_empty()
    }
    pub fn rendered(&self) -> Vec<char> {
        self.state.rendered.clone()
    }
    pub fn rendered_ref(&self) -> &[char] {
        &self.state.rendered
    }
    pub fn phase(&self) -> Phase {
        if self.empty() {
            Phase::Empty
        } else {
            self.state.phase
        }
    }
    pub fn any_transform(&self) -> bool {
        self.state.any_transform
    }
    pub fn escape_next(&self) -> bool {
        self.state.escape_next
    }
    /// Raw alias candidate for macro lookup: seed text + raw keys of the current run.
    pub fn raw_text(&self) -> Vec<char> {
        let mut v = self.seed.clone();
        v.extend_from_slice(&self.raw);
        v
    }
    pub fn validate(&self) -> Validity {
        if self.empty() || self.state.phase != Phase::Composing {
            return Validity::Unknown;
        }
        classify_syllable(&self.state.letters, self.state.tone, self.opt.allow_final_k)
    }

    fn init_from_seed(&self, st: &mut State) {
        if matches!(self.seed_phase, Phase::LiteralEscaped | Phase::LiteralOverflow) {
            st.phase = self.seed_phase;
            st.literal = self.seed.clone();
            return;
        }
        for &c in &self.seed {
            let d = text::decompose(c);
            if d.is_letter {
                st.letters.push(Letter::new(d.base, d.upper, d.modifier, true, false));
                if d.tone != 0 && st.tone == 0 {
                    st.tone = d.tone;
                }
            } else {
                st.letters.push(Letter::new(c, false, Mod::None, false, false));
            }
        }
    }

    fn concat_seed_raw(&self, raw_end: usize) -> Vec<char> {
        let mut v = self.seed.clone();
        v.extend_from_slice(&self.raw[..raw_end]);
        v
    }

    fn replay(&self) -> State {
        let mut st = State::default();
        self.init_from_seed(&mut st);
        for i in 0..self.raw.len() {
            let k = self.raw[i];
            if matches!(st.phase, Phase::LiteralEscaped | Phase::LiteralOverflow) {
                st.literal.push(k);
                st.last_result = KeyResult::Appended;
                continue;
            }
            if self.opt.method != Method::Viqr && self.opt.repeated_escape && st.last_key != '\0' && fold_key(k) == st.last_key {
                st.phase = Phase::LiteralEscaped;
                st.literal = self.concat_seed_raw(i);
                st.last_key = '\0';
                st.last_result = KeyResult::Transformed;
                continue;
            }
            let r = self.apply(&mut st, k, i);
            if r == KeyResult::Rejected {
                st.last_result = r;
                return st;
            }
            st.last_result = r;
            if r == KeyResult::Transformed {
                st.any_transform = true;
                if self.opt.method != Method::Viqr {
                    st.last_key = fold_key(k);
                }
            } else if self.opt.method != Method::Viqr {
                st.last_key = '\0';
            }
            // Live restore: once the structure is impossible for Vietnamese (no further key can fix it),
            // show exactly what was typed and keep the rest of the token literal: dơnl -> downl.
            // ALL-CAPS tokens without a tone may be abbreviations (HĐND, BCHTƯ, ÔTC): the decision is
            // left to the word boundary, where the engine keeps or restores them.
            let mut caps_pending = false;
            if self.opt.caps_abbreviations && st.tone == 0 && self.seed.is_empty() && i >= 1 {
                caps_pending = self.raw[..=i].iter().all(|c| c.is_ascii_uppercase());
            }
            if self.opt.restore_invalid_live
                && self.opt.spelling_check
                && self.opt.method != Method::Viqr
                && st.any_transform
                && st.phase == Phase::Composing
                && !caps_pending
                && !st.escape_next
                && all_alpha(&st.letters)
                && !valid_prefix(&st.letters, self.opt.allow_final_k)
            {
                st.phase = Phase::LiteralEscaped;
                st.literal = self.concat_seed_raw(i + 1);
                st.last_key = '\0';
                st.last_result = KeyResult::Transformed;
            }
        }
        st.rendered = self.render(&st);
        // Right after a rebase the displayed text is exactly the seed: Backspace never moves the
        // marks of the remaining characters. Tone placement is recomputed once new keys arrive.
        if self.raw.is_empty() && st.phase == Phase::Composing && !st.escape_next {
            st.rendered = self.seed.clone();
        }
        // Acronym protection: >= 2 ASCII letters, all alphabetic characters uppercase -> raw.
        if self.opt.protect_uppercase && st.phase == Phase::Composing {
            let full = self.concat_seed_raw(self.raw.len());
            let mut ascii_letters = 0;
            let mut all_upper = true;
            for &c in &full {
                let d = text::decompose(c);
                if text::is_ascii_letter(c) {
                    ascii_letters += 1;
                }
                if d.is_letter && !d.upper {
                    all_upper = false;
                }
            }
            if ascii_letters >= 2 && all_upper {
                st.rendered = full.clone();
                st.any_transform = false;
                st.letters = full.iter().map(|&c| Letter::new(c, false, Mod::None, false, true)).collect();
                st.tone = 0;
            }
        }
        st
    }

    fn apply(&self, st: &mut State, key: char, raw_index: usize) -> KeyResult {
        match self.opt.method {
            Method::Telex | Method::SimpleTelex => self.apply_telex(st, key, raw_index),
            Method::Vni => self.apply_vni(st, key),
            Method::Viqr => self.apply_viqr(st, key),
        }
    }

    fn apply_telex(&self, st: &mut State, key: char, raw_index: usize) -> KeyResult {
        let opt = &self.opt;
        let simple = opt.method == Method::SimpleTelex;
        if !text::is_ascii_letter(key) {
            let l = &mut st.letters;
            if !simple && opt.bracket_shortcuts && (key == '[' || key == ']') {
                l.push(Letter::new(if key == '[' { 'u' } else { 'o' }, false, Mod::Horn, true, false));
                return KeyResult::Transformed;
            }
            if key.is_ascii_digit() {
                push_letter(l, key, false);
                return KeyResult::Appended;
            }
            if text::decompose(key).is_letter {
                push_letter(l, key, false);
                return KeyResult::Appended;
            }
            return KeyResult::Rejected;
        }
        let kl = text::ascii_lower(key);
        let key_upper = key != kl;

        // Quick Telex: only the first pair of the token.
        {
            let l = &mut st.letters;
            if !simple
                && opt.quick_telex
                && self.seed.is_empty()
                && raw_index == 1
                && l.len() == 1
                && l[0].alpha
                && l[0].modifier == Mod::None
                && l[0].ch == kl
            {
                let second = match kl {
                    'c' => Some('h'),
                    'g' => Some('i'),
                    'k' => Some('h'),
                    'n' => Some('g'),
                    'q' => Some('u'),
                    'p' => Some('h'),
                    't' => Some('h'),
                    _ => None,
                };
                if let Some(second) = second {
                    let u1 = l[0].upper;
                    l[0].upper = u1 || key_upper;
                    l.push(Letter::new(second, u1 && key_upper, Mod::None, true, false));
                    return KeyResult::Transformed;
                }
            }
        }

        let tone = telex_tone(kl);
        if tone > 0 && has_vowel(&st.letters) && gate(&st.letters, opt) {
            st.tone = tone;
            return KeyResult::Transformed;
        }
        if kl == 'z' && st.tone != 0 && all_alpha(&st.letters) {
            st.tone = 0;
            return KeyResult::Transformed;
        }
        let gate_now = gate(&st.letters, opt);
        let l = &mut st.letters;
        if (kl == 'a' || kl == 'e' || kl == 'o') && !l.is_empty() {
            let last = l.last_mut().unwrap();
            let ok_mod = last.modifier == Mod::None
                || (kl == 'a' && last.modifier == Mod::Breve)
                || (kl == 'o' && last.modifier == Mod::Horn);
            if last.alpha && !last.locked && last.ch == kl && ok_mod && gate_now {
                last.modifier = Mod::Hat;
                return KeyResult::Transformed;
            }
        }
        if kl == 'w' {
            if simple {
                if !l.is_empty() {
                    let last = l.last_mut().unwrap();
                    let ok = last.alpha
                        && !last.locked
                        && ((last.ch == 'a' && (last.modifier == Mod::None || last.modifier == Mod::Hat))
                            || (last.ch == 'o' && (last.modifier == Mod::None || last.modifier == Mod::Hat))
                            || (last.ch == 'u' && last.modifier == Mod::None));
                    if ok && gate_now {
                        last.modifier = w_mod_for(last.ch);
                        return KeyResult::Transformed;
                    }
                }
            } else {
                if gate_now {
                    let targets = telex_w_targets(l, opt.free_mark_order);
                    if !targets.is_empty() {
                        for t in targets {
                            l[t].modifier = w_mod_for(l[t].ch);
                        }
                        return KeyResult::Transformed;
                    }
                }
                if opt.standalone_w_to_u && l.is_empty() {
                    l.push(Letter::new('u', key_upper, Mod::Horn, true, false));
                    return KeyResult::Transformed;
                }
            }
        }
        if kl == 'd' && !l.is_empty() && l[0].alpha && !l[0].locked && l[0].ch == 'd' && l[0].modifier == Mod::None {
            let adjacent = l.len() == 1;
            if adjacent || (!simple && opt.free_mark_order && gate_now && has_vowel(l)) {
                l[0].modifier = Mod::Stroke;
                return KeyResult::Transformed;
            }
        }
        // ALL-CAPS abbreviation that is not a Vietnamese syllable (HĐND, UBĐ, BCHTƯ, CĐSP): marks apply to
        // the letter just typed — DD -> Đ, AA/EE/OO -> Â/Ê/Ô, UW/OW/AW -> Ư/Ơ/Ă; the same key once more
        // cancels (DDD -> DD). Tone keys stay letters. The boundary decides whether it is kept.
        if !simple && opt.caps_abbreviations && self.seed.is_empty() && st.tone == 0 && key_upper && !l.is_empty() && !gate_now {
            let mut caps = true;
            let mut k2 = 0;
            while k2 < raw_index && k2 < self.raw.len() {
                caps = caps && self.raw[k2].is_ascii_uppercase();
                k2 += 1;
            }
            let last_idx = l.len() - 1;
            let last = l[last_idx];
            if caps && last.alpha && !last.locked {
                let mut want = Mod::None;
                if kl == 'd' && last.ch == 'd' {
                    want = Mod::Stroke;
                } else if (kl == 'a' || kl == 'e' || kl == 'o') && last.ch == kl {
                    want = Mod::Hat;
                } else if kl == 'w' && (last.ch == 'u' || last.ch == 'o' || last.ch == 'a') {
                    want = w_mod_for(last.ch);
                }
                if want != Mod::None {
                    if last.modifier == Mod::None {
                        l[last_idx].modifier = want;
                        return KeyResult::Transformed;
                    }
                    if last.modifier == want {
                        // repeated: cancel and keep the key as a literal letter
                        l[last_idx].modifier = Mod::None;
                        l[last_idx].locked = true;
                        push_letter(l, key, true);
                        return KeyResult::Transformed;
                    }
                }
            }
        }
        push_letter(l, key, false);
        KeyResult::Appended
    }

    fn apply_vni(&self, st: &mut State, key: char) -> KeyResult {
        let opt = &self.opt;
        if key.is_ascii_digit() {
            let d = key as i32 - '0' as i32;
            let p = parse_syllable(&st.letters);
            let ok = gate(&st.letters, opt);
            if (1..=5).contains(&d) && has_vowel(&st.letters) && ok {
                st.tone = d;
                return KeyResult::Transformed;
            }
            if d == 0 && st.tone != 0 && all_alpha(&st.letters) {
                st.tone = 0;
                return KeyResult::Transformed;
            }
            let l = &mut st.letters;
            if ok && p.nucleus_end > p.onset_end {
                for k in (p.onset_end..p.nucleus_end).rev() {
                    let c = &mut l[k];
                    if c.locked {
                        continue;
                    }
                    if d == 6
                        && ((c.ch == 'a' && (c.modifier == Mod::None || c.modifier == Mod::Breve))
                            || (c.ch == 'e' && c.modifier == Mod::None)
                            || (c.ch == 'o' && (c.modifier == Mod::None || c.modifier == Mod::Horn)))
                    {
                        c.modifier = Mod::Hat;
                        return KeyResult::Transformed;
                    }
                    if d == 7
                        && ((c.ch == 'o' && (c.modifier == Mod::None || c.modifier == Mod::Hat))
                            || (c.ch == 'u' && c.modifier == Mod::None))
                    {
                        c.modifier = Mod::Horn;
                        return KeyResult::Transformed;
                    }
                    if d == 8 && c.ch == 'a' && (c.modifier == Mod::None || c.modifier == Mod::Hat) {
                        c.modifier = Mod::Breve;
                        return KeyResult::Transformed;
                    }
                }
            }
            if d == 9
                && !l.is_empty()
                && l[0].alpha
                && l[0].ch == 'd'
                && l[0].modifier == Mod::None
                && !l[0].locked
                && (l.len() == 1 || ok)
            {
                l[0].modifier = Mod::Stroke;
                return KeyResult::Transformed;
            }
            push_letter(l, key, false);
            return KeyResult::Appended;
        }
        if text::is_ascii_letter(key) || text::decompose(key).is_letter {
            push_letter(&mut st.letters, key, false);
            return KeyResult::Appended;
        }
        KeyResult::Rejected
    }

    fn apply_viqr(&self, st: &mut State, key: char) -> KeyResult {
        if st.escape_next {
            st.escape_next = false;
            st.last_key = '\0';
            if text::is_ascii_letter(key) {
                push_letter(&mut st.letters, key, true);
                return KeyResult::Appended;
            }
            st.letters.push(Letter::new(key, false, Mod::None, false, true));
            if viqr_tone(key) > 0 && key != '\'' && key != '`' && key != '~' {
                // An escaped punctuation mark is real punctuation: the rest of the token is literal.
                st.literal = self.render(st);
                st.phase = Phase::LiteralEscaped;
            }
            return KeyResult::Appended;
        }
        if key == '\\' {
            st.escape_next = true;
            st.last_key = '\0';
            return KeyResult::Appended;
        }
        let symbol = viqr_tone(key) > 0 || key == '^' || key == '(' || key == '+';
        if symbol && st.last_key == key {
            // Product rule: repeating the mark right after it applied inserts it literally.
            st.literal = self.render(st);
            st.literal.push(key);
            st.phase = Phase::LiteralEscaped;
            st.last_key = '\0';
            return KeyResult::Appended;
        }
        let tone = viqr_tone(key);
        if tone > 0 {
            if has_vowel(&st.letters) && gate(&st.letters, &self.opt) {
                st.tone = tone;
                st.last_key = key;
                return KeyResult::Transformed;
            }
            return KeyResult::Rejected;
        }
        if key == '0' && st.tone != 0 {
            st.tone = 0;
            st.last_key = key;
            return KeyResult::Transformed;
        }
        if key == '^' || key == '(' || key == '+' {
            if !st.letters.is_empty() && gate(&st.letters, &self.opt) {
                let c = st.letters.last_mut().unwrap();
                let mut ok = false;
                if key == '^'
                    && ((c.ch == 'a' && c.modifier != Mod::Hat)
                        || (c.ch == 'e' && c.modifier == Mod::None)
                        || (c.ch == 'o' && c.modifier != Mod::Hat))
                {
                    c.modifier = Mod::Hat;
                    ok = true;
                } else if key == '(' && c.ch == 'a' && c.modifier != Mod::Breve {
                    c.modifier = Mod::Breve;
                    ok = true;
                } else if key == '+' && ((c.ch == 'o' && c.modifier != Mod::Horn) || (c.ch == 'u' && c.modifier == Mod::None)) {
                    c.modifier = Mod::Horn;
                    ok = true;
                }
                if ok && !c.locked && c.alpha {
                    st.last_key = key;
                    return KeyResult::Transformed;
                }
            }
            return KeyResult::Rejected;
        }
        let l = &mut st.letters;
        if text::is_ascii_letter(key) {
            let kl = text::ascii_lower(key);
            if kl == 'd' && st.last_key == 'd' {
                push_letter(l, key, true);
                st.last_key = '\0';
                return KeyResult::Appended;
            }
            if kl == 'd' && l.len() == 1 && l[0].alpha && !l[0].locked && l[0].ch == 'd' && l[0].modifier == Mod::None {
                l[0].modifier = Mod::Stroke;
                st.last_key = 'd';
                return KeyResult::Transformed;
            }
            push_letter(l, key, false);
            st.last_key = '\0';
            return KeyResult::Appended;
        }
        if key.is_ascii_digit() || text::decompose(key).is_letter {
            push_letter(l, key, false);
            st.last_key = '\0';
            return KeyResult::Appended;
        }
        KeyResult::Rejected
    }

    fn render(&self, st: &State) -> Vec<char> {
        if matches!(st.phase, Phase::LiteralEscaped | Phase::LiteralOverflow) {
            return st.literal.clone();
        }
        let mut out = Vec::with_capacity(st.letters.len() + 1);
        let tgt = if st.tone != 0 { tone_target(&st.letters, self.opt.modern_tone) } else { -1 };
        for (i, l) in st.letters.iter().enumerate() {
            if !l.alpha {
                out.push(l.ch);
                continue;
            }
            let c = text::compose(l.ch, l.modifier, if i as i32 == tgt { st.tone } else { 0 }, l.upper)
                .or_else(|| text::compose(l.ch, l.modifier, 0, l.upper))
                .unwrap_or(if l.upper { text::ascii_upper(l.ch) } else { l.ch });
            out.push(c);
        }
        if st.escape_next {
            out.push('\\');
        }
        out
    }

    pub fn teacher(&self, w_as_u: bool) -> Vec<TeacherChip> {
        let s = |x: &str| -> Vec<char> { x.chars().collect() };
        let mut out: Vec<TeacherChip> = Vec::new();
        let st = &self.state;
        if self.empty() || st.phase != Phase::Composing || st.letters.is_empty() {
            if self.empty() && w_as_u && self.opt.method == Method::Telex {
                out.push(TeacherChip { glyph: s("ư"), formula: s("ư = w"), remaining_keys: s("w"), explanation: s("Gõ w để được ư") });
            }
            return out;
        }
        let last = *st.letters.last().unwrap();
        if !last.alpha || last.locked {
            return out;
        }
        let m = self.opt.method;
        // compose() == 0 in C++ is mapped to '\0' here.
        let shown = |md: Mod, tone: i32| -> char { text::compose(last.ch, md, tone, last.upper).unwrap_or('\0') };
        let cur = if shown(last.modifier, 0) != '\0' { shown(last.modifier, 0) } else { last.ch };
        let chip = |out: &mut Vec<TeacherChip>, glyph: char, keys: &[char], what: &[char]| {
            let g = vec![glyph];
            let mut formula = g.clone();
            formula.extend(" = ".chars());
            formula.push(cur);
            formula.extend(" + ".chars());
            formula.extend_from_slice(keys);
            let mut expl = s("Đã có ");
            expl.push(cur);
            expl.extend(", gõ thêm ".chars());
            expl.extend_from_slice(keys);
            expl.extend(" để ".chars());
            expl.extend_from_slice(what);
            out.push(TeacherChip { glyph: g, formula, remaining_keys: keys.to_vec(), explanation: expl });
        };
        let telex = m == Method::Telex || m == Method::SimpleTelex;
        let pick = |t: &str, v: &str, q: &str| -> Vec<char> {
            if telex {
                s(t)
            } else if m == Method::Vni {
                s(v)
            } else {
                s(q)
            }
        };
        let k_hat_a = pick("a", "6", "^");
        let k_hat_e = pick("e", "6", "^");
        let k_hat_o = pick("o", "6", "^");
        let k_horn = pick("w", "7", "+");
        let k_breve = pick("w", "8", "(");
        let k_stroke = if m == Method::Vni { s("9") } else { s("d") };
        let thanh = |c: char| -> Vec<char> {
            let mut v = s("thành ");
            v.push(c);
            v
        };
        if last.modifier == Mod::None && st.tone == 0 {
            match last.ch {
                'o' => {
                    chip(&mut out, shown(Mod::Horn, 0), &k_horn, &thanh(shown(Mod::Horn, 0)));
                    chip(&mut out, shown(Mod::Hat, 0), &k_hat_o, &thanh(shown(Mod::Hat, 0)));
                }
                'a' => {
                    chip(&mut out, shown(Mod::Breve, 0), &k_breve, &thanh(shown(Mod::Breve, 0)));
                    chip(&mut out, shown(Mod::Hat, 0), &k_hat_a, &thanh(shown(Mod::Hat, 0)));
                }
                'e' => {
                    chip(&mut out, shown(Mod::Hat, 0), &k_hat_e, &thanh(shown(Mod::Hat, 0)));
                }
                'u' => {
                    chip(&mut out, shown(Mod::Horn, 0), &k_horn, &thanh(shown(Mod::Horn, 0)));
                }
                'd' => {
                    if st.letters.len() == 1 {
                        let (g, w) = if last.upper { ('Đ', "thành Đ") } else { ('đ', "thành đ") };
                        chip(&mut out, g, &k_stroke, &s(w));
                    }
                    return out;
                }
                _ => {}
            }
        }
        // Tone chips for every vowel (a ă â e ê i o ô ơ u ư y), in the order à ả ã á ạ
        // (huyền, hỏi, ngã, sắc, nặng) — product decision requested by the user, 2026-11-28.
        if text::is_vowel_base(last.ch) && st.tone == 0 {
            const ORDER: [usize; 5] = [2, 3, 4, 1, 5];
            const TELEX_TONE: [&str; 6] = ["", "s", "f", "r", "x", "j"];
            const VNI_TONE: [&str; 6] = ["", "1", "2", "3", "4", "5"];
            const VIQR_TONE: [&str; 6] = ["", "'", "`", "?", "~", "."];
            const TONE_NAME: [&str; 6] = ["", "sắc", "huyền", "hỏi", "ngã", "nặng"];
            for t in ORDER {
                let k = if telex {
                    TELEX_TONE[t]
                } else if m == Method::Vni {
                    VNI_TONE[t]
                } else {
                    VIQR_TONE[t]
                };
                let g = shown(last.modifier, t as i32);
                if g != '\0' {
                    let mut what = s("thêm dấu ");
                    what.extend(TONE_NAME[t].chars());
                    chip(&mut out, g, &s(k), &what);
                }
            }
        }
        out
    }
}
