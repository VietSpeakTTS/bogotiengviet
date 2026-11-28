//! Production engine surface (port of input_engine.hpp / engine.cpp). No HWND, SQLite, network
//! or COM crosses this interface.
use std::collections::HashMap;
use std::sync::Arc;

use crate::composer::{ComposerOptions, KeyResult, Method, Phase, TokenComposer, Validity};
use crate::lexicon as lex;
use crate::vn_text as text;

pub type InputMethod = Method;

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Default)]
pub enum TonePlacement {
    #[default]
    Traditional,
    Modern,
}
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Default)]
pub enum EventKind {
    #[default]
    Text,
    Backspace,
    DeleteForward,
    Boundary,
    Navigation,
    SelectionChanged,
    FocusLost,
    CompositionLost,
    Paste,
    ToggleMode,
    ExternalEdit,
    ReopenOwnedRange,
}
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Default)]
pub enum BoundaryKind {
    #[default]
    None,
    Space,
    Enter,
    Tab,
    Punctuation,
}
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Default)]
pub enum Disposition {
    #[default]
    PassThrough,
    Consume,
    CancelAndPassThrough,
}
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Default)]
pub enum EditKind {
    #[default]
    None,
    ReplaceOwnedRange,
    CommitOwnedRange,
    ReleaseOwnedRange,
}
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Default)]
pub enum ApplyStatus {
    Applied,
    StateOnly,
    RejectedStaleContext,
    SubmittedUnverified,
    #[default]
    Failed,
}
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Default)]
pub enum Synchronization {
    #[default]
    None,
    VerifiedOwnedRange,
    UnverifiedShadow,
}
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Default)]
pub enum MacroCasePolicy {
    #[default]
    PreserveValue,
    SmartCase,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct EngineOptions {
    pub method: InputMethod,
    pub tone_placement: TonePlacement,
    pub vietnamese_enabled: bool,
    pub repeated_modifier_escape: bool,
    /// spelling_check
    pub spell_filter: bool,
    pub restore_invalid_on_commit: bool,
    /// free_mark_order
    pub free_typing: bool,
    pub teacher_enabled: bool,
    pub macro_enabled: bool,
    pub macro_with_digits: bool,
    /// macro_when_vietnamese_off
    pub macro_in_english: bool,
    pub macro_case_policy: MacroCasePolicy,
    pub macro_trigger_space: bool,
    pub macro_trigger_enter: bool,
    pub macro_trigger_tab: bool,
    pub macro_trigger_punctuation: bool,
    pub undo_macro: bool,
    /// standalone_w_to_u
    pub w_as_u: bool,
    pub bracket_shortcuts: bool,
    pub quick_telex: bool,
    pub auto_capitalize: bool,
    /// always honoured by the composer
    pub preserve_uppercase: bool,
    pub protect_uppercase_tokens: bool,
    pub allow_final_k: bool,
    /// HDDND -> HĐND, UBDD -> UBĐ, BCHTUW -> BCHTƯ
    pub caps_abbreviations: bool,
    pub speech_enabled: bool,
    pub reopen_previous_owned_token: bool,
}

impl Default for EngineOptions {
    fn default() -> Self {
        Self {
            method: InputMethod::Telex,
            tone_placement: TonePlacement::Traditional,
            vietnamese_enabled: true,
            repeated_modifier_escape: true,
            spell_filter: true,
            restore_invalid_on_commit: true,
            free_typing: true,
            teacher_enabled: true,
            macro_enabled: true,
            macro_with_digits: false,
            macro_in_english: false,
            macro_case_policy: MacroCasePolicy::PreserveValue,
            macro_trigger_space: true,
            macro_trigger_enter: false,
            macro_trigger_tab: false,
            macro_trigger_punctuation: false,
            undo_macro: false,
            w_as_u: false,
            bracket_shortcuts: false,
            quick_telex: false,
            auto_capitalize: false,
            preserve_uppercase: true,
            protect_uppercase_tokens: false,
            allow_final_k: false,
            caps_abbreviations: true,
            speech_enabled: false,
            reopen_previous_owned_token: false,
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct ContextStamp {
    pub focus_epoch: u64,
    pub range_id: u64,
    pub document_revision: u64,
    pub config_generation: u64,
    pub selection_collapsed: bool,
    pub at_owned_range_end: bool,
    pub sensitive_field: bool,
    pub can_verify_owned_range: bool,
}

impl Default for ContextStamp {
    fn default() -> Self {
        Self {
            focus_epoch: 0,
            range_id: 0,
            document_revision: 0,
            config_generation: 0,
            selection_collapsed: true,
            at_owned_range_end: true,
            sensitive_field: false,
            can_verify_owned_range: false,
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct InputEvent {
    pub event_id: u64,
    pub kind: EventKind,
    pub text: Vec<char>,
    pub boundary: BoundaryKind,
    pub ctrl: bool,
    pub alt: bool,
    pub shift: bool,
    pub win: bool,
    pub own_injected_event: bool,
    pub context: ContextStamp,
}

#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct Suggestion {
    pub result: Vec<char>,
    pub full_formula: Vec<char>,
    pub keys_to_press_now: Vec<char>,
    pub explanation: Vec<char>,
}

#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct CommitCandidate {
    pub event_id: u64,
    /// committed token text (no boundary)
    pub final_text: Vec<char>,
    /// text the speech subsystem may read; empty = none
    pub speech_text: Vec<char>,
    pub boundary: BoundaryKind,
    pub macro_expanded: bool,
    pub speech_requested: bool,
}

#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct EditPlan {
    pub plan_id: u64,
    pub expected: ContextStamp,
    pub disposition: Disposition,
    pub edit: EditKind,
    pub expected_owned_text: Vec<char>,
    pub replacement_nfc: Vec<char>,
    pub adapter_inserts_boundary: bool,
    /// undo-macro: replace the last verified committed range
    pub targets_last_commit: bool,
    pub suggestions: Vec<Suggestion>,
    pub commit: Option<CommitCandidate>,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct ApplyReceipt {
    pub plan_id: u64,
    pub observed: ContextStamp,
    pub status: ApplyStatus,
}

#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct ResolveResult {
    pub accepted: bool,
    pub synchronization: Synchronization,
    pub confirmed_commit: Option<CommitCandidate>,
}

// ---- Macros ---------------------------------------------------------------------------------
pub const TRIG_SPACE: u32 = 1;
pub const TRIG_ENTER: u32 = 2;
pub const TRIG_TAB: u32 = 4;
pub const TRIG_PUNCT: u32 = 8;

pub fn trigger_bit(b: BoundaryKind) -> u32 {
    match b {
        BoundaryKind::Space => TRIG_SPACE,
        BoundaryKind::Enter => TRIG_ENTER,
        BoundaryKind::Tab => TRIG_TAB,
        BoundaryKind::Punctuation => TRIG_PUNCT,
        BoundaryKind::None => 0,
    }
}

#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct MacroValue {
    pub expansion: Vec<char>,
    pub adapt_case: bool,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct MacroEntry {
    pub alias: Vec<char>,
    pub expansion: Vec<char>,
    /// empty = global; otherwise lowercase exe name / path / package family
    pub app_id: String,
    pub enabled: bool,
    pub case_sensitive: bool,
    pub adapt_case: bool,
    pub trigger_mask: u32,
}

impl Default for MacroEntry {
    fn default() -> Self {
        Self {
            alias: Vec::new(),
            expansion: Vec::new(),
            app_id: String::new(),
            enabled: true,
            case_sensitive: false,
            adapt_case: false,
            trigger_mask: TRIG_SPACE,
        }
    }
}

/// `IMacroSnapshot`.
pub trait MacroSnapshot {
    fn lookup(&self, raw_alias: &[char], boundary: BoundaryKind) -> Option<MacroValue>;
}

/// Immutable, built once and shared. Lookups are O(alias length) hashing; no SQL.
#[derive(Debug, Clone, Default)]
pub struct MacroTable {
    entries: Vec<MacroEntry>,
    global: HashMap<Vec<char>, usize>,
    scoped: HashMap<String, HashMap<Vec<char>, usize>>,
    generation: u64,
}

impl MacroTable {
    pub fn new(entries: Vec<MacroEntry>, generation: u64) -> Self {
        let mut t = MacroTable { entries, global: HashMap::new(), scoped: HashMap::new(), generation };
        for (i, e) in t.entries.iter().enumerate() {
            let key = text::alias_key(&e.alias);
            if e.app_id.is_empty() {
                t.global.entry(key).or_insert(i);
            } else {
                t.scoped.entry(e.app_id.to_ascii_lowercase()).or_default().entry(key).or_insert(i);
            }
        }
        t
    }
    pub fn find(&self, alias: &[char], app_id: &str) -> Option<&MacroEntry> {
        let key = text::alias_key(alias);
        if !app_id.is_empty() {
            if let Some(s) = self.scoped.get(&app_id.to_ascii_lowercase()) {
                if let Some(&i) = s.get(&key) {
                    return Some(&self.entries[i]);
                }
            }
        }
        self.global.get(&key).map(|&i| &self.entries[i])
    }
    pub fn generation(&self) -> u64 {
        self.generation
    }
    pub fn size(&self) -> usize {
        self.entries.len()
    }
    pub fn entries(&self) -> &[MacroEntry] {
        &self.entries
    }
}

/// Per-context view: app scope first, then global. Trigger policy is applied by the engine.
/// Borrows the options like the C++ keeps a `const EngineOptions*`.
#[derive(Debug, Clone)]
pub struct ScopedMacros<'a> {
    table: Option<Arc<MacroTable>>,
    app: String,
    opt: Option<&'a EngineOptions>,
}

impl<'a> ScopedMacros<'a> {
    pub fn new(table: Option<Arc<MacroTable>>, app_id: impl Into<String>, opt: Option<&'a EngineOptions>) -> Self {
        Self { table, app: app_id.into(), opt }
    }
    pub fn table(&self) -> Option<&MacroTable> {
        self.table.as_deref()
    }
}

impl MacroSnapshot for ScopedMacros<'_> {
    fn lookup(&self, raw: &[char], b: BoundaryKind) -> Option<MacroValue> {
        let (table, opt) = match (&self.table, self.opt) {
            (Some(t), Some(o)) if !raw.is_empty() => (t, o),
            _ => return None,
        };
        let e = table.find(raw, &self.app)?;
        if !e.enabled {
            return None;
        }
        let cfg = match b {
            BoundaryKind::Space => opt.macro_trigger_space,
            BoundaryKind::Enter => opt.macro_trigger_enter,
            BoundaryKind::Tab => opt.macro_trigger_tab,
            BoundaryKind::Punctuation => opt.macro_trigger_punctuation,
            BoundaryKind::None => return None,
        };
        if !cfg && !(b != BoundaryKind::Space && (e.trigger_mask & trigger_bit(b)) != 0) {
            return None;
        }
        let has_digit = e.alias.iter().any(|c| c.is_ascii_digit());
        if has_digit && !opt.macro_with_digits {
            return None;
        }
        if e.case_sensitive && text::to_nfc_vietnamese(&e.alias) != text::to_nfc_vietnamese(raw) {
            return None;
        }
        Some(MacroValue { expansion: e.expansion.clone(), adapt_case: e.adapt_case })
    }
}

#[derive(Debug, Clone, Copy, Default)]
pub struct EmptyMacros;

impl MacroSnapshot for EmptyMacros {
    fn lookup(&self, _: &[char], _: BoundaryKind) -> Option<MacroValue> {
        None
    }
}

// ---- Engine ---------------------------------------------------------------------------------
/// `IInputEngine`.
pub trait IInputEngine {
    fn prepare(&mut self, event: &InputEvent, macros: &dyn MacroSnapshot) -> EditPlan;
    fn resolve(&mut self, receipt: &ApplyReceipt) -> ResolveResult;
    fn reset(&mut self);
    fn set_options(&mut self, options: &EngineOptions);
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub enum SentenceStart {
    #[default]
    Unknown,
    Yes,
    No,
}

#[derive(Debug, Clone, Default)]
struct LastCommit {
    valid: bool,
    macro_: bool,
    /// expansion + boundary
    replaced_with: Vec<char>,
    raw_alias: Vec<char>,
}

#[derive(Debug, Clone, Default)]
struct Snapshot {
    tok: TokenComposer,
    suppress_once: bool,
    pending_speech: Vec<char>,
    after_terminal: bool,
    sentence: SentenceStart,
    /// the current sentence is clearly English (set at word boundaries)
    en_ctx: bool,
    last_commit: LastCommit,
}

#[derive(Debug, Clone)]
struct Pending {
    plan_id: u64,
    next: Snapshot,
    commit: Option<CommitCandidate>,
    #[allow(dead_code)]
    edit: EditKind,
}

#[derive(Debug, Clone)]
pub struct InputEngine {
    opt: EngineOptions,
    tok: TokenComposer,
    suppress_once: bool,
    pending_speech: Vec<char>,
    after_terminal: bool,
    sentence: SentenceStart,
    en_ctx: bool,
    last_commit: LastCommit,
    pending: Option<Pending>,
    next_plan_id: u64,
    next_commit_id: u64,
    invocations: u64,
    shadow: bool,
}

impl Default for InputEngine {
    fn default() -> Self {
        Self::new()
    }
}

pub fn is_boundary_punctuation(c: char) -> bool {
    if (c as u32) < 0x20 || c as u32 == 0x7F {
        return false;
    }
    if text::is_ascii_letter(c) || c.is_ascii_digit() {
        return false;
    }
    if text::decompose(c).is_letter {
        return false;
    }
    true
}

fn smart_case(typed: &[char], exp: &[char]) -> Vec<char> {
    let mut letters = 0;
    let mut all_upper = true;
    let mut first_upper = false;
    let mut first_seen = false;
    for &c in typed {
        let d = text::decompose(c);
        if !d.is_letter {
            continue;
        }
        letters += 1;
        if !first_seen {
            first_seen = true;
            first_upper = d.upper;
        }
        if !d.upper {
            all_upper = false;
        }
    }
    if letters >= 2 && all_upper {
        return text::to_upper(exp);
    }
    if first_upper {
        return capitalize_first(exp.to_vec());
    }
    exp.to_vec()
}
fn capitalize_first(mut s: Vec<char>) -> Vec<char> {
    for c in s.iter_mut() {
        if text::decompose(*c).is_letter {
            *c = text::to_upper_char(*c);
            break;
        }
    }
    s
}
/// '\0' = no boundary character.
fn boundary_char(b: BoundaryKind, t: &[char]) -> char {
    match b {
        BoundaryKind::Space => ' ',
        BoundaryKind::Enter => '\n',
        BoundaryKind::Tab => '\t',
        BoundaryKind::Punctuation => t.first().copied().unwrap_or('\0'),
        BoundaryKind::None => '\0',
    }
}
fn is_terminal(c: char) -> bool {
    c == '.' || c == '!' || c == '?'
}

impl InputEngine {
    pub fn new() -> Self {
        let mut e = InputEngine {
            opt: EngineOptions::default(),
            tok: TokenComposer::default(),
            suppress_once: false,
            pending_speech: Vec::new(),
            after_terminal: false,
            sentence: SentenceStart::Unknown,
            en_ctx: false,
            last_commit: LastCommit::default(),
            pending: None,
            next_plan_id: 1,
            next_commit_id: 1,
            invocations: 0,
            shadow: false,
        };
        e.apply_options_now();
        e
    }

    pub fn options(&self) -> &EngineOptions {
        &self.opt
    }

    // Introspection used by adapters, UI and tests.
    pub fn active_text(&self) -> Vec<char> {
        self.tok.rendered()
    }
    pub fn phase(&self) -> Phase {
        self.tok.phase()
    }
    pub fn has_pending_plan(&self) -> bool {
        self.pending.is_some()
    }
    pub fn suppress_expansion_once(&self) -> bool {
        self.suppress_once
    }
    pub fn escape_next(&self) -> bool {
        self.tok.escape_next()
    }
    pub fn english_context(&self) -> bool {
        self.en_ctx
    }
    /// Adapter saw a caret move / shortcut the engine is not told about (arrows, Home/End, Ctrl+…).
    pub fn end_english_context(&mut self) {
        self.en_ctx = false;
    }
    /// Adapter knowledge about the document position (owned test box: Yes; unknown app: Unknown).
    pub fn set_sentence_start(&mut self, s: SentenceStart) {
        self.sentence = s;
    }
    pub fn engine_invocations(&self) -> u64 {
        self.invocations
    }

    pub fn suggestions(&self) -> Vec<Suggestion> {
        if !self.opt.teacher_enabled || !self.opt.vietnamese_enabled {
            return Vec::new();
        }
        Self::chips_to_suggestions(&self.tok, &self.opt)
    }

    fn chips_to_suggestions(tok: &TokenComposer, opt: &EngineOptions) -> Vec<Suggestion> {
        tok.teacher(opt.w_as_u && opt.method == Method::Telex)
            .into_iter()
            .map(|c| Suggestion { result: c.glyph, full_formula: c.formula, keys_to_press_now: c.remaining_keys, explanation: c.explanation })
            .collect()
    }

    /// Adapter verified the exact range `text` ending at the caret; reopen it as semantic seed.
    /// Returns false if the option forbids it (unless `force`, used for owned test editors).
    pub fn reopen_owned(&mut self, t: &[char], force: bool) -> bool {
        if !force && (!self.opt.reopen_previous_owned_token || self.shadow) {
            return false;
        }
        self.pending = None;
        self.tok.seed(t, Phase::Composing);
        self.suppress_once = false;
        self.last_commit = LastCommit::default();
        true
    }

    fn composer_options(&self) -> ComposerOptions {
        let o = &self.opt;
        let full_telex = o.method == Method::Telex;
        ComposerOptions {
            method: o.method,
            modern_tone: o.tone_placement == TonePlacement::Modern,
            spelling_check: o.spell_filter,
            free_mark_order: o.free_typing,
            repeated_escape: o.repeated_modifier_escape,
            standalone_w_to_u: full_telex && o.w_as_u,
            bracket_shortcuts: full_telex && o.bracket_shortcuts,
            quick_telex: full_telex && o.quick_telex,
            protect_uppercase: o.protect_uppercase_tokens,
            allow_final_k: o.allow_final_k,
            restore_invalid_live: o.restore_invalid_on_commit && o.spell_filter,
            caps_abbreviations: o.caps_abbreviations && full_telex,
        }
    }

    fn apply_options_now(&mut self) {
        let c = self.composer_options();
        self.tok.set_options(c);
    }

    fn capture(&self) -> Snapshot {
        Snapshot {
            tok: self.tok.clone(),
            suppress_once: self.suppress_once,
            pending_speech: self.pending_speech.clone(),
            after_terminal: self.after_terminal,
            sentence: self.sentence,
            en_ctx: self.en_ctx,
            last_commit: self.last_commit.clone(),
        }
    }

    fn restore(&mut self, s: Snapshot) {
        self.tok = s.tok;
        self.suppress_once = s.suppress_once;
        self.pending_speech = s.pending_speech;
        self.after_terminal = s.after_terminal;
        self.sentence = s.sentence;
        self.en_ctx = s.en_ctx;
        self.last_commit = s.last_commit;
    }

    fn make_plan(&mut self, ev: &InputEvent, d: Disposition, k: EditKind) -> EditPlan {
        let p = EditPlan { plan_id: self.next_plan_id, expected: ev.context, disposition: d, edit: k, ..Default::default() };
        self.next_plan_id += 1;
        p
    }

    fn immediate(&mut self, ev: &InputEvent, s: Snapshot, d: Disposition, k: EditKind) -> EditPlan {
        let mut p = self.make_plan(ev, d, k);
        self.restore(s);
        p.suggestions = self.suggestions();
        p
    }

    fn set_pending(&mut self, plan_id: u64, next: Snapshot, commit: Option<CommitCandidate>, edit: EditKind) {
        self.pending = Some(Pending { plan_id, next, commit, edit });
    }

    /// Returns (final text, macro_hit).
    fn finalize_token(&self, s: &Snapshot, b: BoundaryKind, macros: &dyn MacroSnapshot) -> (Vec<char>, bool) {
        let opt = &self.opt;
        let mut macro_hit = false;
        let raw = s.tok.raw_text();
        let shown = s.tok.rendered();
        let mut final_text = shown.clone();
        let macro_allowed = opt.macro_enabled && (opt.vietnamese_enabled || opt.macro_in_english);
        if macro_allowed && !s.suppress_once {
            let mut v = macros.lookup(&raw, b);
            if v.is_none() && shown != raw {
                v = macros.lookup(&shown, b);
            }
            if let Some(v) = v {
                let mut exp = text::to_nfc_vietnamese(&v.expansion);
                if opt.macro_case_policy == MacroCasePolicy::SmartCase || v.adapt_case {
                    exp = smart_case(&raw, &exp);
                }
                final_text = exp;
                macro_hit = true;
            }
        }
        if !macro_hit
            && opt.vietnamese_enabled
            && opt.restore_invalid_on_commit
            && opt.spell_filter
            && s.tok.phase() == Phase::Composing
            && s.tok.any_transform()
        {
            let v = s.tok.validate();
            // At a word boundary an incomplete syllable is as wrong as an invalid one ("úe", "ẻu", "lă"),
            // except a lone vowel letter typed on purpose (â, ă, ê, ô, ơ, ư) or consonants only (đ).
            let mut incomplete = false;
            if v == Validity::ValidPrefix {
                let (mut letters, mut vowels) = (0usize, 0usize);
                for &c in &shown {
                    let d = text::decompose(c);
                    if !d.is_letter && !text::is_ascii_letter(c) {
                        continue;
                    }
                    letters += 1;
                    if text::is_vowel_base(if d.is_letter { d.base } else { text::ascii_lower(c) }) {
                        vowels += 1;
                    }
                }
                incomplete = vowels > 0 && letters > 1;
            }
            // Vietnamese ALL-CAPS abbreviation (HĐND, UBĐ, BCHTƯ, ÔTC): short, at most one vowel, marks the
            // user typed (AA EE OO AW OW UW DD) but no tone, and not an English word (ADD, SCHOOL stay English).
            let mut abbrev = false;
            if opt.caps_abbreviations && (v == Validity::Invalid || incomplete) && raw.len() >= 2 && raw.len() <= 8 && shown != raw {
                abbrev = raw.iter().all(|c| c.is_ascii_uppercase());
                let mut vowels = 0usize;
                for &c in &shown {
                    let d = text::decompose(c);
                    if d.tone != 0 {
                        abbrev = false;
                    }
                    if d.is_letter && text::is_vowel_base(d.base) {
                        vowels += 1;
                    }
                }
                abbrev = abbrev && vowels <= 1 && !lex::is_english_word(&raw);
            }
            if (v == Validity::Invalid || incomplete) && !abbrev {
                final_text = raw.clone();
            }
        }
        // Doubled Telex TONE key inside a word (office, current, tariff, possess): the second key
        // cancelled the tone and swallowed a letter. When more letters follow the pair, the user was
        // typing a foreign word, not escaping: commit the keys as typed. A trailing pair (mixx -> mix)
        // and doubled MARK keys (gooogle -> google, DDDR) stay escapes. No dictionary involved.
        if !macro_hit
            && opt.vietnamese_enabled
            && opt.restore_invalid_on_commit
            && opt.spell_filter
            && (opt.method == InputMethod::Telex || opt.method == InputMethod::SimpleTelex)
            && s.tok.phase() == Phase::LiteralEscaped
            && raw.len() > shown.len()
        {
            let ascii = raw.iter().all(|&c| text::is_ascii_letter(c));
            let mut mid_pair = false;
            let mut i = 0;
            while ascii && i + 2 < raw.len() {
                let k1 = text::ascii_lower(raw[i]);
                let k2 = text::ascii_lower(raw[i + 1]);
                if k1 == k2 && matches!(k1, 's' | 'f' | 'r' | 'x' | 'j') {
                    mid_pair = true;
                }
                i += 1;
            }
            if ascii && mid_pair {
                final_text = raw.clone();
            }
        }
        // Small English dictionary (consulted only here, at the word boundary). A transformed token
        // whose keys spell a common English word is committed as typed when its Vietnamese form is not
        // a common syllable (more -> mỏe, post -> pót). Short words (his/hí, car/cả) and common
        // syllables (there/thể) stay Vietnamese unless the sentence is already English.
        if !macro_hit
            && opt.vietnamese_enabled
            && opt.restore_invalid_on_commit
            && opt.spell_filter
            && final_text != raw
            && s.tok.phase() == Phase::Composing
            && lex::is_english_word(&raw)
        {
            // an escape (off -> of) is always honoured
            let protected_vn = raw.len() <= 3 || lex::is_common_vietnamese(&final_text);
            if !protected_vn || s.en_ctx {
                final_text = raw.clone();
            }
        }
        if opt.auto_capitalize && s.sentence == SentenceStart::Yes {
            final_text = capitalize_first(final_text);
        }
        (text::to_nfc_vietnamese(&final_text), macro_hit)
    }

    pub fn prepare(&mut self, ev: &InputEvent, macros: &dyn MacroSnapshot) -> EditPlan {
        self.invocations += 1;
        self.pending = None; // one unresolved plan at a time; a newer event supersedes it
        let mut s = self.capture();

        fn release_all(s: &mut Snapshot, keep_sentence: bool) {
            s.tok.reset();
            s.pending_speech.clear();
            s.suppress_once = false;
            s.last_commit = LastCommit::default();
            s.after_terminal = false;
            s.en_ctx = false;
            if !keep_sentence {
                s.sentence = SentenceStart::Unknown;
            }
        }

        if ev.own_injected_event {
            return self.immediate(ev, s, Disposition::PassThrough, EditKind::None);
        }
        if ev.context.sensitive_field {
            let had = !s.tok.empty();
            release_all(&mut s, false);
            return self.immediate(ev, s, Disposition::PassThrough, if had { EditKind::ReleaseOwnedRange } else { EditKind::None });
        }

        let boundary: BoundaryKind;
        let btext: Vec<char>;

        match ev.kind {
            EventKind::Text => {
                if ev.text.is_empty() {
                    return self.immediate(ev, s, Disposition::PassThrough, EditKind::None);
                }
                let c = ev.text[0];
                if c == ' ' {
                    boundary = BoundaryKind::Space;
                    btext = Vec::new();
                } else if c == '\n' || c == '\r' {
                    boundary = BoundaryKind::Enter;
                    btext = Vec::new();
                } else if c == '\t' {
                    boundary = BoundaryKind::Tab;
                    btext = Vec::new();
                } else if !self.opt.vietnamese_enabled {
                    let wordish = text::is_ascii_letter(c) || c.is_ascii_digit() || text::decompose(c).is_letter;
                    if self.opt.macro_in_english && self.opt.macro_enabled && wordish {
                        let old = s.tok.rendered();
                        if s.tok.empty() {
                            s.tok.seed(&[c], Phase::LiteralEscaped);
                        } else {
                            s.tok.push(c);
                        }
                        let mut p = self.make_plan(ev, Disposition::Consume, EditKind::ReplaceOwnedRange);
                        p.expected_owned_text = old;
                        p.replacement_nfc = s.tok.rendered();
                        self.set_pending(p.plan_id, s, None, p.edit);
                        return p;
                    }
                    if !s.tok.empty() && is_boundary_punctuation(c) {
                        boundary = BoundaryKind::Punctuation;
                        btext = vec![c];
                    } else {
                        s.after_terminal = false;
                        return self.immediate(ev, s, Disposition::PassThrough, EditKind::None);
                    }
                } else {
                    s.pending_speech.clear();
                    if s.tok.accepts_key(c) {
                        let old = s.tok.rendered();
                        let r = s.tok.push(c);
                        if r != KeyResult::Rejected {
                            s.suppress_once = false;
                            s.after_terminal = false;
                            s.last_commit = LastCommit::default();
                            let mut p = self.make_plan(ev, Disposition::Consume, EditKind::ReplaceOwnedRange);
                            p.expected_owned_text = old;
                            p.replacement_nfc = s.tok.rendered();
                            if self.opt.teacher_enabled {
                                p.suggestions = Self::chips_to_suggestions(&s.tok, &self.opt);
                            }
                            self.set_pending(p.plan_id, s, None, p.edit);
                            return p;
                        }
                    }
                    boundary = BoundaryKind::Punctuation;
                    btext = vec![c];
                }
            }
            EventKind::Boundary => {
                boundary = ev.boundary;
                btext = ev.text.clone();
                if boundary == BoundaryKind::Punctuation && btext.is_empty() {
                    return self.immediate(ev, s, Disposition::PassThrough, EditKind::None);
                }
            }
            EventKind::Backspace => {
                if !s.tok.empty() {
                    let old = s.tok.rendered();
                    s.tok.backspace();
                    s.suppress_once = false;
                    let mut p = self.make_plan(ev, Disposition::Consume, EditKind::ReplaceOwnedRange);
                    p.expected_owned_text = old;
                    p.replacement_nfc = s.tok.rendered();
                    self.set_pending(p.plan_id, s, None, p.edit);
                    return p;
                }
                s.en_ctx = false; // deleting into committed text: the English sentence is being rewritten
                if self.opt.undo_macro && !self.shadow && s.last_commit.valid && s.last_commit.macro_ && ev.context.can_verify_owned_range {
                    let mut p = self.make_plan(ev, Disposition::Consume, EditKind::ReplaceOwnedRange);
                    p.targets_last_commit = true;
                    p.expected_owned_text = s.last_commit.replaced_with.clone();
                    p.replacement_nfc = s.last_commit.raw_alias.clone();
                    let alias = s.last_commit.raw_alias.clone();
                    s.tok.seed(&alias, Phase::LiteralEscaped);
                    s.suppress_once = true;
                    s.last_commit = LastCommit::default();
                    s.pending_speech.clear();
                    self.set_pending(p.plan_id, s, None, p.edit);
                    return p;
                }
                s.last_commit = LastCommit::default();
                s.pending_speech.clear();
                s.after_terminal = false;
                return self.immediate(ev, s, Disposition::PassThrough, EditKind::None);
            }
            EventKind::ToggleMode => {
                let had = !s.tok.empty();
                s.tok.reset();
                s.pending_speech.clear();
                s.suppress_once = false;
                s.last_commit = LastCommit::default();
                return self.immediate(ev, s, Disposition::Consume, if had { EditKind::ReleaseOwnedRange } else { EditKind::None });
            }
            EventKind::ReopenOwnedRange => {
                if !self.opt.reopen_previous_owned_token || self.shadow || !ev.context.can_verify_owned_range || ev.text.is_empty() {
                    return self.immediate(ev, s, Disposition::PassThrough, EditKind::None);
                }
                s.tok.seed(&ev.text, Phase::Composing);
                s.suppress_once = false;
                s.last_commit = LastCommit::default();
                s.pending_speech.clear();
                return self.immediate(ev, s, Disposition::Consume, EditKind::None);
            }
            EventKind::DeleteForward
            | EventKind::Navigation
            | EventKind::SelectionChanged
            | EventKind::FocusLost
            | EventKind::CompositionLost
            | EventKind::Paste
            | EventKind::ExternalEdit => {
                let had = !s.tok.empty();
                // The echo of our own commit (the composition ending, the caret moving after it — the TSF
                // adapter reports those as SelectionChanged) must not end an English sentence; arrows, focus
                // changes, paste, forward delete and real external edits do.
                let keep_ctx = ev.kind == EventKind::SelectionChanged || ev.kind == EventKind::CompositionLost;
                let ctx = s.en_ctx;
                release_all(&mut s, false);
                if keep_ctx {
                    s.en_ctx = ctx;
                }
                return self.immediate(ev, s, Disposition::PassThrough, if had { EditKind::ReleaseOwnedRange } else { EditKind::None });
            }
        }

        // ---- Boundary handling ----
        let bch = boundary_char(boundary, &btext);
        if s.tok.empty() {
            if boundary == BoundaryKind::Space && !s.pending_speech.is_empty() && self.opt.speech_enabled && self.opt.vietnamese_enabled {
                let mut p = self.make_plan(ev, Disposition::Consume, EditKind::CommitOwnedRange);
                p.replacement_nfc = vec![' '];
                p.adapter_inserts_boundary = true;
                let cc = CommitCandidate {
                    boundary,
                    speech_text: s.pending_speech.clone(),
                    speech_requested: true,
                    ..Default::default()
                };
                p.commit = Some(cc.clone());
                s.pending_speech.clear();
                if s.after_terminal {
                    s.sentence = SentenceStart::Yes;
                }
                s.after_terminal = false;
                self.set_pending(p.plan_id, s, Some(cc), p.edit);
                return p;
            }
            if boundary == BoundaryKind::Enter || (boundary == BoundaryKind::Punctuation && is_terminal(bch)) {
                s.en_ctx = false;
            }
            match boundary {
                BoundaryKind::Space => {
                    if s.after_terminal {
                        s.sentence = SentenceStart::Yes;
                    }
                    s.after_terminal = false;
                }
                BoundaryKind::Enter => {
                    s.sentence = SentenceStart::Yes;
                    s.after_terminal = false;
                }
                BoundaryKind::Punctuation => {
                    s.after_terminal = is_terminal(bch);
                    s.sentence = SentenceStart::No;
                }
                _ => s.after_terminal = false,
            }
            if boundary != BoundaryKind::Space {
                s.pending_speech.clear();
            }
            s.last_commit = LastCommit::default();
            return self.immediate(ev, s, Disposition::PassThrough, EditKind::None);
        }

        let old = s.tok.rendered();
        let raw_alias = s.tok.raw_text();
        let (final_text, macro_hit) = self.finalize_token(&s, boundary, macros);
        // English sentence context: opened by a word that is certainly English (a Vietnamese-looking
        // token committed back to its keys, or a dictionary word that is not a common syllable);
        // closed by any word committed with Vietnamese letters, by Enter and by . ! ?
        if !macro_hit {
            let mut vn = false;
            let mut ascii = !final_text.is_empty();
            for &c in &final_text {
                if c as u32 > 0x7F {
                    vn = true;
                }
                if !text::is_ascii_letter(c) {
                    ascii = false;
                }
            }
            if vn {
                s.en_ctx = false;
            } else if ascii && (old != final_text || (lex::is_english_word(&final_text) && !lex::is_common_vietnamese(&final_text))) {
                s.en_ctx = true;
            }
        }
        if boundary == BoundaryKind::Enter || (boundary == BoundaryKind::Punctuation && is_terminal(bch)) {
            s.en_ctx = false;
        }
        let mut p = self.make_plan(ev, Disposition::Consume, EditKind::CommitOwnedRange);
        p.expected_owned_text = old;
        p.replacement_nfc = final_text.clone();
        if bch != '\0' {
            p.replacement_nfc.push(bch);
        }
        p.adapter_inserts_boundary = bch != '\0';
        let mut cc = CommitCandidate { final_text: final_text.clone(), boundary, macro_expanded: macro_hit, ..Default::default() };
        let speak = self.opt.speech_enabled && self.opt.vietnamese_enabled && !final_text.is_empty();
        if speak && boundary == BoundaryKind::Space {
            cc.speech_text = final_text.clone();
            cc.speech_requested = true;
            s.pending_speech.clear();
        } else if speak && boundary == BoundaryKind::Punctuation {
            s.pending_speech = final_text.clone();
        } else {
            s.pending_speech.clear();
        }
        p.commit = Some(cc.clone());
        s.last_commit.valid = true;
        s.last_commit.macro_ = macro_hit;
        s.last_commit.replaced_with = p.replacement_nfc.clone();
        s.last_commit.raw_alias = raw_alias;
        s.tok.reset();
        s.suppress_once = false;
        match boundary {
            BoundaryKind::Enter => {
                s.sentence = SentenceStart::Yes;
                s.after_terminal = false;
            }
            BoundaryKind::Punctuation => {
                s.after_terminal = is_terminal(bch);
                s.sentence = SentenceStart::No;
            }
            _ => {
                s.after_terminal = false;
                s.sentence = SentenceStart::No;
            }
        }
        self.set_pending(p.plan_id, s, Some(cc), p.edit);
        p
    }

    pub fn resolve(&mut self, r: &ApplyReceipt) -> ResolveResult {
        let mut out = ResolveResult::default();
        match &self.pending {
            Some(p) if p.plan_id == r.plan_id => {}
            _ => return out, // unknown, duplicate or superseded
        }
        let pend = self.pending.take().unwrap();
        match r.status {
            ApplyStatus::Applied => {
                self.restore(pend.next);
                self.shadow = false;
                out.accepted = true;
                out.synchronization = Synchronization::VerifiedOwnedRange;
                if let Some(mut c) = pend.commit {
                    c.event_id = self.next_commit_id;
                    self.next_commit_id += 1;
                    if !c.speech_requested {
                        c.speech_text.clear();
                    }
                    out.confirmed_commit = Some(c);
                }
            }
            ApplyStatus::SubmittedUnverified => {
                self.restore(pend.next);
                self.shadow = true;
                self.last_commit = LastCommit::default();
                self.pending_speech.clear();
                out.accepted = true;
                out.synchronization = Synchronization::UnverifiedShadow;
            }
            ApplyStatus::StateOnly => {
                // No write happened for an edit plan: ownership cannot be trusted any more.
                self.tok.reset();
                self.suppress_once = false;
                self.last_commit = LastCommit::default();
                self.pending_speech.clear();
                out.accepted = true;
            }
            ApplyStatus::RejectedStaleContext | ApplyStatus::Failed => {
                self.tok.reset();
                self.suppress_once = false;
                self.last_commit = LastCommit::default();
                self.pending_speech.clear();
                out.accepted = false;
            }
        }
        out
    }

    pub fn reset(&mut self) {
        self.pending = None;
        self.tok.reset();
        self.suppress_once = false;
        self.pending_speech.clear();
        self.after_terminal = false;
        self.sentence = SentenceStart::Unknown;
        self.en_ctx = false;
        self.last_commit = LastCommit::default();
        self.shadow = false;
    }

    pub fn set_options(&mut self, o: &EngineOptions) {
        // Options change only at a token boundary. Adapters send ToggleMode first so the
        // displayed token is released; here we make sure no stale token survives.
        self.opt = o.clone();
        self.pending = None;
        self.tok.reset();
        self.apply_options_now();
        self.suppress_once = false;
    }
}

impl IInputEngine for InputEngine {
    fn prepare(&mut self, event: &InputEvent, macros: &dyn MacroSnapshot) -> EditPlan {
        InputEngine::prepare(self, event, macros)
    }
    fn resolve(&mut self, receipt: &ApplyReceipt) -> ResolveResult {
        InputEngine::resolve(self, receipt)
    }
    fn reset(&mut self) {
        InputEngine::reset(self)
    }
    fn set_options(&mut self, options: &EngineOptions) {
        InputEngine::set_options(self, options)
    }
}
