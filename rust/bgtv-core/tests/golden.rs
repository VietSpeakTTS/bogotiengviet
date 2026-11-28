//! Golden fixture runner (port of tests/core/golden_runner.cpp): drives the production InputEngine
//! through a fake editor adapter that verifies ranges/revisions like a real adapter would.
//! Set BGTV_GOLDEN_VERBOSE=1 to print every case, BGTV_GOLDEN_FILTER=ID to run a subset.
use std::collections::BTreeMap;
use std::sync::Arc;

use bgtv_core::vn_text as text;
use bgtv_core::*;
use serde_json::Value;

static NUL: Value = Value::Null;
fn g<'a>(v: &'a Value, k: &str) -> &'a Value {
    v.get(k).unwrap_or(&NUL)
}
fn s(v: &Value) -> String {
    v.as_str().unwrap_or("").to_string()
}
fn b(v: &Value) -> bool {
    v.as_bool().unwrap_or(false)
}
fn n(v: &Value) -> f64 {
    v.as_f64().unwrap_or(0.0)
}
fn arr(v: &Value) -> &[Value] {
    v.as_array().map(|a| a.as_slice()).unwrap_or(&[])
}
fn u(v: &Value) -> Vec<char> {
    s(v).chars().collect()
}
fn q(v: &[char]) -> String {
    let mut o = String::from("\"");
    for &c in v {
        match c {
            '\n' => o.push_str("\\n"),
            '\t' => o.push_str("\\t"),
            c => o.push(c),
        }
    }
    o + "\""
}

#[derive(Clone)]
struct Editor {
    doc: Vec<char>,
    caret: usize,
    sel_start: usize,
    sel_end: usize,
    epoch: u64,
    revision: u64,
    owned: bool,
    owned_start: usize,
    owned_len: usize,
    lc_valid: bool,
    lc_start: usize,
    lc_len: usize,
}
impl Default for Editor {
    fn default() -> Self {
        Editor {
            doc: vec![],
            caret: 0,
            sel_start: 0,
            sel_end: 0,
            epoch: 1,
            revision: 1,
            owned: false,
            owned_start: 0,
            owned_len: 0,
            lc_valid: false,
            lc_start: 0,
            lc_len: 0,
        }
    }
}

struct FakeAdapter {
    eng: InputEngine,
    editors: BTreeMap<String, Editor>,
    cur: String,
    speech: Vec<Vec<char>>,
    gate: bool,
    hold_next: bool,
    held: Option<(EditPlan, InputEvent)>,
    last_receipt: ApplyReceipt,
    coord: InputCoordinator,
    engine_text_events: usize,
    opt: EngineOptions,
    table: Arc<MacroTable>,
    app: String,
}

impl FakeAdapter {
    fn new(o: EngineOptions, table: Arc<MacroTable>, app: String) -> Self {
        let mut eng = InputEngine::new();
        eng.set_options(&o);
        FakeAdapter {
            eng,
            editors: BTreeMap::new(),
            cur: "A".into(),
            speech: vec![],
            gate: false,
            hold_next: false,
            held: None,
            last_receipt: ApplyReceipt::default(),
            coord: InputCoordinator::new(),
            engine_text_events: 0,
            opt: o,
            table,
            app,
        }
    }
    fn ed(&mut self) -> &mut Editor {
        self.editors.entry(self.cur.clone()).or_default()
    }
    fn set_options(&mut self, o: EngineOptions) {
        self.opt = o;
        self.eng.set_options(&self.opt);
    }
    fn ctx(&mut self) -> ContextStamp {
        let e = self.ed();
        ContextStamp {
            focus_epoch: e.epoch,
            document_revision: e.revision,
            selection_collapsed: e.sel_start == e.sel_end,
            can_verify_owned_range: true,
            ..Default::default()
        }
    }
    fn native(&mut self, ev: &InputEvent) {
        self.delete_selection_native();
        let e = self.ed();
        match ev.kind {
            EventKind::Backspace => {
                if e.caret > 0 {
                    let st = text::last_grapheme_start(&e.doc[..e.caret]);
                    e.doc.drain(st..e.caret);
                    e.caret = st;
                }
            }
            EventKind::Text | EventKind::Paste => {
                let at = e.caret;
                e.doc.splice(at..at, ev.text.iter().copied());
                e.caret += ev.text.len();
            }
            EventKind::Boundary => {
                let c = match ev.boundary {
                    BoundaryKind::Space => Some(' '),
                    BoundaryKind::Enter => Some('\n'),
                    BoundaryKind::Tab => Some('\t'),
                    _ => ev.text.first().copied().filter(|&c| c != '\0'),
                };
                if let Some(c) = c {
                    e.doc.insert(e.caret, c);
                    e.caret += 1;
                }
            }
            _ => return,
        }
        e.revision += 1;
        e.owned = false;
        e.lc_valid = false;
    }
    fn delete_selection_native(&mut self) {
        let e = self.ed();
        if e.sel_start != e.sel_end {
            e.doc.drain(e.sel_start..e.sel_end);
            e.caret = e.sel_start;
            e.sel_end = e.sel_start;
            e.revision += 1;
            e.owned = false;
        }
    }
    fn key(&mut self, mut ev: InputEvent) {
        if self.gate {
            self.native(&ev);
            return;
        }
        self.delete_selection_native();
        ev.context = self.ctx();
        if ev.kind == EventKind::Text {
            self.engine_text_events += 1;
        }
        let view = ScopedMacros::new(Some(self.table.clone()), self.app.clone(), Some(&self.opt));
        let plan = self.eng.prepare(&ev, &view);
        if self.hold_next && plan.edit != EditKind::None {
            self.held = Some((plan, ev));
            self.hold_next = false;
            return;
        }
        self.apply(&plan, &ev);
    }
    fn apply(&mut self, plan: &EditPlan, ev: &InputEvent) {
        let mut rc = ApplyReceipt { plan_id: plan.plan_id, ..Default::default() };
        if plan.edit == EditKind::None || plan.edit == EditKind::ReleaseOwnedRange {
            if plan.edit == EditKind::ReleaseOwnedRange {
                self.ed().owned = false;
            }
            if plan.disposition == Disposition::PassThrough {
                self.native(ev);
            }
            rc.status = ApplyStatus::StateOnly;
        } else {
            let e = self.ed();
            let mut ok = plan.expected.focus_epoch == e.epoch && plan.expected.document_revision == e.revision;
            let (mut start, mut len) = (e.caret, 0usize);
            if ok {
                if plan.targets_last_commit {
                    ok = e.lc_valid && e.caret == e.lc_start + e.lc_len;
                    start = e.lc_start;
                    len = e.lc_len;
                } else if e.owned {
                    ok = e.caret == e.owned_start + e.owned_len;
                    start = e.owned_start;
                    len = e.owned_len;
                } else {
                    ok = plan.expected_owned_text.is_empty();
                }
            }
            if ok {
                ok = start + len <= e.doc.len()
                    && text::to_nfc_vietnamese(&e.doc[start..start + len]) == text::to_nfc_vietnamese(&plan.expected_owned_text);
            }
            if !ok {
                rc.status = ApplyStatus::RejectedStaleContext;
            } else {
                e.doc.splice(start..start + len, plan.replacement_nfc.iter().copied());
                e.caret = start + plan.replacement_nfc.len();
                e.revision += 1;
                e.lc_valid = false;
                if plan.edit == EditKind::CommitOwnedRange {
                    e.owned = false;
                    e.lc_valid = true;
                    e.lc_start = start;
                    e.lc_len = plan.replacement_nfc.len();
                } else {
                    e.owned = !plan.replacement_nfc.is_empty();
                    e.owned_start = start;
                    e.owned_len = plan.replacement_nfc.len();
                }
                rc.status = ApplyStatus::Applied;
            }
        }
        rc.observed = self.ctx();
        self.last_receipt = rc;
        let res = self.eng.resolve(&rc);
        if let Some(c) = res.confirmed_commit {
            if c.speech_requested {
                self.speech.push(c.speech_text);
            }
        }
    }
}

fn apply_config(o: &mut EngineOptions, cfg: &Value, unknown: &mut Vec<String>) -> bool {
    let Some(obj) = cfg.as_object() else { return true };
    for (k, v) in obj {
        let bv = b(v);
        match k.as_str() {
            "method" => match s(v).as_str() {
                "telex" => o.method = Method::Telex,
                "vni" => o.method = Method::Vni,
                "simple_telex" => o.method = Method::SimpleTelex,
                "viqr" => o.method = Method::Viqr,
                _ => return false,
            },
            "tone_placement" => {
                o.tone_placement = if s(v) == "modern" { TonePlacement::Modern } else { TonePlacement::Traditional }
            }
            "vietnamese_enabled" => o.vietnamese_enabled = bv,
            "free_mark_order" => o.free_typing = bv,
            "spelling_check" => o.spell_filter = bv,
            "restore_invalid_on_commit" => o.restore_invalid_on_commit = bv,
            "standalone_w_to_u" => o.w_as_u = bv,
            "bracket_shortcuts" => o.bracket_shortcuts = bv,
            "macro_enabled" => o.macro_enabled = bv,
            "macro_when_vietnamese_off" => o.macro_in_english = bv,
            "macro_with_digits" => o.macro_with_digits = bv,
            "macro_case_policy" => {
                o.macro_case_policy = if s(v) == "smart_case" { MacroCasePolicy::SmartCase } else { MacroCasePolicy::PreserveValue }
            }
            "macro_trigger_space" => o.macro_trigger_space = bv,
            "macro_trigger_enter" => o.macro_trigger_enter = bv,
            "macro_trigger_tab" => o.macro_trigger_tab = bv,
            "macro_trigger_punctuation" => o.macro_trigger_punctuation = bv,
            "auto_capitalize_sentence" => o.auto_capitalize = bv,
            "preserve_uppercase" => o.preserve_uppercase = bv,
            "teacher_enabled" => o.teacher_enabled = bv,
            "speech_enabled" => o.speech_enabled = bv,
            "reopen_previous_owned_token" => o.reopen_previous_owned_token = bv,
            "undo_macro" => o.undo_macro = bv,
            "quick_telex" => o.quick_telex = bv,
            "protect_uppercase_tokens" => o.protect_uppercase_tokens = bv,
            "allow_final_k" => o.allow_final_k = bv,
            _ => unknown.push(k.clone()),
        }
    }
    true
}

struct CaseResult {
    id: String,
    tier: String,
    failures: Vec<String>,
    // Final observed state (used by the differential generator below).
    doc: String,
    active: String,
    phase: String,
    suggestions: Vec<(String, String, String)>,
    speech: Vec<String>,
}

fn check_state(r: &mut CaseResult, a: &mut FakeAdapter, exp: &Value, w: &str) {
    let has = |k: &str| exp.get(k).is_some();
    if has("document") {
        let want = u(g(exp, "document"));
        let got = a.ed().doc.clone();
        if got != want {
            r.failures.push(format!("{w} document: want {} got {}", q(&want), q(&got)));
        }
    }
    if has("active_text") {
        let want = u(g(exp, "active_text"));
        if a.eng.active_text() != want {
            r.failures.push(format!("{w} active_text: want {} got {}", q(&want), q(&a.eng.active_text())));
        }
    }
    if has("phase") {
        let got = phase_name(a.eng.phase());
        if got != s(g(exp, "phase")) {
            r.failures.push(format!("{w} phase: want {} got {got}", s(g(exp, "phase"))));
        }
    }
    if has("speech") {
        let want: Vec<Vec<char>> = arr(g(exp, "speech")).iter().map(u).collect();
        if want != a.speech {
            let gs: Vec<String> = a.speech.iter().map(|x| q(x)).collect();
            r.failures.push(format!("{w} speech mismatch, got [{}]", gs.join(" ")));
        }
    }
    if has("suggestions") {
        let got = a.eng.suggestions();
        let want = arr(g(exp, "suggestions"));
        let mut ok = got.len() == want.len();
        let mut i = 0;
        while ok && i < want.len() {
            let st = |x: &[char]| x.iter().collect::<String>();
            ok = st(&got[i].result) == s(g(&want[i], "glyph"))
                && st(&got[i].full_formula) == s(g(&want[i], "formula"))
                && st(&got[i].keys_to_press_now) == s(g(&want[i], "remaining_keys"));
            i += 1;
        }
        if !ok {
            let gs: Vec<String> = got.iter().map(|x| format!("[{}]", x.full_formula.iter().collect::<String>())).collect();
            r.failures.push(format!("{w} suggestions mismatch, got {}", gs.join(" ")));
        }
    }
    if let Some(od) = g(exp, "other_documents").as_object() {
        for (id, v) in od {
            let want = u(v);
            let got = a.editors.entry(id.clone()).or_default().doc.clone();
            if got != want {
                r.failures.push(format!("{w} other_documents[{id}]: want {} got {}", q(&want), q(&got)));
            }
        }
    }
    if has("suppress_expansion_once") && b(g(exp, "suppress_expansion_once")) != a.eng.suppress_expansion_once() {
        r.failures.push(format!("{w} suppress_expansion_once mismatch"));
    }
    if has("escape_next") && b(g(exp, "escape_next")) != a.eng.escape_next() {
        r.failures.push(format!("{w} escape_next mismatch"));
    }
}

fn text_event(c: char) -> InputEvent {
    let mut ev = InputEvent::default();
    match c {
        ' ' => {
            ev.kind = EventKind::Boundary;
            ev.boundary = BoundaryKind::Space;
        }
        '\n' => {
            ev.kind = EventKind::Boundary;
            ev.boundary = BoundaryKind::Enter;
        }
        '\t' => {
            ev.kind = EventKind::Boundary;
            ev.boundary = BoundaryKind::Tab;
        }
        _ => {
            ev.kind = EventKind::Text;
            ev.text = vec![c];
        }
    }
    ev
}

fn run_case(c: &Value) -> CaseResult {
    let mut r = CaseResult {
        id: s(g(c, "id")),
        tier: s(g(c, "tier")),
        failures: vec![],
        doc: String::new(),
        active: String::new(),
        phase: String::new(),
        suggestions: vec![],
        speech: vec![],
    };
    let mut opt = EngineOptions::default();
    let mut unknown = vec![];
    if !apply_config(&mut opt, g(c, "config"), &mut unknown) {
        r.failures.push("unsupported config value".into());
        return r;
    }
    let fx = g(c, "fixtures");
    let mut rows = vec![];
    for m in arr(g(c, "macro_rows")) {
        let mut e = MacroEntry { alias: u(g(m, "alias")), expansion: u(g(m, "replacement")), ..Default::default() };
        if s(g(m, "scope")) == "app" {
            e.app_id = s(g(m, "app_id"));
        }
        rows.push(e);
    }
    let table = Arc::new(MacroTable::new(rows, 1));
    let mut a = FakeAdapter::new(opt, table, s(g(fx, "app_id")));
    a.cur = if fx.get("initial_editor_id").is_some() { s(g(fx, "initial_editor_id")) } else { "A".into() };
    {
        let e0 = a.ed();
        e0.doc = u(g(fx, "initial_document"));
        e0.caret = if fx.get("caret_utf16").is_some() { n(g(fx, "caret_utf16")) as usize } else { e0.doc.len() };
    }
    a.gate = b(g(fx, "secure_input")) || b(g(fx, "app_excluded"));
    let empty_doc = a.ed().doc.is_empty();
    a.eng.set_sentence_start(if empty_doc { SentenceStart::Yes } else { SentenceStart::Unknown });
    let mut epoch_counter: u64 = 1;

    for ev in arr(g(c, "events")) {
        let t = s(g(ev, "type"));
        match t.as_str() {
            "text" => {
                for ch in u(g(ev, "text")) {
                    a.key(text_event(ch));
                }
            }
            "key" => {
                let cnt = if ev.get("count").is_some() { n(g(ev, "count")) as i32 } else { 1 };
                let k = s(g(ev, "key"));
                for _ in 0..cnt {
                    let mut ie = InputEvent::default();
                    match k.as_str() {
                        "SPACE" => {
                            ie.kind = EventKind::Boundary;
                            ie.boundary = BoundaryKind::Space;
                        }
                        "ENTER" => {
                            ie.kind = EventKind::Boundary;
                            ie.boundary = BoundaryKind::Enter;
                        }
                        "TAB" => {
                            ie.kind = EventKind::Boundary;
                            ie.boundary = BoundaryKind::Tab;
                        }
                        "BACKSPACE" => ie.kind = EventKind::Backspace,
                        _ => {
                            r.failures.push(format!("unknown key {k}"));
                            break;
                        }
                    }
                    a.key(ie);
                }
            }
            "assert" => check_state(&mut r, &mut a, ev, "intermediate"),
            "paste" => {
                let mut ie = InputEvent { kind: EventKind::Paste, text: u(g(ev, "text")), ..Default::default() };
                if a.gate {
                    a.native(&ie);
                } else {
                    ie.context = a.ctx();
                    let p = a.eng.prepare(&ie, &EmptyMacros);
                    a.apply(&p, &ie);
                }
            }
            "set_mode" => {
                let mut ie = InputEvent { kind: EventKind::ToggleMode, ..Default::default() };
                ie.context = a.ctx();
                let p = a.eng.prepare(&ie, &EmptyMacros);
                a.apply(&p, &ie);
                let mut o = a.opt.clone();
                let mut sub = ev.clone();
                if let Some(m) = sub.as_object_mut() {
                    m.remove("type");
                }
                let mut u2 = vec![];
                apply_config(&mut o, &sub, &mut u2);
                a.set_options(o);
            }
            "focus_change" => {
                let mut ie = InputEvent { kind: EventKind::FocusLost, ..Default::default() };
                ie.context = a.ctx();
                let p = a.eng.prepare(&ie, &EmptyMacros);
                a.apply(&p, &ie);
                a.eng.reset();
                a.cur = s(g(ev, "editor_id"));
                epoch_counter += 1;
                let ne = a.ed();
                ne.doc = u(g(ev, "document"));
                ne.caret = n(g(ev, "caret_utf16")) as usize;
                ne.epoch = epoch_counter + 100;
            }
            "external_replace_document" => {
                {
                    let e = a.ed();
                    e.doc = u(g(ev, "text"));
                    e.caret = n(g(ev, "caret_utf16")) as usize;
                    e.revision += 1;
                    e.owned = false;
                    e.lc_valid = false;
                }
                let mut ie = InputEvent { kind: EventKind::ExternalEdit, ..Default::default() };
                ie.context = a.ctx();
                let p = a.eng.prepare(&ie, &EmptyMacros);
                let rc = ApplyReceipt { plan_id: p.plan_id, observed: a.ctx(), status: ApplyStatus::StateOnly };
                a.eng.resolve(&rc);
            }
            "external_selection" => {
                {
                    let e = a.ed();
                    e.sel_start = n(g(ev, "start_utf16")) as usize;
                    e.sel_end = n(g(ev, "end_utf16")) as usize;
                    e.caret = e.sel_end;
                    e.owned = false;
                }
                let mut ie = InputEvent { kind: EventKind::SelectionChanged, ..Default::default() };
                ie.context = a.ctx();
                let _ = a.eng.prepare(&ie, &EmptyMacros);
            }
            "seed_owned_range" => {
                let doc = {
                    let e = a.ed();
                    e.doc = u(g(ev, "text"));
                    e.caret = e.doc.len();
                    e.owned = true;
                    e.owned_start = 0;
                    e.owned_len = e.doc.len();
                    e.revision += 1;
                    e.doc.clone()
                };
                a.eng.reopen_owned(&doc, true);
            }
            "reopen_owned_range" => {
                let range = arr(g(ev, "range"));
                let s0 = n(&range[0]) as usize;
                let s1 = n(&range[1]) as usize;
                let txt = u(g(ev, "text"));
                let verified = {
                    let e = a.ed();
                    b(g(ev, "verified")) && s1 <= e.doc.len() && s0 <= s1 && e.doc[s0..s1] == txt[..] && e.caret == s1
                };
                if verified {
                    let mut ie = InputEvent { kind: EventKind::ReopenOwnedRange, text: txt, ..Default::default() };
                    ie.context = a.ctx();
                    let p = a.eng.prepare(&ie, &EmptyMacros);
                    if p.disposition == Disposition::Consume {
                        let e = a.ed();
                        e.owned = true;
                        e.owned_start = s0;
                        e.owned_len = s1 - s0;
                    }
                }
            }
            "injected_text" => {
                // Own injected output: dropped by the self-injection guard, never reaches the engine.
                if s(g(ev, "source_tag")) != "this_adapter" {
                    for ch in u(g(ev, "text")) {
                        a.key(text_event(ch));
                    }
                }
            }
            "repeat_last_apply_ack" => {
                let rc = a.last_receipt;
                let res = a.eng.resolve(&rc);
                if res.accepted {
                    r.failures.push("duplicate receipt was accepted".into());
                }
                if let Some(c) = res.confirmed_commit {
                    if c.speech_requested {
                        a.speech.push(c.speech_text);
                    }
                }
            }
            "hold_next_apply" => a.hold_next = true,
            "release_pending_apply" => {
                if let Some((p, e)) = a.held.take() {
                    a.apply(&p, &e);
                }
            }
            "physical_key_with_two_observers" => {
                let ctx_id = 42;
                a.coord.claim(ctx_id, if s(g(ev, "owner")) == "tsf" { AdapterId::Tsf } else { AdapterId::Hook });
                for obs in [AdapterId::Tsf, AdapterId::Hook] {
                    if a.coord.should_handle(ctx_id, obs) {
                        for ch in u(g(ev, "text")) {
                            a.key(text_event(ch));
                        }
                    }
                }
            }
            _ => r.failures.push(format!("unknown event type: {t}")),
        }
    }
    check_state(&mut r, &mut a, g(c, "expected"), "final");
    r.doc = a.ed().doc.iter().collect();
    r.active = a.eng.active_text().iter().collect();
    r.phase = phase_name(a.eng.phase()).to_string();
    r.speech = a.speech.iter().map(|x| x.iter().collect()).collect();
    let st = |x: &[char]| x.iter().collect::<String>();
    r.suggestions =
        a.eng.suggestions().iter().map(|x| (st(&x.result), st(&x.full_formula), st(&x.keys_to_press_now))).collect();
    for asr in arr(g(g(c, "expected"), "assertions")) {
        match s(asr).as_str() {
            "Engine invocation count is zero." => {
                if a.eng.engine_invocations() != 0 {
                    r.failures.push("engine was invoked under gate".into());
                }
            }
            "Exactly two TextKey events reach the engine." => {
                if a.engine_text_events != 2 {
                    r.failures.push(format!("engine received {} text events", a.engine_text_events));
                }
            }
            _ => {}
        }
    }
    r
}

#[test]
fn golden_cases() {
    // Same inputs as CMake's `add_test(golden ...)`: golden_cases.json + advanced_cases.json.
    let dir = concat!(env!("CARGO_MANIFEST_DIR"), "/../../tests/");
    let verbose = std::env::var("BGTV_GOLDEN_VERBOSE").is_ok();
    let filter = std::env::var("BGTV_GOLDEN_FILTER").unwrap_or_default();
    let mut tiers: BTreeMap<String, (usize, usize)> = BTreeMap::new();
    let (mut total, mut passed) = (0, 0);
    let mut failed_ids = vec![];
    let mut all_cases = vec![];
    for f in ["golden_cases.json", "advanced_cases.json"] {
        let data = std::fs::read_to_string(format!("{dir}{f}")).unwrap_or_else(|e| panic!("read {f}: {e}"));
        let root: Value = serde_json::from_str(data.trim_start_matches('\u{FEFF}')).unwrap_or_else(|e| panic!("parse {f}: {e}"));
        all_cases.extend(arr(g(&root, "cases")).iter().cloned());
    }
    for c in &all_cases {
        if !filter.is_empty() && !s(g(c, "id")).contains(&filter) {
            continue;
        }
        let r = run_case(c);
        total += 1;
        let t = tiers.entry(r.tier.clone()).or_default();
        t.1 += 1;
        let pass = r.failures.is_empty();
        if pass {
            passed += 1;
            t.0 += 1;
        } else {
            failed_ids.push(r.id.clone());
        }
        if !pass || verbose {
            println!("{} {:<28} [{}]", if pass { "PASS" } else { "FAIL" }, r.id, r.tier);
            for m in &r.failures {
                println!("     - {m}");
            }
        }
    }
    println!("\n== Golden results ==");
    for (k, v) in &tiers {
        println!("  {:<22} {}/{}", k, v.0, v.1);
    }
    println!("  TOTAL                  {passed}/{total}");
    assert!(total > 0, "no golden cases found");
    assert_eq!(passed, total, "failing golden cases: {failed_ids:?}");
}

/// Differential generator (ignored by default). Writes random cases whose `expected` block is what
/// this Rust port produces; feeding the file to the C++ `bgtv_golden.exe` checks the C++ agrees.
///   set BGTV_DIFF_OUT=path.json && cargo test --release --test golden -- --ignored
#[test]
#[ignore]
fn generate_differential_cases() {
    let Ok(out) = std::env::var("BGTV_DIFF_OUT") else { return };
    let count: usize = std::env::var("BGTV_DIFF_COUNT").ok().and_then(|x| x.parse().ok()).unwrap_or(3000);
    let mut seed: u64 = std::env::var("BGTV_DIFF_SEED").ok().and_then(|x| x.parse().ok()).unwrap_or(0x5EED_2026_1128);
    let mut rnd = move || {
        seed ^= seed << 13;
        seed ^= seed >> 7;
        seed ^= seed << 17;
        (seed >> 32) as usize
    };
    let methods = ["telex", "telex", "telex", "vni", "simple_telex", "viqr"];
    let bools = [
        "free_mark_order", "spelling_check", "restore_invalid_on_commit", "standalone_w_to_u", "bracket_shortcuts",
        "macro_enabled", "macro_when_vietnamese_off", "macro_with_digits", "macro_trigger_space", "macro_trigger_enter",
        "macro_trigger_tab", "macro_trigger_punctuation", "auto_capitalize_sentence", "teacher_enabled", "speech_enabled",
        "undo_macro", "quick_telex", "protect_uppercase_tokens", "allow_final_k",
    ];
    let defaults_true = ["free_mark_order", "spelling_check", "restore_invalid_on_commit", "macro_enabled", "macro_trigger_space", "teacher_enabled"];
    let words = [
        "vieetj", "nguwowif", "dduwowcj", "tieengs", "hoaf", "thuys", "khuyeenr", "dowwnload", "office", "current", "there",
        "more", "post", "car", "his", "HDDND", "UBDD", "BCHTUW", "API", "HTTP", "Vieejt", "VIEETJ", "gif", "quas", "giuwx",
        "uow", "w", "[", "]", "mixx", "gooogle", "tariff", "the", "and", "chairs", "nuts", "vn", "ko", "hs", "Vn", "KO",
        "vie6t5", "ngu7o7i2", "d9u7o7c5", "a8n", "to^i", "vie^.t", "d\\d", "a''", "o+", "ddd", "aaa", "duowng", "thuowr",
        "khoong", "nghieeng", "ddeen", "laf", "hoaf", "cuar", "luaatj", "ngoaif", "xoong", "oaij", "uyeen", "gin", "ginf",
    ];
    let alphabet: Vec<char> = "aeiouydwsfrxjzqtnghcmplbvkAEOWDSJF0123456789.,?!'`~^(+\\[]-éươđ".chars().collect();
    let mut cases = vec![];
    for i in 0..count {
        let mut cfg = serde_json::Map::new();
        cfg.insert("method".into(), Value::from(methods[rnd() % methods.len()]));
        cfg.insert("tone_placement".into(), Value::from(if rnd() % 2 == 0 { "traditional" } else { "modern" }));
        cfg.insert("vietnamese_enabled".into(), Value::from(rnd() % 10 != 0));
        cfg.insert("macro_case_policy".into(), Value::from(if rnd() % 2 == 0 { "preserve_value" } else { "smart_case" }));
        for k in bools {
            let def = defaults_true.contains(&k);
            let v = if rnd() % 3 == 0 { !def } else { def };
            cfg.insert(k.into(), Value::from(v));
        }
        let mut events = vec![];
        let n_ev = 1 + rnd() % 6;
        for _ in 0..n_ev {
            match rnd() % 10 {
                0..=4 => {
                    let mut t = String::from(words[rnd() % words.len()]);
                    if rnd() % 3 == 0 {
                        t.push([' ', ' ', ' ', '\n', '\t', '.', ',', '?'][rnd() % 8]);
                    }
                    events.push(serde_json::json!({"type": "text", "text": t}));
                }
                5 | 6 => {
                    let len = 1 + rnd() % 8;
                    let t: String = (0..len).map(|_| alphabet[rnd() % alphabet.len()]).collect();
                    events.push(serde_json::json!({"type": "text", "text": t}));
                }
                7 => events.push(serde_json::json!({"type": "key", "key": "BACKSPACE", "count": 1 + rnd() % 3})),
                8 => {
                    let k = ["SPACE", "ENTER", "TAB"][rnd() % 3];
                    events.push(serde_json::json!({"type": "key", "key": k}))
                }
                _ => events.push(serde_json::json!({"type": "text", "text": " "})),
            }
        }
        let macro_rows = serde_json::json!([
            {"alias": "vn", "replacement": "Việt Nam", "scope": "global"},
            {"alias": "ko", "replacement": "không", "scope": "global"},
            {"alias": "hs", "replacement": "học sinh", "scope": "global"},
            {"alias": "a1", "replacement": "alpha one", "scope": "global"}
        ]);
        let initial = ["", "", "", "Xin chào. "][rnd() % 4];
        let mut case = serde_json::json!({
            "id": format!("DIFF-{i:05}"),
            "tier": "differential",
            "config": Value::Object(cfg),
            "fixtures": {"app_id": "notepad.exe", "initial_document": initial},
            "macro_rows": macro_rows,
            "events": events,
            "expected": {}
        });
        let r = run_case(&case);
        let sugg: Vec<Value> = r
            .suggestions
            .iter()
            .map(|(gl, f, k)| serde_json::json!({"glyph": gl, "formula": f, "remaining_keys": k}))
            .collect();
        case["expected"] = serde_json::json!({
            "document": r.doc, "active_text": r.active, "phase": r.phase, "speech": r.speech, "suggestions": sugg
        });
        cases.push(case);
    }
    let root = serde_json::json!({"cases": cases});
    std::fs::write(&out, serde_json::to_string_pretty(&root).unwrap()).unwrap();
    println!("wrote {count} differential cases to {out}");
}
